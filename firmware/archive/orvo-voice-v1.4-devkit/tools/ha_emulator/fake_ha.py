#!/usr/bin/env python3
"""Fake Home Assistant for testing Orvo end to end on a PC.

It plays the role of HA's Wyoming integration (homeassistant/components/wyoming/
assist_satellite.py) using the real `wyoming` Python library:

  connect -> run-satellite -> describe/info -> ping/pong every 2 s
  satellite sends run-pipeline(wake -> tts, restart_on_end) and streams its mic
  -> detect -> detection -> transcribe -> voice-started -> voice-stopped -> transcript
  -> synthesize(text) -> audio-start / audio-chunk... / audio-stop (Piper TTS WAV, 22.05 kHz)
  <- played   (and timer-started / timer-finished for timer commands)

What is real and what is emulated:
  * real: Wyoming wire protocol, event order, the satellite's TCP server, mic streaming,
          TTS audio transfer + resampling + playback pacing, "played", the face director.
  * wake word: REAL detection with the trained hey_orvo.tflite on the streamed mic audio
          when --wake-model is given (needs tensorflow + onnxruntime); otherwise the
          detection is scripted at the known end of "Hey Orvo" in the test audio.
  * VAD: real energy-based voice start/stop on the streamed audio.
  * STT + intent: emulated -- the transcript is the text we synthesized for the mic, and a
          tiny rule table produces HA-style responses ("Turned on the lights").

Usage (normally via run_scenarios.py):
  fake_ha.py --port 10700 --script scenario.json [--wake-model hey_orvo.tflite --oww-data DIR]
"""
import argparse, asyncio, io, json, os, sys, time, wave
import numpy as np
from wyoming.client import AsyncTcpClient
from wyoming.event import Event
from wyoming.info import Describe, Info
from wyoming.ping import Ping, Pong
from wyoming.satellite import RunSatellite
from wyoming.pipeline import RunPipeline
from wyoming.wake import Detect, Detection
from wyoming.asr import Transcribe, Transcript
from wyoming.vad import VoiceStarted, VoiceStopped
from wyoming.tts import Synthesize, SynthesizeVoice
from wyoming.audio import AudioChunk, AudioStart, AudioStop
from wyoming.snd import Played
from wyoming.error import Error
from wyoming.timer import TimerStarted, TimerFinished

LOG = []


def log(kind, msg):
    t = time.time()
    LOG.append({"t": t, "kind": kind, "msg": msg})
    print(f"[fake-ha {time.strftime('%H:%M:%S', time.localtime(t))}.{int(t * 1000) % 1000:03d}] {kind:10s} {msg}", flush=True)


# --------------------------------------------------------------------------- "intent" stand-in
def respond(transcript):
    t = transcript.lower()
    if "good night" in t or "goodnight" in t:
        return "Good night! I turned off all the lights.", None
    if "kitchen" in t and "on" in t:
        return "Turned on the lights.", None
    if "timer" in t:
        return "Timer set for 5 seconds.", {"seconds": 5}
    if "coffee" in t or "ready bull" in t:
        return "Starting the coffee maker.", None
    return "Sorry, I couldn't understand that.", None


class WakeDetector:
    """openWakeWord-style detector: mel + embedding ONNX models + our classifier TFLite."""

    def __init__(self, model, data):
        import onnxruntime as ort
        import tensorflow as tf
        self.mel = ort.InferenceSession(os.path.join(data, "melspectrogram.onnx"))
        self.emb = ort.InferenceSession(os.path.join(data, "embedding_model.onnx"))
        self.cls = tf.lite.Interpreter(model_path=model)
        self.cls.allocate_tensors()
        self.i = self.cls.get_input_details()[0]["index"]
        self.o = self.cls.get_output_details()[0]["index"]
        self.buf = np.zeros(0, np.int16)
        self.pending = 0
        self.best = 0.0

    def feed(self, pcm):
        """Returns score for each 80 ms hop."""
        self.buf = np.concatenate([self.buf, pcm])[-int(2.2 * 16000):]
        self.pending += len(pcm)
        scores = []
        while self.pending >= 1280:
            self.pending -= 1280
            if len(self.buf) < int(2.0 * 16000):
                continue
            x = self.buf[None, :].astype(np.float32)
            spec = np.squeeze(self.mel.run(None, {"input": x})[0], axis=1)[0] / 10.0 + 2.0
            starts = list(range(0, spec.shape[0] - 76 + 1, 8))[-16:]
            wins = np.stack([spec[s:s + 76] for s in starts])[:, :, :, None].astype(np.float32)
            e = self.emb.run(None, {"input_1": wins})[0].reshape(1, 16, 96).astype(np.float32)
            self.cls.set_tensor(self.i, e)
            self.cls.invoke()
            s = float(self.cls.get_tensor(self.o)[0, 0])
            self.best = max(self.best, s)
            scores.append(s)
        return scores


def tts_wav(voice, text):
    from piper import SynthesisConfig
    chunks = list(voice.synthesize(text, syn_config=SynthesisConfig(length_scale=1.0)))
    pcm = np.concatenate([c.audio_int16_array for c in chunks])
    return chunks[0].sample_rate, pcm


async def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=10700)
    ap.add_argument("--script", required=True, help="scenario JSON written by run_scenarios.py")
    ap.add_argument("--tts-voice", required=True, help="Piper voice .onnx for Orvo's replies")
    ap.add_argument("--wake-model", default=None)
    ap.add_argument("--oww-data", default=None)
    ap.add_argument("--threshold", type=float, default=0.5)
    ap.add_argument("--log-json", default=None)
    ap.add_argument("--timeout", type=float, default=40)
    args = ap.parse_args()
    sc = json.load(open(args.script))
    from piper import PiperVoice
    voice = PiperVoice.load(args.tts_voice)
    det = WakeDetector(args.wake_model, args.oww_data) if args.wake_model else None
    log("setup", f"wake word: {'REAL hey_orvo model @' + str(args.threshold) if det else 'scripted (no model)'}")

    client = None
    for _ in range(100):
        try:
            client = AsyncTcpClient(args.host, args.port)
            await client.connect()
            break
        except OSError:
            client = None
            await asyncio.sleep(0.1)
    if client is None:
        sys.exit("could not connect to the satellite")
    log("connect", f"connected to satellite at {args.host}:{args.port}")
    await client.write_event(RunSatellite().event())
    await client.write_event(Describe().event())

    results = {"info": None, "pongs": 0, "played": 0, "interactions": [], "wake_scores": [], "errors": []}
    state = {"stage": "idle", "audio_ms": 0, "pipeline": False}
    commands = list(sc["commands"])        # [{"text":..., "wake_end_ms":..., "cmd_end_ms":...}]
    cur = None
    vad = {"speech_ms": 0, "silence_ms": 0, "started": False}
    played_evt = asyncio.Event()
    t_start = time.time()

    async def pinger():
        while True:
            await asyncio.sleep(2)
            await client.write_event(Ping(text="fake-ha").event())

    ping_task = asyncio.create_task(pinger())

    async def run_reply(text, timer):
        if timer:
            await client.write_event(TimerStarted(id="t1", total_seconds=timer["seconds"], name=None,
                                                  start_hours=0, start_minutes=0,
                                                  start_seconds=timer["seconds"]).event())
            log("timer", f"timer-started {timer['seconds']} s")
        await client.write_event(Synthesize(text=text, voice=SynthesizeVoice(name="en_US-lessac-medium", language="en_US")).event())
        log("tts", f"synthesize \"{text}\"")
        rate, pcm = tts_wav(voice, text)
        played_evt.clear()
        await client.write_event(AudioStart(rate=rate, width=2, channels=1, timestamp=0).event())
        ts = 0
        for i in range(0, len(pcm), 1024):     # HA streams faster than real time
            seg = pcm[i:i + 1024]
            await client.write_event(AudioChunk(rate=rate, width=2, channels=1, audio=seg.tobytes(), timestamp=ts).event())
            ts += int(len(seg) * 1000 / rate)
        await client.write_event(AudioStop(timestamp=ts).event())
        log("tts", f"sent {len(pcm) / rate:.2f} s of {rate} Hz reply audio, waiting for played")
        try:
            await asyncio.wait_for(played_evt.wait(), timeout=len(pcm) / rate + 5)
            log("played", "satellite reported played")
        except asyncio.TimeoutError:
            log("FAIL", "no played event")
            results["errors"].append("no played")
        if timer:
            await asyncio.sleep(timer["seconds"])
            await client.write_event(TimerFinished(id="t1").event())
            log("timer", "timer-finished")

    reply_task = None
    while time.time() - t_start < args.timeout:
        try:
            ev = await asyncio.wait_for(client.read_event(), timeout=1.0)
        except asyncio.TimeoutError:
            if not commands and cur is None and (reply_task is None or reply_task.done()):
                break
            continue
        if ev is None:
            if commands or cur is not None:
                log("FAIL", "satellite disconnected mid-test")
                results["errors"].append("disconnected")
            else:
                log("close", "satellite closed the connection (end of test)")
            break
        if Info.is_type(ev.type):
            info = Info.from_event(ev)
            results["info"] = ev.data
            log("info", f"satellite name={info.satellite.name if info.satellite else None} mic={ev.data.get('mic', [{}])[0].get('mic_format')}")
        elif Pong.is_type(ev.type):
            results["pongs"] += 1
        elif Ping.is_type(ev.type):
            await client.write_event(Pong(text=Ping.from_event(ev).text).event())
        elif Played.is_type(ev.type):
            results["played"] += 1
            played_evt.set()
            if state["stage"] == "reply":
                state["stage"] = "wake"        # restart_on_end: HA starts the next wake run
                await client.write_event(Detect(names=None).event())
        elif RunPipeline.is_type(ev.type):
            rp = RunPipeline.from_event(ev)
            log("pipeline", f"run-pipeline {rp.start_stage.value}->{rp.end_stage.value} restart_on_end={rp.restart_on_end}")
            state["pipeline"] = True
            state["stage"] = "wake"
            await client.write_event(Detect(names=None).event())
        elif AudioChunk.is_type(ev.type):
            ch = AudioChunk.from_event(ev)
            pcm = np.frombuffer(ch.audio, np.int16)
            ms = int(len(pcm) * 1000 / ch.rate)
            state["audio_ms"] += ms
            now_ms = state["audio_ms"]
            if not state["pipeline"]:
                continue
            if state["stage"] == "wake":
                fired = False
                if det:
                    scores = det.feed(pcm)
                    if scores:
                        results["wake_scores"].append([now_ms, max(scores)])
                    fired = any(s >= args.threshold for s in scores)
                elif commands and now_ms >= commands[0]["wake_end_ms"]:
                    fired = True
                if fired:
                    if not commands:
                        log("FAIL", f"false wake at {now_ms} ms")
                        results["errors"].append(f"false wake at {now_ms} ms")
                        continue
                    cur = commands.pop(0)
                    cur["detected_ms"] = now_ms
                    log("wake", f"wake word detected at mic t={now_ms} ms (phrase ended at {cur['wake_end_ms']} ms)")
                    await client.write_event(Detection(name="hey_orvo", timestamp=now_ms).event())
                    await client.write_event(Transcribe(language="en").event())
                    state["stage"] = "stt"
                    vad.update(speech_ms=0, silence_ms=0, started=False)
                    if det:
                        det.buf = np.zeros(0, np.int16)
            elif state["stage"] == "stt":
                rms = float(np.sqrt(np.mean(pcm.astype(np.float32) ** 2)))
                loud = rms > 300
                if loud:
                    vad["speech_ms"] += ms; vad["silence_ms"] = 0
                else:
                    vad["silence_ms"] += ms
                if not vad["started"] and vad["speech_ms"] >= 128:
                    vad["started"] = True
                    await client.write_event(VoiceStarted(timestamp=now_ms).event())
                    log("vad", f"voice-started at {now_ms} ms")
                if vad["started"] and vad["silence_ms"] >= 700:
                    await client.write_event(VoiceStopped(timestamp=now_ms).event())
                    log("vad", f"voice-stopped at {now_ms} ms (command ended at {cur['cmd_end_ms']} ms)")
                    await client.write_event(Transcript(text=cur["text"]).event())
                    log("stt", f"transcript \"{cur['text']}\" (emulated STT)")
                    state["stage"] = "intent"
                    text, timer = respond(cur["text"])
                    cur["response"] = text
                    results["interactions"].append(dict(cur))
                    await asyncio.sleep(1.0)            # "thinking" (intent + TTS synthesis time)
                    state["stage"] = "reply"
                    reply_task = asyncio.create_task(run_reply(text, timer))
                    cur = None
        else:
            log("event", ev.type)
    ping_task.cancel()
    results["elapsed_s"] = time.time() - t_start
    if det:
        results["wake_best"] = det.best
    if args.log_json:
        json.dump({"results": results, "log": LOG}, open(args.log_json, "w"), indent=1)
    ok = (results["info"] is not None and results["played"] == len(results["interactions"]) == len(sc["commands"])
          and not results["errors"])
    log("RESULT", "PASS" if ok else f"FAIL {results['errors']}")
    await client.disconnect()
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    asyncio.run(main())
