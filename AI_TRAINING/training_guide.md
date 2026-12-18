# Wall-E Junior — Training Guide (Windows 11 laptop)

This guide explains **exactly** what to run on your Windows 11 laptop (Intel 13th HX, 16 GB RAM, RTX 3050) to train, evaluate, and export the Wall-E Junior 4-class waste classifier.

## 0) What you are building (important)

The camera + AI model must visually classify **all 4** categories:

1. `wet`
2. `dry`
3. `metal`
4. `plastic`

The camera image and ESP32-S3 model alone determine waste categories. Firmware decisions use model output and confidence; RCWL motion and ultrasonic fill data are separate control functions and never override a category. The existing four-class model (`wet`, `dry`, `metal`, `plastic`) is not being retrained for this hardware correction.

## 1) Prerequisites

- Windows 11
- Python 3.10 or 3.11 recommended (3.11 is fine)
- VS Code (optional but recommended)
- Git

Check Python:

```powershell
python --version
```

If `python` is not found, try `py -3.11 --version`.

## 2) Open the project

```powershell
cd path\to\Wall-E-Junior
```

(Replace with your actual clone path.)

## 3) Create a Python virtual environment

A virtual environment keeps project packages isolated.

```powershell
python -m venv .venv
.\.venv\Scripts\Activate.ps1
```

If PowerShell blocks activation, run this once in PowerShell (as your user) and retry:

```powershell
Set-ExecutionPolicy -ExecutionPolicy RemoteSigned -Scope CurrentUser
```

After activation, your prompt should show `(.venv)`.

Upgrade pip:

```powershell
python -m pip install --upgrade pip
```

## 4) Install dependencies

```powershell
pip install -r AI_TRAINING/requirements.txt
```

This installs TensorFlow, NumPy, Pillow, scikit-learn, matplotlib, pytest.

### GPU (RTX 3050) check

After install, check whether TensorFlow sees your GPU:

```powershell
python -c "import tensorflow as tf; print('TF:', tf.__version__); print('GPUs:', tf.config.list_physical_devices('GPU'))"
```

- If it lists a GPU: training can use it.
- If it lists `[]`: training still works on CPU (slower, but OK for a small dataset / smoke test).

Do **not** block on GPU setup if the deadline is tight — CPU is a valid fallback.

## 5) (Optional but recommended) Run the unit tests

From the repo root:

```powershell
python -m pytest AI_TRAINING/tests -v
```

What this verifies:
- config labels are the 4 canonical classes (`wet, dry, metal, plastic`)
- dataset loader validation/splitting/manifest logic
- preprocessing shape/normalization
- model factory basic behavior
- (optional) export/dependency guards

## 6) Smoke-test the pipeline with a tiny synthetic dataset

This proves the pipeline works **before** you collect real photos.

### 6a. Generate synthetic sample images (smoke test only)

```powershell
python AI_TRAINING/tools/make_sample_dataset.py --per-class 24 --out AI_TRAINING/dataset/raw
```

What it does:
- creates small placeholder images in `AI_TRAINING/dataset/raw/<class>/`
- classes: `wet, dry, metal, plastic`
- **NOT real waste photos** (do not use for accuracy claims)

### 6b. Validate and split the dataset

```powershell
python AI_TRAINING/dataset_loader.py --prepare
```

What it does:
- scans `AI_TRAINING/dataset/raw/`
- validates images (corrupt/unreadable detection)
- detects exact duplicates and warns on near-duplicates
- creates a reproducible stratified split into:
  - `AI_TRAINING/dataset/processed/train/<class>/`
  - `AI_TRAINING/dataset/processed/val/<class>/`
  - `AI_TRAINING/dataset/processed/test/<class>/`
- writes `manifest.csv` and `split_summary.json`

Report-only mode (no files written):

```powershell
python AI_TRAINING/dataset_loader.py --report-only
```

## 7) Train the model (smoke test)

Use the small fallback model for a very fast smoke test:

```powershell
python AI_TRAINING/train.py --model tiny_cnn --epochs 3 --fine-tune-epochs 0 --batch-size 8
```

Or train the recommended MobileNetV1 (better, slower; downloads ImageNet weights on first use if enabled):

```powershell
python AI_TRAINING/train.py --model mobilenet_v1_0_25_96 --epochs 5 --fine-tune-epochs 5 --batch-size 16
```

What training does:
- loads processed train/val splits
- applies augmentation to training only
- computes class weights (helps imbalance)
- trains and saves the best model to `AI_TRAINING/models/best_model.keras`
- saves history/logs/plots to `AI_TRAINING/outputs/`

Outputs to look for:
- `AI_TRAINING/models/best_model.keras`
- `AI_TRAINING/models/final_model.keras`
- `AI_TRAINING/outputs/training_history.json`
- `AI_TRAINING/outputs/training_curves.png`
- `AI_TRAINING/outputs/training_log.csv`

## 8) Evaluate on the test split

```powershell
python AI_TRAINING/evaluate.py --model AI_TRAINING/models/best_model.keras
```

What it does:
- evaluates on `AI_TRAINING/dataset/processed/test` (held-out split)
- prints accuracy, per-class precision/recall/F1, confusion matrix
- saves:
  - `AI_TRAINING/outputs/evaluation_report.json`
  - `AI_TRAINING/outputs/confusion_matrix.png`
  - `AI_TRAINING/outputs/misclassified_samples.png` (if any)

## 9) Predict a single image (desktop test)

```powershell
python AI_TRAINING/predict.py --model AI_TRAINING/models/best_model.keras --image "path\to\some_image.jpg"
```

What it does:
- runs the same preprocessing used in training
- prints per-class probabilities
- prints top prediction + confidence
- returns `UNKNOWN` when confidence is below threshold (does **not** force a class)

This is **visual prediction only**. Sensor measurements are outside the model/classification path.

## 10) Export for ESP32-S3 (TFLite + INT8 + C array)

```powershell
python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras
```

What it does:
- exports float32 `.tflite` (reference)
- exports INT8 quantized `.tflite` (for ESP32/TFLite Micro) using representative images
- generates C model files:
  - `AI_TRAINING/models/model_data.cc`
  - `AI_TRAINING/models/model_data.h`
  - `AI_TRAINING/models/labels.h`
- saves metadata/report:
  - `AI_TRAINING/models/model_meta.json`
  - `AI_TRAINING/models/deployment_report.md`
- copies artifacts to:
  - `DEPLOYMENT/model_artifacts/`
  - `ESP32_FIRMWARE/model/` (convenience copy)

## 11) Replace synthetic data with REAL photos (required for real accuracy)

Delete or move synthetic images, then collect real photos into:

```text
AI_TRAINING/dataset/raw/wet/
AI_TRAINING/dataset/raw/dry/
AI_TRAINING/dataset/raw/metal/
AI_TRAINING/dataset/raw/plastic/
```

Guidelines:
- use diverse lighting/background/angles/distances
- do not put near-identical photos of the same object in train and test
- keep test images genuinely unseen
- collect enough images per class (more is better; small datasets overfit)
- label by the **visual** class you want the camera model to learn

Then re-run:

```powershell
python AI_TRAINING/dataset_loader.py --prepare
python AI_TRAINING/train.py
python AI_TRAINING/evaluate.py --model AI_TRAINING/models/best_model.keras
python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras
```

## 12) Common Windows issues

### `Activate.ps1 cannot be loaded`
Run:

```powershell
Set-ExecutionPolicy -ExecutionPolicy RemoteSigned -Scope CurrentUser
```

Then activate again.

### TensorFlow install fails
- confirm Python version (`python --version`)
- use Python 3.10/3.11
- install CPU-only fallback by using the same requirements (TF package) and running on CPU

### GPU not detected
- the training script will print GPU status
- CPU training still works
- do not claim GPU acceleration unless it is actually detected

### `No module named ...`
Make sure the venv is activated and you installed requirements:

```powershell
.\.venv\Scripts\Activate.ps1
pip install -r AI_TRAINING/requirements.txt
```

## 13) What NOT to claim

- Do not claim real-world accuracy from the synthetic smoke test.
- Do not claim ESP32 deployment works until the model is built, flashed, and measured on the actual board.
- The `wet`/`dry` training labels are visual dataset categories, not guaranteed physical moisture measurements; do not claim objective moisture detection without validated image data.
