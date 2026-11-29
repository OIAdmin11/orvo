#!/usr/bin/env python3
"""Check Orvo's reply-audio path bit-for-bit-ish: send a known 22.05 kHz stereo-free test signal
over Wyoming, capture what the satellite "played" (orvo_sim --spk-out), and compare with a
reference 22.05k -> 16k resample (pass "odd" to split samples across chunks). Also checks that 'played' arrives about when playback ends."""
import asyncio, os, subprocess, sys, time, wave
import numpy as np
from scipy import signal
from wyoming.client import AsyncTcpClient
from wyoming.satellite import RunSatellite
from wyoming.audio import AudioChunk, AudioStart, AudioStop
from wyoming.snd import Played

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PORT = 10791
ODD = "odd" in sys.argv[1:]


async def main():
    out = "/tmp/orvo-audio-test.wav"
    sim = subprocess.Popen([os.path.join(ROOT, "tools/sim/orvo_sim"), "--port", str(PORT), "--duration", "6",
                            "--spk-out", out], stdout=subprocess.DEVNULL)
    time.sleep(0.3)
    c = AsyncTcpClient("127.0.0.1", PORT); await c.connect()
    await c.write_event(RunSatellite().event())
    rate = 22050
    t = np.arange(int(1.5 * rate)) / rate
    x = (6000 * np.sin(2 * np.pi * 440 * t) + 3000 * np.sin(2 * np.pi * 1870 * t) * (t > 0.5)).astype(np.int16)
    await c.write_event(AudioStart(rate=rate, width=2, channels=1).event())
    raw = x.tobytes()
    step = 1023 if ODD else 2048        # "odd": chunks that split samples (streamed TTS can do that)
    for i in range(0, len(raw), step):
        await c.write_event(AudioChunk(rate=rate, width=2, channels=1, audio=raw[i:i + step]).event())
    await c.write_event(AudioStop().event())
    t0 = time.time()
    while True:
        ev = await asyncio.wait_for(c.read_event(), 5)
        if Played.is_type(ev.type):
            break
    dt = time.time() - t0
    await c.disconnect()
    sim.wait()
    w = wave.open(out)
    y = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(np.float32)
    ref = signal.resample_poly(x.astype(np.float32), 320, 441)
    n = min(len(y), len(ref))
    corr = np.corrcoef(y[:n], ref[:n])[0, 1]
    err = np.sqrt(np.mean((y[:n] - ref[:n]) ** 2)) / np.sqrt(np.mean(ref[:n] ** 2))
    print(f"played after {dt:.2f} s for {len(x) / rate:.2f} s of audio; got {len(y)} samples (expected ~{len(ref)})")
    print(f"correlation with reference resample {corr:.5f}, relative RMS error {err:.4f}")
    ok = corr > 0.995 and abs(len(y) - len(ref)) < 40 and len(x) / rate - 0.2 < dt < len(x) / rate + 0.8
    print("PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


asyncio.run(main())
