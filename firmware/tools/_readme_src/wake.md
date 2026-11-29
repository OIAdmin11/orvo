**Status: trained here on a CPU. Experimental, and not yet tested with a real voice or the board's mic.**

`../wakeword/hey_orvo.tflite` is an openWakeWord classifier (input `[1,16,96]`, the same format as the
stock models) trained on a PC with `../wakeword/train_hey_orvo.py` in about 25 minutes, no GPU:

* 6,000 synthetic "Hey Orvo" clips from Piper's 904-speaker LibriTTS-R voice (speakers 0–799), each
  augmented twice with reverb, noise, babble and EQ. Plus 6,000 sound-alike/other-phrase negatives
  ("hey arvo", "hey bravo", "hey jarvis", "okay nabu", commands …), cut-off "Hey Or…" negatives,
  ~1.03 M windows of openWakeWord's ACAV100M negative features, and hard negatives mined from half
  of openWakeWord's validation set.
* Measured results (`../wakeword/hey_orvo_metrics.json`), threshold 0.5:
  * **recall 90.6 %** on 800 clips from **held-out synthetic speakers** (800–903)
  * **0.93 false accepts per hour** on the other 5.3 h of openWakeWord's validation audio, which
    training never saw (0.75/h at threshold 0.9)
* The first attempt without the extra negatives had 5.6–9.9 false accepts/h, so it was rejected
  (`../wakeword/hey_orvo_metrics_v1_rejected.json`).

What that means: it should wake on "Hey Orvo", but it was tested only on synthetic voices. Real
voices, accents and the actual room are untested, and its false-wake rate is higher than the stock
models (which target well under 0.5/h). If it misfires:

* raise the openWakeWord add-on's `threshold` option (default 0.5); try 0.7–0.9.
* or retrain with recordings of your own voice (below), or
* use a stock placeholder: choose **okay_nabu** or **hey_jarvis** as the pipeline's streaming wake
  word (and `Wake word Orvo asks for` in menuconfig, which is only a hint).

**Retrain / improve** (Ubuntu or WSL; about 4 GB of disk and 30 minutes):

```bash
WITH_TF=1 WITH_TRAINING_DATA=1 tools/setup_pc_tests.sh
# optional: 3 more ACAV slices from deeper in the 17 GB file (more varied negatives), see the
# acav_slice*.raw note in train_hey_orvo.py
tools/.pc/venv/bin/python ../wakeword/train_hey_orvo.py --data tools/.pc/data --out tools/.pc/out
cp tools/.pc/out/hey_orvo.tflite ../wakeword/
```

Best improvement: record 50–200 real "Hey Orvo"s (you and family, at desk distance, 16 kHz WAV)
and add them to the positives. Alternatives: openWakeWord's Colab "automatic model training"
notebook (GPU, full 2,000 h negative set) gives a stronger model with the same file format.
