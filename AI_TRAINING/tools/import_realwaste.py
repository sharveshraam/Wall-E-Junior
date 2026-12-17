"""
Import a reviewed subset of the official UCI RealWaste dataset into the
Wall-E Junior raw dataset layout.

Default behavior is DRY-RUN (no files copied). Use --apply to copy.

This script intentionally applies ONLY the explicitly approved mapping
(user-approved 2026-12-17 baseline training mapping):
    RealWaste "Food Organics"  -> raw/wet/   (WEAK label: not guaranteed wet)
    RealWaste "Cardboard"      -> raw/dry/   (WEAK label: not guaranteed dry)
    RealWaste "Paper"          -> raw/dry/   (WEAK label: not guaranteed dry)
    RealWaste "Metal"          -> raw/metal/
    RealWaste "Glass"          -> raw/metal/ (approved sorting policy: Glass
                                              shares the Metal bin)
    RealWaste "Plastic"        -> raw/plastic/

Excluded by default (NOT copied; require a defensible image-level review
process before any Wet/Dry assignment):
    Miscellaneous Trash, Textile Trash, Vegetation

Rationale: Wall-E Junior has exactly 4 classes (wet/dry/metal/plastic).
RealWaste labels do not map 1:1 to these visual/physical bins. In particular,
"Food Organics" is not always visually wet, and "Cardboard/Paper" may be
soiled/wet in real waste. These are WEAK initial labels, not ground-truth
moisture labels. The original source category is preserved in the manifest
for every image. Review samples before using for training.

The script does NOT train, does NOT modify existing pipeline code, and does NOT
delete source images.

Usage (from repo root):
    .venv/bin/python AI_TRAINING/tools/import_realwaste.py --dry-run
    .venv/bin/python AI_TRAINING/tools/import_realwaste.py --apply

After import:
    .venv/bin/python AI_TRAINING/dataset_loader.py --report-only
    .venv/bin/python AI_TRAINING/dataset_loader.py --prepare
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import shutil
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_SOURCE = REPO_ROOT / "AI_TRAINING" / "dataset" / "realwaste_original" / "realwaste-main" / "RealWaste"
DEFAULT_RAW = REPO_ROOT / "AI_TRAINING" / "dataset" / "raw"

# Explicit approved mapping only (user-approved for the deadline baseline,
# 2026-12-17). Do NOT add excluded classes here without manual review and a
# documented label decision. The original source_class is always preserved
# in the output manifest.
APPROVED_MAPPING: dict[str, str] = {
    "Food Organics": "wet",
    "Cardboard": "dry",
    "Paper": "dry",
    "Metal": "metal",
    "Glass": "metal",  # approved policy: Metal + Glass share the Metal bin
    "Plastic": "plastic",
}

# Weak-label mapping: these source classes are mapped to target classes that
# are NOT ground-truth for the target concept (moisture). Recorded so the
# manifest can flag them for later review.
WEAK_LABEL_SOURCES = {"Food Organics", "Cardboard", "Paper"}

EXCLUDED_CLASSES = [
    "Miscellaneous Trash",
    "Textile Trash",
    "Vegetation",
]

IMAGE_EXTS = {".jpg", ".jpeg", ".png", ".bmp"}


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", type=Path, default=DEFAULT_SOURCE,
                    help="RealWaste root containing class folders (default: downloaded original location)")
    ap.add_argument("--raw-dest", type=Path, default=DEFAULT_RAW,
                    help="Wall-E Junior raw dataset root (default: AI_TRAINING/dataset/raw)")
    ap.add_argument("--apply", action="store_true", help="Actually copy files (default is dry-run)")
    ap.add_argument("--dry-run", action="store_true", help="Explicit dry-run (default behavior; no files copied)")
    ap.add_argument("--manifest", type=Path, default=REPO_ROOT / "AI_TRAINING" / "outputs" / "realwaste_import_manifest.csv",
                    help="Where to write the import manifest CSV")
    args = ap.parse_args()

    source = args.source
    raw_dest = args.raw_dest
    dry_run = not args.apply

    if not source.exists():
        print(f"ERROR: source not found: {source}")
        print("Download/extract RealWaste first (see AI_TRAINING/dataset/REALWASTE_LICENSE_ATTRIBUTION.md).")
        return 2

    print("=" * 72)
    print("WALL-E JUNIOR — RealWaste import (approved mapping only)")
    print("=" * 72)
    print(f"source   : {source}")
    print(f"raw dest : {raw_dest}")
    print(f"mode     : {'DRY-RUN (no files copied)' if dry_run else 'APPLY (copying files)'}")
    print()
    print("Approved mapping:")
    for src, dst in APPROVED_MAPPING.items():
        print(f"  {src:25s} -> {dst}")
    print()
    print("Excluded (NOT copied; manual review required):")
    for name in EXCLUDED_CLASSES:
        print(f"  - {name}")
    print()

    rows = []
    total = 0
    for src_name, dst_class in APPROVED_MAPPING.items():
        src_dir = source / src_name
        if not src_dir.exists():
            print(f"WARNING: missing source class folder: {src_dir}")
            continue
        dst_dir = raw_dest / dst_class
        files = sorted([p for p in src_dir.iterdir() if p.is_file() and p.suffix.lower() in IMAGE_EXTS])
        print(f"{src_name:25s} -> {dst_class:7s} : {len(files)} images")
        for p in files:
            # Prefix filename to avoid collisions across source classes (e.g. Cardboard_1.jpg vs Paper_1.jpg)
            safe_src = src_name.lower().replace(" ", "_")
            dst_name = f"realwaste_{safe_src}__{p.name}"
            dst_path = dst_dir / dst_name
            rows.append({
                "source_class": src_name,
                "target_class": dst_class,
                "label_quality": "weak_moisture_label" if src_name in WEAK_LABEL_SOURCES else "material_label",
                "source_path": str(p),
                "dest_path": str(dst_path),
                "dest_filename": dst_name,
                "sha256": sha256(p),
                "status": "planned" if dry_run else "copied",
            })
            total += 1
            if not dry_run:
                dst_dir.mkdir(parents=True, exist_ok=True)
                if not dst_path.exists():
                    shutil.copy2(p, dst_path)
                else:
                    # identical name means same intended file; skip
                    pass

    print()
    print(f"Total images in approved mapping: {total}")
    print()

    # Write manifest (even in dry-run, for review)
    args.manifest.parent.mkdir(parents=True, exist_ok=True)
    with args.manifest.open("w", newline="", encoding="utf-8") as f:
        fieldnames = ["source_class", "target_class", "label_quality", "source_path", "dest_path", "dest_filename", "sha256", "status"]
        w = csv.DictWriter(f, fieldnames=fieldnames)
        w.writeheader()
        w.writerows(rows)
    print(f"Manifest written: {args.manifest}")
    print()

    if dry_run:
        print("DRY-RUN complete. No files were copied.")
        print("Re-run with --apply to copy the approved mapping into raw/.")
    else:
        print("APPLY complete. Files copied into raw/ (existing files not overwritten).")
        print("Next: run dataset_loader.py --report-only / --prepare (does NOT train).")
    print()
    print("REMINDER: these are WEAK initial labels, not ground-truth moisture labels.")
    print("  - Food Organics may include dry-looking items.")
    print("  - Cardboard/Paper may include soiled/wet items.")
    print("  - Textile Trash / Vegetation / Miscellaneous Trash were NOT mapped")
    print("    (require a defensible image-level review process first).")
    print("  - Original source_class is preserved in the manifest for every image.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
