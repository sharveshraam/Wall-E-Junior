"""
Model factory for Wall-E Junior (System A).

Supported models (select via config.MODEL_NAME):
- "mobilenet_v1_0_25_96" (RECOMMENDED): MobileNetV1 alpha=0.25, 96x96x3.
  Good accuracy/size tradeoff; depthwise-separable convs are TFLite-Micro
  friendly and have optimized ESP-NN kernels on ESP32-S3.
- "tiny_cnn" (FALLBACK): very small custom CNN for tight-memory boards or
  quick smoke tests. Lower accuracy than MobileNet but easy to deploy.

Design notes:
- The model outputs a SOFTMAX probability vector over config.CLASS_NAMES.
- Exactly 4 classes by default: wet, dry, metal, plastic.
- The model performs visual classification only. Runtime waste-category
  decisions use only camera-derived model output and confidence; sensors do not
  provide evidence or overrides in the decision layer.
- Transfer learning is used for MobileNetV1 when config.USE_PRETRAINED_WEIGHTS
  is True (ImageNet weights, then fine-tuning).
"""

from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import config


def _require_tensorflow():
    try:
        import tensorflow as tf  # noqa: F401
        return tf
    except Exception as exc:  # noqa: BLE001
        raise RuntimeError(
            "TensorFlow is required for model training/export but is not installed.\n"
            "Install dependencies with:\n"
            "  pip install -r AI_TRAINING/requirements.txt\n"
            f"Original import error: {exc}"
        ) from exc


def build_mobilenet_v1_0_25(
    input_shape: tuple[int, int, int] | None = None,
    num_classes: int | None = None,
    weights: str | None = "imagenet",
    dropout: float = 0.2,
    trainable_base: bool = False,
):
    """Build MobileNetV1 alpha=0.25 for classification.

    Args:
        input_shape: (H, W, C). Default from config.
        num_classes: number of output classes. Default from config.
        weights: "imagenet" or None.
        dropout: dropout before the final dense layer.
        trainable_base: if False, freeze the base for transfer learning.
    """
    tf = _require_tensorflow()
    input_shape = tuple(input_shape or config.INPUT_SHAPE)
    num_classes = int(num_classes or config.NUM_CLASSES)

    if input_shape[0] not in (96, 128, 160, 192, 224) or input_shape[1] != input_shape[0]:
        # Keras MobileNet supports specific sizes; 96 is fine for our default.
        # We allow other sizes but warn the caller via exception for obviously bad ones.
        if input_shape[0] < 32 or input_shape[1] < 32:
            raise ValueError(f"Input shape too small for MobileNetV1: {input_shape}")

    inputs = tf.keras.Input(shape=input_shape, name="image_input")

    # Keras MobileNet expects inputs in [-1, 1] when using preprocess_input,
    # but our preprocessing already normalizes to [-1, 1]. So we pass the
    # normalized input directly to the base model.
    base = tf.keras.applications.MobileNet(
        input_shape=input_shape,
        alpha=0.25,
        depth_multiplier=1,
        dropout=dropout,
        include_top=False,
        weights=weights,
        pooling=None,
    )
    base.trainable = trainable_base

    x = base(inputs, training=False)
    x = tf.keras.layers.GlobalAveragePooling2D(name="gap")(x)
    x = tf.keras.layers.Dropout(dropout, name="head_dropout")(x)
    outputs = tf.keras.layers.Dense(num_classes, activation="softmax", name="class_probs")(x)

    model = tf.keras.Model(inputs=inputs, outputs=outputs, name="wall_e_junior_mobilenet_v1_0_25")
    return model


def build_tiny_cnn(
    input_shape: tuple[int, int, int] | None = None,
    num_classes: int | None = None,
    dropout: float = 0.25,
):
    """Build a very small CNN fallback.

    This is intentionally simple and small. It is useful when:
    - you need a fast smoke test without downloading pretrained weights,
    - the target board cannot fit MobileNetV1,
    - you want a baseline to compare against.

    It is NOT expected to beat a well-tuned MobileNet on real data.
    """
    tf = _require_tensorflow()
    input_shape = tuple(input_shape or config.INPUT_SHAPE)
    num_classes = int(num_classes or config.NUM_CLASSES)

    inputs = tf.keras.Input(shape=input_shape, name="image_input")
    # Block 1
    x = tf.keras.layers.Conv2D(16, 3, strides=2, padding="same", use_bias=False, name="conv1")(inputs)
    x = tf.keras.layers.BatchNormalization(name="bn1")(x)
    x = tf.keras.layers.ReLU(name="relu1")(x)
    # Block 2 (depthwise-separable style)
    x = tf.keras.layers.DepthwiseConv2D(3, padding="same", use_bias=False, name="dw2")(x)
    x = tf.keras.layers.BatchNormalization(name="bn2a")(x)
    x = tf.keras.layers.ReLU(name="relu2a")(x)
    x = tf.keras.layers.Conv2D(32, 1, padding="same", use_bias=False, name="pw2")(x)
    x = tf.keras.layers.BatchNormalization(name="bn2b")(x)
    x = tf.keras.layers.ReLU(name="relu2b")(x)
    x = tf.keras.layers.MaxPooling2D(2, name="pool2")(x)
    # Block 3
    x = tf.keras.layers.DepthwiseConv2D(3, padding="same", use_bias=False, name="dw3")(x)
    x = tf.keras.layers.BatchNormalization(name="bn3a")(x)
    x = tf.keras.layers.ReLU(name="relu3a")(x)
    x = tf.keras.layers.Conv2D(64, 1, padding="same", use_bias=False, name="pw3")(x)
    x = tf.keras.layers.BatchNormalization(name="bn3b")(x)
    x = tf.keras.layers.ReLU(name="relu3b")(x)
    x = tf.keras.layers.MaxPooling2D(2, name="pool3")(x)
    # Block 4
    x = tf.keras.layers.DepthwiseConv2D(3, padding="same", use_bias=False, name="dw4")(x)
    x = tf.keras.layers.BatchNormalization(name="bn4a")(x)
    x = tf.keras.layers.ReLU(name="relu4a")(x)
    x = tf.keras.layers.Conv2D(96, 1, padding="same", use_bias=False, name="pw4")(x)
    x = tf.keras.layers.BatchNormalization(name="bn4b")(x)
    x = tf.keras.layers.ReLU(name="relu4b")(x)

    x = tf.keras.layers.GlobalAveragePooling2D(name="gap")(x)
    x = tf.keras.layers.Dropout(dropout, name="head_dropout")(x)
    outputs = tf.keras.layers.Dense(num_classes, activation="softmax", name="class_probs")(x)

    model = tf.keras.Model(inputs=inputs, outputs=outputs, name="wall_e_junior_tiny_cnn")
    return model


def build_model(
    model_name: str | None = None,
    input_shape: tuple[int, int, int] | None = None,
    num_classes: int | None = None,
    use_pretrained_weights: bool | None = None,
):
    """Build the configured model.

    Returns a compiled-not-yet Keras model (compile in train.py).
    """
    model_name = (model_name or config.MODEL_NAME).lower().strip()
    input_shape = tuple(input_shape or config.INPUT_SHAPE)
    num_classes = int(num_classes or config.NUM_CLASSES)

    if model_name in ("mobilenet_v1_0_25_96", "mobilenet_v1_0.25_96", "mobilenet_v1"):
        weights = "imagenet" if (config.USE_PRETRAINED_WEIGHTS if use_pretrained_weights is None else use_pretrained_weights) else None
        # Transfer learning (pretrained): freeze base in stage 1, train head only,
        # then unfreeze the top fraction in stage 2 (train.py).
        # Training FROM SCRATCH (weights=None, e.g. no network access to fetch
        # ImageNet weights): a frozen random base would make the head useless,
        # so the whole network must be trainable from the start.
        model = build_mobilenet_v1_0_25(
            input_shape=input_shape,
            num_classes=num_classes,
            weights=weights,
            dropout=0.2,
            trainable_base=(weights is None),
        )
        return model

    if model_name in ("tiny_cnn", "tinycnn", "small_cnn"):
        return build_tiny_cnn(input_shape=input_shape, num_classes=num_classes, dropout=0.25)

    raise ValueError(
        f"Unknown MODEL_NAME {model_name!r}. Supported: 'mobilenet_v1_0_25_96', 'tiny_cnn'. "
        f"Update config.MODEL_NAME."
    )


def unfreeze_top_layers(model, fraction: float = 0.3):
    """Unfreeze the top fraction of layers in the base model (for fine-tuning).

    Works for the MobileNetV1 transfer-learning model where layer[1] is the
    MobileNet base.
    """
    tf = _require_tensorflow()
    if len(model.layers) < 3:
        return 0
    # Heuristic: find the base model layer (a nested Model).
    base = None
    for layer in model.layers:
        if isinstance(layer, tf.keras.Model) and layer.name.lower().startswith("mobilenet"):
            base = layer
            break
    if base is None:
        # Fall back: unfreeze last N layers of the whole model.
        n = len(model.layers)
        cut = int(n * (1.0 - fraction))
        for layer in model.layers[cut:]:
            layer.trainable = True
        return n - cut

    base.trainable = True
    n = len(base.layers)
    cut = int(n * (1.0 - fraction))
    for layer in base.layers[:cut]:
        layer.trainable = False
    for layer in base.layers[cut:]:
        layer.trainable = True
    return n - cut


def describe_model(model) -> dict:
    """Return a JSON-serializable model summary."""
    total = int(model.count_params())
    trainable = int(sum(int(tf_size(w)) for w in model.trainable_weights))
    non_trainable = total - trainable
    return {
        "name": model.name,
        "total_params": total,
        "trainable_params": trainable,
        "non_trainable_params": non_trainable,
        "input_shape": [list(layer.shape) if hasattr(layer, "shape") else None for layer in model.inputs][0],
        "output_shape": [list(layer.shape) if hasattr(layer, "shape") else None for layer in model.outputs][0],
        "num_layers": len(model.layers),
    }


def tf_size(weight) -> int:
    """Number of scalars in a TF/Keras weight tensor."""
    try:
        return int(weight.shape.num_elements())
    except Exception:
        # Fallback
        n = 1
        for d in weight.shape:
            n *= int(d)
        return n


if __name__ == "__main__":
    tf = _require_tensorflow()
    print("TensorFlow:", tf.__version__)
    print("Building model:", config.MODEL_NAME)
    model = build_model()
    model.summary()
    print()
    print(describe_model(model))
