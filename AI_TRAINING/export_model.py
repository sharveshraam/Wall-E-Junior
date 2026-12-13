"""
Export and quantize the trained Wall-E Junior model for ESP32-S3 deployment.

What this does:
1. Loads the best trained Keras model.
2. Exports a float32 TFLite model (reference).
3. Exports an INT8 fully-quantized TFLite model (for TFLite Micro / ESP32-S3).
4. Generates a C byte array (model_data.cc/.h) for firmware embedding.
5. Saves labels.txt and model_meta.json.
6. Compares Keras vs float TFLite vs INT8 TFLite predictions on sample images.
7. Writes a deployment report (sizes, quantization params, checks).

Run:
    python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras

For INT8 calibration, the script uses images from the processed train split by
default (or --representative-dir).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import sys
from datetime import datetime
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import config
import preprocessing


def _require_tensorflow():
    try:
        import tensorflow as tf
        return tf
    except Exception as exc:  # noqa: BLE001
        raise RuntimeError(
            "TensorFlow is required for export/conversion.\n"
            "Install: pip install -r AI_TRAINING/requirements.txt\n"
            f"Original error: {exc}"
        ) from exc


def _git_sha() -> str:
    try:
        out = subprocess.check_output(
            ["git", "rev-parse", "HEAD"],
            cwd=str(config.PROJECT_ROOT),
            stderr=subprocess.DEVNULL,
            text=True,
        ).strip()
        return out
    except Exception:
        return "unknown"


def collect_representative_images(rep_dir: Path, limit: int) -> list[Path]:
    paths: list[Path] = []
    for class_name in config.CLASS_NAMES:
        class_dir = rep_dir / class_name
        if not class_dir.exists():
            continue
        for p in sorted(class_dir.iterdir()):
            if p.is_file() and p.suffix.lower() in config.IMAGE_EXTENSIONS:
                paths.append(p)
    # Also allow flat dir
    if not paths:
        for p in sorted(rep_dir.iterdir()):
            if p.is_file() and p.suffix.lower() in config.IMAGE_EXTENSIONS:
                paths.append(p)
    # Deterministic sample
    rng = np.random.default_rng(config.RANDOM_SEED)
    if len(paths) > limit:
        idx = rng.choice(len(paths), size=limit, replace=False)
        paths = [paths[i] for i in sorted(idx)]
    return paths


def make_representative_dataset_gen(image_paths: list[Path]):
    """Yield preprocessed float32 inputs for TFLite INT8 calibration."""
    def gen():
        for p in image_paths:
            arr = preprocessing.decode_and_preprocess(p)
            arr = np.expand_dims(arr, axis=0).astype(np.float32)
            yield [arr]
    return gen


def convert_float_tflite(model):
    tf = _require_tensorflow()
    converter = tf.lite.TFLiteConverter.from_keras_model(model)
    # Keep default optimizations off for the reference float model.
    tflite_model = converter.convert()
    return bytes(tflite_model)


def convert_int8_tflite(model, rep_images: list[Path]):
    tf = _require_tensorflow()
    if not rep_images:
        raise ValueError(
            "No representative images found for INT8 calibration. "
            "Provide --representative-dir pointing to a folder of images "
            "(e.g. AI_TRAINING/dataset/processed/train)."
        )
    converter = tf.lite.TFLiteConverter.from_keras_model(model)
    converter.optimizations = [tf.lite.Optimize.DEFAULT]
    converter.representative_dataset = make_representative_dataset_gen(rep_images)
    # Full integer quantization for TFLite Micro.
    converter.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS_INT8]
    converter.inference_input_type = tf.int8
    converter.inference_output_type = tf.int8
    tflite_model = converter.convert()
    return bytes(tflite_model)


def inspect_tflite_model(tflite_bytes: bytes) -> dict:
    tf = _require_tensorflow()
    interpreter = tf.lite.Interpreter(model_content=tflite_bytes)
    interpreter.allocate_tensors()
    inp = interpreter.get_input_details()[0]
    out = interpreter.get_output_details()[0]

    def _tensor_info(d: dict) -> dict:
        scale, zp = d.get("quantization", (0.0, 0))
        return {
            "name": d.get("name"),
            "shape": [int(x) for x in d.get("shape", [])],
            "dtype": str(np.dtype(d.get("dtype", np.float32))),
            "quantization_scale": float(scale),
            "quantization_zero_point": int(zp),
        }

    # Tensor arena estimate: sum of all tensor sizes.
    tensor_details = interpreter.get_tensor_details()
    total_tensor_bytes = 0
    for t in tensor_details:
        try:
            total_tensor_bytes += int(np.prod(t["shape"])) * int(np.dtype(t["dtype"]).itemsize)
        except Exception:
            pass

    return {
        "input": _tensor_info(inp),
        "output": _tensor_info(out),
        "num_tensors": len(tensor_details),
        "total_tensor_bytes_estimate": int(total_tensor_bytes),
    }


def run_tflite_inference(tflite_bytes: bytes, image_path: Path) -> np.ndarray:
    tf = _require_tensorflow()
    interpreter = tf.lite.Interpreter(model_content=tflite_bytes)
    interpreter.allocate_tensors()
    inp = interpreter.get_input_details()[0]
    out = interpreter.get_output_details()[0]

    arr = preprocessing.decode_and_preprocess(image_path)
    arr = np.expand_dims(arr, axis=0)
    arr = preprocessing.quantize_input_for_tflite(arr, inp)
    interpreter.set_tensor(inp["index"], arr)
    interpreter.invoke()
    result = interpreter.get_tensor(out["index"])[0]
    result = preprocessing.dequantize_output(result, out)
    return np.array(result, dtype=np.float32)


def compare_predictions(keras_model, float_bytes: bytes | None, int8_bytes: bytes | None, image_paths: list[Path]) -> list[dict]:
    rows = []
    for p in image_paths:
        row = {"image": str(p.name)}
        # Keras
        arr = preprocessing.decode_and_preprocess(p)
        k_probs = keras_model.predict(np.expand_dims(arr, 0), verbose=0)[0].astype(np.float32)
        row["keras_top"] = config.CLASS_NAMES[int(np.argmax(k_probs))]
        row["keras_conf"] = float(np.max(k_probs))
        row["keras_probs"] = [float(x) for x in k_probs]

        if float_bytes:
            f_probs = run_tflite_inference(float_bytes, p)
            row["float_tflite_top"] = config.CLASS_NAMES[int(np.argmax(f_probs))]
            row["float_tflite_conf"] = float(np.max(f_probs))
            row["float_tflite_max_abs_diff"] = float(np.max(np.abs(k_probs - f_probs)))

        if int8_bytes:
            q_probs = run_tflite_inference(int8_bytes, p)
            row["int8_tflite_top"] = config.CLASS_NAMES[int(np.argmax(q_probs))]
            row["int8_tflite_conf"] = float(np.max(q_probs))
            row["int8_tflite_max_abs_diff"] = float(np.max(np.abs(k_probs - q_probs)))
            row["int8_tflite_agrees_with_keras"] = row["int8_tflite_top"] == row["keras_top"]
        rows.append(row)
    return rows


def write_c_array(tflite_bytes: bytes, cc_path: Path, h_path: Path, var_name: str, len_name: str) -> None:
    """Write model bytes as a C/C++ array for ESP32 embedding."""
    cc_path.parent.mkdir(parents=True, exist_ok=True)
    h_path.parent.mkdir(parents=True, exist_ok=True)

    guard = "WALL_E_JUNIOR_MODEL_DATA_H"
    hex_lines = []
    for i in range(0, len(tflite_bytes), 12):
        chunk = tflite_bytes[i:i + 12]
        hex_lines.append("  " + ", ".join(f"0x{b:02x}" for b in chunk) + ",")
    body = "\n".join(hex_lines)

    header = f"""#ifndef {guard}
#define {guard}

#include <cstddef>
#include <cstdint>

// Wall-E Junior embedded model (TFLite).
// Generated from the laptop training pipeline. Do not hand-edit.
// Model metadata (labels, input shape, quantization) is in model_meta.json
// and labels.h / model_config.h.

extern const unsigned char {var_name}[];
extern const unsigned int {len_name};

#endif  // {guard}
"""

    source = f"""#include "{h_path.name}"

#include <cstddef>
#include <cstdint>

// Keep the model in flash (not RAM). On ESP32 this goes into .rodata.
alignas(16) const unsigned char {var_name}[] = {{
{body}
}};

const unsigned int {len_name} = {len(tflite_bytes)};
"""
    h_path.write_text(header, encoding="utf-8")
    cc_path.write_text(source, encoding="utf-8")


def write_labels_header(class_names: list[str], out_path: Path) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    items = ",\n".join(f'  "{name}"' for name in class_names)
    content = f"""#ifndef WALL_E_JUNIOR_LABELS_H
#define WALL_E_JUNIOR_LABELS_H

// Auto-synced with AI_TRAINING/config.py CLASS_NAMES.
// Order matters: index = model output index.
static const char* kWallEJuniorLabels[] = {{
{items}
}};

static const unsigned int kWallEJuniorNumClasses = {len(class_names)};

#endif  // WALL_E_JUNIOR_LABELS_H
"""
    out_path.write_text(content, encoding="utf-8")


def write_deployment_report(report: dict, out_path: Path) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    lines = []
    lines.append("# Wall-E Junior — Deployment Report")
    lines.append("")
    lines.append(f"- Generated: {report['timestamp']}")
    lines.append(f"- Git commit: {report['git_sha']}")
    lines.append(f"- Source model: `{report['source_model']}`")
    lines.append(f"- Model name: {report['model_name']}")
    lines.append(f"- Classes ({len(report['class_names'])}): {', '.join(report['class_names'])}")
    lines.append("")
    lines.append("## Preprocessing (must match ESP32)")
    lines.append("")
    for k, v in report["preprocessing"].items():
        lines.append(f"- {k}: `{v}`")
    lines.append("")
    lines.append("## Exported files")
    lines.append("")
    for name, info in report["files"].items():
        lines.append(f"- **{name}**: {info}")
    lines.append("")
    lines.append("## TFLite model details")
    lines.append("")
    for variant, details in report.get("tflite", {}).items():
        lines.append(f"### {variant}")
        lines.append("")
        for k, v in details.items():
            lines.append(f"- {k}: `{v}`")
        lines.append("")
    lines.append("## INT8 quantization comparison (sample)")
    lines.append("")
    comp = report.get("comparison", [])
    if not comp:
        lines.append("_No comparison run._")
    else:
        lines.append("| image | keras_top | float_top | int8_top | int8 agrees | keras conf | int8 conf | max abs diff |")
        lines.append("|---|---|---|---|---:|---:|---:|---:|")
        for row in comp:
            lines.append(
                f"| {row.get('image','')} | {row.get('keras_top','')} | {row.get('float_tflite_top','-')} | "
                f"{row.get('int8_tflite_top','-')} | {row.get('int8_tflite_agrees_with_keras','-')} | "
                f"{row.get('keras_conf',0):.4f} | {row.get('int8_tflite_conf',0):.4f} | {row.get('int8_tflite_max_abs_diff',0):.6f} |"
            )
    lines.append("")
    lines.append("## Memory / deployment notes")
    lines.append("")
    for note in report.get("notes", []):
        lines.append(f"- {note}")
    lines.append("")
    lines.append("## Next step")
    lines.append("")
    lines.append("- Copy `model_data.cc/.h`, `labels.h`, and `model_meta.json` into `ESP32_FIRMWARE/model/` (or point firmware build to them).")
    lines.append("- Confirm ESP32-S3 board flash/PSRAM and camera pinout before flashing.")
    lines.append("- Keep actuation disabled until servo hardware is verified.")
    lines.append("")
    out_path.write_text("\n".join(lines), encoding="utf-8")


def export(args: argparse.Namespace) -> dict:
    tf = _require_tensorflow()
    model_path = Path(args.model)
    if not model_path.exists():
        raise FileNotFoundError(f"Model not found: {model_path}")

    config.MODELS_DIR.mkdir(parents=True, exist_ok=True)
    config.MODEL_ARTIFACTS_DIR.mkdir(parents=True, exist_ok=True)

    print("=" * 70)
    print("WALL-E JUNIOR — MODEL EXPORT / QUANTIZATION")
    print("=" * 70)
    print(f"Source model : {model_path}")
    print(f"Classes      : {config.CLASS_NAMES}")
    print()

    model = tf.keras.models.load_model(str(model_path))

    files: dict[str, str] = {}
    tflite_details: dict[str, dict] = {}

    # --- Float TFLite ---
    float_bytes = None
    float_path = config.MODELS_DIR / config.FLOAT_TFLITE_NAME
    if config.EXPORT_FLOAT_TFLITE:
        print("Converting float32 TFLite...")
        float_bytes = convert_float_tflite(model)
        float_path.write_bytes(float_bytes)
        files["float_tflite"] = f"{float_path} ({len(float_bytes):,} bytes)"
        tflite_details["float32"] = inspect_tflite_model(float_bytes)
        print(f"  saved: {float_path} ({len(float_bytes):,} bytes)")

    # --- INT8 TFLite ---
    int8_bytes = None
    int8_path = config.MODELS_DIR / config.INT8_TFLITE_NAME
    rep_dir = Path(args.representative_dir)
    rep_images = collect_representative_images(rep_dir, args.representative_samples)
    print(f"Representative images for INT8 calibration: {len(rep_images)} (from {rep_dir})")

    if config.EXPORT_INT8_TFLITE:
        print("Converting INT8 TFLite (full integer quantization)...")
        try:
            int8_bytes = convert_int8_tflite(model, rep_images)
            int8_path.write_bytes(int8_bytes)
            files["int8_tflite"] = f"{int8_path} ({len(int8_bytes):,} bytes)"
            tflite_details["int8"] = inspect_tflite_model(int8_bytes)
            print(f"  saved: {int8_path} ({len(int8_bytes):,} bytes)")
        except Exception as exc:  # noqa: BLE001
            print(f"  ERROR: INT8 conversion failed: {exc}")
            print("  The float model is still usable as a reference.")
            files["int8_tflite_error"] = str(exc)

    # --- C array (prefer INT8 for MCU) ---
    c_source_bytes = int8_bytes or float_bytes
    c_variant = "int8" if int8_bytes else "float32"
    if c_source_bytes is None:
        raise RuntimeError("No TFLite model was produced; cannot generate C array.")
    cc_path = config.MODELS_DIR / config.C_ARRAY_FILENAME
    h_path = config.MODELS_DIR / config.C_ARRAY_HEADER_FILENAME
    write_c_array(c_source_bytes, cc_path, h_path, config.C_ARRAY_VAR_NAME, config.C_ARRAY_LEN_NAME)
    files["c_array_source"] = str(cc_path)
    files["c_array_header"] = str(h_path)
    print(f"C array ({c_variant}) written: {cc_path}, {h_path}")

    # --- Labels ---
    labels_path = config.MODELS_DIR / config.LABELS_FILENAME
    labels_path.write_text("\n".join(config.CLASS_NAMES) + "\n", encoding="utf-8")
    files["labels_txt"] = str(labels_path)

    labels_h = config.MODELS_DIR / "labels.h"
    write_labels_header(config.CLASS_NAMES, labels_h)
    files["labels_h"] = str(labels_h)

    # --- Comparison ---
    comparison = []
    compare_images = rep_images[: min(8, len(rep_images))]
    if compare_images:
        print(f"Comparing predictions on {len(compare_images)} sample image(s)...")
        comparison = compare_predictions(model, float_bytes, int8_bytes, compare_images)
        for row in comparison:
            agree = row.get("int8_tflite_agrees_with_keras")
            agree_s = "AGREE" if agree else ("DIFFER" if agree is False else "n/a")
            print(f"  {row['image']}: keras={row['keras_top']} int8={row.get('int8_tflite_top','n/a')} [{agree_s}]")

    # --- Metadata ---
    meta = {
        "timestamp": datetime.now().isoformat(timespec="seconds"),
        "git_sha": _git_sha(),
        "source_model": str(model_path),
        "model_name": config.MODEL_NAME,
        "class_names": list(config.CLASS_NAMES),
        "class_display_names": config.CLASS_DISPLAY_NAMES,
        "num_classes": len(config.CLASS_NAMES),
        "input_shape": list(config.INPUT_SHAPE),
        "preprocessing": preprocessing.get_preprocessing_spec(),
        "normalization": config.NORMALIZATION,
        "confidence_threshold_default": config.CONFIDENCE_THRESHOLD,
        "files": files,
        "tflite": tflite_details,
        "c_array_variant": c_variant,
        "c_array_var_name": config.C_ARRAY_VAR_NAME,
        "c_array_len_name": config.C_ARRAY_LEN_NAME,
        "representative_images_count": len(rep_images),
        "comparison": comparison,
        "notes": [
            "Camera + AI model must visually classify all 4 categories: wet, dry, metal, plastic.",
            "Raindrop sensor is supporting wetness evidence only; do not use it as sole wet/dry decider.",
            "Decision layer must combine AI prediction/confidence with sensor state/reliability via configurable rules.",
            "On camera/sensor disagreement, use configurable rule or UNKNOWN; never silently force a class.",
            "INT8 model uses full integer quantization (int8 input/output) for TFLite Micro.",
            "Verify tensor arena size on the actual ESP32-S3 board before claiming deployment success.",
        ],
    }
    meta_path = config.MODELS_DIR / config.MODEL_META_FILENAME
    meta_path.write_text(json.dumps(meta, indent=2), encoding="utf-8")
    files["model_meta_json"] = str(meta_path)
    print(f"Metadata saved: {meta_path}")

    # --- Deployment report ---
    report_path = config.MODELS_DIR / config.DEPLOYMENT_REPORT_FILENAME
    write_deployment_report(meta, report_path)
    files["deployment_report"] = str(report_path)
    print(f"Deployment report: {report_path}")

    # --- Copy artifacts to DEPLOYMENT/model_artifacts ---
    copy_names = [
        config.FLOAT_TFLITE_NAME,
        config.INT8_TFLITE_NAME,
        config.C_ARRAY_FILENAME,
        config.C_ARRAY_HEADER_FILENAME,
        config.LABELS_FILENAME,
        "labels.h",
        config.MODEL_META_FILENAME,
        config.DEPLOYMENT_REPORT_FILENAME,
    ]
    for name in copy_names:
        src = config.MODELS_DIR / name
        if src.exists():
            dst = config.MODEL_ARTIFACTS_DIR / name
            dst.write_bytes(src.read_bytes())
    print(f"Artifacts copied to: {config.MODEL_ARTIFACTS_DIR}")

    # --- Copy to firmware model dir (convenience) ---
    for name in [config.C_ARRAY_FILENAME, config.C_ARRAY_HEADER_FILENAME, "labels.h", config.MODEL_META_FILENAME]:
        src = config.MODELS_DIR / name
        if src.exists():
            dst = config.FIRMWARE_MODEL_DIR / name
            dst.parent.mkdir(parents=True, exist_ok=True)
            dst.write_bytes(src.read_bytes())
    print(f"Firmware model files copied to: {config.FIRMWARE_MODEL_DIR}")

    # Summary
    print()
    print("EXPORT SUMMARY")
    print("-" * 70)
    for k, v in files.items():
        print(f"  {k}: {v}")
    if "int8" in tflite_details:
        inp = tflite_details["int8"]["input"]
        out = tflite_details["int8"]["output"]
        print()
        print("INT8 model (for ESP32 TFLite Micro):")
        print(f"  input : shape={inp['shape']} dtype={inp['dtype']} scale={inp['quantization_scale']} zp={inp['quantization_zero_point']}")
        print(f"  output: shape={out['shape']} dtype={out['dtype']} scale={out['quantization_scale']} zp={out['quantization_zero_point']}")
        print(f"  total tensor bytes (est): {tflite_details['int8']['total_tensor_bytes_estimate']:,}")
    print()
    print("IMPORTANT: Verify actual tensor arena size on the target ESP32-S3.")
    print("           Do not claim it fits until the board is confirmed and tested.")

    return meta


def build_arg_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description="Export/quantize Wall-E Junior model for ESP32.")
    p.add_argument("--model", required=True, help="Path to trained .keras model.")
    p.add_argument("--representative-dir", type=Path, default=config.PROCESSED_DATASET_DIR / "train",
                   help="Directory of images for INT8 calibration (default: processed/train).")
    p.add_argument("--representative-samples", type=int, default=config.REPRESENTATIVE_DATASET_SAMPLES)
    return p


if __name__ == "__main__":
    export(build_arg_parser().parse_args())
