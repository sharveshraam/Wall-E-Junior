"""
Evaluation script for Wall-E Junior (System A).

Evaluates a trained model on the held-out processed/test split.

Outputs:
- overall accuracy
- per-class precision / recall / F1
- confusion matrix (printed + saved as .png)
- classification report (JSON + text)
- misclassified sample list and optional montage

Run:
    python AI_TRAINING/evaluate.py --model AI_TRAINING/models/best_model.keras
    python AI_TRAINING/evaluate.py --model AI_TRAINING/models/best_model.keras --split test
"""

from __future__ import annotations

import argparse
import json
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
            "TensorFlow is required for .keras model evaluation.\n"
            "Install: pip install -r AI_TRAINING/requirements.txt\n"
            f"Original error: {exc}"
        ) from exc


def load_image_paths_and_labels(split_dir: Path, class_names: list[str]) -> tuple[list[Path], list[int]]:
    """Collect image paths and integer labels from split_dir/<class_name>/."""
    paths: list[Path] = []
    labels: list[int] = []
    for label_idx, class_name in enumerate(class_names):
        class_dir = split_dir / class_name
        if not class_dir.exists():
            continue
        for p in sorted(class_dir.iterdir()):
            if p.is_file() and p.suffix.lower() in config.IMAGE_EXTENSIONS:
                paths.append(p)
                labels.append(label_idx)
    return paths, labels


def predict_keras(model, image_paths: list[Path], batch_size: int = 32) -> np.ndarray:
    """Return softmax probabilities array of shape (N, num_classes)."""
    probs_all = []
    for i in range(0, len(image_paths), batch_size):
        batch_paths = image_paths[i:i + batch_size]
        batch = preprocessing.preprocess_batch(batch_paths)
        probs = model.predict(batch, verbose=0)
        probs_all.append(probs)
    return np.vstack(probs_all)


def compute_metrics(y_true: list[int], y_pred: list[int], class_names: list[str]) -> dict:
    from sklearn.metrics import (
        accuracy_score,
        classification_report,
        confusion_matrix,
        f1_score,
        precision_score,
        recall_score,
    )

    labels = list(range(len(class_names)))
    acc = float(accuracy_score(y_true, y_pred))
    macro_p = float(precision_score(y_true, y_pred, labels=labels, average="macro", zero_division=0))
    macro_r = float(recall_score(y_true, y_pred, labels=labels, average="macro", zero_division=0))
    macro_f1 = float(f1_score(y_true, y_pred, labels=labels, average="macro", zero_division=0))
    weighted_f1 = float(f1_score(y_true, y_pred, labels=labels, average="weighted", zero_division=0))

    report = classification_report(
        y_true, y_pred, labels=labels, target_names=class_names, zero_division=0, output_dict=True
    )
    cm = confusion_matrix(y_true, y_pred, labels=labels).tolist()

    per_class = {}
    for i, name in enumerate(class_names):
        per_class[name] = {
            "precision": float(report[name]["precision"]),
            "recall": float(report[name]["recall"]),
            "f1": float(report[name]["f1-score"]),
            "support": int(report[name]["support"]),
        }

    return {
        "overall_accuracy": acc,
        "macro_precision": macro_p,
        "macro_recall": macro_r,
        "macro_f1": macro_f1,
        "weighted_f1": weighted_f1,
        "per_class": per_class,
        "confusion_matrix": cm,
        "labels": class_names,
    }


def plot_confusion_matrix(cm: list[list[int]], class_names: list[str], out_path: Path) -> None:
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except Exception as exc:  # noqa: BLE001
        print(f"WARNING: could not plot confusion matrix ({exc}).")
        return

    arr = np.array(cm)
    fig, ax = plt.subplots(figsize=(7, 6))
    im = ax.imshow(arr, interpolation="nearest")
    ax.figure.colorbar(im, ax=ax)
    ax.set(
        xticks=np.arange(len(class_names)),
        yticks=np.arange(len(class_names)),
        xticklabels=class_names,
        yticklabels=class_names,
        ylabel="True label",
        xlabel="Predicted label",
        title="Confusion Matrix (test set)",
    )
    plt.setp(ax.get_xticklabels(), rotation=30, ha="right", rotation_mode="anchor")

    thresh = arr.max() / 2.0 if arr.size else 0
    for i in range(arr.shape[0]):
        for j in range(arr.shape[1]):
            ax.text(j, i, str(arr[i, j]), ha="center", va="center",
                    color="white" if arr[i, j] > thresh else "black")

    fig.tight_layout()
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path, dpi=150)
    plt.close(fig)


def save_misclassified(
    image_paths: list[Path],
    y_true: list[int],
    y_pred: list[int],
    probs: np.ndarray,
    class_names: list[str],
    out_path: Path,
    max_items: int = 16,
) -> list[dict]:
    """Save a montage of misclassified samples and return their metadata."""
    wrong = []
    for i, (t, p) in enumerate(zip(y_true, y_pred)):
        if t != p:
            wrong.append({
                "path": str(image_paths[i]),
                "true_label": class_names[t],
                "predicted_label": class_names[p],
                "confidence": float(np.max(probs[i])),
                "probabilities": {class_names[j]: float(probs[i][j]) for j in range(len(class_names))},
            })

    if not wrong:
        return wrong

    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        from PIL import Image

        n = min(len(wrong), max_items)
        cols = 4
        rows = (n + cols - 1) // cols
        fig, axes = plt.subplots(rows, cols, figsize=(4 * cols, 4 * rows))
        axes = np.array(axes).reshape(-1)
        for ax in axes:
            ax.axis("off")
        for idx in range(n):
            item = wrong[idx]
            img = Image.open(item["path"]).convert("RGB")
            axes[idx].imshow(img)
            axes[idx].set_title(
                f"T:{item['true_label']} P:{item['predicted_label']}\nconf={item['confidence']:.2f}",
                fontsize=9,
            )
            axes[idx].axis("off")
        fig.tight_layout()
        out_path.parent.mkdir(parents=True, exist_ok=True)
        fig.savefig(out_path, dpi=150)
        plt.close(fig)
    except Exception as exc:  # noqa: BLE001
        print(f"WARNING: could not save misclassified montage ({exc}).")

    return wrong


def compute_unknown_analysis(probs: np.ndarray, y_true: list[int], class_names: list[str], threshold: float) -> dict:
    """Report how confidence thresholding affects predictions.

    UNKNOWN means top confidence < threshold: the system should NOT force a class.
    This is critical for safe robot actuation.
    """
    total = len(y_true)
    unknown = 0
    confident_correct = 0
    confident_wrong = 0
    per_class = {name: {"total": 0, "unknown": 0, "confident_correct": 0, "confident_wrong": 0} for name in class_names}
    for i, true_idx in enumerate(y_true):
        name = class_names[true_idx]
        per_class[name]["total"] += 1
        top_idx = int(np.argmax(probs[i]))
        top_conf = float(np.max(probs[i]))
        if top_conf < threshold:
            unknown += 1
            per_class[name]["unknown"] += 1
        elif top_idx == true_idx:
            confident_correct += 1
            per_class[name]["confident_correct"] += 1
        else:
            confident_wrong += 1
            per_class[name]["confident_wrong"] += 1

    confident_total = confident_correct + confident_wrong
    return {
        "threshold": float(threshold),
        "total": total,
        "unknown_count": unknown,
        "unknown_rate": float(unknown / total) if total else 0.0,
        "confident_count": confident_total,
        "confident_correct": confident_correct,
        "confident_wrong": confident_wrong,
        "confident_accuracy": float(confident_correct / confident_total) if confident_total else None,
        "coverage": float(confident_total / total) if total else 0.0,
        "per_class": per_class,
    }


def evaluate(args: argparse.Namespace) -> dict:
    tf = _require_tensorflow()

    model_path = Path(args.model)
    if not model_path.exists():
        raise FileNotFoundError(f"Model not found: {model_path}")

    split_dir = Path(args.processed_dir) / args.split
    if not split_dir.exists():
        raise FileNotFoundError(
            f"Split directory not found: {split_dir}. "
            "Run dataset_loader.py --prepare first."
        )

    print("=" * 70)
    print("WALL-E JUNIOR — EVALUATION")
    print("=" * 70)
    print(f"Timestamp  : {datetime.now().isoformat(timespec='seconds')}")
    print(f"Model      : {model_path}")
    print(f"Split      : {split_dir}")
    print(f"Classes    : {config.CLASS_NAMES}")
    print()

    model = tf.keras.models.load_model(str(model_path))

    image_paths, y_true = load_image_paths_and_labels(split_dir, config.CLASS_NAMES)
    if not image_paths:
        raise ValueError(f"No images found in {split_dir}")

    print(f"Test images: {len(image_paths)}")
    for i, name in enumerate(config.CLASS_NAMES):
        n = sum(1 for t in y_true if t == i)
        print(f"  {name:10s}: {n}")
    print()

    probs = predict_keras(model, image_paths, batch_size=args.batch_size)
    y_pred = [int(np.argmax(p)) for p in probs]

    metrics = compute_metrics(y_true, y_pred, config.CLASS_NAMES)
    unknown_analysis = compute_unknown_analysis(probs, y_true, config.CLASS_NAMES, args.threshold)

    print("RESULTS")
    print("-" * 70)
    print(f"Overall accuracy : {metrics['overall_accuracy']:.4f}")
    print(f"Macro precision  : {metrics['macro_precision']:.4f}")
    print(f"Macro recall     : {metrics['macro_recall']:.4f}")
    print(f"Macro F1         : {metrics['macro_f1']:.4f}")
    print(f"Weighted F1      : {metrics['weighted_f1']:.4f}")
    print()
    print("Per-class:")
    for name in config.CLASS_NAMES:
        m = metrics["per_class"][name]
        print(f"  {name:10s}  precision={m['precision']:.4f}  recall={m['recall']:.4f}  f1={m['f1']:.4f}  support={m['support']}")
    print()
    print("Confusion matrix (rows=true, cols=pred):")
    header = "true\\pred".ljust(12) + "".join(n[:8].rjust(9) for n in config.CLASS_NAMES)
    print(header)
    for i, row in enumerate(metrics["confusion_matrix"]):
        print(config.CLASS_NAMES[i].ljust(12) + "".join(str(v).rjust(9) for v in row))
    print()
    print(f"UNKNOWN / confidence-threshold analysis (threshold={args.threshold:.2f}):")
    print(f"  unknown_count    : {unknown_analysis['unknown_count']} / {unknown_analysis['total']} ({unknown_analysis['unknown_rate']*100:.1f}%)")
    print(f"  confident_count  : {unknown_analysis['confident_count']}")
    print(f"  confident_correct: {unknown_analysis['confident_correct']}")
    print(f"  confident_wrong  : {unknown_analysis['confident_wrong']}")
    if unknown_analysis['confident_accuracy'] is not None:
        print(f"  confident_accuracy: {unknown_analysis['confident_accuracy']:.4f} (accuracy on non-UNKNOWN predictions only)")
    else:
        print("  confident_accuracy: n/a (no confident predictions)")
    print("  NOTE: UNKNOWN predictions should NOT actuate the robot.")
    print()

    # Save outputs
    out_dir = Path(args.output_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    report = {
        "timestamp": datetime.now().isoformat(timespec="seconds"),
        "model_path": str(model_path),
        "split_dir": str(split_dir),
        "num_images": len(image_paths),
        "class_names": list(config.CLASS_NAMES),
        "metrics": metrics,
        "unknown_analysis": unknown_analysis,
        "notes": [
            "Metrics are on the processed test split only.",
            "Real-world accuracy depends on dataset size, diversity, lighting, camera angle, and class balance.",
            "Do not treat this as proof of field performance without hardware-side validation.",
            "UNKNOWN predictions (below confidence threshold) must not actuate sorting hardware.",
        ],
    }
    report_path = out_dir / "evaluation_report.json"
    report_path.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"Saved report: {report_path}")

    cm_path = out_dir / "confusion_matrix.png"
    plot_confusion_matrix(metrics["confusion_matrix"], config.CLASS_NAMES, cm_path)
    print(f"Saved confusion matrix: {cm_path}")

    wrong = save_misclassified(
        image_paths, y_true, y_pred, probs, config.CLASS_NAMES,
        out_path=out_dir / "misclassified_samples.png",
        max_items=args.max_misclassified,
    )
    wrong_path = out_dir / "misclassified.json"
    wrong_path.write_text(json.dumps(wrong, indent=2), encoding="utf-8")
    print(f"Misclassified samples: {len(wrong)} (details: {wrong_path})")
    if wrong:
        print(f"Misclassified montage: {out_dir / 'misclassified_samples.png'}")

    return report


def build_arg_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description="Evaluate a trained Wall-E Junior model.")
    p.add_argument("--model", required=True, help="Path to .keras model (e.g. AI_TRAINING/models/best_model.keras)")
    p.add_argument("--processed-dir", type=Path, default=config.PROCESSED_DATASET_DIR)
    p.add_argument("--split", default="test", choices=["train", "val", "test"])
    p.add_argument("--batch-size", type=int, default=32)
    p.add_argument("--output-dir", type=Path, default=config.OUTPUTS_DIR)
    p.add_argument("--max-misclassified", type=int, default=16)
    p.add_argument("--threshold", type=float, default=config.CONFIDENCE_THRESHOLD,
                   help="Confidence threshold for UNKNOWN analysis (default: config.CONFIDENCE_THRESHOLD).")
    return p


if __name__ == "__main__":
    evaluate(build_arg_parser().parse_args())
