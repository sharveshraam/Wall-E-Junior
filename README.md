# Wall-E Junior — Edge AI Waste Classification (WIP)

Wall-E Junior is an autonomous waste-sorting robot project. This repository contains the **AI waste-classification subsystem** (laptop training pipeline + ESP32-S3 firmware architecture) being built incrementally.

> **Status:** laptop-side training pipeline implemented and smoke-tested (non-TF parts in this sandbox). ESP32-S3 firmware is an architecture skeleton with decision logic tested on host; hardware integration is pending board/camera/sensor confirmation.

## 1) Canonical waste classes (exactly 4)

The camera + AI model must visually classify **all four**:

1. `wet`
2. `dry`
3. `metal`
4. `plastic`

No other class is part of the project taxonomy.

## 2) Camera vs raindrop sensor (important)

- **Camera + AI model** = primary visual classifier for all 4 classes (including wet vs dry).
- **Raindrop sensor** = supporting wetness evidence only.
  - detects water on the exposed plate (not whole-item moisture content)
  - must **not** replace camera wet/dry classification
  - must **not** be the sole wet/dry decider
- **Decision layer** combines (configurable rules):
  - AI predicted category
  - AI confidence
  - raindrop sensor state
  - sensor reliability

On camera/sensor disagreement (example: camera says `dry`, sensor says `wet`), the default policy returns **`UNKNOWN`** (no actuation) instead of silently choosing.

## 3) Repository layout

```text
AI_TRAINING/        # System A: dataset/preprocess/train/evaluate/predict/export
ESP32_FIRMWARE/     # System B: ESP32-S3 firmware skeleton (modular, no pin assumptions)
DEPLOYMENT/         # exported model artifacts + deployment notes
DOCUMENTATION/      # architecture, training guide, dataset guide, troubleshooting
```

## 4) Quick start (Windows 11 laptop)

See **[DOCUMENTATION/training_guide.md](DOCUMENTATION/training_guide.md)** for the full step-by-step commands.

Smoke-test (synthetic data, verifies pipeline only):

```powershell
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r AI_TRAINING/requirements.txt

python AI_TRAINING/tools/make_sample_dataset.py --per-class 24
python AI_TRAINING/dataset_loader.py --prepare
python AI_TRAINING/train.py --model tiny_cnn --epochs 3 --fine-tune-epochs 0 --batch-size 8
python AI_TRAINING/evaluate.py --model AI_TRAINING/models/best_model.keras
python AI_TRAINING/predict.py --model AI_TRAINING/models/best_model.keras --image AI_TRAINING/dataset/processed/test/wet/<one-image>.jpg
python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras
```

## 5) What is implemented now

- Configurable 4-class label system (`wet,dry,metal,plastic`)
- Dataset validation + reproducible stratified split + manifest
- Preprocessing module with shared contract (ESP32 must match)
- Model factory: MobileNetV1-0.25-96 (recommended) + tiny CNN fallback
- Training script (augmentation, class weights, checkpoints, history plots)
- Evaluation script (accuracy, precision/recall/F1, confusion matrix)
- Single-image prediction script (UNKNOWN threshold)
- Export script (float TFLite, INT8 TFLite, C array, metadata, report)
- Firmware decision logic (configurable, safe defaults, host-tested)
- Firmware stubs for camera/AI/sensor/servo/main (no hardware assumptions)

## 6) What is NOT claimed yet

- No real-world accuracy claim (especially not from synthetic smoke data)
- No ESP32-S3 on-device inference claim until built/flashed/measured on the real board
- No raindrop-sensor moisture accuracy claim until calibrated on real hardware
- No camera wiring/compatibility claim until the exact module is confirmed

## 7) Next hardware confirmations needed

1. Exact ESP32-S3 board model + flash/PSRAM
2. Exact camera module type (AI-Thinker ESP32-CAM board vs bare OV2640 module)
3. Raindrop sensor calibration plan/placement
4. Servo model/power/angle/mechanical details
5. Final disagreement policy for ambiguous real cases (configurable in firmware)
