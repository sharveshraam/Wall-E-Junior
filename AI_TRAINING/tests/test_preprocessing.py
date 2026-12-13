from __future__ import annotations

import sys
from pathlib import Path

import numpy as np
from PIL import Image

AI_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(AI_ROOT))

import config
import preprocessing


def test_get_preprocessing_spec_has_required_keys():
    spec = preprocessing.get_preprocessing_spec()
    for key in ["image_width", "image_height", "image_channels", "color_mode", "normalization", "input_shape"]:
        assert key in spec
    assert spec["image_width"] == config.IMAGE_WIDTH
    assert spec["image_height"] == config.IMAGE_HEIGHT


def test_preprocess_pil_outputs_correct_shape_and_range():
    img = Image.new("RGB", (320, 240), (255, 128, 0))
    arr = preprocessing.preprocess_pil(img)
    assert arr.shape == (config.IMAGE_HEIGHT, config.IMAGE_WIDTH, config.IMAGE_CHANNELS)
    assert arr.dtype == np.float32
    # mobilenet_v1 normalization: [-1, 1]
    assert arr.min() >= -1.0 - 1e-6
    assert arr.max() <= 1.0 + 1e-6


def test_preprocess_normalization_mobilenet_v1():
    # White pixel (255) -> 1.0, black (0) -> -1.0, mid (127.5) -> 0.0
    img = Image.new("RGB", (96, 96), (255, 255, 255))
    arr = preprocessing.preprocess_pil(img, width=96, height=96, normalization="mobilenet_v1")
    assert np.allclose(arr, 1.0, atol=1e-5)

    img = Image.new("RGB", (96, 96), (0, 0, 0))
    arr = preprocessing.preprocess_pil(img, width=96, height=96, normalization="mobilenet_v1")
    assert np.allclose(arr, -1.0, atol=1e-5)


def test_preprocess_normalization_zero_one():
    img = Image.new("RGB", (96, 96), (255, 255, 255))
    arr = preprocessing.preprocess_pil(img, width=96, height=96, normalization="zero_one")
    assert np.allclose(arr, 1.0, atol=1e-5)
    img = Image.new("RGB", (96, 96), (0, 0, 0))
    arr = preprocessing.preprocess_pil(img, width=96, height=96, normalization="zero_one")
    assert np.allclose(arr, 0.0, atol=1e-5)


def test_decode_and_preprocess_from_file(tmp_path: Path):
    p = tmp_path / "sample.jpg"
    Image.new("RGB", (200, 100), (10, 20, 30)).save(p)
    arr = preprocessing.decode_and_preprocess(p)
    assert arr.shape == config.INPUT_SHAPE
    assert arr.dtype == np.float32


def test_preprocess_rejects_missing_file():
    try:
        preprocessing.decode_and_preprocess("/nope/does-not-exist.jpg")
        assert False, "should have raised"
    except preprocessing.PreprocessingError as e:
        assert "not found" in str(e).lower()


def test_preprocess_batch(tmp_path: Path):
    paths = []
    for i in range(3):
        p = tmp_path / f"img_{i}.jpg"
        Image.new("RGB", (64, 64), (i * 10, i * 20, i * 30)).save(p)
        paths.append(p)
    batch = preprocessing.preprocess_batch(paths)
    assert batch.shape == (3, config.IMAGE_HEIGHT, config.IMAGE_WIDTH, config.IMAGE_CHANNELS)
    assert batch.dtype == np.float32


def test_rgba_is_converted_to_rgb(tmp_path: Path):
    p = tmp_path / "rgba.png"
    Image.new("RGBA", (50, 50), (255, 0, 0, 128)).save(p)
    arr = preprocessing.decode_and_preprocess(p)
    assert arr.shape == config.INPUT_SHAPE


def test_quantize_and_dequantize_round_trip():
    # Simulate float [-1,1] input quantized to int8.
    float_arr = np.array([[-1.0, 0.0, 1.0]], dtype=np.float32)
    input_details = {"dtype": np.int8, "quantization": (1 / 127.5, -1)}  # example
    # Our helper should produce an int8 array
    q = preprocessing.quantize_input_for_tflite(float_arr, {"dtype": np.int8, "quantization": (1.0 / 127.5, 0)})
    assert q.dtype == np.int8
    # Dequantize should be close
    dq = preprocessing.dequantize_output(q, {"dtype": np.int8, "quantization": (1.0 / 127.5, 0)})
    assert np.allclose(dq, float_arr, atol=0.02)
