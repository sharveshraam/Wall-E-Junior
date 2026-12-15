# Wall-E Junior — Edge AI Waste Classification

Wall-E Junior is an autonomous waste-sorting robot project. This repository contains the **AI waste-classification subsystem** (laptop training pipeline + ESP32-S3 firmware architecture) built incrementally.

## Status (software foundation)

- ✅ 4-class laptop AI pipeline implemented (dataset, preprocess, train, eval, predict, export)
- ✅ End-to-end smoke test executed in sandbox on **synthetic data** (train → eval → predict → float TFLite → INT8 TFLite → C array). *Synthetic results are not real accuracy.*
- ✅ INT8 TFLite export verified (int8 in/out, quantized model inspected)
- ✅ ESP32 firmware decision logic implemented + host-tested (18 cases, incl. camera/sensor disagreement)
- ✅ Camera transfer protocol implemented + host-tested (CRC16 framing/ACK-chunk parser)
- ✅ RGB565→RGB888→int8 preprocessing implemented + host-tested
- ✅ Real TFLite Micro inference code written for ESP-IDF (`ai_inference.cpp`, compiles with esp-tflite-micro; host fallback for tests)
- ⚠️ Not yet validated on physical ESP32-S3 / real camera / real sensors (hardware-dependent)

## Waste classes (exactly 4)

The camera + AI model must visually classify **all four**:

1. `wet`
2. `dry`
3. `metal`
4. `plastic`

No other class is in the project taxonomy.

## Sensor roles

- **Camera + AI model (primary):** visually classifies all 4 classes (including wet vs dry).
- **Raindrop sensor (supporting evidence only):** plate-wetness signal; does **not** replace camera wet/dry classification.
- **Inductive proximity sensor (supporting evidence only):** metal-detection signal; does **not** replace camera metal classification.
- **Decision layer (configurable):** combines AI prediction + confidence + raindrop state/reliability + inductive state/reliability.
  - Default on disagreement: **`UNKNOWN`** (no actuation). Example: camera=`dry`, sensor=`wet` => `UNKNOWN`.

## Confirmed hardware

- ESP32-S3-N16R8 (16 MB flash, 8 MB PSRAM) — main AI controller
- ESP32-CAM (separate MCU) + ESP32-CAM-MB adapter, camera marking RHYX M21-45 (sensor identity **not verified**)
- 12V lithium-ion NMC battery (nominal 12V confirmed; 4–4.5A rating meaning **unverified**; cell config/capacity/BMS unknown)
- 4 × MG90S micro servos, L298N + 4 × BO motors
- 3 × HC-SR04 ultrasonic sensors
- 1 × Einstronic IR obstacle sensor module
- 1 × raindrop sensor module (separate detection plate)
- 1 × LJ12A3 NPN inductive proximity sensor
- 1 × DST-013 OLED display
- RCWL-0516 (previously documented; verify if in final build)
- **No pins/wiring finalized.**

## Quick start (Windows 11)

See [`AI_TRAINING/training_guide.md`](AI_TRAINING/training_guide.md) for full steps.

```powershell
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r AI_TRAINING/requirements.txt

# Smoke test (synthetic only)
python AI_TRAINING/tools/make_sample_dataset.py --per-class 24
python AI_TRAINING/dataset_loader.py --prepare
python AI_TRAINING/train.py --model tiny_cnn --epochs 3 --fine-tune-epochs 0 --batch-size 8
python AI_TRAINING/evaluate.py --model AI_TRAINING/models/best_model.keras
python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras
```

## Real training (when you have real photos)

```powershell
# put images in AI_TRAINING/dataset/raw/{wet,dry,metal,plastic}/
python AI_TRAINING/dataset_loader.py --report-only
python AI_TRAINING/dataset_loader.py --prepare
python AI_TRAINING/train.py --model mobilenet_v1_0_25_96 --epochs 5 --fine-tune-epochs 10 --batch-size 16
python AI_TRAINING/evaluate.py --model AI_TRAINING/models/best_model.keras
python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras
```

## Repo layout

```text
AI_TRAINING/        # training pipeline + guides
ESP32_FIRMWARE/     # ESP32-S3 firmware (real inference + protocol + decision logic)
DEPLOYMENT/         # exported model artifacts / notes
DOCUMENTATION/      # architecture and reference docs
```

## Safety / honesty notes

- Do not claim real-world accuracy from synthetic smoke tests.
- Do not claim ESP32 on-device performance until measured on real board.
- Do not connect NPN inductive sensor / raindrop AO to 3.3V GPIO without level/voltage verification.
- HC-SR04 ECHO is typically 5V — level-shift/divide before ESP32-S3 GPIO. Verify Einstronic IR output voltage before GPIO.
- 12V NMC battery is confirmed, but 4–4.5A rating meaning/capacity/BMS are unknown — do not assume safe continuous/peak current.
- Never power servos/DC motors from ESP32 GPIO. Use separate regulated servo rail + common ground.
- Keep `WEJ_DEBUG_NO_ACTUATION=1` and `WEJ_ENABLE_ACTUATION=0` until hardware is verified.
