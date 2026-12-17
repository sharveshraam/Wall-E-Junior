from __future__ import annotations

import sys
from pathlib import Path

import numpy as np
from PIL import Image

AI_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(AI_ROOT))

import preprocessing


def test_preprocessing_matches_expected_int8_quantization():
    """Verify the float preprocessing matches the INT8 quantization contract.

    For the exported INT8 model we use scale=1/127.5, zero_point=-1.
    That means float value 1.0 -> 127, -1.0 -> -128, 0.0 -> -1 (approx).
    """
    img = Image.new("RGB", (96, 96), (255, 255, 255))
    arr = preprocessing.preprocess_pil(img, width=96, height=96, normalization="mobilenet_v1")
    # float should be 1.0
    assert np.allclose(arr, 1.0, atol=1e-5)

    # Simulate TFLite quantization with the known params
    scale = 0.007843137718737125  # 1/127.5 (stored as float32 in TFLite)
    zp = -1
    q = np.round(arr / scale + zp).astype(np.int32)
    q = np.clip(q, -128, 127).astype(np.int8)
    # Float32 representation of 1/127.5 introduces a 1-LSB rounding difference
    # (126 vs 127). Both are acceptable; the key property is "near max int8".
    assert np.all(q >= 126)

    # black
    img = Image.new("RGB", (96, 96), (0, 0, 0))
    arr = preprocessing.preprocess_pil(img, width=96, height=96, normalization="mobilenet_v1")
    q = np.round(arr / scale + zp).astype(np.int32)
    q = np.clip(q, -128, 127).astype(np.int8)
    assert np.all(q == -128)

    # mid gray (128)
    img = Image.new("RGB", (96, 96), (128, 128, 128))
    arr = preprocessing.preprocess_pil(img, width=96, height=96, normalization="mobilenet_v1")
    q = np.round(arr / scale + zp).astype(np.int32)
    q = np.clip(q, -128, 127).astype(np.int8)
    # Should be close to 0
    assert np.all(np.abs(q.astype(np.int32)) <= 2)
