"""
Dataset loading, validation, splitting, and statistics for Wall-E Junior.

Responsibilities (System A):
- Scan raw class folders.
- Validate images (openable, correct mode, non-corrupt, minimum size).
- Detect exact duplicates (SHA-256 of file bytes).
- Detect near-duplicates (average perceptual hash) and WARN.
- Assign labels from config.CLASS_NAMES.
- Produce a reproducible stratified train/val/test split.
- Copy split images into dataset/processed/{train,val,test}/{class}/.
- Write a manifest (CSV) so the split is auditable and reproducible.
- Report class distribution and validation issues.

Important limitations (documented honestly):
- Exact duplicate detection catches identical files.
- Perceptual-hash near-duplicate detection catches resized/recompressed/very
  similar images, but it CANNOT guarantee that two different photos of the
  same physical object end up in different splits. Avoid photographing the
  same object for both train and test; keep test images genuinely unseen.
- The split is stratified by class and deterministic (fixed RANDOM_SEED).
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import random
import shutil
from collections import Counter, defaultdict
from dataclasses import dataclass, asdict
from pathlib import Path
from typing import Iterable

from PIL import Image, ImageStat

# Allow running as `python AI_TRAINING/dataset_loader.py` or from inside AI_TRAINING/
import sys as _sys
from pathlib import Path as _Path
_sys.path.insert(0, str(_Path(__file__).resolve().parent))
import config


# ---------------------------------------------------------------------------
# Data structures
# ---------------------------------------------------------------------------
@dataclass
class ImageRecord:
    path: str               # absolute path as string
    relative_path: str      # relative to RAW_DATASET_DIR
    class_name: str
    label_index: int
    width: int
    height: int
    mode: str
    file_bytes: int
    sha256: str
    ahash: str              # average perceptual hash (hex)
    status: str             # "ok" | "corrupt" | "too_small" | "unsupported"
    error: str = ""


@dataclass
class SplitRecord:
    path: str
    relative_path: str
    class_name: str
    label_index: int
    split: str              # train/val/test
    sha256: str
    ahash: str


# ---------------------------------------------------------------------------
# Validation / hashing helpers
# ---------------------------------------------------------------------------
def is_supported_image(path: Path) -> bool:
    return path.suffix.lower() in config.IMAGE_EXTENSIONS


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def average_hash(image: Image.Image, hash_size: int = 8) -> str:
    """Simple average perceptual hash (aHash). No extra dependencies.

    Good for catching resized/recompressed/near-identical duplicates.
    Not a semantic similarity measure.
    """
    # Convert to grayscale and shrink.
    img = image.convert("L").resize((hash_size, hash_size), Image.Resampling.LANCZOS)
    # Pillow 10+ deprecates getdata(); get_flattened_data() is the replacement.
    get_pixels = getattr(img, "get_flattened_data", None) or img.getdata
    pixels = list(get_pixels())
    avg = sum(pixels) / len(pixels)
    bits = "".join("1" if px >= avg else "0" for px in pixels)
    # Pack bits into hex.
    width = (hash_size * hash_size + 3) // 4
    return f"{int(bits, 2):0{width}x}"


def hamming_distance_hex(h1: str, h2: str) -> int:
    """Hamming distance between two same-length hex hashes."""
    if len(h1) != len(h2):
        # Different hash sizes shouldn't happen; treat as maximally different.
        return max(len(h1), len(h2)) * 4
    b1 = int(h1, 16)
    b2 = int(h2, 16)
    return (b1 ^ b2).bit_count()


def validate_image(path: Path, min_size: int = 16) -> tuple[bool, dict, str]:
    """Return (ok, info_dict, error_message).

    Opens and fully verifies the image. Uses Image.verify() for structural
    checks, then re-opens for actual pixel access.
    """
    info: dict = {}
    try:
        with Image.open(path) as img:
            img.verify()  # checks file structure; does not decode all pixels

        # Re-open after verify() (Pillow requirement).
        with Image.open(path) as img:
            img.load()  # force pixel decode to catch truncation/corruption
            width, height = img.size
            mode = img.mode
            info = {"width": width, "height": height, "mode": mode}
            if width < min_size or height < min_size:
                return False, info, f"too small ({width}x{height}, min {min_size})"
            # Compute perceptual hash on the loaded image.
            info["ahash"] = average_hash(img)
        return True, info, ""
    except Exception as exc:  # noqa: BLE001 - we want to report any corrupt file
        return False, info, f"{type(exc).__name__}: {exc}"


# ---------------------------------------------------------------------------
# Scanning
# ---------------------------------------------------------------------------
def scan_raw_dataset(
    raw_dir: Path | None = None,
    class_names: list[str] | None = None,
    min_size: int = 16,
) -> list[ImageRecord]:
    """Scan raw dataset folders and validate every image.

    Expected layout:
        raw_dir/<class_name>/*.<ext>

    Only classes listed in class_names are scanned (config.CLASS_NAMES by default).
    """
    raw_dir = Path(raw_dir or config.RAW_DATASET_DIR)
    class_names = list(class_names or config.CLASS_NAMES)

    records: list[ImageRecord] = []
    class_to_index = {name: i for i, name in enumerate(class_names)}

    for class_name in class_names:
        class_dir = raw_dir / class_name
        if not class_dir.exists():
            # Missing class folder is reported but not fatal; caller decides.
            continue
        for path in sorted(class_dir.rglob("*")):
            if not path.is_file():
                continue
            if not is_supported_image(path):
                # Skip non-image files silently (e.g. .gitkeep).
                continue
            rel = path.relative_to(raw_dir).as_posix()
            file_bytes = path.stat().st_size
            file_hash = sha256_file(path)
            ok, info, err = validate_image(path, min_size=min_size)
            rec = ImageRecord(
                path=str(path.resolve()),
                relative_path=rel,
                class_name=class_name,
                label_index=class_to_index[class_name],
                width=int(info.get("width", 0)),
                height=int(info.get("height", 0)),
                mode=str(info.get("mode", "")),
                file_bytes=file_bytes,
                sha256=file_hash,
                ahash=str(info.get("ahash", "")),
                status="ok" if ok else "corrupt",
                error=err,
            )
            records.append(rec)
    return records


# ---------------------------------------------------------------------------
# Duplicate detection
# ---------------------------------------------------------------------------
def find_exact_duplicates(records: list[ImageRecord]) -> dict[str, list[ImageRecord]]:
    """Group records by identical file content (SHA-256)."""
    by_hash: dict[str, list[ImageRecord]] = defaultdict(list)
    for r in records:
        if r.status == "ok":
            by_hash[r.sha256].append(r)
    return {h: recs for h, recs in by_hash.items() if len(recs) > 1}


def find_near_duplicates(
    records: list[ImageRecord],
    max_distance: int = 4,
) -> list[tuple[ImageRecord, ImageRecord, int]]:
    """Find near-duplicate pairs by perceptual hash (aHash) Hamming distance.

    O(n^2) pairwise comparison — fine for the small/medium datasets expected
    for this POC. Returns pairs with distance <= max_distance.
    """
    ok = [r for r in records if r.status == "ok" and r.ahash]
    pairs: list[tuple[ImageRecord, ImageRecord, int]] = []
    for i in range(len(ok)):
        for j in range(i + 1, len(ok)):
            dist = hamming_distance_hex(ok[i].ahash, ok[j].ahash)
            if dist <= max_distance:
                pairs.append((ok[i], ok[j], dist))
    return pairs


# ---------------------------------------------------------------------------
# Statistics / reporting
# ---------------------------------------------------------------------------
def compute_class_distribution(records: list[ImageRecord], class_names: list[str] | None = None) -> dict[str, int]:
    class_names = list(class_names or config.CLASS_NAMES)
    counts = Counter(r.class_name for r in records if r.status == "ok")
    return {name: int(counts.get(name, 0)) for name in class_names}


def print_dataset_report(
    records: list[ImageRecord],
    class_names: list[str] | None = None,
    near_dup_pairs: list[tuple[ImageRecord, ImageRecord, int]] | None = None,
) -> None:
    class_names = list(class_names or config.CLASS_NAMES)
    total = len(records)
    ok = [r for r in records if r.status == "ok"]
    bad = [r for r in records if r.status != "ok"]
    dist = compute_class_distribution(records, class_names)

    print("=" * 60)
    print("WALL-E JUNIOR — DATASET REPORT")
    print("=" * 60)
    print(f"Raw dataset dir : {config.RAW_DATASET_DIR}")
    print(f"Total files scanned (supported images): {total}")
    print(f"Valid images    : {len(ok)}")
    print(f"Invalid/corrupt : {len(bad)}")
    print()
    print("Class distribution (valid images):")
    for name in class_names:
        print(f"  - {name:15s}: {dist.get(name, 0)}")
    print()

    if bad:
        print("Invalid/corrupt files:")
        for r in bad:
            print(f"  - {r.relative_path}: {r.error}")
        print()

    exact_dups = find_exact_duplicates(ok)
    if exact_dups:
        print(f"Exact duplicate groups (identical bytes): {len(exact_dups)}")
        for sha, group in list(exact_dups.items())[:10]:
            print(f"  sha256={sha[:12]}...")
            for r in group:
                print(f"    - {r.relative_path}")
        if len(exact_dups) > 10:
            print(f"  ... and {len(exact_dups) - 10} more groups")
        print()
    else:
        print("Exact duplicate groups: 0")
        print()

    if near_dup_pairs:
        print(f"Near-duplicate pairs (aHash distance <= 4): {len(near_dup_pairs)}")
        print("  WARNING: review these. They may be resized/recompressed copies or")
        print("  different photos of the same object. Do NOT let the same physical")
        print("  object appear in both train and test splits.")
        for a, b, dist in near_dup_pairs[:15]:
            print(f"  - d={dist}: {a.relative_path}  <->  {b.relative_path}")
        if len(near_dup_pairs) > 15:
            print(f"  ... and {len(near_dup_pairs) - 15} more pairs")
        print()
    else:
        print("Near-duplicate pairs: 0")
        print()


# ---------------------------------------------------------------------------
# Splitting
# ---------------------------------------------------------------------------
def stratified_split(
    records: list[ImageRecord],
    train_ratio: float = config.TRAIN_RATIO,
    val_ratio: float = config.VAL_RATIO,
    test_ratio: float = config.TEST_RATIO,
    seed: int = config.RANDOM_SEED,
    class_names: list[str] | None = None,
) -> list[SplitRecord]:
    """Create a deterministic stratified split.

    - Uses only records with status == "ok".
    - Removes exact duplicates (keeps the first occurrence by sorted path).
    - Shuffles within each class using the fixed seed.
    - Splits per class so every split gets representatives of every class.
    """
    class_names = list(class_names or config.CLASS_NAMES)
    ratio_sum = train_ratio + val_ratio + test_ratio
    if abs(ratio_sum - 1.0) > 1e-6:
        raise ValueError(f"Split ratios must sum to 1.0, got {ratio_sum}")

    ok = [r for r in records if r.status == "ok"]

    # Remove exact duplicates (keep first by relative path for determinism).
    seen_hashes: set[str] = set()
    deduped: list[ImageRecord] = []
    for r in sorted(ok, key=lambda x: x.relative_path):
        if r.sha256 in seen_hashes:
            continue
        seen_hashes.add(r.sha256)
        deduped.append(r)

    rng = random.Random(seed)
    by_class: dict[str, list[ImageRecord]] = defaultdict(list)
    for r in deduped:
        by_class[r.class_name].append(r)

    splits: list[SplitRecord] = []
    for class_name in class_names:
        items = list(by_class.get(class_name, []))
        # Deterministic shuffle.
        rng.shuffle(items)
        n = len(items)
        n_train = int(n * train_ratio)
        n_val = int(n * val_ratio)
        # Remainder goes to test so totals add up.
        n_test = n - n_train - n_val

        assignments = (
            [("train", items[:n_train]),
             ("val", items[n_train:n_train + n_val]),
             ("test", items[n_train + n_val:])]
        )
        for split_name, split_items in assignments:
            for r in split_items:
                splits.append(SplitRecord(
                    path=r.path,
                    relative_path=r.relative_path,
                    class_name=r.class_name,
                    label_index=r.label_index,
                    split=split_name,
                    sha256=r.sha256,
                    ahash=r.ahash,
                ))

    # Stable ordering for manifest readability.
    splits.sort(key=lambda s: (s.split, s.class_name, s.relative_path))
    return splits


def summarize_split(split_records: list[SplitRecord], class_names: list[str] | None = None) -> dict:
    class_names = list(class_names or config.CLASS_NAMES)
    summary: dict = {"total": len(split_records), "by_split": {}, "by_class": {}}
    for split_name in ("train", "val", "test"):
        subset = [s for s in split_records if s.split == split_name]
        summary["by_split"][split_name] = {
            "total": len(subset),
            "by_class": {c: sum(1 for s in subset if s.class_name == c) for c in class_names},
        }
    for c in class_names:
        summary["by_class"][c] = sum(1 for s in split_records if s.class_name == c)
    return summary


# ---------------------------------------------------------------------------
# Materialize split (copy files into processed/)
# ---------------------------------------------------------------------------
def materialize_split(
    split_records: list[SplitRecord],
    output_dir: Path | None = None,
    clean: bool = True,
) -> Path:
    """Copy split images into output_dir/{train,val,test}/{class}/.

    Also writes manifest.csv and split_summary.json.
    Returns the output directory path.
    """
    output_dir = Path(output_dir or config.PROCESSED_DATASET_DIR)
    if clean and output_dir.exists():
        shutil.rmtree(output_dir)

    for split_name in ("train", "val", "test"):
        for class_name in config.CLASS_NAMES:
            (output_dir / split_name / class_name).mkdir(parents=True, exist_ok=True)

    manifest_path = output_dir / "manifest.csv"
    with manifest_path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(
            f,
            fieldnames=["split", "class_name", "label_index", "relative_path", "sha256", "ahash", "source_path"],
        )
        writer.writeheader()
        for rec in split_records:
            src = Path(rec.path)
            dst = output_dir / rec.split / rec.class_name / src.name
            # Avoid name collisions (same filename in different raw subdirs).
            if dst.exists():
                stem = dst.stem
                suffix = dst.suffix
                dst = output_dir / rec.split / rec.class_name / f"{stem}__{rec.sha256[:8]}{suffix}"
            shutil.copy2(src, dst)
            writer.writerow({
                "split": rec.split,
                "class_name": rec.class_name,
                "label_index": rec.label_index,
                "relative_path": rec.relative_path,
                "sha256": rec.sha256,
                "ahash": rec.ahash,
                "source_path": rec.path,
            })

    summary = summarize_split(split_records, config.CLASS_NAMES)
    summary_path = output_dir / "split_summary.json"
    summary_path.write_text(json.dumps(summary, indent=2), encoding="utf-8")

    return output_dir


# ---------------------------------------------------------------------------
# Convenience: load split records from an existing processed manifest
# ---------------------------------------------------------------------------
def load_manifest(manifest_path: Path | None = None) -> list[dict]:
    manifest_path = Path(manifest_path or (config.PROCESSED_DATASET_DIR / "manifest.csv"))
    if not manifest_path.exists():
        raise FileNotFoundError(
            f"Manifest not found: {manifest_path}. Run dataset_loader.py --prepare first."
        )
    with manifest_path.open("r", newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


# ---------------------------------------------------------------------------
# High-level entry point
# ---------------------------------------------------------------------------
def prepare_dataset(
    raw_dir: Path | None = None,
    output_dir: Path | None = None,
    class_names: list[str] | None = None,
    seed: int = config.RANDOM_SEED,
    clean: bool = True,
    min_size: int = 16,
    near_dup_distance: int = 4,
) -> dict:
    """Validate raw data, report issues, split, and materialize processed dataset.

    Returns a summary dict. Raises ValueError if the dataset is too small or
    missing required classes.
    """
    raw_dir = Path(raw_dir or config.RAW_DATASET_DIR)
    output_dir = Path(output_dir or config.PROCESSED_DATASET_DIR)
    class_names = list(class_names or config.CLASS_NAMES)

    # Ensure raw class folders exist (helpful first-run experience).
    for name in class_names:
        (raw_dir / name).mkdir(parents=True, exist_ok=True)

    records = scan_raw_dataset(raw_dir=raw_dir, class_names=class_names, min_size=min_size)
    ok_records = [r for r in records if r.status == "ok"]
    near_dups = find_near_duplicates(ok_records, max_distance=near_dup_distance)
    print_dataset_report(records, class_names=class_names, near_dup_pairs=near_dups)

    dist = compute_class_distribution(ok_records, class_names)
    missing = [c for c in class_names if dist.get(c, 0) == 0]
    too_small = [c for c in class_names if 0 < dist.get(c, 0) < config.MIN_IMAGES_PER_CLASS]

    if missing:
        raise ValueError(
            "No valid images found for class(es): "
            + ", ".join(missing)
            + f". Add images under {raw_dir}/<class_name>/ and re-run. "
            + "For a quick smoke test, run: python AI_TRAINING/tools/make_sample_dataset.py"
        )
    if too_small:
        raise ValueError(
            "Not enough images for class(es): "
            + ", ".join(f"{c} ({dist[c]})" for c in too_small)
            + f". Minimum per class is {config.MIN_IMAGES_PER_CLASS}. "
            + "Add more images or lower MIN_IMAGES_PER_CLASS in config.py for smoke tests only."
        )

    # Warn (but do not block) if exact duplicates exist across classes — that's a label conflict.
    exact_dups = find_exact_duplicates(ok_records)
    cross_class_dups = []
    for sha, group in exact_dups.items():
        classes = {r.class_name for r in group}
        if len(classes) > 1:
            cross_class_dups.append((sha, group))
    if cross_class_dups:
        print("ERROR: identical files appear in DIFFERENT classes (label conflict):")
        for sha, group in cross_class_dups:
            for r in group:
                print(f"  - {r.class_name}: {r.relative_path}")
        raise ValueError(
            "Cross-class exact duplicates found. Fix the labels/files before splitting."
        )

    splits = stratified_split(
        ok_records,
        train_ratio=config.TRAIN_RATIO,
        val_ratio=config.VAL_RATIO,
        test_ratio=config.TEST_RATIO,
        seed=seed,
        class_names=class_names,
    )
    out = materialize_split(splits, output_dir=output_dir, clean=clean)
    summary = summarize_split(splits, class_names)

    # Save a machine-readable dataset report for traceability.
    report = {
        "raw_dir": str(raw_dir),
        "output_dir": str(out),
        "class_names": class_names,
        "total_scanned": len(records),
        "total_valid": len(ok_records),
        "total_invalid": len([r for r in records if r.status != "ok"]),
        "class_distribution": dist,
        "exact_duplicate_groups": len(exact_dups),
        "cross_class_duplicate_groups": len(cross_class_dups),
        "near_duplicate_pairs": len(near_dups),
        "split_summary": summary,
        "seed": seed,
        "ratios": {"train": config.TRAIN_RATIO, "val": config.VAL_RATIO, "test": config.TEST_RATIO},
    }
    report_path = Path(out) / "dataset_report.json"
    report_path.write_text(json.dumps(report, indent=2), encoding="utf-8")

    print("Split written to:", out)
    print("Report:   ", report_path)
    print("Split summary:")
    for split_name in ("train", "val", "test"):
        s = summary["by_split"][split_name]
        print(f"  {split_name:5s}: {s['total']}  {s['by_class']}")
    print()
    print("Manifest:", out / "manifest.csv")
    print("Summary: ", out / "split_summary.json")
    print()
    print("NOTE: exact duplicates were removed before splitting.")
    print("NOTE: near-duplicate detection is heuristic; different photos of the")
    print("      SAME physical object may still leak across splits if you took")
    print("      multiple shots. Keep test images genuinely unseen.")

    return {
        "raw_dir": str(raw_dir),
        "output_dir": str(out),
        "class_names": class_names,
        "total_valid": len(ok_records),
        "total_split": len(splits),
        "near_duplicate_pairs": len(near_dups),
        "exact_duplicate_groups": len(exact_dups),
        "summary": summary,
    }


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------
def build_arg_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description="Validate and split the Wall-E Junior dataset.")
    p.add_argument("--raw-dir", type=Path, default=config.RAW_DATASET_DIR, help="Raw dataset directory.")
    p.add_argument("--out-dir", type=Path, default=config.PROCESSED_DATASET_DIR, help="Processed output directory.")
    p.add_argument("--seed", type=int, default=config.RANDOM_SEED, help="Random seed.")
    p.add_argument("--no-clean", action="store_true", help="Do not delete existing processed dir first.")
    p.add_argument("--report-only", action="store_true", help="Scan and report only; do not write split.")
    p.add_argument("--prepare", action="store_true", help="Validate, split, and write processed dataset (default action).")
    p.add_argument("--min-size", type=int, default=16, help="Minimum image width/height in pixels.")
    p.add_argument("--near-dup-distance", type=int, default=4, help="aHash Hamming distance threshold.")
    return p


def main() -> None:
    args = build_arg_parser().parse_args()
    if args.report_only and args.prepare:
        raise SystemExit("Choose either --report-only or --prepare, not both.")
    if args.report_only:
        for name in config.CLASS_NAMES:
            (args.raw_dir / name).mkdir(parents=True, exist_ok=True)
        records = scan_raw_dataset(raw_dir=args.raw_dir, min_size=args.min_size)
        ok = [r for r in records if r.status == "ok"]
        near_dups = find_near_duplicates(ok, max_distance=args.near_dup_distance)
        print_dataset_report(records, class_names=config.CLASS_NAMES, near_dup_pairs=near_dups)
        return

    prepare_dataset(
        raw_dir=args.raw_dir,
        output_dir=args.out_dir,
        seed=args.seed,
        clean=not args.no_clean,
        min_size=args.min_size,
        near_dup_distance=args.near_dup_distance,
    )


if __name__ == "__main__":
    main()
