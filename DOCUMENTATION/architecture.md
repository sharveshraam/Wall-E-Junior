# Wall-E Junior — Architecture (updated)

## 1. System goal

Build a local AI waste-classification system for Wall-E Junior that:
- runs visual waste classification on a laptop for training/evaluation/export
- runs local inference on ESP32-S3 (target) without internet
- uses a camera as the primary classifier input
- uses a raindrop sensor as **supporting wetness evidence**
- keeps final sorting decisions configurable and safe

## 2. Canonical classes (exactly 4)

1. `wet`
2. `dry`
3. `metal`
4. `plastic`

No other class is part of the project taxonomy.

## 3. Camera + sensor roles (critical)

### Camera + AI model (primary visual classifier)
- The AI model must visually classify **all 4** categories.
- Wet vs Dry is learned from images (visual cues), not delegated to the sensor.

### Raindrop sensor (supporting evidence only)
- Provides extra wetness evidence to support/validate camera prediction.
- Must NOT replace camera wet/dry classification.
- Must NOT be the sole wet/dry decider.
- Detects water on the exposed plate, not whole-item moisture content.
- Can be `DRY`, `WET`, `UNKNOWN`, or `SENSOR_FAULT`.

### Decision layer (configurable)
Combines independent inputs:
- AI predicted category
- AI confidence
- raindrop sensor state
- sensor reliability

Rules are configurable. On disagreement (example: camera=`dry`, sensor=`wet`), the default policy returns `UNKNOWN` (no actuation) instead of silently choosing.

## 4. Software components

### System A — Laptop AI training (Python)
- `config.py` — single source of truth (labels, preprocessing, training/export settings)
- `dataset_loader.py` — validation, duplicate checks, reproducible split, manifest
- `preprocessing.py` — shared preprocessing contract
- `model.py` — MobileNetV1-0.25-96 (recommended) + tiny CNN fallback
- `train.py` — training, augmentation, checkpoints, history
- `evaluate.py` — test-set metrics + confusion matrix
- `predict.py` — single-image prediction + UNKNOWN threshold
- `export_model.py` — float TFLite, INT8 TFLite, C array, metadata, report

### System B — ESP32-S3 firmware (C++ skeleton)
- `config/*.h` — board/model/sensor/servo config (no assumed pins)
- `camera.*` — capture interface (stub until hardware confirmed)
- `image_processing.*` — resize/normalize/quantize (stub)
- `ai_inference.*` — TFLite Micro inference (stub)
- `prediction_handler.*` — probability interpretation
- `raindrop_sensor.*` — ADC sampling/calibration/fault handling (stub)
- `classification_logic.*` — configurable decision rules (implemented + tested)
- `servo_controller.*` — safe command interface (actuation disabled)
- `main.cpp` — orchestration/demo flow

## 5. Data flow

```text
Camera frame
  -> preprocess (96x96 RGB, normalize, quantize)
  -> TFLite Micro inference (local)
  -> visual probabilities [wet,dry,metal,plastic] + confidence

Raindrop ADC
  -> filtered reading
  -> calibrated sensor state (DRY/WET/UNKNOWN/FAULT) + reliability

(visual prediction + sensor evidence)
  -> configurable decision layer
  -> route class OR UNKNOWN
  -> servo command printed / (actuation only when explicitly enabled and safe)
```

## 6. Safety defaults

- confidence below threshold => `UNKNOWN`
- sensor unreliable/fault => conservative `UNKNOWN` (configurable)
- camera/sensor disagreement => `UNKNOWN` by default (configurable)
- no physical actuation on unknown/unsafe
- debug mode and actuation enable flags default to safe

## 7. What is still pending (must be confirmed)

- exact ESP32-S3 board model / flash / PSRAM
- exact camera module type and wiring
- raindrop sensor calibration values and mounting method
- servo models/power/angles/mechanism
- final disagreement policy for ambiguous real-world cases
