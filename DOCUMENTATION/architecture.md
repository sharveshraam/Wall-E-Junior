# Wall-E Junior — Architecture (updated)

## 1. System goal

Build a local AI waste-classification system for Wall-E Junior that:
- trains/evaluates/exports a 4-class visual classifier on a laptop
- runs local INT8 inference on ESP32-S3 (ESP32-S3-N16R8, 16MB flash, 8MB PSRAM)
- uses a camera as the primary classifier input
- uses raindrop + inductive sensors as **supporting evidence** (not sole deciders)
- keeps final sorting decisions configurable and safe

## 2. Canonical classes (exactly 4)

1. `wet`
2. `dry`
3. `metal`
4. `plastic`

No other class is part of the project taxonomy.

## 3. Sensor roles (critical)

### Camera + AI model (primary visual classifier)
- The AI model must visually classify **all 4** categories.
- Wet vs Dry is learned from images (visual cues), not delegated to the sensor.

### Raindrop sensor (supporting wetness evidence only)
- Provides extra wetness evidence to support/validate camera prediction.
- Must NOT replace camera wet/dry classification.
- Must NOT be the sole wet/dry decider.
- Detects water on the exposed plate, not whole-item moisture content.
- States: `DRY`, `WET`, `UNKNOWN`, `SENSOR_FAULT`.

### Inductive proximity sensor (supporting metal evidence only)
- LJ12A3-style NPN sensor (exact variant/datasheet must be confirmed).
- Provides supplementary metal-detection evidence.
- Must NOT replace camera metal classification.
- Must NOT be assumed GPIO-safe without level verification.
- States: `NO_METAL`, `METAL_DETECTED`, `UNKNOWN`, `FAULT`.

### Decision layer (configurable)
Combines independent inputs:
- AI predicted category + confidence
- raindrop sensor state + reliability
- inductive sensor state + reliability

Rules are configurable. On disagreement (example: camera=`dry`, sensor=`wet`), the default policy returns `UNKNOWN` (no actuation) instead of silently choosing.

## 4. Software components

### System A — Laptop AI training (Python)
- `config.py` — single source of truth
- `dataset_loader.py` — validation, duplicate checks, reproducible split, manifest
- `preprocessing.py` — shared preprocessing contract
- `model.py` — MobileNetV1-0.25-96 (recommended) + tiny CNN fallback
- `train.py` — training, augmentation, checkpoints, history
- `evaluate.py` — test-set metrics + confusion matrix + UNKNOWN-threshold analysis
- `predict.py` — single-image prediction + UNKNOWN threshold
- `export_model.py` — float TFLite, INT8 TFLite, C array, metadata, report

### System B — ESP32-S3 firmware (C++ / ESP-IDF target)
- `config/*.h` — board/model/sensor/servo config (no assumed pins)
- `camera_protocol.*` — framed UART/stream image transfer protocol (host-tested)
- `camera.*` — capture interface (stub until hardware confirmed)
- `image_processing.*` — RGB565->RGB888, resize, normalize, int8 quantize (host-tested)
- `ai_inference.*` — TFLite Micro inference (real implementation for ESP-IDF+TFLM; host fallback)
- `prediction_handler.*` — probability interpretation
- `raindrop_sensor.*` — ADC sampling/calibration/fault handling (stub)
- `inductive_sensor.*` — inductive metal sensor interface (stub)
- `classification_logic.*` — configurable decision rules (implemented + host-tested)
- `servo_controller.*` — safe command interface (actuation disabled)
- `main.cpp` — orchestration/demo flow

## 5. Data flow

```text
ESP32-CAM (separate MCU)
  -> capture frame
  -> resize/encode
  -> framed packets over UART (CRC16, seq/ack/nack)
  -> ESP32-S3 receives frame

ESP32-S3
  -> preprocess (RGB565/RGB888 -> 96x96 RGB, normalize, quantize int8)
  -> TFLite Micro inference (local)
  -> visual probabilities [wet,dry,metal,plastic] + confidence

Raindrop ADC -> calibrated state (DRY/WET/UNKNOWN/FAULT) + reliability
Inductive sensor -> state (NO_METAL/METAL_DETECTED/UNKNOWN/FAULT) + reliability

(visual prediction + sensor evidence)
  -> configurable decision layer
  -> route class OR UNKNOWN
  -> servo command printed / (actuation only when explicitly enabled and safe)
```

## 6. Safety defaults

- confidence below threshold => `UNKNOWN`
- raindrop unreliable/fault => conservative `UNKNOWN` (configurable)
- inductive unreliable/fault when enabled => conservative `UNKNOWN` (configurable)
- camera/sensor disagreement => `UNKNOWN` by default (configurable)
- no physical actuation on unknown/unsafe
- debug mode and actuation enable flags default to safe
- `WEJ_DEBUG_NO_ACTUATION=1`, `WEJ_ENABLE_ACTUATION=0`

## 7. Confirmed hardware / still pending

Confirmed:
- ESP32-S3-N16R8 (16MB flash, 8MB PSRAM) — main AI controller
- ESP32-CAM + ESP32-CAM-MB — separate camera MCU
- Camera marking RHYX M21-45 (sensor identity not verified)
- 12V lithium-ion NMC battery (nominal 12V confirmed; 4–4.5A rating meaning unverified; cell config/capacity/BMS unknown)
- 4 × MG90S micro servos
- L298N motor driver + 4 × BO motors
- 3 × HC-SR04 ultrasonic sensors
- 1 × Einstronic IR obstacle sensor module
- 1 × raindrop sensor module (separate detection plate)
- 1 × LJ12A3 NPN inductive proximity sensor
- 1 × DST-013 OLED display
- RCWL-0516 (previously documented; verify if in final build)

Pending:
- exact camera sensor/driver and pin mapping
- ESP32-S3 GPIO pinout selection
- battery cell config/capacity/BMS and true current capability
- 12V->5V/6V regulator selection and power distribution validation
- HC-SR04 echo level-shifter design (5V -> 3.3V)
- Einstronic IR output voltage verification
- raindrop calibration values and mounting
- LJ12A3 safe GPIO interface (NPN level concern)
- MG90S mechanical assignment/angles/power rail validation
- DST-013 interface/voltage confirmation
- motor driver wiring and motor voltage confirmation
- final disagreement policy for ambiguous real-world cases
