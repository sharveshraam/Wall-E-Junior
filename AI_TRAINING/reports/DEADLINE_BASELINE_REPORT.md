# Wall-E Junior — Final Status Report: Three-Source Training & INT8 Deployment

Date: 2026-12-17 · Branch: `arena/52f9a5a2-wall-e-junior` · Env: Linux x86_64, Python 3.11, TensorFlow 2.17.1 CPU-only (2 cores, no GPU)

## 1. Result summary

| Item | Status |
|---|---|
| RealWaste prepare/import (4,752 verified → 3,503 mapped) | **COMPLETE AND VERIFIED** |
| TrashBusters retrieval + harmonized import (3 of 4 components → 21,400 mapped, author configs) | **COMPLETE AND VERIFIED** |
| Waste Segregation Images (wet/dry) | **BLOCKED — licence condition failed** (card has no licence; ATTRIBUTION.txt disclaims licensing the collection; wet/dry therefore unlicensed → excluded by the user's own "only if licence valid" rule; e-waste excluded by rule) |
| TrashBusters `tricascade` component | **BLOCKED — not retrievable** (Kaggle `salam035/waste-datasets` only; sandbox cannot reach Kaggle; distinctive-string GitHub searches found no mirror) |
| Cross-source dedup + quarantine of conflicting labels | **COMPLETE AND VERIFIED** (108 byte-identical cross-class files quarantined with CSV record; 2,767 near-dup groups forced single-split; exact dups collapsed) |
| Leakage-safe 70/15/15 split rebuild | **COMPLETE AND VERIFIED** (21,684 unique images) |
| Training (MobileNetV1-0.25-96, from scratch, class weights, logs, curves, snapshots) | **COMPLETE AND VERIFIED** (best val_acc **0.589**) |
| Held-out test evaluation (one-shot, selected by val only) | **COMPLETE AND VERIFIED** (test acc **0.6128**) |
| INT8 export + full verification (shapes, quant params, integer-only graph, 3-way agreement) | **COMPLETE AND VERIFIED** (INT8 307,200 B, test 0.6124, agreement 96.67%) |
| C array + labels + metadata for ESP-IDF | **COMPLETE AND VERIFIED** (host-side) |
| Firmware host tests + smoke compile | **COMPLETE AND VERIFIED** (host only) |
| ESP32-S3 target build / on-device run | **BLOCKED** — no ESP-IDF toolchain, no board |
| Multi-object detection, severe-contamination detection, real moisture claims, sensor fusion, physical sorting validation | **NOT IMPLEMENTED** (documented future work) |

## 2. How the datasets were obtained (execution record)

`huggingface.co` is unreachable from this sandbox (allow-listed egress; verified HTTP 000 repeatedly), the GitHub App token lacks the `workflows` permission (Actions fallback rejected), and the user declined manual upload. The TrashBusters dataset was therefore **reconstructed from GitHub mirrors of its own four MIT-licensed Kaggle sources**, using the **authors' exact harmonization configs** vendored from their project repository `masim3/domain_generalization_trash_images` (`label_mapping_*.json`, `harmonization_report.md`, Kaggle source IDs → `AI_TRAINING/dataset/trashbusters_provenance/`).

| Component | Mirror (codeload) | Kaggle ID | seen → mapped |
|---|---|---|---|
| trashnet | `garythung/trashnet` (MIT) | `feyzazkefe/trashnet` | 2,527 → 2,390 |
| household_garbage | `AyushKumarSD/Recyclable-and-Household-Waste-Classification` | `alistairking/recyclable-and-household-waste-classification` | 15,000 → 12,000 |
| garbage_dataset | `osama-rafat/garbage-classifier` | `sumn2u/garbage-classification-v2` | 12,259 → 7,010 |
| tricascade | **none found** | `salam035/waste-datasets` | **0 (blocked)** |
| RealWaste | `sam-single/realwaste` (UCI DOI 10.24432/C5SS4G) | — | 4,752 → 3,503 |

Rules applied exactly: stage-1 = authors' 6-class harmonization (cardboard/glass/metal/paper/plastic/trash + their `exclude` list); stage-2 = user rules (cardboard/paper→Dry, glass/metal→Metal, plastic→Plastic, `trash` excluded as ambiguous, e-waste never auto-Metal). Exclusions: ambiguous `trash` 2,789; authors' `exclude` 5,597; corrupt 0; unmapped 0. Licence: MIT per the TrashBusters card for all sources; per-image provenance (source, original class, mirror, Kaggle ID, licence, sha256) in `outputs/*_import_manifest.csv`.

## 3. Data pipeline

- Raw after imports: wet 411 / dry 8,705 / metal 8,287 / plastic 7,500 = 24,903 (TrashBusters contributes no wet class; wet remains RealWaste-only with weak Food-Organics labels).
- **Quarantine (never silent deletion):** 34 groups / 108 byte-identical files with conflicting class labels moved to `dataset/raw_quarantine/`, recorded in `outputs/cross_class_dup_quarantine.csv`.
- `dataset_loader.py --prepare` (seed 42): exact-dup collapse → **21,684 unique**; **2,767 near-duplicate groups** (32×32 RGB RMSE ≤ 10) forced into single splits.

| Split | Total | wet | dry | metal | plastic |
|---|---:|---:|---:|---:|---:|
| train | 15,775 | 288 | 5,699 | 5,193 | 4,595 |
| val | 2,996 | 61 | 1,073 | 1,004 | 858 |
| test | 2,913 | 62 | 1,048 | 992 | 811 |

## 4. Training (revertible by design)

- MobileNetV1 α0.25 @96×96, 4 outputs `[wet,dry,metal,plastic]`, **219,572 params** (214,100 trainable), from scratch (ImageNet-weights host unreachable; stage-2 fine-tune skipped). Augmentation on train only; class weights (wet 13.69 / dry 0.692 / metal 0.759 / plastic 0.858); ModelCheckpoint(val_acc) + EarlyStopping(val_loss) + ReduceLROnPlateau + CSVLogger; seed 42.
- **Run A** — 14 epochs @1e-3: best val_acc **0.508**. Snapshot: `outputs/runA_14ep/` (best sha256 `bee9ebf3…`).
- **Run B** — resume + 8 epochs @5e-4: best val_acc **0.589** (global best; selected by validation only, never test). Snapshot: `outputs/runB_8ep/` (best sha256 `42dd7ae6…` = current `models/best_model.keras`).
- **Revert chain:** every stage snapshotted (runA/runB) + all code/records committed → any later training can be rolled back by restoring a snapshot or `git revert`. (Note: pre-reset model files from the earlier RealWaste-only baseline were lost when the workspace was reset to `03f026c` mid-session; recovery from origin is documented in §7.)
- Train acc 0.586 ≈ val 0.589 at end — no overfitting signature; curve still shallow-rising (optional further low-LR extension exists).

## 5. Held-out test results (2,913 images, evaluated once on the val-selected model)

**Overall accuracy: 0.6128** · macro F1 0.6635 · weighted F1 0.6105

| Class | Precision | Recall | F1 | Support |
|---|---:|---:|---:|---:|
| wet | 0.7763 | 0.9516 | 0.8551 | 62 |
| dry | 0.6393 | 0.6613 | 0.6501 | 1,048 |
| metal | 0.6069 | 0.6351 | 0.6207 | 992 |
| plastic | 0.5636 | 0.4969 | 0.5282 | 811 |

Confusion (rows=true, cols=pred):
```
true\pred   wet   dry  metal  plastic
wet         59     0     1      2
dry          7   693   190    158
metal        3   207   630    152
plastic      7   184   217    403
```
- Wet↔Dry is nearly clean (wet→dry 0; dry→wet 7 of 1,048) — the headline confusion is solved; wet recall 95.2%.
- Material confusions remain (metal↔dry 190/207; plastic↔metal 217/152) — expected from weak material labels + white-bg TrashNet-style photos; plastic is the weakest class.
- Confidence 0.60: 50.7% UNKNOWN, confident-only accuracy 0.7422 (UNKNOWN must not actuate).
- Reports: `reports/evaluation_report.json`, `reports/confusion_matrix.png`, `outputs/misclassified.*`.

**Domain honesty:** these are RealWaste+Kaggle-domain numbers. Robot-camera, all-lighting, and field performance are UNVERIFIED. Material labels are not moisture ground truth.

## 6. INT8 export & verification

| Artifact | Value |
|---|---|
| `wall_e_junior_float32.tflite` | 865,012 bytes |
| `wall_e_junior_int8.tflite` | **307,200 bytes** |
| Input tensor | `[1,96,96,3]` int8, scale 0.00784314, zero-point −1 |
| Output tensor | `[1,4]` int8, scale 0.00390625, zero-point −128 |
| Graph audit | **fully integer** — 63 int8 + 30 int32 tensors, no float tensors; ops CONV_2D×14, DEPTHWISE_CONV_2D×13, PAD×4, MEAN, FULLY_CONNECTED, SOFTMAX (all TFLM-supported, registered in `ai_inference.cpp`) |
| Full test set (2,913) | Keras **0.6128** = float **0.6128** (agreement 100.00%) · INT8 **0.6124** (Δ −0.04 pp) · Keras↔INT8 agreement **96.67%** · per-class recall deltas within ±1.6 pp |
| Copies | `DEPLOYMENT/model_artifacts/` and `ESP32_FIRMWARE/model/` (C array `g_wall_e_junior_model`, `labels.h`, `model_meta.json`) |

Firmware contract match: shapes, int8 I/O, class order, `(pixel/127.5)-1` normalization all match `model_config.h` / `image_processing.cpp` / `ai_inference.cpp`.

## 7. Verification tests & incidents

- `pytest AI_TRAINING/tests -q` → **33 passed, 1 skipped** (includes Glass→Metal import test, near-dup grouping tests, from-scratch trainable-base test).
- C++ host tests: classification logic **18/18**, camera protocol **ALL PASSED**, image processing **ALL PASSED**; firmware smoke compile exit 0 (disagreement → `unknown`, `safe_to_actuate=0`; actuation flags untouched: `WEJ_DEBUG_NO_ACTUATION=1`, `WEJ_ENABLE_ACTUATION=0`).
- **Incident — workspace reset:** mid-session the workspace was reset to the branch base `03f026c`, deleting untracked artifacts (venv, images, models, logs). Recovered: `git reset --hard origin/…` (all commits intact), venv rebuilt (TF 2.17.1 / keras 3.15.1 / pyarrow 17.0.0), RealWaste re-downloaded/re-imported, TrashBusters components imported, splits retrained from scratch. Commit chain post-recovery: `5b94c86 → a910b4e → (this report)`.

## 8. Genuine blockers (unchanged after this run)

1. **`huggingface.co` unreachable** from the sandbox (allow-listed egress) — full byte-identical TrashBusters parquet (2.07 GB) and Waste Segregation images cannot be pulled directly.
2. **`tricascade` component (11,974/29,849 images per authors' report)** — Kaggle-only host; no GitHub mirror after distinctive-string search. Reconstructing it requires Kaggle access.
3. **Waste Segregation wet/dry licence** — not established by the publisher's own notices; excluded under the user's conditional rule.
4. **GitHub App lacks `workflows` permission** — Actions-based transfer pipeline blocked (workflow YAML preserved at `AI_TRAINING/tools/fetch-hf-data.workflow.yml`).
5. **ImageNet weights host unreachable** — trained from scratch (`USE_PRETRAINED_WEIGHTS` path remains for internet-enabled runs).
6. **No ESP-IDF toolchain / no board** — no target build, no tensor-arena measurement, no on-device run. Host-side verification only.

## 9. Model artifacts & retrieval

Generated (gitignored by project convention; reproducible via §6 of `DATASET_MAPPING.md`):
- `AI_TRAINING/models/` — `best_model.keras` (val 0.589), `wall_e_junior_float32.tflite`, `wall_e_junior_int8.tflite`, `model_data.cc/.h`, `labels.txt/h`, `model_meta.json`
- Snapshots: `outputs/runA_14ep/`, `outputs/runB_8ep/` (revert points)
- `DEPLOYMENT/model_artifacts/`, `ESP32_FIRMWARE/model/` (export copies)
- Committed evidence: `AI_TRAINING/reports/` (logs runA/runB/final, evaluation JSON, confusion matrix, metadata, this report), `DATASET_MAPPING.md` (full provenance + reproduction), `outputs/*_import_manifest.csv`, `outputs/cross_class_dup_quarantine.csv`

## 10. Outstanding work

- Retrieve `tricascade` (Kaggle) and an explicit licence for Waste Segregation wet/dry → re-run import/quarantine/split → retrain (pipeline is scripted).
- Optional: further low-LR extension (val curve still rising) and ImageNet-pretrained run when weights host reachable.
- In-domain robot-camera capture; tensor-arena measurement + ESP-IDF target build on ESP32-S3-N16R8; field validation.
- Advanced sorting-policy features (multi-object detection, severe-contamination attribute, recapture/nearest-first, post-sort verification) — documented, not implemented.
