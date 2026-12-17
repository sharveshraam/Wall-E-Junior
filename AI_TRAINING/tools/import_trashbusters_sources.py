"""
Import the three retrievable TrashBusters source datasets (via GitHub mirrors)
into the Wall-E Junior raw dataset layout, applying the AUTHORITATIVE TrashBusters
harmonization configs, then the user-approved 4-class mapping.

Default behavior is DRY-RUN (no files written). Use --apply to copy.

Two-stage label pipeline (exact fidelity to the approved TrashBusters dataset):
  Stage 1 - TrashBusters harmonization (configs from the TrashBusters project
            repo masim3/domain_generalization_trash_images, saved under
            dataset/trashbusters_provenance/):
              source class -> {cardboard, glass, metal, paper, plastic, trash}
              (plus "exclude" for classes the authors excluded)
  Stage 2 - User-approved 4-class rules (2026-12-17):
              cardboard -> dry, paper -> dry,
              glass -> metal, metal -> metal,
              plastic -> plastic,
              trash -> EXCLUDED (ambiguous per user rule),
              exclude  -> EXCLUDED (authors' exclusion)

Sources (all MIT per the TrashBusters dataset card; Kaggle IDs recorded):
  trashnet         garythung/trashnet                          feyzazkefe/trashnet
  household_garbage AyushKumarSD/Recyclable-and-Household-...  alistairking/recyclable-and-household-waste-classification
  garbage_dataset  osama-rafat/garbage-classifier              sumn2u/garbage-classification-v2

BLOCKED COMPONENT: tricascade (salam035/waste-datasets, Kaggle-only, no GitHub
mirror found) is NOT included; documented in DATASET_MAPPING.md.

Every image is validated with PIL before being written; corrupt images are
recorded and skipped. Originals are never modified. Per-image sha256 is kept
for cross-source duplicate evidence (dataset_loader grouping handles dedup).

Usage (from repo root):
    .venv/bin/python AI_TRAINING/tools/import_trashbusters_sources.py --dry-run
    .venv/bin/python AI_TRAINING/tools/import_trashbusters_sources.py --apply

After import:
    .venv/bin/python AI_TRAINING/dataset_loader.py --prepare
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import io
import json
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
PROVENANCE = REPO_ROOT / "AI_TRAINING" / "dataset" / "trashbusters_provenance"
DEFAULT_RAW = REPO_ROOT / "AI_TRAINING" / "dataset" / "raw"
DEFAULT_MANIFEST = REPO_ROOT / "AI_TRAINING" / "outputs" / "trashbusters_sources_import_manifest.csv"

CLASS_NAMES = ["wet", "dry", "metal", "plastic"]

# Stage 2: user-approved TrashBusters -> 4-class rules (2026-12-17).
STAGE2 = {
    "cardboard": "dry",
    "paper": "dry",
    "glass": "metal",
    "metal": "metal",
    "plastic": "plastic",
    # trash -> excluded (ambiguous); exclude -> excluded (author decision)
}

LICENSE_BY_SOURCE = "MIT (per TrashBusters/combined dataset card; sources are Kaggle re-uploads)"

# Source discovery layouts:
#   class_dir     -> root/<class>/**images
#   class_ctx     -> root/<class>/<default|real_world>/**images
#   split_class   -> root/<train|val|test>/<class>/**images
SOURCES: dict[str, dict] = {
    "trashnet": {
        "root": Path("/tmp/hf_extract/trashnet_unz/dataset-resized"),
        "layout": "class_dir",
        "mirror_repo": "garythung/trashnet",
        "mirror_url": "https://github.com/garythung/trashnet",
        "kaggle_id": "feyzazkefe/trashnet",
    },
    "household_garbage": {
        "root": Path("/tmp/hf_extract/Recyclable-and-Household-Waste-Classification-main/images"),
        "layout": "class_ctx",
        "mirror_repo": "AyushKumarSD/Recyclable-and-Household-Waste-Classification",
        "mirror_url": "https://github.com/AyushKumarSD/Recyclable-and-Household-Waste-Classification",
        "kaggle_id": "alistairking/recyclable-and-household-waste-classification",
    },
    "garbage_dataset": {
        "root": Path("/tmp/hf_extract/garbage-classifier-main/garbage_split"),
        "layout": "split_class",
        "mirror_repo": "osama-rafat/garbage-classifier",
        "mirror_url": "https://github.com/osama-rafat/garbage-classifier",
        "kaggle_id": "sumn2u/garbage-classification-v2",
    },
}

IMAGE_EXTS = {".jpg", ".jpeg", ".png", ".bmp", ".webp", ".gif"}

MANIFEST_FIELDS = [
    "filename", "relative_path", "mapped_class", "label_index",
    "harmonized_label", "source_class", "source_dataset", "image_context",
    "original_split", "mirror_repo", "kaggle_id", "licence",
    "source_file", "sha256", "width", "height", "status", "note",
]


def load_stage1(source_name: str) -> dict[str, str]:
    path = PROVENANCE / f"label_mapping_{source_name}.json"
    with path.open() as f:
        data = json.load(f)
    mapping = data[source_name]
    # Drop non-label helper keys (e.g. tricascade's "comment").
    return {k: v for k, v in mapping.items() if isinstance(v, str)}


def iter_images(source_name: str, src: dict):
    """Yield (path, source_class, image_context, original_split)."""
    root: Path = src["root"]
    layout = src["layout"]
    if not root.is_dir():
        print(f"  WARNING: missing source root {root} (skipped)", file=sys.stderr)
        return
    if layout == "class_dir":
        for cls_dir in sorted(p for p in root.iterdir() if p.is_dir()):
            for img in sorted(cls_dir.rglob("*")):
                if img.is_file() and img.suffix.lower() in IMAGE_EXTS:
                    yield img, cls_dir.name, "", ""
    elif layout == "class_ctx":
        for cls_dir in sorted(p for p in root.iterdir() if p.is_dir()):
            for ctx_dir in sorted(p for p in cls_dir.iterdir() if p.is_dir()):
                for img in sorted(ctx_dir.rglob("*")):
                    if img.is_file() and img.suffix.lower() in IMAGE_EXTS:
                        yield img, cls_dir.name, ctx_dir.name, ""
    elif layout == "split_class":
        for split_dir in sorted(p for p in root.iterdir() if p.is_dir()):
            for cls_dir in sorted(p for p in split_dir.iterdir() if p.is_dir()):
                for img in sorted(cls_dir.rglob("*")):
                    if img.is_file() and img.suffix.lower() in IMAGE_EXTS:
                        yield img, cls_dir.name, "", split_dir.name
    else:
        raise ValueError(f"unknown layout {layout}")


def validate_image(path: Path):
    from PIL import Image

    try:
        with Image.open(path) as img:
            img.verify()
        with Image.open(path) as img:
            img.load()
            w, h = img.size
            mode = img.mode
        note = "" if mode == "RGB" else f"mode={mode} (converted at load time)"
        return True, w, h, note
    except Exception as exc:  # noqa: BLE001
        return False, 0, 0, f"corrupt: {exc.__class__.__name__}: {exc}"


def main() -> int:
    ap = argparse.ArgumentParser(description="Import TrashBusters SOURCE datasets "
                                             "(dry-run by default).")
    ap.add_argument("--raw", type=Path, default=DEFAULT_RAW)
    ap.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--dry-run", action="store_true", default=True)
    mode.add_argument("--apply", action="store_true")
    args = ap.parse_args()
    apply = args.apply

    stage1_cache = {name: load_stage1(name) for name in SOURCES}

    totals = {c: 0 for c in CLASS_NAMES}
    excluded_trash = 0
    excluded_author = 0
    excluded_unmapped = 0
    corrupt = 0
    seen_rows = 0
    per_source: dict[str, dict] = {}
    unexpected: dict[str, int] = {}
    rows: list[dict] = []
    idx = {c: 0 for c in CLASS_NAMES}

    for source_name, src in SOURCES.items():
        s1 = stage1_cache[source_name]
        st = {"seen": 0, "mapped": 0, "trash": 0, "author_exclude": 0,
              "unmapped": 0, "corrupt": 0}
        print(f"Scanning {source_name} ({src['root']}) ...")
        for img_path, src_class, ctx, split in iter_images(source_name, src):
            st["seen"] += 1
            seen_rows += 1

            harm = s1.get(src_class)
            if harm is None:
                # Class not in the authors' mapping at all.
                st["unmapped"] += 1
                excluded_unmapped += 1
                unexpected[src_class] = unexpected.get(src_class, 0) + 1
                continue
            if harm == "exclude":
                st["author_exclude"] += 1
                excluded_author += 1
                continue
            mapped = STAGE2.get(harm)
            if mapped is None:
                # harm == "trash" (or anything without a 4-class target)
                st["trash"] += 1
                excluded_trash += 1
                continue

            ok, w, h, note = validate_image(img_path)
            if not ok:
                st["corrupt"] += 1
                corrupt += 1
                rows.append({
                    "filename": "", "relative_path": "", "mapped_class": mapped,
                    "label_index": CLASS_NAMES.index(mapped),
                    "harmonized_label": harm, "source_class": src_class,
                    "source_dataset": source_name, "image_context": ctx,
                    "original_split": split, "mirror_repo": src["mirror_repo"],
                    "kaggle_id": src["kaggle_id"], "licence": LICENSE_BY_SOURCE,
                    "source_file": str(img_path), "sha256": "",
                    "width": w, "height": h, "status": "corrupt", "note": note,
                })
                continue

            idx[mapped] += 1
            totals[mapped] += 1
            st["mapped"] += 1
            fname = f"tb_{source_name}_{src_class}_{idx[mapped]:06d}{img_path.suffix.lower()}"
            rel = f"{mapped}/{fname}"
            sha = hashlib.sha256(img_path.read_bytes()).hexdigest()
            rows.append({
                "filename": fname, "relative_path": rel, "mapped_class": mapped,
                "label_index": CLASS_NAMES.index(mapped),
                "harmonized_label": harm, "source_class": src_class,
                "source_dataset": source_name, "image_context": ctx,
                "original_split": split, "mirror_repo": src["mirror_repo"],
                "kaggle_id": src["kaggle_id"], "licence": LICENSE_BY_SOURCE,
                "source_file": img_path.name, "sha256": sha,
                "width": w, "height": h, "status": "ok", "note": note,
            })
            if apply:
                dest = args.raw / mapped / fname
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(img_path.read_bytes())

        per_source[source_name] = st
        print(f"  seen={st['seen']} mapped={st['mapped']} trash_excl={st['trash']} "
              f"author_excl={st['author_exclude']} unmapped={st['unmapped']} "
              f"corrupt={st['corrupt']}")

    if apply:
        args.manifest.parent.mkdir(parents=True, exist_ok=True)
        with args.manifest.open("w", newline="", encoding="utf-8") as f:
            writer = csv.DictWriter(f, fieldnames=MANIFEST_FIELDS)
            writer.writeheader()
            writer.writerows(rows)

    print()
    print("=" * 70)
    print("TRASHBUSTERS SOURCES IMPORT SUMMARY")
    print("=" * 70)
    for name, st in per_source.items():
        print(f"  {name:20s} {st}")
    print(f"  TOTAL scanned        : {seen_rows}")
    for c in CLASS_NAMES:
        print(f"  mapped -> {c:8s}: {totals[c]}")
    print(f"  excluded trash(ambig): {excluded_trash}")
    print(f"  excluded author      : {excluded_author}")
    print(f"  excluded unmapped    : {excluded_unmapped}"
          + (f" detail={unexpected}" if unexpected else ""))
    print(f"  corrupt              : {corrupt}")
    print(f"  mode                 : {'APPLY' if apply else 'DRY-RUN'}")
    if apply:
        print(f"  manifest             : {args.manifest}")
    print()
    print("PROVENANCE: TrashBusters harmonization configs (masim3 project repo)")
    print("            + user 4-class rules (2026-12-17). tricascade component")
    print("            BLOCKED (Kaggle-only, no GitHub mirror).")
    print(f"  licence: {LICENSE_BY_SOURCE}")
    print("  wet class: NOT contributed by these sources (TrashBusters has no")
    print("  wet class); wet remains RealWaste-only. Material labels are not")
    print("  moisture ground truth.")

    if unexpected:
        print("\nERROR: source classes missing from authors' label_mapping — "
              "investigate before applying.", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
