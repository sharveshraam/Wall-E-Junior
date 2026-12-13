from __future__ import annotations

import sys
from pathlib import Path

import pytest

AI_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(AI_ROOT))

import config
import model


def test_unknown_model_name_raises():
    with pytest.raises(ValueError):
        model.build_model(model_name="not_a_real_model")


def test_build_model_requires_tensorflow_when_missing():
    # This test is meaningful in environments without TF (like this sandbox).
    # On a machine with TF installed, we skip because the build would actually work.
    try:
        import tensorflow  # noqa: F401
        pytest.skip("TensorFlow is installed; skip missing-TF behavior test.")
    except Exception:
        pass
    with pytest.raises(RuntimeError) as exc:
        model.build_model(model_name="tiny_cnn")
    assert "TensorFlow is required" in str(exc.value)
