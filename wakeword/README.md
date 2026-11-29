# "Hey Orvo" wake word

| File | What |
|---|---|
| `hey_orvo.tflite` | openWakeWord classifier, input `[1,16,96]` (same format as the stock models) |
| `hey_orvo_metrics.json` | evaluation of this model |
| `hey_orvo_metrics_v1_rejected.json` | first attempt, rejected for too many false wakes |
| `train_hey_orvo.py` | CPU training script (no GPU needed, about 25 minutes) |

**Status: experimental.** Measured on synthetic held-out speakers at threshold 0.5: recall
90.6 %, 0.93 false accepts per hour on 5.3 h of unseen audio. Real voices and rooms are untested.

## Use it

Copy `hey_orvo.tflite` into your openWakeWord custom model folder (for the openWakeWord
add-on: `/share/openwakeword/`; for the `rhasspy/wyoming-openwakeword` container: the folder
mounted with `--custom-model-dir`), restart openWakeWord, then pick `hey_orvo` as the
streaming wake word of the voice pipeline Orvo uses. If it misfires, raise the threshold
(0.7-0.9).

## Retrain

The training data is downloaded, not stored here (Piper voices, openWakeWord feature models,
openWakeWord's validation features and a 1.6 GB slice of the ACAV100M negative features;
about 4 GB in total):

```bash
cd firmware
WITH_TF=1 WITH_TRAINING_DATA=1 tools/setup_pc_tests.sh
tools/.pc/venv/bin/python ../wakeword/train_hey_orvo.py --data tools/.pc/data --out tools/.pc/out
cp tools/.pc/out/hey_orvo.tflite ../wakeword/
```

Recording 50-200 real "Hey Orvo" clips and adding them to the positives is the best way to
improve it. Check the licenses of any datasets you use before you redistribute a model.
