# AI_TRAINING — Wall-E Junior (4-class waste classifier)

This folder contains the **laptop-side AI pipeline** for Wall-E Junior.

## Classes (exactly 4)

The camera/AI model must visually classify:
- `wet`
- `dry`
- `metal`
- `plastic`

`biodegradable` is **not** a project class.

## What this pipeline does

1. Validate/split dataset (`dataset_loader.py`)
2. Train model (`train.py`) — MobileNetV1-0.25-96 (default) or `tiny_cnn` fallback
3. Evaluate on held-out test set (`evaluate.py`)
4. Predict a single image (`predict.py`)
5. Export for ESP32-S3 (`export_model.py`) — float32 TFLite + INT8 TFLite + C array + metadata

## Quick commands (Windows 11 PowerShell)

```powershell
# 1) Setup (once)
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r AI_TRAINING/requirements.txt

# 2) Smoke test (synthetic images only - NOT real accuracy)
python AI_TRAINING/tools/make_sample_dataset.py --per-class 24
python AI_TRAINING/dataset_loader.py --prepare
python AI_TRAINING/train.py --model tiny_cnn --epochs 3 --fine-tune-epochs 0 --batch-size 8
python AI_TRAINING/evaluate.py --model AI_TRAINING/models/best_model.keras
python AI_TRAINING/predict.py --model AI_TRAINING/models/best_model.keras --image AI_TRAINING/dataset/processed/test/wet/<image>.jpg
python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras

# 3) Real training (after you collect real photos)
python AI_TRAINING/dataset_loader.py --report-only
python AI_TRAINING/dataset_loader.py --prepare
python AI_TRAINING/train.py --model mobilenet_v1_0_25_96 --epochs 5 --fine-tune-epochs 10 --batch-size 16
python AI_TRAINING/evaluate.py --model AI_TRAINING/models/best_model.keras
python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras
```

## Important notes

- Waste categories are determined only from camera input and the ESP32-S3 AI model. RCWL is motion-trigger-only; ultrasonic sensing is partition-fill-only. Do not add sensor-based category overrides.
- Do not claim real-world accuracy from synthetic smoke tests.
- `UNKNOWN` predictions (low confidence) must not actuate robot hardware.
- See `training_guide.md`, `dataset_guide.md`, `deployment_guide.md`, `hardware_requirements.md` in this folder.
