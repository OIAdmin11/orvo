#!/usr/bin/env python3
"""End-to-end voice tests on a PC: orvo_sim (real firmware logic) <-> fake_ha.py (real wyoming lib).

For each scenario it
  1. synthesizes what *you* say into a 16 kHz "microphone recording" with Piper
     (LibriTTS-R speaker, different from Orvo's reply voice),
  2. starts tools/sim/orvo_sim (Wyoming satellite + face director + renderer),
  3. runs the fake Home Assistant against it,
  4. checks the face timeline (expected faces in order) and renders a captioned GIF + MP4.

  python run_scenarios.py --voices DIR [--wake-model hey_orvo.tflite] [--out ../../previews]
DIR must contain libritts.onnx(.json) (your voice), lessac.onnx(.json) (Orvo's voice) and, for
real wake word detection, melspectrogram.onnx + embedding_model.onnx.
"""
import argparse, json, os, subprocess, sys, time, wave
import numpy as np
from scipy import signal
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
SIM = os.path.join(ROOT, "tools", "sim", "orvo_sim")

SCENARIOS = {
    "kitchen-lights": {
        "say": [("Hey Orvo,", "turn on the kitchen lights.")],
        "expect": ["listening", "thinking", "talking", "happy"],
        "tail_s": 5.0,
    },
    "good-night": {
        "say": [("Hey Orvo,", "good night.")],
        "expect": ["listening", "thinking", "talking", "sleepy"],
        "tail_s": 5.0,
    },
    "timer": {
        "say": [("Hey Orvo,", "set a timer for five seconds.")],
        "expect": ["listening", "thinking", "talking", "thinking", "happy", "listening", "happy"],
        "tail_s": 14.0,
    },
    "not-understood": {
        "say": [("Hey Orvo,", "flibber the garage wobble.")],
        "expect": ["listening", "thinking", "talking", "confused"],
        "tail_s": 5.0,
    },
    "coffee": {
        "say": [("Hey Orvo,", "make me a coffee.")],
        "expect": ["listening", "thinking", "talking", "drinking"],
        "tail_s": 8.0,
    },
}


def synth(voice, text, speaker, length=1.0):
    from piper import SynthesisConfig
    ch = list(voice.synthesize(text, syn_config=SynthesisConfig(speaker_id=speaker, length_scale=length)))
    a = np.concatenate([c.audio_int16_array for c in ch]).astype(np.float32)
    a = signal.resample_poly(a, 320, 441)
    env = np.convolve(np.abs(a), np.ones(160) / 160, mode="same")
    idx = np.where(env > 0.03 * env.max())[0]
    a = a[max(0, idx[0] - 300): idx[-1] + 600]
    return (a / np.abs(a).max() * 14000).astype(np.int16)


def write_wav(path, pcm, rate=16000):
    with wave.open(path, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate); w.writeframes(pcm.tobytes())


def build_mic(voice, sc, speaker):
    parts, t = [np.zeros(int(1.6 * 16000), np.int16)], 1.6
    cmds = []
    for wake, cmd in sc["say"]:
        w = synth(voice, wake, speaker); parts.append(w); t += len(w) / 16000
        wake_end = t
        g = np.zeros(int(0.35 * 16000), np.int16); parts.append(g); t += 0.35
        c = synth(voice, cmd, speaker); parts.append(c); t += len(c) / 16000
        cmds.append({"text": (wake + " " + cmd).replace("Hey Orvo, ", "").strip(" ."),
                     "wake_end_ms": int(wake_end * 1000), "cmd_start_ms": int((wake_end + 0.35) * 1000),
                     "cmd_end_ms": int(t * 1000), "spoken": f"{wake} {cmd}"})
        parts.append(np.zeros(int(12 * 16000), np.int16)); t += 12
    return np.concatenate(parts), cmds


def face_runs(sidecar):
    lines = open(sidecar).read().strip().split("\n")
    hdr = lines[0].split()
    frames = [l.split() for l in lines[1:]]
    runs = []
    for f in frames:
        if not runs or runs[-1][0] != f[2]:
            runs.append([f[2], float(f[1]), f[3]])
    return hdr, frames, runs


def render(name, out_dir, frames_path, sidecar, ha_log, sim_log, mic_pcm, spk_wav, fps):
    hdr, frames, runs = face_runs(sidecar)
    W, H, CAP = 400, 240, 64
    font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 13)
    bold = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 13)
    small = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 11)
    ha = json.load(open(ha_log))["log"]
    mic_start = None
    for l in open(sim_log):
        ts, msg = l.rstrip("\n").split("\t", 1)
        if msg.startswith("mic: test recording starts"):
            mic_start = float(ts)
    sim_events = [(float(l.split("\t", 1)[0]), l.rstrip("\n").split("\t", 1)[1]) for l in open(sim_log)]
    tts_spans, cur = [], None
    for ts, msg in sim_events:
        if msg.startswith("voice event tts-start"): cur = ts
        if msg.startswith("voice event tts-end") and cur: tts_spans.append((cur, ts)); cur = None
    replies = [(e["t"], e["msg"].split('"')[1]) for e in ha if e["kind"] == "tts" and e["msg"].startswith("synthesize")]
    said = json.load(open(ha_log))["results"]["interactions"]
    # captions
    def caption(t):
        you = orvo = None
        for it in said:
            s = mic_start + (it["wake_end_ms"] / 1000 - 1.1)
            e = mic_start + it["cmd_end_ms"] / 1000 + 0.6
            if s <= t <= e: you = it["spoken"]
        for (a, b), (_, txt) in zip(tts_spans, replies):
            if a - 0.1 <= t <= b + 0.4: orvo = txt
        last = None
        for e in ha:
            if e["t"] <= t and e["kind"] in ("wake", "vad", "stt", "tts", "played", "timer"):
                last = e
        return you, orvo, last
    raw = open(frames_path, "rb").read()
    n = len(raw) // (W * H * 3)
    imgs = []
    for i in range(min(n, len(frames))):
        t = float(frames[i][1])
        im = Image.new("RGB", (W, H + CAP), (24, 30, 28))
        im.paste(Image.frombytes("RGB", (W, H), raw[i * W * H * 3:(i + 1) * W * H * 3]), (0, 0))
        d = ImageDraw.Draw(im)
        you, orvo, last = caption(t)
        y = H + 6
        if you:
            d.text((8, y), "You:", font=bold, fill=(255, 214, 120)); d.text((46, y), you, font=font, fill=(255, 255, 255))
        if orvo:
            d.text((8, y + 18), "Orvo:", font=bold, fill=(143, 207, 184)); d.text((52, y + 18), orvo, font=font, fill=(255, 255, 255))
        face = frames[i][2]
        st = f"face: {face}" + ("  (idle)" if frames[i][3] == "idle" else "")
        d.text((8, y + 38), st, font=small, fill=(170, 180, 176))
        if last is not None and t - last["t"] < 2.5:
            m = last["msg"]
            m = m if len(m) < 44 else m[:41] + "..."
            d.text((150, y + 38), "HA: " + m, font=small, fill=(170, 180, 176))
        imgs.append(im)
    gif = os.path.join(out_dir, f"voice-{name}.gif")
    p = subprocess.Popen(["ffmpeg", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H + CAP}",
                          "-r", str(fps), "-i", "-", "-vf",
                          "split[a][b];[a]palettegen=max_colors=96:stats_mode=full[p];[b][p]paletteuse=dither=none",
                          "-loop", "0", gif], stdin=subprocess.PIPE)
    for im in imgs: p.stdin.write(im.tobytes())
    p.stdin.close(); p.wait()
    # MP4 with sound: your voice (mic) + Orvo's speaker output, aligned on the wall clock
    t0 = float(frames[0][1])
    total = len(imgs) / fps
    mix = np.zeros(int(total * 16000) + 16000, np.float32)
    off = int((mic_start - t0) * 16000)
    m = mic_pcm.astype(np.float32)[: max(0, len(mix) - off)]
    if off >= 0: mix[off: off + len(m)] += m * 0.8
    with wave.open(spk_wav) as w:
        spk = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(np.float32)
    pos = 0
    for (a, b) in tts_spans:
        L = int((b - a) * 16000)
        seg = spk[pos: pos + L]; pos += L
        o = int((a - t0) * 16000)
        if 0 <= o < len(mix): mix[o: o + len(seg)] += seg[: len(mix) - o]
    wav = os.path.join(out_dir, f".mix-{name}.wav")
    write_wav(wav, np.clip(mix, -32768, 32767).astype(np.int16))
    mp4 = os.path.join(out_dir, f"voice-{name}.mp4")
    p = subprocess.Popen(["ffmpeg", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H + CAP}",
                          "-r", str(fps), "-i", "-", "-i", wav, "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20",
                          "-c:a", "aac", "-b:a", "96k", "-shortest", "-movflags", "+faststart", mp4], stdin=subprocess.PIPE)
    for im in imgs: p.stdin.write(im.tobytes())
    p.stdin.close(); p.wait()
    os.remove(wav)
    return gif, mp4, runs


def check(runs, expect):
    seq = [r[0] for r in runs if r[2] == "voice" or r[0] in expect]
    i = 0
    for f in seq:
        if i < len(expect) and f == expect[i]: i += 1
    return i == len(expect), seq


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--voices", required=True)
    ap.add_argument("--wake-model", default=None)
    ap.add_argument("--out", default=os.path.join(ROOT, "previews"))
    ap.add_argument("--only", nargs="*")
    ap.add_argument("--fps", type=int, default=15)
    ap.add_argument("--port", type=int, default=10790)
    ap.add_argument("--speaker", type=int, default=163)
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    work = os.path.join("/tmp", "orvo-e2e"); os.makedirs(work, exist_ok=True)
    from piper import PiperVoice
    me = PiperVoice.load(os.path.join(args.voices, "libritts.onnx"))
    summary = {}
    for name, sc in SCENARIOS.items():
        if args.only and name not in args.only: continue
        mic, cmds = build_mic(me, sc, args.speaker)
        mic_wav = os.path.join(work, f"{name}-mic.wav"); write_wav(mic_wav, mic)
        script = os.path.join(work, f"{name}.json"); json.dump({"commands": cmds}, open(script, "w"))
        dur = cmds[-1]["cmd_end_ms"] / 1000 + sc["tail_s"] + 6
        frames = os.path.join(work, f"{name}.rgb")
        sim_log = os.path.join(work, f"{name}-sim.log")
        spk = os.path.join(work, f"{name}-spk.wav")
        ha_log = os.path.join(work, f"{name}-ha.json")
        print(f"\n=== {name}: \"{cmds[0]['spoken']}\"  ({dur:.0f} s)")
        sim = subprocess.Popen([SIM, "--port", str(args.port), "--mic", mic_wav, "--frames", frames, "--fps", str(args.fps),
                                "--duration", f"{dur:.1f}", "--spk-out", spk, "--log", sim_log, "--start", "happy",
                                "--dwell-min", "60000", "--dwell-max", "60000"],
                               stdout=open(os.path.join(work, f"{name}-sim.out"), "w"), stderr=subprocess.STDOUT)
        time.sleep(0.3)
        ha_cmd = [sys.executable, os.path.join(HERE, "fake_ha.py"), "--port", str(args.port), "--script", script,
                  "--tts-voice", os.path.join(args.voices, "lessac.onnx"), "--log-json", ha_log, "--timeout", f"{dur - 1:.0f}"]
        if args.wake_model:
            ha_cmd += ["--wake-model", args.wake_model, "--oww-data", args.voices]
        ha = subprocess.run(ha_cmd)
        sim.wait()
        gif, mp4, runs = render(name, args.out, frames, frames + ".txt", ha_log, sim_log, mic, spk, args.fps)
        ok, seq = check(runs, sc["expect"])
        res = json.load(open(ha_log))["results"]
        summary[name] = {"ha_protocol": ha.returncode == 0, "faces_ok": ok, "faces": seq, "expected": sc["expect"],
                         "pongs": res["pongs"], "played": res["played"], "gif": gif, "mp4": mp4,
                         "wake": ("real model, best score %.3f" % res["wake_best"]) if "wake_best" in res else "scripted",
                         "detected_vs_phrase_end_ms": [(i.get("detected_ms"), i["wake_end_ms"]) for i in res["interactions"]]}
        print(json.dumps(summary[name], indent=1))
    json.dump(summary, open(os.path.join(args.out, "voice-e2e-results.json"), "w"), indent=1)
    allok = all(v["ha_protocol"] and v["faces_ok"] for v in summary.values())
    print("\nALL PASS" if allok else "\nSOME FAILED")
    sys.exit(0 if allok else 1)


if __name__ == "__main__":
    main()
