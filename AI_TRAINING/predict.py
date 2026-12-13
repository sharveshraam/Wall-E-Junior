"""
Single-image prediction for Wall-E Junior (System A).

Runs the visual classifier on one image and prints:
- predicted visual category
- confidence per class
- highest-confidence category
- uncertainty / UNKNOWN status (based on confidence threshold)

IMPORTANT:
- This is the CAMERA/VISUAL model prediction only.
- It does NOT read the raindrop sensor.
- The final embedded decision layer combines visual prediction + sensor
  evidence using configurable rules (see firmware classification_logic).

Run:
    python AI_TRAINING/predict.py --model AI_TRAINING/models/best_model.keras --image path/to/image.jpg
    python AI_TRAINING/predict.py --model AI_TRAINING/models/wall_e_junior_int8.tflite --image path/to/image.jpg
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import config
import preprocessing


def load_keras_model(model_path: Path):
    try:
        import tensorflow as tf
    except Exception as exc:  # noqa: BLE001
        raise RuntimeError(
            "TensorFlow is required to load a .keras model.\n"
            "Install: pip install -r AI_TRAINING/requirements.txt\n"
            f"Original error: {exc}"
        ) from exc
    return tf.keras.models.load_model(str(model_path))


def predict_with_keras(model, image_path: Path) -> np.ndarray:
    arr = preprocessing.decode_and_preprocess(image_path)
    batch = np.expand_dims(arr, axis=0)
    probs = model.predict(batch, verbose=0)[0]
    return np.array(probs, dtype=np.float32)


def predict_with_tflite(model_path: Path, image_path: Path) -> np.ndarray:
    """Run inference using a TFLite model (float or int8)."""
    try:
        import tensorflow as tf
        interpreter = tf.lite.Interpreter(model_path=str(model_path))
    except Exception:
        # Fall back to tflite_runtime if available
        try:
            from tflite_runtime.interpreter import Interpreter  # type: ignore
            interpreter = Interpreter(model_path=str(model_path))
        except Exception as exc:  # noqa: BLE001
            raise RuntimeError(
                "Could not load TFLite interpreter. Install tensorflow or tflite_runtime.\n"
                f"Original error: {exc}"
            ) from exc

    interpreter.allocate_tensors()
    input_details = interpreter.get_input_details()[0]
    output_details = interpreter.get_output_details()[0]

    # Preprocess to float [-1,1] (our standard), then quantize if needed.
    arr = preprocessing.decode_and_preprocess(image_path)
    arr = np.expand_dims(arr, axis=0)
    arr = preprocessing.quantize_input_for_tflite(arr, input_details)

    interpreter.set_tensor(input_details["index"], arr)
    interpreter.invoke()
    out = interpreter.get_tensor(output_details["index"])[0]
    out = preprocessing.dequantize_output(out, output_details)
    return np.array(out, dtype=np.float32)


def predict_image(model_path: str | Path, image_path: str | Path) -> np.ndarray:
    model_path = Path(model_path)
    image_path = Path(image_path)
    if not model_path.exists():
        raise FileNotFoundError(f"Model not found: {model_path}")
    if not image_path.exists():
        raise FileNotFoundError(f"Image not found: {image_path}")

    suffix = model_path.suffix.lower()
    if suffix == ".tflite":
        return predict_with_tflite(model_path, image_path)
    # Default: keras/saved model path
    model = load_keras_model(model_path)
    return predict_with_keras(model, image_path)


def format_prediction(
    image_path: str | Path,
    probs: np.ndarray,
    class_names: list[str],
    threshold: float,
) -> dict:
    probs = np.array(probs, dtype=np.float32)
    if len(probs) != len(class_names):
        raise ValueError(
            f"Model output has {len(probs)} classes but config.CLASS_NAMES has {len(class_names)}. "
            "Model/config mismatch."
        )

    top_idx = int(np.argmax(probs))
    top_label = class_names[top_idx]
    top_conf = float(probs[top_idx])
    is_uncertain = top_conf < float(threshold)

    # Also flag close top-2 predictions as ambiguous (useful safety signal).
    sorted_idx = np.argsort(-probs)
    margin = float(probs[sorted_idx[0]] - probs[sorted_idx[1]]) if len(sorted_idx) > 1 else 1.0

    result = {
        "image": str(image_path),
        "predicted_label": top_label,
        "predicted_label_display": config.CLASS_DISPLAY_NAMES.get(top_label, top_label),
        "confidence": top_conf,
        "is_uncertain": is_uncertain,
        "uncertainty_reason": (
            f"Top confidence {top_conf:.4f} is below threshold {threshold:.4f}."
            if is_uncertain else ""
        ),
        "threshold": float(threshold),
        "top2_margin": margin,
        "probabilities": {name: float(probs[i]) for i, name in enumerate(class_names)},
        "probabilities_percent": {name: round(float(probs[i]) * 100.0, 2) for i, name in enumerate(class_names)},
        "status": "UNKNOWN" if is_uncertain else "OK",
        "note": "Visual prediction only. Final routing must also consider raindrop sensor evidence via configurable decision rules.",
    }
    return result


def print_prediction(result: dict) -> None:
    print("=" * 60)
    print("WALL-E JUNIOR — VISUAL PREDICTION (camera model only)")
    print("=" * 60)
    print(f"Image: {result['image']}")
    print()
    print(f"Visual prediction: {result['predicted_label_display']}")
    print(f"Confidence:        {result['confidence'] * 100:.2f}%")
    print(f"Status:            {result['status']}")
    if result["is_uncertain"]:
        print(f"Uncertainty:       {result['uncertainty_reason']}")
        print("Action:            DO NOT force into a class. Treat as UNKNOWN.")
    print()
    print("Class probabilities:")
    for name, pct in result["probabilities_percent"].items():
        marker = " <-- top" if name == result["predicted_label"] else ""
        print(f"  {config.CLASS_DISPLAY_NAMES.get(name, name):10s}: {pct:6.2f}%{marker}")
    print()
    print(f"Top-2 margin: {result['top2_margin'] * 100:.2f}%")
    print()
    print("NOTE:", result["note"])


def build_arg_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description="Predict waste class for a single image.")
    p.add_argument("--model", required=True, help="Path to .keras or .tflite model.")
    p.add_argument("--image", required=True, help="Path to image file.")
    p.add_argument("--threshold", type=float, default=config.CONFIDENCE_THRESHOLD, help="Confidence threshold for UNKNOWN.")
    p.add_argument("--json", action="store_true", help="Print JSON result.")
    return p


def main() -> None:
    args = build_arg_parser().parse_args()
    probs = predict_image(args.model, args.image)
    result = format_prediction(args.image, probs, config.CLASS_NAMES, args.threshold)
    if args.json:
        print(json.dumps(result, indent=2))
    else:
        print_prediction(result)


if __name__ == "__main__":
    main()
