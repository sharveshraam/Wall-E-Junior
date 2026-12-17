# Wall-E Junior — Deadline Baseline: Training & Deployment Status Report

Date: 2026-12-17 · Branch: `arena/52f9a5a2-wall-e-junior` · Environment: Linux x86_64, Python 3.11, TensorFlow 2.17.1 (CPU-only, 2 cores, no GPU)

## 1. Result summary

| Item | Status |
|---|---|
| RealWaste preparation (4,752 verified, 3,503 mapped, manifests) | **COMPLETE AND VERIFIED** |
| Leakage-safe split (stratified 70/15/15, near-dup grouping) | **COMPLETE AND VERIFIED** |
| Training (MobileNetV1-0.25-96, real images, class weights, curves, logs) | **COMPLETE AND VERIFIED** |
| Held-out test evaluation (acc, P/R/F1, confusion matrix) | **COMPLETE AND VERIFIED** |
| INT8 TFLite export + verification (shapes, quant params, ops, agreement) | **COMPLETE AND VERIFIED** |
| C array + labels + metadata for ESP-IDF firmware | **COMPLETE AND VERIFIED** (host-side) |
| Firmware host tests + smoke compile | **COMPLETE AND VERIFIED** (host only) |
| ESP32-S3 target build / on-device run | **BLOCKED** — no ESP-IDF toolchain in this environment; no board connected |
| TrashBusters + Waste Segregation (Hugging Face) merge | **BLOCKED** — `huggingface.co` unreachable (network allow-list: github/PyPI/npm only); no authoritative GitHub mirror found |
| ImageNet pretrained weights | **BLOCKED** — `storage.googleapis.com` unreachable; trained from scratch |
| Multi-object detection, severe-contamination detection, real moisture claims, sensor fusion, physical sorting validation | **NOT IMPLEMENTED** (documented future work; out of deadline scope) |

## 2. Architecture selected

- **MobileNetV1 alpha 0.25, input 96×96×3 RGB, 4 outputs** (`wet, dry, metal, plastic` in fixed index order 0..3).
- 219,572 parameters (214,100 trainable when from-scratch). Preprocessing: bilinear resize → `(pixel/127.5)-1.0` float32 → matches `ESP32_FIRMWARE/config/model_config.h` and `image_processing.cpp`.
- **Trained from scratch** (base kept trainable; stage-2 fine-tune skipped) because ImageNet weights could not be downloaded in this sandbox. `tiny_cnn` fallback was not needed.
- Dependency pin added: `keras==3.15.1` (keras 3.16.0 + numpy 1.26.4 breaks `model.fit` at end of epoch 1 — verified and fixed).

## 3. Dataset (RealWaste only — see blockers)

- Source: official UCI RealWaste (DOI 10.24432/C5SS4G) via authors' GitHub mirror; read-only at `AI_TRAINING/dataset/realwaste_original/`; license policy CC BY-NC-SA 4.0 (stricter of conflicting declarations) — see `dataset/REALWASTE_LICENSE_ATTRIBUTION.md`.
- Mapping (weak labels documented): Food Organics→wet (411), Cardboard→dry (461), Paper→dry (500), Metal→metal (790), **Glass→metal (420)**, Plastic→plastic (921). Textile/Vegetation/Misc Trash excluded (1,249) pending image-level review. Original source category preserved per image in the import manifest.
- Validation: 4,752/4,752 images open (RGB 524×524), 0 corrupt, 0 byte-duplicates; split grouping found 11 near-identical groups (32×32 RGB RMSE ≤ 10) all forced into single splits.
- Splits (seed 42): train 2,456 (wet 288 / dry 672 / metal 851 / plastic 645) · val 521 (61/144/178/138) · test 526 (62/145/181/138).
- Full mapping + supplementary-source search + 3-source approval/blocker: `AI_TRAINING/dataset/DATASET_MAPPING.md`.

## 4. Training

- Run 1: 11 epochs @1e-3 (ReduceLR ×2, early stop) → best val_acc **0.4434** (snapshot in `outputs/run1/`).
- Run 2 (resume, @2.5e-4→6.25e-5): 30 epochs → best val_acc **0.5144** (epoch 25) — selected by validation accuracy (never by test).
- Class weights (wet 2.13 / dry 0.91 / metal 0.72 / plastic 0.95), augmentation (rot 20°, shift 10%, zoom 15%, h-flip, brightness 0.8–1.2; train split only), ModelCheckpoint(best val_acc), EarlyStopping, ReduceLROnPlateau, CSV log.
- Logs: `AI_TRAINING/reports/training_log_{run1,final}.csv`, `training_history_*.json`, curves PNG in `outputs/`.
- Honest assessment: train acc 0.616 vs val 0.514 — model still improves slowly from scratch; weak source labels (esp. Food Organics→wet) cap achievable wet/dry fidelity; no overfitting signature (train and val both rising).

## 5. Held-out test results (526 images, evaluated once on the selected model)

**Overall accuracy: 0.6768** · macro F1 0.6977 · weighted F1 0.6739

| Class | Precision | Recall | F1 | Support |
|---|---:|---:|---:|---:|
| wet | 0.7857 | 0.8871 | 0.8333 | 62 |
| dry | 0.6570 | 0.7793 | 0.7129 | 145 |
| metal | 0.7410 | 0.5691 | 0.6438 | 181 |
| plastic | 0.5862 | 0.6159 | 0.6007 | 138 |

Confusion matrix (rows=true, cols=pred):
```
true\pred    wet   dry  metal  plastic
wet          55     0     2      5
dry           9   113    12     11
metal         2    32   103     44
plastic       4    27    22     85
```
- Wet↔Dry: wet→dry 0, dry→wet 9 (the headline confusion is acceptable; wet class is strongest).
- Metal→plastic 44 + metal→dry 32 drives metal recall 0.569 — weakest pair; typical for shiny/ambiguous landfill items from scratch training.
- Confidence threshold 0.60: 37.1% UNKNOWN, confident-only accuracy 0.7553 (UNKNOWN must not actuate).
- Reports: `AI_TRAINING/reports/evaluation_report.json`, `confusion_matrix.png`, `outputs/misclassified.{json,png}`.

**These are RealWaste-domain numbers only. Real-world/robot-camera performance is UNVERIFIED.**

## 6. INT8 export & verification

| Artifact | Size / value |
|---|---|
| `wall_e_junior_float32.tflite` | 865,012 bytes |
| `wall_e_junior_int8.tflite` | **307,200 bytes** |
| `model_data.cc/.h` (INT8 C array, `g_wall_e_junior_model`) | generated for ESP-IDF |
| `labels.txt` / `labels.h` / `model_meta.json` | order: wet, dry, metal, plastic |

- Input tensor: `[1,96,96,3]` int8, scale 0.00781238, zero-point 0. Output: `[1,4]` int8, scale 0.00390625, zero-point −128.
- **Full-integer graph verified**: all tensors int8/int32 (no float tensors); ops = CONV_2D ×14, DEPTHWISE_CONV_2D ×13, PAD ×4, MEAN, FULLY_CONNECTED, SOFTMAX — all supported by TFLite Micro (registered in `ai_inference.cpp`).
- Full test-set inference (526 images): Keras 0.6768 · float TFLite 0.6768 (100% agreement with Keras) · **INT8 0.6806** (no degradation; +0.38 pp) · Keras↔INT8 top-1 agreement **96.58%**; per-class recall deltas within ±1.5 pp.
- Firmware contract match: shapes, int8 in/out, class order, and normalization all match `model_config.h` / `image_processing.cpp` / `ai_inference.cpp`. C array + labels + metadata copied to `ESP32_FIRMWARE/model/` and `DEPLOYMENT/model_artifacts/`.

## 7. Firmware verification (host only)

- `pytest AI_TRAINING/tests -q` → **33 passed, 1 skipped** (includes new tests: Glass→Metal import mapping, near-dup grouping, from-scratch trainable-base).
- C++ host tests: classification logic 18/18, camera protocol ALL PASSED, image processing ALL PASSED.
- Firmware smoke compile (`g++ ESP32_FIRMWARE/main/*.cpp`) → OK; demo disagreement → `unknown`, `safe_to_actuate=0`; actuation flags untouched (`WEJ_DEBUG_NO_ACTUATION=1`, `WEJ_ENABLE_ACTUATION=0`).
- **No ESP-IDF toolchain present → no target build, no on-device inference, no tensor-arena measurement. Do not claim ESP32 deployment complete.**

## 8. Genuine blockers

1. **huggingface.co unreachable** (TrashBusters `TrashBusters/combined`, Waste Segregation `manojgup/waste-segregation-dataset`): sandbox outbound access is allow-listed to github.com / codeload.github.com / api.github.com / pypi.org / registry.npmjs.org. Verified HTTP 000 on both dataset URLs; no authoritative GitHub mirror found. Approved mapping rules for both sources are recorded in `dataset/DATASET_MAPPING.md` §4 ready to execute once reachable.
2. **storage.googleapis.com unreachable** → no ImageNet pretrained MobileNet weights → from-scratch training (lower ceiling than transfer learning).
3. **No ESP-IDF/PlatformIO toolchain and no physical board** → target build/firmware-on-device validation impossible here.

## 9. How to retrieve model artifacts

Artifacts are generated (gitignored by project convention, not committed):
- `AI_TRAINING/models/` — `best_model.keras`, `wall_e_junior_float32.tflite`, `wall_e_junior_int8.tflite`, `model_data.cc/.h`, `labels.*`, `model_meta.json`
- `DEPLOYMENT/model_artifacts/` — export copies (tflite, C array, labels, metadata, deployment report)
- `ESP32_FIRMWARE/model/` — `model_data.cc/.h`, `labels.h`, `model_meta.json`

Reproduce end-to-end:
```bash
python -m venv .venv && .venv/bin/pip install -r AI_TRAINING/requirements.txt
.venv/bin/python AI_TRAINING/tools/import_realwaste.py --apply
.venv/bin/python AI_TRAINING/dataset_loader.py --prepare
.venv/bin/python AI_TRAINING/train.py --model mobilenet_v1_0_25_96 --epochs 11 --fine-tune-epochs 0 --batch-size 16 --no-pretrained-weights
.venv/bin/python AI_TRAINING/train.py --resume AI_TRAINING/models/best_model.keras --epochs 30 --fine-tune-epochs 0 --batch-size 16 --learning-rate 2.5e-4
.venv/bin/python AI_TRAINING/evaluate.py --model AI_TRAINING/models/best_model.keras
.venv/bin/python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras
```
(Committed text evidence lives in `AI_TRAINING/reports/`.)

## 10. Outstanding work (post-deadline)

- Merge the two Hugging Face datasets when reachable (licence check → mapping → cross-source dedup → re-split → retrain).
- Re-run with ImageNet weights when reachable (likely sizeable accuracy gain).
- In-domain robot-camera capture + image-level wet/dry review of weak labels; measure tensor arena on ESP32-S3; ESP-IDF target build.
- Advanced sorting policy features (multi-object detection, severe-contamination attribute, recapture/nearest-first workflow, post-sort verification) — documented, not implemented.
