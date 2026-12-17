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


def test_mobilenet_from_scratch_keeps_base_trainable():
    """Without pretrained weights the base must NOT be frozen (random features)."""
    tf = pytest.importorskip("tensorflow")
    m = model.build_model(model_name="mobilenet_v1_0_25_96", use_pretrained_weights=False)
    base_layers = [l for l in m.layers if isinstance(l, tf.keras.Model)]
    assert base_layers, "expected a nested base Model layer"
    assert base_layers[0].trainable, "from-scratch training requires trainable base"
    # Output contract: 4 classes, 96x96x3 input
    assert m.output_shape[-1] == config.NUM_CLASSES == 4
    assert tuple(m.input_shape[1:]) == (96, 96, 3)
    # Head-only path stays frozen for pretrained builds cannot be tested here
    # (requires downloading ImageNet weights); covered implicitly by train.py.
