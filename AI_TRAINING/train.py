"""
Training script for Wall-E Junior (System A).

What this does:
- Loads the processed dataset (train/val) created by dataset_loader.py.
- Builds the selected model (config.MODEL_NAME).
- Trains with augmentation, class weights, checkpoints, and LR scheduling.
- Saves the best model + training history + plots.

Run from repo root (recommended):
    python AI_TRAINING/train.py

Common options:
    python AI_TRAINING/train.py --epochs 10
    python AI_TRAINING/train.py --model tiny_cnn --batch-size 8
    python AI_TRAINING/train.py --resume AI_TRAINING/models/best_model.keras
"""

from __future__ import annotations

import argparse
import json
import os
import random
import sys
from datetime import datetime
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import config
import preprocessing
from model import build_model, describe_model, unfreeze_top_layers, _require_tensorflow


def set_global_seed(seed: int) -> None:
    random.seed(seed)
    np.random.seed(seed)
    os.environ["PYTHONHASHSEED"] = str(seed)
    try:
        tf = _require_tensorflow()
        tf.random.set_seed(seed)
    except Exception:
        pass


def configure_gpu(memory_growth: bool = True) -> list:
    """Detect GPUs and optionally enable memory growth. Returns list of GPUs."""
    tf = _require_tensorflow()
    gpus = tf.config.list_physical_devices("GPU")
    if gpus:
        print(f"GPU(s) detected: {len(gpus)}")
        for gpu in gpus:
            print(f"  - {gpu}")
            if memory_growth:
                try:
                    tf.config.experimental.set_memory_growth(gpu, True)
                except Exception as exc:  # noqa: BLE001
                    print(f"  WARNING: could not set memory growth for {gpu}: {exc}")
    else:
        print("No GPU detected. Training will run on CPU (slower but functional).")
    return gpus


def make_augmentation_layer():
    tf = _require_tensorflow()
    aug = config.AUGMENTATION
    layers = [
        tf.keras.layers.RandomFlip(
            "horizontal" if aug.get("horizontal_flip", True) else None,
            name="aug_flip",
        ),
        tf.keras.layers.RandomRotation(
            aug.get("rotation_range", 20) / 360.0,
            fill_mode=aug.get("fill_mode", "nearest"),
            name="aug_rotation",
        ),
        tf.keras.layers.RandomZoom(
            height_factor=(-aug.get("zoom_range", 0.15), aug.get("zoom_range", 0.15)),
            width_factor=(-aug.get("zoom_range", 0.15), aug.get("zoom_range", 0.15)),
            fill_mode=aug.get("fill_mode", "nearest"),
            name="aug_zoom",
        ),
        tf.keras.layers.RandomTranslation(
            height_factor=aug.get("height_shift_range", 0.1),
            width_factor=aug.get("width_shift_range", 0.1),
            fill_mode=aug.get("fill_mode", "nearest"),
            name="aug_translate",
        ),
        tf.keras.layers.RandomContrast(0.15, name="aug_contrast"),
    ]
    # Brightness is handled via RandomBrightness in newer Keras; fall back safely.
    brightness = aug.get("brightness_range", None)
    if brightness:
        # Keras RandomBrightness takes factor in [0, 1]; map (0.8, 1.2) roughly.
        max_delta = max(abs(1.0 - brightness[0]), abs(brightness[1] - 1.0))
        if hasattr(tf.keras.layers, "RandomBrightness"):
            layers.append(tf.keras.layers.RandomBrightness(max_delta, name="aug_brightness"))

    pipe = tf.keras.Sequential(layers, name="augmentation")

    def apply(images, labels):
        return pipe(images, training=True), labels

    return apply


def make_normalization_layer():
    tf = _require_tensorflow()
    norm = config.NORMALIZATION.lower()
    if norm == "mobilenet_v1":
        # Input from image_dataset_from_directory is float32 [0,255] if we cast,
        # or uint8. We'll cast to float32 first then rescale.
        return tf.keras.layers.Rescaling(1.0 / 127.5, offset=-1.0, name="norm_mobilenet_v1")
    if norm == "zero_one":
        return tf.keras.layers.Rescaling(1.0 / 255.0, name="norm_zero_one")
    raise ValueError(f"Unsupported NORMALIZATION: {config.NORMALIZATION}")


def load_datasets(
    processed_dir: Path | None = None,
    batch_size: int | None = None,
    image_size: tuple[int, int] | None = None,
    seed: int | None = None,
):
    """Load train/val datasets from processed/{train,val}/{class}.

    IMPORTANT: class_names is passed explicitly so label indices match config.
    """
    tf = _require_tensorflow()
    processed_dir = Path(processed_dir or config.PROCESSED_DATASET_DIR)
    batch_size = int(batch_size or config.BATCH_SIZE)
    image_size = tuple(image_size or (config.IMAGE_HEIGHT, config.IMAGE_WIDTH))
    seed = int(seed if seed is not None else config.RANDOM_SEED)

    train_dir = processed_dir / "train"
    val_dir = processed_dir / "val"
    if not train_dir.exists() or not val_dir.exists():
        raise FileNotFoundError(
            f"Processed dataset not found at {processed_dir}.\n"
            f"Expected: {train_dir} and {val_dir}\n"
            "Run these steps first:\n"
            "  1) Put images in AI_TRAINING/dataset/raw/<class_name>/\n"
            "  2) python AI_TRAINING/dataset_loader.py --prepare\n"
            "For a smoke test:\n"
            "  python AI_TRAINING/tools/make_sample_dataset.py\n"
            "  python AI_TRAINING/dataset_loader.py --prepare"
        )

    common = dict(
        image_size=image_size,
        batch_size=batch_size,
        label_mode="categorical",
        class_names=list(config.CLASS_NAMES),  # critical: preserves label index order
        color_mode="rgb" if config.COLOR_MODE.upper() == "RGB" else "grayscale",
        shuffle=True,
        seed=seed,
    )

    train_ds = tf.keras.utils.image_dataset_from_directory(train_dir, **common)
    val_ds = tf.keras.utils.image_dataset_from_directory(val_dir, **{**common, "shuffle": False})

    # Verify class mapping
    if train_ds.class_names != list(config.CLASS_NAMES):
        raise RuntimeError(
            f"Dataset class_names {train_ds.class_names} do not match config.CLASS_NAMES {config.CLASS_NAMES}. "
            "This would corrupt label indices. Fix the dataset folders/config."
        )

    norm = make_normalization_layer()
    aug = make_augmentation_layer()

    autotune = tf.data.AUTOTUNE
    # IMPORTANT: augment in float [0,255] space, THEN normalize to model range.
    # This keeps brightness/contrast augmentation meaningful and matches the
    # preprocessing contract (normalization is the last step before the model).
    train_ds = train_ds.map(lambda x, y: (tf.cast(x, tf.float32), y), num_parallel_calls=autotune)
    train_ds = train_ds.map(aug, num_parallel_calls=autotune)
    train_ds = train_ds.map(lambda x, y: (norm(x), y), num_parallel_calls=autotune)
    train_ds = train_ds.prefetch(autotune)

    val_ds = val_ds.map(lambda x, y: (norm(tf.cast(x, tf.float32)), y), num_parallel_calls=autotune)
    val_ds = val_ds.prefetch(autotune)

    return train_ds, val_ds


def compute_class_weights_from_dir(train_dir: Path, class_names: list[str]) -> dict[int, float]:
    """Compute inverse-frequency class weights from the processed train folder."""
    counts = []
    for name in class_names:
        n = len([p for p in (train_dir / name).iterdir() if p.is_file() and p.suffix.lower() in config.IMAGE_EXTENSIONS])
        counts.append(max(n, 1))
    total = sum(counts)
    n_classes = len(class_names)
    weights = {i: (total / (n_classes * c)) for i, c in enumerate(counts)}
    return weights


def plot_history(history: dict, out_path: Path) -> None:
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except Exception as exc:  # noqa: BLE001
        print(f"WARNING: could not plot training history ({exc}). Skipping plot.")
        return

    fig, axes = plt.subplots(1, 2, figsize=(12, 4))
    # Accuracy
    axes[0].plot(history.get("accuracy", []), label="train_accuracy")
    axes[0].plot(history.get("val_accuracy", []), label="val_accuracy")
    axes[0].set_title("Accuracy")
    axes[0].set_xlabel("Epoch")
    axes[0].set_ylabel("Accuracy")
    axes[0].legend()
    axes[0].grid(True, alpha=0.3)
    # Loss
    axes[1].plot(history.get("loss", []), label="train_loss")
    axes[1].plot(history.get("val_loss", []), label="val_loss")
    axes[1].set_title("Loss")
    axes[1].set_xlabel("Epoch")
    axes[1].set_ylabel("Loss")
    axes[1].legend()
    axes[1].grid(True, alpha=0.3)

    fig.tight_layout()
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path, dpi=150)
    plt.close(fig)


def build_callbacks(out_models_dir: Path, out_outputs_dir: Path):
    tf = _require_tensorflow()
    out_models_dir.mkdir(parents=True, exist_ok=True)
    out_outputs_dir.mkdir(parents=True, exist_ok=True)

    best_path = out_models_dir / config.BEST_KERAS_MODEL_NAME
    csv_path = out_outputs_dir / "training_log.csv"

    callbacks = [
        tf.keras.callbacks.ModelCheckpoint(
            filepath=str(best_path),
            monitor="val_accuracy",
            mode="max",
            save_best_only=True,
            save_weights_only=False,
            verbose=1,
        ),
        tf.keras.callbacks.EarlyStopping(
            monitor="val_loss",
            mode="min",
            patience=config.EARLY_STOPPING_PATIENCE,
            restore_best_weights=True,
            verbose=1,
        ),
        tf.keras.callbacks.ReduceLROnPlateau(
            monitor="val_loss",
            mode="min",
            factor=config.REDUCE_LR_FACTOR,
            patience=config.REDUCE_LR_PATIENCE,
            min_lr=config.MIN_LEARNING_RATE,
            verbose=1,
        ),
        tf.keras.callbacks.CSVLogger(str(csv_path), append=False),
    ]
    return callbacks, best_path, csv_path


def train(args: argparse.Namespace) -> dict:
    tf = _require_tensorflow()
    set_global_seed(args.seed)
    configure_gpu(memory_growth=not args.no_gpu_memory_growth)

    print("=" * 70)
    print("WALL-E JUNIOR — TRAINING")
    print("=" * 70)
    print(f"Timestamp      : {datetime.now().isoformat(timespec='seconds')}")
    print(f"Model          : {args.model}")
    print(f"Classes ({len(config.CLASS_NAMES)}): {config.CLASS_NAMES}")
    print(f"Input shape    : {config.INPUT_SHAPE}")
    print(f"Batch size     : {args.batch_size}")
    print(f"Epochs         : {args.epochs}")
    print(f"Seed           : {args.seed}")
    print(f"Processed dir  : {args.processed_dir}")
    print()
    print(preprocessing.describe_preprocessing())
    print()

    train_ds, val_ds = load_datasets(
        processed_dir=args.processed_dir,
        batch_size=args.batch_size,
        seed=args.seed,
    )

    # Class weights
    class_weights = None
    if config.USE_CLASS_WEIGHTS and not args.no_class_weights:
        class_weights = compute_class_weights_from_dir(args.processed_dir / "train", config.CLASS_NAMES)
        print("Class weights:")
        for i, name in enumerate(config.CLASS_NAMES):
            print(f"  {i} {name:10s}: {class_weights[i]:.4f}")
        print()

    # Build or resume model
    if args.resume:
        resume_path = Path(args.resume)
        if not resume_path.exists():
            raise FileNotFoundError(f"Resume model not found: {resume_path}")
        print(f"Resuming from: {resume_path}")
        model = tf.keras.models.load_model(str(resume_path))
    else:
        model = build_model(
            model_name=args.model,
            input_shape=config.INPUT_SHAPE,
            num_classes=config.NUM_CLASSES,
            use_pretrained_weights=not args.no_pretrained_weights,
        )

    model.compile(
        optimizer=tf.keras.optimizers.Adam(learning_rate=args.learning_rate),
        loss="categorical_crossentropy",
        metrics=["accuracy"],
    )

    print("Model summary:")
    model.summary()
    print()
    model_info = describe_model(model)
    print("Model info:", json.dumps(model_info, indent=2))
    print()

    callbacks, best_path, csv_path = build_callbacks(config.MODELS_DIR, config.OUTPUTS_DIR)

    # Stage 1: train (head only for MobileNet; full for tiny_cnn)
    print("=" * 70)
    print("STAGE 1: Training")
    print("=" * 70)
    history1 = model.fit(
        train_ds,
        validation_data=val_ds,
        epochs=args.epochs,
        callbacks=callbacks,
        class_weight=class_weights,
        verbose=config.VERBOSE,
    )

    combined_history = {k: list(v) for k, v in history1.history.items()}

    # Stage 2: fine-tune MobileNet base (optional).
    # Skipped when training from scratch (--no-pretrained-weights): stage 1
    # already trained the full network, and unfreeze_top_layers() would
    # otherwise FREEZE the bottom 70% of the base mid-training.
    did_finetune = False
    if (
        args.model.lower().strip() in ("mobilenet_v1_0_25_96", "mobilenet_v1_0.25_96", "mobilenet_v1")
        and args.fine_tune_epochs > 0
        and not args.no_fine_tune
        and not args.resume
        and not args.no_pretrained_weights
    ):
        n_unfrozen = unfreeze_top_layers(model, fraction=config.FINE_TUNE_UNFREEZE_FRACTION)
        if n_unfrozen > 0:
            print()
            print("=" * 70)
            print(f"STAGE 2: Fine-tuning (unfroze {n_unfrozen} layers in base)")
            print("=" * 70)
            model.compile(
                optimizer=tf.keras.optimizers.Adam(learning_rate=args.fine_tune_learning_rate),
                loss="categorical_crossentropy",
                metrics=["accuracy"],
            )
            # Continue CSV logging by appending
            ft_callbacks, _, _ = build_callbacks(config.MODELS_DIR, config.OUTPUTS_DIR)
            # Replace CSVLogger with append mode
            ft_callbacks = [cb for cb in ft_callbacks if not isinstance(cb, tf.keras.callbacks.CSVLogger)]
            ft_callbacks.append(tf.keras.callbacks.CSVLogger(str(csv_path), append=True))

            initial_epoch = len(combined_history.get("loss", []))
            history2 = model.fit(
                train_ds,
                validation_data=val_ds,
                epochs=initial_epoch + args.fine_tune_epochs,
                initial_epoch=initial_epoch,
                callbacks=ft_callbacks,
                class_weight=class_weights,
                verbose=config.VERBOSE,
            )
            for k, v in history2.history.items():
                combined_history.setdefault(k, []).extend(list(v))
            did_finetune = True

    # Save final model too (best is already saved by checkpoint)
    final_path = config.MODELS_DIR / "final_model.keras"
    model.save(str(final_path))
    print(f"Final model saved: {final_path}")
    print(f"Best model saved:  {best_path}")

    # Save training history
    history_path = config.OUTPUTS_DIR / "training_history.json"
    history_path.parent.mkdir(parents=True, exist_ok=True)
    history_payload = {
        "model_name": args.model,
        "class_names": list(config.CLASS_NAMES),
        "input_shape": list(config.INPUT_SHAPE),
        "config": {
            "batch_size": args.batch_size,
            "epochs_stage1": args.epochs,
            "epochs_stage2": args.fine_tune_epochs if did_finetune else 0,
            "learning_rate": args.learning_rate,
            "fine_tune_learning_rate": args.fine_tune_learning_rate,
            "seed": args.seed,
            "use_class_weights": config.USE_CLASS_WEIGHTS and not args.no_class_weights,
            "normalization": config.NORMALIZATION,
        },
        "history": combined_history,
    }
    history_path.write_text(json.dumps(history_payload, indent=2), encoding="utf-8")
    print(f"History saved:     {history_path}")

    # Plot
    plot_path = config.OUTPUTS_DIR / "training_curves.png"
    plot_history(combined_history, plot_path)
    print(f"Curves saved:      {plot_path}")

    # Final metrics
    final_metrics = {}
    for k, v in combined_history.items():
        if v:
            final_metrics[f"last_{k}"] = float(v[-1])
    # Best val accuracy
    if "val_accuracy" in combined_history and combined_history["val_accuracy"]:
        best_epoch = int(np.argmax(combined_history["val_accuracy"]))
        final_metrics["best_val_accuracy"] = float(combined_history["val_accuracy"][best_epoch])
        final_metrics["best_val_accuracy_epoch"] = best_epoch + 1
    print()
    print("Final metrics (last epoch):")
    for k in ["last_accuracy", "last_val_accuracy", "last_loss", "last_val_loss"]:
        if k in final_metrics:
            print(f"  {k}: {final_metrics[k]:.4f}")
    if "best_val_accuracy" in final_metrics:
        print(f"  best_val_accuracy: {final_metrics['best_val_accuracy']:.4f} (epoch {final_metrics['best_val_accuracy_epoch']})")

    print()
    print("Next steps:")
    print("  1) Evaluate on the held-out test set:")
    print("     python AI_TRAINING/evaluate.py --model AI_TRAINING/models/best_model.keras")
    print("  2) Test a single image:")
    print("     python AI_TRAINING/predict.py --model AI_TRAINING/models/best_model.keras --image path/to/image.jpg")
    print("  3) Export for ESP32:")
    print("     python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras")

    return final_metrics


def build_arg_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description="Train the Wall-E Junior waste classifier.")
    p.add_argument("--model", default=config.MODEL_NAME, help="Model name (see config.MODEL_NAME).")
    p.add_argument("--processed-dir", type=Path, default=config.PROCESSED_DATASET_DIR, help="Processed dataset directory.")
    p.add_argument("--batch-size", type=int, default=config.BATCH_SIZE)
    p.add_argument("--epochs", type=int, default=config.FREEZE_BASE_EPOCHS, help="Stage-1 epochs (head training).")
    p.add_argument("--fine-tune-epochs", type=int, default=config.FINE_TUNE_EPOCHS, help="Stage-2 fine-tune epochs (MobileNet only).")
    p.add_argument("--learning-rate", type=float, default=config.LEARNING_RATE)
    p.add_argument("--fine-tune-learning-rate", type=float, default=config.FINE_TUNE_LEARNING_RATE)
    p.add_argument("--seed", type=int, default=config.RANDOM_SEED)
    p.add_argument("--resume", type=str, default=None, help="Path to a .keras model to resume from.")
    p.add_argument("--no-pretrained-weights", action="store_true", help="Do not load ImageNet weights.")
    p.add_argument("--no-class-weights", action="store_true", help="Disable class weighting.")
    p.add_argument("--no-fine-tune", action="store_true", help="Skip stage-2 fine-tuning.")
    p.add_argument("--no-gpu-memory-growth", action="store_true", help="Disable GPU memory growth.")
    return p


if __name__ == "__main__":
    train(build_arg_parser().parse_args())
