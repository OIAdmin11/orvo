#!/usr/bin/env python3
"""Train a custom openWakeWord model for "Hey Orvo" on a CPU (no GPU, no Colab).

Output: hey_orvo.tflite (+ .onnx-free Keras copy and a metrics JSON). Drop the .tflite into
Home Assistant's /share/openwakeword/ folder and pick "hey_orvo" as the wake word of the
Assist pipeline (see README "Wake word").

Pipeline (same idea as openWakeWord's automatic_model_training notebook, scaled down):
  1. Synthesize positives ("Hey Orvo" variants) with Piper's 904-speaker LibriTTS-R voice,
     with random speed / noise settings; speakers 0..799 train, 800..903 are held out.
  2. Synthesize adversarial negatives (sound-alikes, other wake words, normal commands).
  3. Augment: random gain, synthetic room reverb, coloured noise / babble at 3..30 dB SNR.
  4. Featurize with openWakeWord's frozen melspectrogram.onnx + embedding_model.onnx
     (16 x 96 embedding windows = 1.28 s).
  5. General negatives: slices of openWakeWord's pre-computed ACAV100M features (~2000 h
     corpus, 17 GB; we fetch ~3.1 GB = ~1M windows from 4 places with HTTP range requests),
     plus hard negatives mined from the first half of openWakeWord's validation features.
  6. Train openWakeWord's classifier head (Flatten -> Dense/LayerNorm/ReLU x3 -> sigmoid).
  7. Evaluate: recall on held-out speakers, false accepts/hour on the other (unseen) half of
     openWakeWord's ~11 h validation_set_features.npy. Export TFLite with input [1, 16, 96].

Usage:  python train_hey_orvo.py --data ../firmware/tools/.pc/data --out out
Needs:  pip install tensorflow-cpu onnxruntime numpy scipy piper-tts
Data:   see README (melspectrogram.onnx, embedding_model.onnx, validation_set_features.npy,
        acav_part.npy, libritts.onnx/.json).
"""
import argparse, json, os, random, sys, time
import numpy as np
from scipy import signal

SR = 16000
CLIP_S = 2.2                    # audio per training example
N_EMB = 16                      # openWakeWord window (16 x 80 ms)

POS_TEXTS = ["Hey Orvo.", "Hey Orvo!", "Hey, Orvo.", "hey orvo", "Hey Orvo?", "Hey Orvoh.",
             "Hay Orvo.", "Hey Orvo,", "Hey, Orvo!", "Heyy Orvo."]
ADV_TEXTS = [
    "Hey Arvo.", "Hey Orville.", "Hey Bravo.", "Hey Marvel.", "Hey over.", "Hey turbo.", "Hey Volvo.",
    "Hey Elvo.", "Hey Alvo.", "Hey Oreo.", "Hey Ordo.", "Hey servo.", "Hey Ava.", "Hey Arlo.", "Hey Orbit.",
    "Hey order.", "Hey Otto.", "Hey Orlando.", "Hey Oro.", "Hey Harvey.", "Hey Jarvis.", "Okay Nabu.",
    "Hey Google.", "Hey Siri.", "Alexa.", "Hey there.", "Hey!", "Hey you.", "Hey, over here.", "Orvo.",
    "Or vote.", "Our vote.", "Hey mister.", "Hey Rover.", "Hey Bruno.", "Hey Carlo.", "Hey Marlo.",
    "Turn on the kitchen lights.", "Good night.", "What's the weather like?", "Set a timer for five minutes.",
    "Turn off the lights.", "I'm going over there.", "Hey, are we ready?", "Bravo, well done.",
    "Hello, how are you?", "Let's order pizza.", "Open the garage door.", "Is the oven on?",
    "Hey, hey, hey.", "Oh, OK.", "Her vote counts.", "Hey Orca.", "Hey Orion.", "Hey Olga.",
]


def log(*a):
    print(time.strftime("%H:%M:%S"), *a, flush=True)


# ----------------------------------------------------------------------------- synthesis
def synth_set(voice, texts, n, speakers, rng):
    from piper import SynthesisConfig
    out = []
    for i in range(n):
        txt = texts[i % len(texts)] if i < len(texts) * 2 else rng.choice(texts)
        cfg = SynthesisConfig(speaker_id=int(rng.choice(speakers)), length_scale=float(rng.uniform(0.75, 1.35)),
                              noise_scale=float(rng.uniform(0.4, 0.9)), noise_w_scale=float(rng.uniform(0.5, 1.0)))
        a = np.concatenate([c.audio_int16_array for c in voice.synthesize(txt, syn_config=cfg)]).astype(np.float32)
        # 22.05k -> 16k
        a = signal.resample_poly(a, 320, 441).astype(np.float32)
        # trim leading/trailing silence (keeps the "end of word" alignment honest)
        env = np.convolve(np.abs(a), np.ones(160) / 160, mode="same")
        idx = np.where(env > 0.02 * env.max())[0]
        if len(idx): a = a[max(0, idx[0] - 400): idx[-1] + 800]
        out.append(a / (np.abs(a).max() + 1e-6))
        if (i + 1) % 1000 == 0: log(f"  synthesized {i + 1}/{n}")
    return out


# ----------------------------------------------------------------------------- augmentation
def colored_noise(n, rng):
    kind = rng.integers(0, 4)
    w = rng.standard_normal(n).astype(np.float32)
    if kind == 0: return w                                   # white
    spec = np.fft.rfft(w)
    f = np.arange(len(spec)) + 1.0
    if kind == 1: spec /= np.sqrt(f)                         # pink
    elif kind == 2: spec /= f                                # brown
    else:                                                    # hum + harmonics + some pink
        spec /= np.sqrt(f)
        t = np.arange(n) / SR
        return (np.fft.irfft(spec, n) * 0.3 + sum(np.sin(2 * np.pi * h * rng.choice([50, 60]) * t) / h for h in range(1, 5))).astype(np.float32)
    return np.fft.irfft(spec, n).astype(np.float32)


def rir(rng):
    rt60 = rng.uniform(0.15, 0.8)
    n = int(SR * rt60)
    t = np.arange(n) / SR
    h = rng.standard_normal(n) * np.exp(-6.9 * t / rt60)
    h[0] = 1.0 / rng.uniform(0.2, 1.0)                       # direct path vs reverb ratio
    return (h / np.sqrt(np.sum(h ** 2))).astype(np.float32)


def place(word, rng, babble_pool, end_jitter=(0.02, 0.28)):
    """Return a CLIP_S clip with the word ending end_jitter seconds before the clip end."""
    n = int(CLIP_S * SR)
    x = np.zeros(n, np.float32)
    w = word * rng.uniform(0.15, 1.0)
    if rng.random() < 0.5:
        w = signal.fftconvolve(w, rir(rng))[: len(w) + int(0.3 * SR)]
    if rng.random() < 0.3:                                   # mild EQ (cheap mics / speakers)
        b, a = signal.butter(2, [rng.uniform(80, 400), rng.uniform(3000, 7600)], btype="band", fs=SR)
        w = signal.lfilter(b, a, w).astype(np.float32)
    end = n - int(rng.uniform(*end_jitter) * SR)
    start = end - len(w)
    if start < 0: w = w[-start:]; start = 0
    x[start:start + len(w)] += w[: n - start]
    sig_rms = np.sqrt(np.mean(w ** 2) + 1e-9)
    noise = colored_noise(n, rng)
    if babble_pool and rng.random() < 0.35:                  # other people talking
        b = babble_pool[rng.integers(len(babble_pool))]
        off = rng.integers(0, n)
        seg = np.zeros(n, np.float32); seg[off: off + len(b)] = b[: n - off]
        noise = noise * 0.3 + seg * 3.0
    snr = rng.uniform(3, 30)
    noise *= sig_rms / (np.sqrt(np.mean(noise ** 2)) + 1e-9) / (10 ** (snr / 20))
    if rng.random() < 0.08: noise *= 0                       # some clean examples
    x = x + noise
    x *= rng.uniform(0.1, 0.9) / (np.abs(x).max() + 1e-6)    # random level, no clipping
    return (x * 32767).astype(np.int16)


# ----------------------------------------------------------------------------- features
class Featurizer:
    def __init__(self, data):
        import onnxruntime as ort
        so = ort.SessionOptions(); so.intra_op_num_threads = os.cpu_count() or 4
        self.mel = ort.InferenceSession(os.path.join(data, "melspectrogram.onnx"), so)
        self.emb = ort.InferenceSession(os.path.join(data, "embedding_model.onnx"), so)

    def embeddings(self, clips):
        """clips: (B, n) int16 -> (B, E, 96) float32"""
        x = np.asarray(clips).astype(np.float32)
        spec = self.mel.run(None, {"input": x})[0]           # (B, 1, frames, 32)
        spec = np.squeeze(spec, axis=1) / 10.0 + 2.0          # openWakeWord's transform
        B, F, _ = spec.shape
        starts = list(range(0, F - 76 + 1, 8))
        wins = np.stack([spec[:, s:s + 76, :] for s in starts], axis=1)   # (B, E, 76, 32)
        e = self.emb.run(None, {"input_1": wins.reshape(-1, 76, 32, 1).astype(np.float32)})[0]
        return e.reshape(B, len(starts), 96)


def featurize(fz, clips, bs=64):
    outs = []
    for i in range(0, len(clips), bs):
        outs.append(fz.embeddings(np.stack(clips[i:i + bs])))
    return np.concatenate(outs)


# ----------------------------------------------------------------------------- model
def build_model(layer=64, blocks=2):
    import tensorflow as tf
    L = tf.keras.layers
    inp = L.Input((N_EMB, 96))
    x = L.Flatten()(inp)
    x = L.Dense(layer)(x); x = L.LayerNormalization()(x); x = L.ReLU()(x)
    for _ in range(blocks):
        x = L.Dense(layer)(x); x = L.LayerNormalization()(x); x = L.ReLU()(x)
    out = L.Dense(1, activation="sigmoid")(x)
    return tf.keras.Model(inp, out)


def fa_per_hour(model, val, thr, bs=8192):
    """Sliding 16-frame windows over the continuous validation features; count triggers
    with a 1.5 s refractory period (like a real detector)."""
    n = val.shape[0] - N_EMB + 1
    preds = np.empty(n, np.float32)
    for i in range(0, n, bs):
        j = min(n, i + bs)
        idx = np.arange(i, j)[:, None] + np.arange(N_EMB)[None, :]
        preds[i:j] = model.predict(val[idx], batch_size=bs, verbose=0)[:, 0]
    hours = val.shape[0] * 0.08 / 3600
    res = {}
    for t in thr:
        hits, last = 0, -999
        for k in np.where(preds >= t)[0]:
            if k - last > 19: hits += 1
            last = k
        res[f"{t:.2f}"] = hits / hours
    return res, hours


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--n-pos", type=int, default=6000)
    ap.add_argument("--n-adv", type=int, default=6000)
    ap.add_argument("--n-test", type=int, default=800)
    ap.add_argument("--aug-copies", type=int, default=2, help="augmented copies per positive")
    ap.add_argument("--steps", type=int, default=40000)
    ap.add_argument("--max-neg-weight", type=float, default=40.0)
    ap.add_argument("--seed", type=int, default=7)
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    rng = np.random.default_rng(args.seed); random.seed(args.seed)
    import tensorflow as tf
    tf.random.set_seed(args.seed)
    from piper import PiperVoice

    cache = os.path.join(args.out, "features.npz")
    if os.path.exists(cache):
        log("loading cached features", cache)
        z = np.load(cache)
        Xp, Xa, Xt, Xpart = z["Xp"], z["Xa"], z["Xt"], z["Xpart"]
    else:
        voice = PiperVoice.load(os.path.join(args.data, "libritts.onnx"))
        train_spk, test_spk = np.arange(0, 800), np.arange(800, 904)
        log("synthesizing positives"); pos = synth_set(voice, POS_TEXTS, args.n_pos, train_spk, rng)
        log("synthesizing held-out positives"); tst = synth_set(voice, POS_TEXTS, args.n_test, test_spk, rng)
        log("synthesizing adversarial negatives"); adv = synth_set(voice, ADV_TEXTS, args.n_adv, np.arange(904), rng)
        babble = adv[:400]
        log("augmenting")
        pos_clips = [place(w, rng, babble) for w in pos for _ in range(args.aug_copies)]
        # "partial" negatives: the same positives but cut off before the word ends
        part_clips = []
        for w in pos[: args.n_pos // 2]:
            cut = int(len(w) * rng.uniform(0.35, 0.7))
            part_clips.append(place(w[:cut], rng, babble))
        adv_clips = [place(w, rng, babble, end_jitter=(0.0, 0.6)) for w in adv for _ in range(args.aug_copies)]
        tst_clips = [place(w, rng, babble) for w in tst]
        fz = Featurizer(args.data)
        log(f"featurizing {len(pos_clips)} pos, {len(adv_clips)} adv, {len(part_clips)} partial, {len(tst_clips)} test")
        Xp = featurize(fz, pos_clips)[:, -N_EMB:]
        Xa_full = featurize(fz, adv_clips)
        E = Xa_full.shape[1]
        Xa = np.concatenate([Xa_full[:, E - N_EMB:], Xa_full[:, max(0, E - N_EMB - 2):E - 2]])   # 2 windows / clip
        Xpart = featurize(fz, part_clips)[:, -N_EMB:]
        Xt = featurize(fz, tst_clips)[:, -N_EMB:]
        np.savez_compressed(cache, Xp=Xp, Xa=Xa, Xt=Xt, Xpart=Xpart)
        log("features cached")
    log(f"shapes pos {Xp.shape} adv {Xa.shape} partial {Xpart.shape} test {Xt.shape}")

    # The ACAV100M slices were downloaded with HTTP range requests: acav_part.npy is the head
    # of the .npy (its header claims all 5.6M rows, so map only what is present) and
    # acav_slice*.raw are headerless row-aligned chunks from later in the file.
    path = os.path.join(args.data, "acav_part.npy")
    with open(path, "rb") as f:
        import numpy.lib.format as fmt
        ver = fmt.read_magic(f)
        shape, fo, dt = fmt.read_array_header_1_0(f) if ver == (1, 0) else fmt.read_array_header_2_0(f)
        off = f.tell()
    pools = []
    rows = (os.path.getsize(path) - off) // (16 * 96 * 2)
    pools.append(np.memmap(path, dtype=np.float16, mode="r", offset=off, shape=(rows, 16, 96)))
    import glob
    for sp in sorted(glob.glob(os.path.join(args.data, "acav_slice*.raw"))):
        r = os.path.getsize(sp) // (16 * 96 * 2)
        pools.append(np.memmap(sp, dtype=np.float16, mode="r", shape=(r, 16, 96)))
    sizes = np.array([len(p) for p in pools], float)
    total_rows = int(sizes.sum())
    log(f"ACAV100M negative windows available: {total_rows} in {len(pools)} slices")

    def acav_batch(n):
        k = rng.choice(len(pools), size=n, p=sizes / sizes.sum())
        out = np.empty((n, 16, 96), np.float32)
        for j in range(len(pools)):
            m = k == j
            if m.any():
                idx = np.sort(rng.integers(0, len(pools[j]), int(m.sum())))
                out[m] = np.asarray(pools[j][idx], np.float32)
        return out

    val_all = np.asarray(np.load(os.path.join(args.data, "validation_set_features.npy"), mmap_mode="r"), np.float32)
    # first half of openWakeWord's validation audio: hard-negative mining; second half: evaluation only
    half = val_all.shape[0] // 2
    val_mine, val = val_all[:half], val_all[half:]

    model = build_model()
    opt = tf.keras.optimizers.Adam(1e-3)
    bce = tf.keras.losses.BinaryCrossentropy()

    @tf.function
    def step(x, y, w):
        with tf.GradientTape() as tape:
            p = model(x, training=True)
            loss = bce(y, p, sample_weight=w)
        g = tape.gradient(loss, model.trainable_variables)
        opt.apply_gradients(zip(g, model.trainable_variables))
        return loss

    def windows(feat, idx):
        return feat[np.asarray(idx)[:, None] + np.arange(N_EMB)[None, :]]

    def mine(feat, thr=0.05, cap=60000):
        n = feat.shape[0] - N_EMB + 1
        preds = np.empty(n, np.float32)
        for i in range(0, n, 8192):
            j = min(n, i + 8192)
            preds[i:j] = model.predict(windows(feat, np.arange(i, j)), batch_size=8192, verbose=0)[:, 0]
        hard = np.where(preds >= thr)[0]
        if len(hard) > cap: hard = rng.choice(hard, cap, replace=False)
        return windows(feat, np.sort(hard)) if len(hard) else np.zeros((0, N_EMB, 96), np.float32)

    Xh = np.zeros((0, N_EMB, 96), np.float32)
    nP, nA, nPa, nG, nH = 160, 96, 32, 224, 0
    t0 = time.time()
    mine_at = {int(args.steps * f) for f in (0.35, 0.6, 0.8)}
    for it in range(args.steps):
        if it == int(args.steps * 0.6): opt.learning_rate.assign(3e-4)
        if it == int(args.steps * 0.85): opt.learning_rate.assign(1e-4)
        if it in mine_at:
            new = mine(val_mine)
            Xh = np.concatenate([Xh, new])[-120000:]
            nH = 96 if len(Xh) else 0
            log(f"step {it}: mined {len(new)} hard negatives from the mining half (pool {len(Xh)})")
        parts = [Xp[rng.integers(0, len(Xp), nP)], Xa[rng.integers(0, len(Xa), nA)],
                 Xpart[rng.integers(0, len(Xpart), nPa)], acav_batch(nG)]
        if nH: parts.append(Xh[rng.integers(0, len(Xh), nH)])
        xb = np.concatenate(parts)
        nneg = nA + nPa + nG + nH
        yb = np.concatenate([np.ones(nP), np.zeros(nneg)]).astype(np.float32)[:, None]
        # negatives weigh more as training goes on (fewer false accepts), like openWakeWord
        wneg = 1.0 + (args.max_neg_weight - 1.0) * min(1.0, it / (0.6 * args.steps))
        wb = np.concatenate([np.ones(nP), np.full(nneg, wneg)]).astype(np.float32)
        loss = step(xb, yb, wb)
        if it % 2000 == 0 or it == args.steps - 1:
            pt = model.predict(Xt, verbose=0)[:, 0]
            log(f"step {it:6d} loss {float(loss):.4f}  held-out recall@0.5 {np.mean(pt >= 0.5):.3f}  ({time.time() - t0:.0f}s)")
    rows = total_rows

    pt = model.predict(Xt, verbose=0)[:, 0]
    thr = [0.3, 0.5, 0.7, 0.8, 0.9]
    fa, hours = fa_per_hour(model, val, thr)
    metrics = {"held_out_speakers": "LibriTTS-R ids 800..903 (synthetic, augmented)",
               "held_out_clips": int(len(Xt)),
               "recall": {f"{t:.2f}": float(np.mean(pt >= t)) for t in thr},
               "false_accepts_per_hour": fa, "validation_hours": hours,
               "train": {"pos": int(len(Xp)), "adv": int(len(Xa)), "partial": int(len(Xpart)),
                         "acav_windows": int(rows), "hard_negatives": int(len(Xh)), "steps": args.steps,
                         "max_neg_weight": args.max_neg_weight},
               "eval_note": "false accepts measured on the 2nd half of validation_set_features.npy, never used for training/mining"}
    log(json.dumps(metrics, indent=1))
    json.dump(metrics, open(os.path.join(args.out, "hey_orvo_metrics.json"), "w"), indent=1)
    model.save(os.path.join(args.out, "hey_orvo.keras"))

    # TFLite with a fixed [1, 16, 96] input like the stock openWakeWord models
    fixed = tf.keras.Model(*(lambda i: (i, model(i)))(tf.keras.Input((N_EMB, 96), batch_size=1)))
    conv = tf.lite.TFLiteConverter.from_keras_model(fixed)
    tfl = conv.convert()
    open(os.path.join(args.out, "hey_orvo.tflite"), "wb").write(tfl)
    # sanity: tflite == keras
    it_ = tf.lite.Interpreter(model_content=tfl); it_.allocate_tensors()
    i0, o0 = it_.get_input_details()[0], it_.get_output_details()[0]
    diffs = []
    for k in range(32):
        it_.set_tensor(i0["index"], Xt[k:k + 1].astype(np.float32)); it_.invoke()
        diffs.append(abs(float(it_.get_tensor(o0["index"])[0, 0]) - float(pt[k])))
    log(f"tflite written ({len(tfl)} bytes), input {i0['shape']}, max |tflite-keras| = {max(diffs):.2e}")


if __name__ == "__main__":
    main()
