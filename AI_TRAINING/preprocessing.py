"""
Image preprocessing for Wall-E Junior (System A).

This module is the SINGLE SOURCE OF TRUTH for preprocessing.
The ESP32 firmware must replicate this logic exactly (see
ESP32_FIRMWARE/main/image_processing.* and config/model_config.h).

Preprocessing contract (must match training and inference):
- Input: image file (jpg/png/bmp) or PIL Image
- Resize: IMAGE_WIDTH x IMAGE_HEIGHT (default 96x96), bilinear
- Color: RGB (3 channels) by default
- Dtype: float32 for training/inference on laptop
- Normalization (default "mobilenet_v1"):
    normalized = (pixel / 127.5) - 1.0   -> range [-1.0, 1.0]
  Alternatives (config.NORMALIZATION):
    "zero_one" -> pixel / 255.0           -> range [0.0, 1.0]
- Output shape: (IMAGE_HEIGHT, IMAGE_WIDTH, IMAGE_CHANNELS)

For INT8 TFLite deployment, the float range is quantized by the TFLite
converter using the representative dataset. The ESP32 side must use the
same resize/color order and the quantization parameters stored in the
model metadata (scale/zero_point).
"""

from __future__ import annotations

import sys
from pathlib import Path
from typing import Iterable

import numpy as np
from PIL import Image

# Allow running as script from repo root or from AI_TRAINING/
sys.path.insert(0, str(Path(__file__).resolve().parent))
import config


class PreprocessingError(ValueError):
    """Raised when an image cannot be preprocessed."""


def get_preprocessing_spec() -> dict:
    """Return a machine-readable preprocessing spec (for metadata/export)."""
    return {
        "image_width": config.IMAGE_WIDTH,
        "image_height": config.IMAGE_HEIGHT,
        "image_channels": config.IMAGE_CHANNELS,
        "color_mode": config.COLOR_MODE,
        "normalization": config.NORMALIZATION,
        "input_shape": list(config.INPUT_SHAPE),
        "dtype": "float32",
        "resize_method": "bilinear",
        "pixel_range_input": "[0, 255] uint8 decoded",
        "pixel_range_output": "[-1.0, 1.0] float32" if config.NORMALIZATION == "mobilenet_v1" else "[0.0, 1.0] float32",
    }


def load_image(path: str | Path) -> Image.Image:
    """Load an image from disk and return a PIL Image.

    Raises PreprocessingError on failure.
    """
    path = Path(path)
    if not path.exists():
        raise PreprocessingError(f"Image not found: {path}")
    try:
        with Image.open(path) as img:
            img.load()
            return img.copy()
    except Exception as exc:  # noqa: BLE001
        raise PreprocessingError(f"Failed to load image {path}: {type(exc).__name__}: {exc}") from exc


def ensure_rgb(image: Image.Image, color_mode: str | None = None) -> Image.Image:
    """Convert image to the configured color mode."""
    color_mode = (color_mode or config.COLOR_MODE).upper()
    if color_mode == "RGB":
        # Convert RGBA/P/L/etc. to RGB explicitly.
        if image.mode != "RGB":
            return image.convert("RGB")
        return image
    if color_mode == "GRAYSCALE":
        return image.convert("L")
    raise PreprocessingError(f"Unsupported COLOR_MODE: {color_mode!r} (expected 'RGB' or 'GRAYSCALE')")


def resize_image(
    image: Image.Image,
    width: int | None = None,
    height: int | None = None,
) -> Image.Image:
    """Resize image to the model input size."""
    width = int(width or config.IMAGE_WIDTH)
    height = int(height or config.IMAGE_HEIGHT)
    if width <= 0 or height <= 0:
        raise PreprocessingError(f"Invalid target size: {width}x{height}")
    return image.resize((width, height), Image.Resampling.BILINEAR)


def normalize_pixels(array: np.ndarray, normalization: str | None = None) -> np.ndarray:
    """Normalize a float32 array in [0, 255] to the configured range."""
    normalization = (normalization or config.NORMALIZATION).lower()
    if normalization == "mobilenet_v1":
        # [-1, 1]
        return (array / 127.5) - 1.0
    if normalization == "zero_one":
        return array / 255.0
    raise PreprocessingError(f"Unsupported NORMALIZATION: {normalization!r}")


def preprocess_pil(
    image: Image.Image,
    *,
    width: int | None = None,
    height: int | None = None,
    color_mode: str | None = None,
    normalization: str | None = None,
    dtype: np.dtype = np.float32,
) -> np.ndarray:
    """Preprocess a PIL image into a model-ready numpy array.

    Returns an array of shape (H, W, C) with dtype float32.
    """
    image = ensure_rgb(image, color_mode=color_mode)
    image = resize_image(image, width=width, height=height)

    arr = np.asarray(image, dtype=np.float32)
    if arr.ndim == 2:
        # Grayscale -> (H, W, 1)
        arr = np.expand_dims(arr, axis=-1)
    if arr.ndim != 3:
        raise PreprocessingError(f"Expected image array with 3 dims, got shape {arr.shape}")

    expected_channels = 1 if (color_mode or config.COLOR_MODE).upper() == "GRAYSCALE" else config.IMAGE_CHANNELS
    if arr.shape[-1] != expected_channels:
        raise PreprocessingError(
            f"Channel mismatch: got {arr.shape[-1]}, expected {expected_channels}. "
            f"Check COLOR_MODE/config."
        )

    arr = normalize_pixels(arr, normalization=normalization)
    arr = arr.astype(dtype, copy=False)

    expected_shape = (int(height or config.IMAGE_HEIGHT), int(width or config.IMAGE_WIDTH), expected_channels)
    if arr.shape != expected_shape:
        raise PreprocessingError(f"Output shape {arr.shape} != expected {expected_shape}")

    return arr


def decode_and_preprocess(
    path: str | Path,
    **kwargs,
) -> np.ndarray:
    """Load an image path and return a preprocessed numpy array (H, W, C)."""
    image = load_image(path)
    return preprocess_pil(image, **kwargs)


def preprocess_batch(paths: Iterable[str | Path], **kwargs) -> np.ndarray:
    """Preprocess multiple image paths into a batch array (N, H, W, C)."""
    arrays = [decode_and_preprocess(p, **kwargs) for p in paths]
    if not arrays:
        raise PreprocessingError("No images provided to preprocess_batch().")
    return np.stack(arrays, axis=0)


def preprocess_for_int8_inference(image: Image.Image) -> np.ndarray:
    """Preprocess an image for INT8 TFLite inference (float in [-1,1], then caller quantizes).

    We return float32 normalized to [-1,1] here because TFLite's quantize
    layer/input quantization parameters handle the float->int8 mapping.
    The caller should use the model's input_details scale/zero_point.
    """
    return preprocess_pil(image, normalization="mobilenet_v1", dtype=np.float32)


def quantize_input_for_tflite(float_array: np.ndarray, input_details: dict) -> np.ndarray:
    """Quantize a float32 input array using TFLite input tensor details.

    Use this when running INT8 TFLite inference on laptop/desktop.
    On ESP32, equivalent quantization must use the same scale/zero_point.
    """
    dtype = input_details.get("dtype", np.float32)
    scale, zero_point = input_details.get("quantization", (0.0, 0))
    if dtype == np.float32 or scale == 0:
        return float_array.astype(np.float32)
    quantized = float_array / scale + zero_point
    if dtype == np.int8:
        quantized = np.clip(quantized, -128, 127).astype(np.int8)
    elif dtype == np.uint8:
        quantized = np.clip(quantized, 0, 255).astype(np.uint8)
    else:
        quantized = quantized.astype(dtype)
    return quantized


def dequantize_output(output_array: np.ndarray, output_details: dict) -> np.ndarray:
    """Dequantize a TFLite output tensor to float values."""
    dtype = output_details.get("dtype", np.float32)
    scale, zero_point = output_details.get("quantization", (0.0, 0))
    if dtype == np.float32 or scale == 0:
        return output_array.astype(np.float32)
    return (output_array.astype(np.float32) - zero_point) * scale


def describe_preprocessing() -> str:
    """Human-readable preprocessing description for logs/docs."""
    spec = get_preprocessing_spec()
    lines = ["Preprocessing spec (must match ESP32):"]
    for k, v in spec.items():
        lines.append(f"  - {k}: {v}")
    return "\n".join(lines)


if __name__ == "__main__":
    print(describe_preprocessing())
