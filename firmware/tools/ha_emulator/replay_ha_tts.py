#!/usr/bin/env python3
"""Replay Home Assistant's real Wyoming TTS delivery against a live Orvo, the way HA's
wyoming/assist_satellite.py `_stream_tts` does it: audio-start (22050 Hz, 16-bit, mono, timestamp),
then 2048-byte audio-chunks written back-to-back with no pacing, then audio-stop -- while the
satellite keeps streaming its mic to us, as it does to HA. Takes over the satellite connection
(HA reconnects by itself afterwards). Stdlib only.

usage: replay_ha_tts.py HOST [seconds_of_reply ...]     e.g.  replay_ha_tts.py <orvo-ip> 8 20 30
"""
import json, math, socket, struct, sys, threading, time

RATE, CHUNK = 22050, 2048          # HA: _TTS_SAMPLE_RATE, _AUDIO_CHUNK_BYTES


def send(sock, typ, data=None, payload=b""):
    hdr = {"type": typ, "version": "1.5.4"}
    body = json.dumps(data).encode() if data else b""
    if body: hdr["data_length"] = len(body)
    if payload: hdr["payload_length"] = len(payload)
    sock.sendall(json.dumps(hdr).encode() + b"\n" + body + payload)


def reader(sock, stats, stop):
    f = sock.makefile("rb")
    while not stop.is_set():
        try:
            line = f.readline()
        except OSError:
            break
        if not line:
            stats["closed"] = True; break
        h = json.loads(line)
        if h.get("data_length"): f.read(h["data_length"])
        if h.get("payload_length"): f.read(h["payload_length"])
        t = h["type"]
        if t == "audio-chunk":
            now = time.time()
            if stats["last_mic"]: stats["mic_gap"] = max(stats["mic_gap"], now - stats["last_mic"])
            stats["last_mic"] = now; stats["mic"] += 1
        elif t == "played":
            stats["played"] = time.time()
        elif t == "ping":
            send(sock, "pong")


def tts_pcm(seconds):
    n = int(seconds * RATE)   # speech-like: 180 Hz voice with a syllable envelope
    return b"".join(struct.pack("<h", int(7000 * math.sin(2 * math.pi * 180 * i / RATE)
                                           * (0.5 + 0.5 * math.sin(2 * math.pi * 4 * i / RATE))))
                    for i in range(n))


def run(host, seconds):
    s = socket.create_connection((host, 10700), timeout=10)
    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    s.settimeout(None)   # writes block while Orvo's speaker ring is full, as with HA
    stats = {"mic": 0, "last_mic": 0, "mic_gap": 0, "played": 0, "closed": False}
    stop = threading.Event()
    th = threading.Thread(target=reader, args=(s, stats, stop), daemon=True); th.start()
    send(s, "run-satellite")
    time.sleep(2.0)
    pcm = tts_pcm(seconds)
    t0 = time.time(); ts = 0
    send(s, "audio-start", {"rate": RATE, "width": 2, "channels": 1, "timestamp": 0})
    for i in range(0, len(pcm), CHUNK):
        part = pcm[i:i + CHUNK]
        send(s, "audio-chunk", {"rate": RATE, "width": 2, "channels": 1, "timestamp": ts}, part)
        ts += int(len(part) / 2 / RATE * 1000)
    send(s, "audio-stop", {"timestamp": ts})
    sent = time.time() - t0
    while not stats["played"] and not stats["closed"] and time.time() - t0 < seconds + 15:
        time.sleep(0.05)
    played = stats["played"] - t0 if stats["played"] else None
    stop.set(); s.close()
    if played is None and stats["closed"]:
        raise ConnectionResetError("satellite connection closed before 'played'")
    ok = played is not None and seconds - 0.3 < played < seconds + 2.0 and stats["mic_gap"] < 1.0
    print(f"{seconds:5.1f} s reply ({len(pcm) // 1024} KiB): sent in {sent:.2f} s, played after "
          f"{played if played is None else round(played, 2)} s, mic chunks {stats['mic']}, "
          f"worst mic gap {stats['mic_gap'] * 1000:.0f} ms -> {'PASS' if ok else 'FAIL'}", flush=True)
    return ok


if __name__ == "__main__":
    host = sys.argv[1]
    lens = [float(x) for x in sys.argv[2:]] or [8, 20]
    res = []
    for L in lens:     # HA reconnects and takes the satellite back now and then: retry that reply
        for attempt in range(6):
            try:
                res.append(run(host, L)); break
            except OSError as e:
                print(f"{L:5.1f} s reply: connection taken back ({e.__class__.__name__}), retrying", flush=True)
                time.sleep(1)
        else:
            res.append(False)
    sys.exit(0 if all(res) else 1)
