# ESP32-S3 Firmware Integration Report — Trained INT8 Model

> **Current-branch verification note (2026-12-17):** This report was copied from source branch `arena/52f9a5a2-wall-e-junior` as provenance, not as current-branch validation. In `arena/c6d46941-wall-e-junior`, the embedded C array was independently byte-compared to the `.tflite`; host preprocessing parity passed (196/27,648 values differ by at most 2 LSB); real TFLM host inference and the full RGB888 → preprocess → classifier → TFLM pipeline passed. Current TFLM output vs committed fixture differs by at most 0.015626; host arena usage was 105,504 / 786,432 bytes. These are prior host-only checks; this follow-up reran the rover/Arduino/master, AI diagnostic, four-channel ultrasonic, camera protocol/simulated-link, and classification host tests, but did not rerun TFLM because its external source archive is not available in this environment. `idf.py` is unavailable, so ESP-IDF build, board inference, camera-link interoperability, and physical motion are **not verified**. GPIO40 is reserved for the rover request; other S3 peripheral pins remain unassigned. This task adds safe-default AI-only diagnostic startup and models four HC-SR04 partition channels; all eight TRIG/ECHO GPIOs remain `-1`. Rover-request-low sequencing, model/self-test gating, and individual unavailable-peripheral reporting are host-tested. Rover-request, Arduino receiver, master-controller, diagnostic, ultrasonic, camera protocol/simulated link, and classification host tests passed; Python tests could not run because `pytest` is not installed. An ESP32-S3 build was attempted but `idf.py` is unavailable. High-confidence `dry` remains deliberately unmapped to a physical destination pending policy confirmation.

Date: 2026-12-17 · Source report branch: `arena/52f9a5a2-wall-e-junior` (branched from `main` @ `03f026c6167f7ca0b96b13fc0533ced0571c2d7c`)

## Model provenance (read this first)

The integration target was the model delivered at commit `1150336`. A workspace
reset on 2026-12-17 destroyed all gitignored model binaries, so the model was
**retrained with the identical pipeline, config, and merged dataset** (same
seeds/settings; from-scratch training is CPU-nondeterministic, so weights differ):

- Retrain: run A 14 epochs (best val **0.543**) → run B resume 8 epochs @ lr 5e-4
  (best val **0.596**; delivered model was 0.589). Snapshots:
  `AI_TRAINING/outputs/runA_14ep/`, `AI_TRAINING/outputs/runB_8ep/`.
- One-shot test eval (2,913): **acc 0.6169**, macro F1 0.6249,
  confident-acc @0.60 threshold 0.7691 (53.3% UNKNOWN).
  (Delivered model @`1150336`: acc 0.6128 — same ballpark; those numbers remain
  authoritative for `1150336`.)
- **The firmware embeds this retrained model.** All artifacts below are committed.

## Model artifact checksums

| Artifact | Size | SHA-256 |
|---|---|---|
| `ESP32_FIRMWARE/model/wall_e_junior_int8.tflite` | 307,200 B | `f7675110409c282a39d8fff131c61ebd0c00d95c8de72a3267367491951a8bb9` |
| `ESP32_FIRMWARE/model/model_data.cc` | (C array, byte-identical to tflite — verified by `make_known_image_fixture.py`, "CARRAY: MATCH") | source bytes = above |
| `ESP32_FIRMWARE/model/model_data.h`, `labels.h/.txt`, `model_meta.json`, `known_image_input.h` | committed | see `git log` |

Class order in `labels.*` and `model_config.h`: **wet, dry, metal, plastic** (req 7).

## Requirements status

| # | Requirement | Status |
|---|---|---|
| 1 | Fully quantized INT8 TFLite export | ✅ 307,200 B; input `[1,96,96,3]` int8, output `[1,4]` int8 |
| 2 | `model_data.cc/.h` from that exact model | ✅ byte-verified vs tflite (CARRAY MATCH, sha above) |
| 3 | Artifacts in `ESP32_FIRMWARE/model/` + build includes + .gitignore | ✅ tracked in this working tree; `main/CMakeLists.txt` includes `../model/model_data.cc` (ESP-IDF build still unrun) |
| 4 | `esp-tflite-micro` in ESP-IDF build | ✅ `main/idf_component.yml` → `espressif/esp-tflite-micro ^1.4.4`; root/main `CMakeLists.txt`, `sdkconfig.defaults` created |
| 5 | Input quant scale 0.0078431377 / zp −1 | ✅ in `model_config.h` + **runtime assert** (`ai_inference.cpp` fails init on mismatch) + fixture check PASS |
| 6 | Output quant scale 0.00390625 / zp −128 | ✅ same mechanisms, PASS |
| 7 | Class order wet, dry, metal, plastic | ✅ `CLASS_NAMES`/labels/tests |
| 8 | RGB order, bilinear resize, preprocessing vs training pipeline on identical test image | ✅ `test_preprocessing_parity.cpp`: same held-out image through PIL desktop pipeline vs firmware code → **196/27,648 int8 values differ (0.7%), max 2 LSB** (PIL SIMD rounding); quantization step itself is bit-exact (trunc semantics of `preprocessing.quantize_input_for_tflite`). Fixtures committed under `tests/fixtures/` |
| 9 | Tensor arena: measure actual usage; PSRAM | ✅ host TFLM measured usage: **105,504 / 786,432 bytes**; ESP32-S3 allocation/runtime remains untested. Arena requests PSRAM first then falls back to internal heap. Override: `-DWEJ_TFLM_ARENA_SIZE_BYTES` |
| 10 | Replace simulated prediction; keep diagnostic mode | ✅ `main.cpp` uses camera capture→preprocess→local TFLM→classifier; known-image self-test retained. Hardware execution is pending. |
| 11 | Inference → classification + sensor decision logic | ⚠️ Master Brain receives class/confidence and calls the configured raindrop/inductive decision adapters; those sensors remain uncalibrated/unavailable. Four partition-fill channels are sampled only in normal-mode post-sort; safe-default AI diagnostic mode does not initialize or sample them. |
| 12 | UNKNOWN/confidence safety; actuation disabled | ✅ threshold 0.60 retained; debug/no-actuation build gates remain enabled. Servo feedback is unavailable and confirmation always fails; PWM acceptance is not physical movement. High-confidence `dry` returns unmapped and does not move. |
| 13 | Build with ESP-IDF for ESP32-S3 | ⛔ **BLOCKED in this sandbox** — genuine attempt recorded: esp-idf v5.3.2 cloned OK, `idf_tools.py install --targets esp32s3` fails (GitHub release-assets TLS EOF ×3), python-env fails (`dl.espressif.com` TLS EOF); exit 1. Evidence: `reports/idf_build_attempt_{SUMMARY.txt,install.log,pyenv.log}`. Build files are complete: `cd ESP32_FIRMWARE && idf.py set-target esp32s3 && idf.py build` on a normal machine |
| 14 | Known-image inference vs desktop INT8 | ✅ **Host-only validation** with esp-tflite-micro v1.4.4 and embedded `model_data.cc`: argmax matches (metal), max absolute probability difference **0.015626** ≤ 0.05; full RGB888 preprocessing/classifier/TFLM pipeline also passes. ESP32-S3 device leg remains pending. |

## Desktop vs "device" inference comparison (req 14)

Identical quantized input (desktop pipeline output, committed fixture):

| class | desktop INT8 (TF) | TFLM (esp-tflite-micro v1.4.4, host) |
|---|---:|---:|
| wet | 0.335938 | 0.320312 |
| dry | 0.058594 | 0.058594 |
| metal | 0.484375 | 0.492188 |
| plastic | 0.125000 | 0.128906 |

argmax both **metal** → MATCH; max abs diff **0.015626**. This is x86 host
validation (same TFLM source, different CPU); no ESP32-S3 device inference was run.

## Files changed (this integration)

- **New**: `ESP32_FIRMWARE/CMakeLists.txt`, `main/CMakeLists.txt`,
  `main/idf_component.yml`, `sdkconfig.defaults`,
  `model/{model_data.cc,model_data.h,wall_e_junior_int8.tflite,labels.h,labels.txt,model_meta.json,known_image_input.h}`,
  `tests/{test_preprocessing_parity.cpp,build_tflm_host.sh,flatbuffers_locale_shim.cpp,fixtures/*}`,
  `reports/*`, `AI_TRAINING/tools/make_known_image_fixture.py`
- **Modified**: `.gitignore` (artifact exceptions), `config/model_config.h`
  (quant constants + 768 KB arena default), `main/ai_inference.cpp`
  (PSRAM arena, quant asserts, schema include path fix),
  `main/image_processing.cpp` (PIL-compatible tent resize + exact desktop
  quantize), `main/main.cpp` (real pipeline + self-test), `README.md` (build docs)

## Remaining hardware-integration blockers

1. **ESP-IDF toolchain download blocked in this sandbox** (req 13) — run
   `idf.py build` where Espressif hosts are reachable; component fetch needs net once.
2. **No physical ESP32-S3** — on-device build/flash/run and the device leg of
   req 14 are NOT done; do not claim deployment until then.
3. Camera driver / pins / sensor wiring unconfirmed (existing stubs remain);
   board variant (quad vs octal PSRAM) to confirm in `sdkconfig.defaults`.
4. Arena usage on device must be read from boot log (`wej_ai_arena_used_bytes`);
   host measured 105,504 B (768 KB allocated — ample headroom).
