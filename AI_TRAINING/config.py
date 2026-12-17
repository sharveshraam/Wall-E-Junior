"""
WALL-E JUNIOR — Central configuration (System A: laptop training pipeline).

This is the SINGLE SOURCE OF TRUTH for dataset labels, image preprocessing,
model selection, training hyperparameters, export settings, and paths.

IMPORTANT PROJECT NOTES (read before training):
- There are EXACTLY 4 waste categories for this project:
    1) wet
    2) dry
    3) metal
    4) plastic
  "Biodegradable" is NOT a project category and must not be added back.
- Labels are CONFIGURABLE in code (change CLASS_NAMES here), but the
  default/expected project taxonomy is the 4 classes above.
- The CAMERA + AI MODEL must visually identify ALL FOUR categories.
  Wet vs Dry is a visual classification task learned from images.
- The RAINDROP SENSOR is a supporting wetness-evidence input only.
  It must NOT replace camera wet/dry classification and must NOT be the
  sole wet/dry decider. It detects water on its exposed plate, not the
  moisture content of the whole waste item.
- Keep these independent:
    - Camera AI prediction + confidence scores
    - Raindrop sensor reading + calibrated wetness state + reliability
- Final routing is made by a CONFIGURABLE decision layer that combines
  those inputs. Do NOT hardcode arbitrary priority rules for camera/sensor
  disagreement (e.g. camera says Dry, sensor says wet). Disagreement must
  be handled by configurable rules and may produce UNKNOWN.
- Unknown / low-confidence / unreliable-sensor cases must NOT be forced
  into a class. The safe default is NO ACTUATION.
- Preprocessing settings here must match ESP32_FIRMWARE/config/model_config.h.
"""

from __future__ import annotations

from pathlib import Path

# ---------------------------------------------------------------------------
# Paths
# ---------------------------------------------------------------------------
AI_ROOT = Path(__file__).resolve().parent
PROJECT_ROOT = AI_ROOT.parent

DATASET_DIR = AI_ROOT / "dataset"
RAW_DATASET_DIR = DATASET_DIR / "raw"
PROCESSED_DATASET_DIR = DATASET_DIR / "processed"

MODELS_DIR = AI_ROOT / "models"
OUTPUTS_DIR = AI_ROOT / "outputs"

# Deployment handoff (System A -> System B)
DEPLOYMENT_DIR = PROJECT_ROOT / "DEPLOYMENT"
MODEL_ARTIFACTS_DIR = DEPLOYMENT_DIR / "model_artifacts"
FIRMWARE_MODEL_DIR = PROJECT_ROOT / "ESP32_FIRMWARE" / "model"

# ---------------------------------------------------------------------------
# Labels (CONFIGURABLE IN CODE — project taxonomy is fixed to these 4)
# ---------------------------------------------------------------------------
# Canonical project classes (exactly 4). Order defines label indices everywhere
# (dataset manifests, model output, evaluation, export metadata, firmware).
# Keep this list in sync with dataset folder names under RAW_DATASET_DIR.
CLASS_NAMES: list[str] = ["wet", "dry", "metal", "plastic"]

# Optional human-readable display names (same order as CLASS_NAMES).
CLASS_DISPLAY_NAMES: dict[str, str] = {
    "wet": "Wet",
    "dry": "Dry",
    "metal": "Metal",
    "plastic": "Plastic",
}

# NOTE: Only these 4 classes are valid. Do not add a 5th class.

# PENDING (do not hardcode in logic):
#   - Final camera-vs-sensor disagreement policy (configurable rule / UNKNOWN).
#   - Final sorting priority for ambiguous items (e.g. wet metal, wet plastic,
#     food-soiled plastic, damp/dry-looking items with wet sensor reading).
#   - Physical UNKNOWN/low-confidence action (safe default: no actuation).

# Decision rules are intentionally NOT defined here. See
# ESP32_FIRMWARE/main/classification_logic.* and DOCUMENTATION/architecture.md.
DECISION_RULES_PENDING = True

# ---------------------------------------------------------------------------
# Reproducibility
# ---------------------------------------------------------------------------
RANDOM_SEED: int = 42

# ---------------------------------------------------------------------------
# Dataset split (applied reproducibly by dataset_loader.py)
# ---------------------------------------------------------------------------
# Ratios must sum to 1.0. Split is stratified by class.
TRAIN_RATIO: float = 0.70
VAL_RATIO: float = 0.15
TEST_RATIO: float = 0.15

# Minimum images per class required to attempt a split/train. Kept small so a
# tiny sample dataset can be used for smoke tests; real training should use more.
MIN_IMAGES_PER_CLASS: int = 5

# Supported image extensions for dataset loading.
IMAGE_EXTENSIONS: tuple[str, ...] = (".jpg", ".jpeg", ".png", ".bmp")

# ---------------------------------------------------------------------------
# Image preprocessing (MUST match ESP32 firmware preprocessing)
# ---------------------------------------------------------------------------
# MobileNetV1 0.25 default. Change to 128 for higher accuracy if memory allows.
IMAGE_SIZE: int = 96
IMAGE_WIDTH: int = IMAGE_SIZE
IMAGE_HEIGHT: int = IMAGE_SIZE
IMAGE_CHANNELS: int = 3  # RGB
COLOR_MODE: str = "RGB"  # "RGB" or "GRAYSCALE" (grayscale is a memory fallback only)

# Normalization applied to pixels after resizing:
#   "mobilenet_v1" -> (pixel / 127.5) - 1.0  => float32 in [-1, 1]
#   "zero_one"     -> pixel / 255.0          => float32 in [0, 1]
#   "int8"         -> int8 in [-128, 127] (for quantized inference reference)
# The training pipeline uses NORMALIZATION for float training; export records
# the equivalent quantization scale/zero-point in model metadata.
NORMALIZATION: str = "mobilenet_v1"

# ---------------------------------------------------------------------------
# Model (selectable)
# ---------------------------------------------------------------------------
# Supported: "mobilenet_v1_0_25_96" (recommended POC), "tiny_cnn" (fallback)
MODEL_NAME: str = "mobilenet_v1_0_25_96"
INPUT_SHAPE: tuple[int, int, int] = (IMAGE_HEIGHT, IMAGE_WIDTH, IMAGE_CHANNELS)
NUM_CLASSES: int = len(CLASS_NAMES)

# Transfer learning (for MobileNetV1)
USE_PRETRAINED_WEIGHTS: bool = True
FREEZE_BASE_EPOCHS: int = 5        # train head first
FINE_TUNE_EPOCHS: int = 20         # then fine-tune top layers
FINE_TUNE_UNFREEZE_FRACTION: float = 0.3  # unfreeze top 30% of base

# ---------------------------------------------------------------------------
# Training
# ---------------------------------------------------------------------------
BATCH_SIZE: int = 16
EPOCHS: int = 25                    # used when not doing the two-stage schedule
LEARNING_RATE: float = 1e-3
FINE_TUNE_LEARNING_RATE: float = 1e-4
EARLY_STOPPING_PATIENCE: int = 7
REDUCE_LR_PATIENCE: int = 3
REDUCE_LR_FACTOR: float = 0.5
MIN_LEARNING_RATE: float = 1e-6

# Class weighting helps when the dataset is imbalanced. Recommended True.
USE_CLASS_WEIGHTS: bool = True

# Data augmentation (training only). Kept conservative so we don't fabricate
# "wet" appearance unrealistically.
AUGMENTATION = {
    "rotation_range": 20,
    "width_shift_range": 0.10,
    "height_shift_range": 0.10,
    "zoom_range": 0.15,
    "horizontal_flip": True,
    "vertical_flip": False,
    "brightness_range": (0.80, 1.20),
    "fill_mode": "nearest",
}

# ---------------------------------------------------------------------------
# Evaluation / prediction
# ---------------------------------------------------------------------------
# If the top confidence is below this, report as UNKNOWN/uncertain rather than
# forcing a class. This is a safety default; tune on the validation set.
CONFIDENCE_THRESHOLD: float = 0.60

# ---------------------------------------------------------------------------
# Export / quantization
# ---------------------------------------------------------------------------
# Float TFLite is always produced. INT8 is produced when quantization is enabled
# and a representative dataset is available.
EXPORT_FLOAT_TFLITE: bool = True
EXPORT_INT8_TFLITE: bool = True
REPRESENTATIVE_DATASET_SAMPLES: int = 100  # max images used for INT8 calibration

# TFLite file names (written under MODELS_DIR and copied to MODEL_ARTIFACTS_DIR)
FLOAT_TFLITE_NAME: str = "wall_e_junior_float32.tflite"
INT8_TFLITE_NAME: str = "wall_e_junior_int8.tflite"
SAVED_MODEL_DIRNAME: str = "saved_model"
BEST_KERAS_MODEL_NAME: str = "best_model.keras"
LABELS_FILENAME: str = "labels.txt"
MODEL_META_FILENAME: str = "model_meta.json"
DEPLOYMENT_REPORT_FILENAME: str = "deployment_report.md"

# C array export (for embedding into ESP32 firmware)
C_ARRAY_FILENAME: str = "model_data.cc"
C_ARRAY_HEADER_FILENAME: str = "model_data.h"
C_ARRAY_VAR_NAME: str = "g_wall_e_junior_model"
C_ARRAY_LEN_NAME: str = "g_wall_e_junior_model_len"

# ---------------------------------------------------------------------------
# Logging / diagnostics
# ---------------------------------------------------------------------------
VERBOSE: int = 1
