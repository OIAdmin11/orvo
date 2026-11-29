#!/usr/bin/env python3
"""Home Assistant's device coordinator polls a satellite with short side connections
(describe -> info -> close) every ~30 s. Check that such a poll, in the middle of a reply,
gets its info and leaves the satellite connection and the reply alone (fw <= 1.5.1 dropped
both), and that a side connection asking for run-satellite does take over."""
import asyncio, os, subprocess, sys, time
import numpy as np
from wyoming.client import AsyncTcpClient
from wyoming.satellite import RunSatellite
from wyoming.audio import AudioChunk, AudioStart, AudioStop
from wyoming.info import Describe, Info
from wyoming.snd import Played

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PORT = 10792


async def next_of(c, typ, timeout):
    end = time.time() + timeout
    while time.time() < end:
        ev = await asyncio.wait_for(c.read_event(), max(0.1, end - time.time()))
        if ev is None:
            return None
        if ev.type == typ:
            return ev
    return None


async def main():
    sim = subprocess.Popen([os.path.join(ROOT, "tools/sim/orvo_sim"), "--port", str(PORT), "--duration", "8"],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    time.sleep(0.3)
    ok = True
    sat = AsyncTcpClient("127.0.0.1", PORT); await sat.connect()
    await sat.write_event(RunSatellite().event())
    rate = 22050
    x = (6000 * np.sin(2 * np.pi * 440 * np.arange(int(1.5 * rate)) / rate)).astype(np.int16)
    await sat.write_event(AudioStart(rate=rate, width=2, channels=1).event())
    for i in range(0, len(x) // 2, 1024):
        await sat.write_event(AudioChunk(rate=rate, width=2, channels=1, audio=x[i:i + 1024].tobytes()).event())
    # coordinator poll in the middle of the reply
    side = AsyncTcpClient("127.0.0.1", PORT); await side.connect()
    await side.write_event(Describe().event())
    info = await next_of(side, "info", 2)
    await side.disconnect()
    print("side describe -> info:", "ok" if info and Info.from_event(info).satellite else "MISSING")
    ok &= bool(info)
    for i in range(len(x) // 2 - (len(x) // 2) % 1024, len(x), 1024):
        await sat.write_event(AudioChunk(rate=rate, width=2, channels=1, audio=x[i:i + 1024].tobytes()).event())
    await sat.write_event(AudioStop().event())
    played = await next_of(sat, Played().event().type, 4)
    print("reply still played on the satellite connection:", "ok" if played else "NO")
    ok &= bool(played)
    # a new connection that asks to be the satellite takes over
    new = AsyncTcpClient("127.0.0.1", PORT); await new.connect()
    await new.write_event(RunSatellite().event())
    rp = await next_of(new, "run-pipeline", 2)
    print("run-satellite on a new connection takes over:", "ok" if rp else "NO")
    ok &= bool(rp)
    await new.disconnect()
    out = sim.communicate(timeout=15)[0]
    replaced = out.count("replaced by new connection")
    print("satellite replacements logged:", replaced, "(expected 1)")
    ok &= replaced == 1
    print("PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


asyncio.run(main())
