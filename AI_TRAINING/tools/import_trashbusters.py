"""
Import the approved TrashBusters/combined parquet shards into the Wall-E
Junior raw dataset layout.

Default behavior is DRY-RUN (no files written). Use --apply to copy.

This script applies ONLY the explicitly approved mapping (user-approved
2026-12-17 three-source training rules):
    TrashBusters cardboard -> raw/dry/   (approved rule)
    TrashBusters paper     -> raw/dry/   (approved rule)
    TrashBusters glass     -> raw/metal/ (approved rule: Glass shares Metal bin)
    TrashBusters metal     -> raw/metal/ (approved rule)
    TrashBusters plastic   -> raw/plastic/ (approved rule)

Excluded (NOT copied; ambiguous labels per user rule "Exclude ambiguous labels"):
    TrashBusters trash      (catch-all: mixed/unknown/food/diapers/etc.)
    any unexpected label    (counted and reported, never silently mapped)

Notes:
- The harmonized labels are material labels, NOT moisture ground truth; the
  wet class is NOT touched by this importer (TrashBusters has no wet class).
- Source metadata (source_dataset, original_label, image_context) is preserved
  per image in the manifest. Each image's sha256 is recorded for cross-source
  duplicate evidence (the split pipeline additionally groups near-duplicates).
- Every image is validated with PIL before being written. Corrupt images are
  recorded and skipped; originals are never modified or deleted.
- Licence: TrashBusters/combined is MIT per its dataset card; this copy was
  duplicated by the user to https://huggingface.co/datasets/sharveshraam/combined

Usage (from repo root):
    .venv/bin/python AI_TRAINING/tools/import_trashbusters.py --dry-run
    .venv/bin/python AI_TRAINING/tools/import_trashbusters.py --apply

After import:
    .venv/bin/python AI_TRAINING/dataset_loader.py --prepare
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import io
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_SOURCE = REPO_ROOT / "AI_TRAINING" / "dataset" / "hf_uploads"
DEFAULT_RAW = REPO_ROOT / "AI_TRAINING" / "dataset" / "raw"
DEFAULT_MANIFEST = REPO_ROOT / "AI_TRAINING" / "outputs" / "trashbusters_import_manifest.csv"

SOURCE_REPO = "sharveshraam/combined"
SOURCE_URL = "https://huggingface.co/datasets/sharveshraam/combined"
UPSTREAM_URL = "https://huggingface.co/datasets/TrashBusters/combined"
LICENCE = "MIT (per TrashBusters/combined dataset card)"

# Explicit approved mapping only (user-approved three-source rules, 2026-12-17).
# Do NOT add entries here without a documented label decision.
APPROVED_MAPPING: dict[str, str] = {
    "cardboard": "dry",
    "paper": "dry",
    "glass": "metal",
    "metal": "metal",
    "plastic": "plastic",
}

# Labels that are never imported (ambiguous per user rule).
EXCLUDED_LABELS = {"trash"}

CLASS_NAMES = ["wet", "dry", "metal", "plastic"]

MANIFEST_FIELDS = [
    "filename",
    "relative_path",
    "mapped_class",
    "label_index",
    "harmonized_label",
    "source_dataset",
    "original_label",
    "image_context",
    "source_repo",
    "source_url",
    "licence",
    "source_file",
    "row_index",
    "sha256",
    "width",
    "height",
    "status",
    "note",
]


def _as_array(col):
    """Flatten a ChunkedArray to a plain Array (pyarrow version-proof)."""
    import pyarrow as pa

    if isinstance(col, pa.ChunkedArray):
        if col.num_chunks == 0:
            return pa.array([], type=col.type)
        return col.chunk(0) if col.num_chunks == 1 else pa.concat_arrays(col.chunks)
    return col


def _image_bytes_and_path(img_col):
    """Yield (bytes, path) from a parquet image column (struct or binary)."""
    import pyarrow as pa

    col = _as_array(img_col)
    if pa.types.is_struct(col.type):
        field_names = [col.type.field(i).name for i in range(col.type.num_fields)]
        b = col.field("bytes") if "bytes" in field_names else None
        p = col.field("path") if "path" in field_names else None
        if b is None:
            raise TypeError(f"struct image column lacks 'bytes' field: {field_names}")
        for i in range(len(col)):
            bb = b[i].as_py()
            pp = p[i].as_py() if p is not None else None
            yield bb, pp
    elif pa.types.is_binary(col.type) or pa.types.is_large_binary(col.type):
        for i in range(len(col)):
            yield col[i].as_py(), None
    else:
        raise TypeError(f"unsupported image column type: {col.type}")


def _validate_image(data: bytes):
    """Validate image bytes with PIL. Returns (ok, width, height, note)."""
    from PIL import Image

    try:
        with Image.open(io.BytesIO(data)) as img:
            img.verify()
        with Image.open(io.BytesIO(data)) as img:
            img.load()
            w, h = img.size
            mode = img.mode
        note = "" if mode == "RGB" else f"mode={mode} (converted at load time)"
        return True, w, h, note
    except Exception as exc:  # noqa: BLE001 - record any decode failure
        return False, 0, 0, f"corrupt: {exc.__class__.__name__}: {exc}"


def _safe_name(orig_path: str | None, idx: int, suffix: str) -> str:
    base = Path(orig_path).name if orig_path else f"image_{idx:06d}"
    # Keep it filesystem-safe and collision-free across shards.
    cleaned = "".join(c if c.isalnum() or c in "._-" else "_" for c in base)
    return f"trashbusters_{idx:06d}_{cleaned}"


def iter_parquet_files(source_dir: Path) -> list[Path]:
    files = sorted(source_dir.glob("*.parquet"))
    return files


def import_files(parquet_files: list[Path], raw_dir: Path, manifest_path: Path,
                 apply: bool) -> int:
    import pyarrow.parquet as pq

    totals = {"mapped": {c: 0 for c in CLASS_NAMES}, "excluded": 0,
              "unexpected": 0, "corrupt": 0, "rows": 0}
    excluded_detail: dict[str, int] = {}
    unexpected_detail: dict[str, int] = {}
    rows_out: list[dict] = []
    global_idx = 0

    for pf in parquet_files:
        table = pq.read_table(
            pf,
            columns=["image", "label_name", "source_dataset",
                     "original_label", "image_context"],
        )
        label_names = table.column("label_name").to_pylist()
        source_datasets = table.column("source_dataset").to_pylist()
        original_labels = table.column("original_label").to_pylist()
        image_contexts = table.column("image_context").to_pylist()

        n = table.num_rows
        totals["rows"] += n
        print(f"  {pf.name}: {n} rows")

        for i, label in enumerate(label_names):
            global_idx += 1
            mapped = APPROVED_MAPPING.get(label)
            if mapped is None:
                if label in EXCLUDED_LABELS:
                    totals["excluded"] += 1
                    excluded_detail[label] = excluded_detail.get(label, 0) + 1
                else:
                    totals["unexpected"] += 1
                    unexpected_detail[str(label)] = unexpected_detail.get(str(label), 0) + 1
                continue

            data, orig_path = next(_image_bytes_and_path(table.column("image").slice(i, 1)))
            if not data:
                totals["corrupt"] += 1
                rows_out.append(_manifest_row(
                    filename="", relative_path="", mapped=mapped, label=label,
                    src=source_datasets[i], orig=original_labels[i],
                    ctx=image_contexts[i], source_file=pf.name, row_index=i,
                    sha256="", w=0, h=0, status="corrupt", note="empty bytes"))
                continue

            ok, w, h, note = _validate_image(data)
            sha = hashlib.sha256(data).hexdigest()
            fname = _safe_name(orig_path, global_idx, "")
            rel = f"{mapped}/{fname}"
            if not ok:
                totals["corrupt"] += 1
                rows_out.append(_manifest_row(
                    filename=fname, relative_path=rel, mapped=mapped, label=label,
                    src=source_datasets[i], orig=original_labels[i],
                    ctx=image_contexts[i], source_file=pf.name, row_index=i,
                    sha256=sha, w=w, h=h, status="corrupt", note=note))
                continue

            totals["mapped"][mapped] += 1
            rows_out.append(_manifest_row(
                filename=fname, relative_path=rel, mapped=mapped, label=label,
                src=source_datasets[i], orig=original_labels[i],
                ctx=image_contexts[i], source_file=pf.name, row_index=i,
                sha256=sha, w=w, h=h, status="ok", note=note))

            if apply:
                dest = raw_dir / mapped / fname
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(data)

    # Write manifest (always, even on dry-run? No: dry-run writes nothing.)
    if apply:
        manifest_path.parent.mkdir(parents=True, exist_ok=True)
        with manifest_path.open("w", newline="", encoding="utf-8") as f:
            writer = csv.DictWriter(f, fieldnames=MANIFEST_FIELDS)
            writer.writeheader()
            writer.writerows(rows_out)

    # Summary
    print()
    print("=" * 70)
    print("TRASHBUSTERS IMPORT SUMMARY")
    print("=" * 70)
    print(f"  parquet files      : {len(parquet_files)}")
    print(f"  total rows         : {totals['rows']}")
    for c in CLASS_NAMES:
        print(f"  mapped -> {c:8s}: {totals['mapped'][c]}")
    print(f"  excluded (ambiguous): {totals['excluded']}"
          + (f"  detail={excluded_detail}" if excluded_detail else ""))
    if totals["unexpected"]:
        print(f"  UNEXPECTED labels : {totals['unexpected']}  detail={unexpected_detail}")
    print(f"  corrupt            : {totals['corrupt']}")
    print(f"  mode               : {'APPLY (files written)' if apply else 'DRY-RUN (no files written)'}")
    if apply:
        print(f"  manifest           : {manifest_path}")
    print()
    print("REMINDER: harmonized labels are MATERIAL labels, not moisture ground")
    print("truth. The wet class is unaffected by this import. Review sample")
    print("images before trusting any individual label.")
    print(f"  licence: {LICENCE}")
    print(f"  source: {SOURCE_URL} (duplicate of {UPSTREAM_URL})")

    # Fail loudly on unexpected labels so nothing is silently skipped.
    if totals["unexpected"] > 0:
        print("\nERROR: unexpected labels found — update APPROVED_MAPPING only "
              "with a documented decision.", file=sys.stderr)
        return 2
    return 0


def _manifest_row(*, filename, relative_path, mapped, label, src, orig, ctx,
                  source_file, row_index, sha256, w, h, status, note) -> dict:
    return {
        "filename": filename,
        "relative_path": relative_path,
        "mapped_class": mapped,
        "label_index": CLASS_NAMES.index(mapped) if mapped in CLASS_NAMES else "",
        "harmonized_label": label,
        "source_dataset": src or "",
        "original_label": orig or "",
        "image_context": ctx or "",
        "source_repo": SOURCE_REPO,
        "source_url": SOURCE_URL,
        "licence": LICENCE,
        "source_file": source_file,
        "row_index": row_index,
        "sha256": sha256,
        "width": w,
        "height": h,
        "status": status,
        "note": note,
    }


def main() -> int:
    ap = argparse.ArgumentParser(description="Import TrashBusters parquet shards "
                                             "into raw/{class}/ (dry-run by default).")
    ap.add_argument("--source", type=Path, default=DEFAULT_SOURCE,
                    help="Directory containing TrashBusters .parquet files")
    ap.add_argument("--raw", type=Path, default=DEFAULT_RAW)
    ap.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--dry-run", action="store_true", default=True,
                      help="Scan and report only (default).")
    mode.add_argument("--apply", action="store_true",
                      help="Write validated images + manifest.")
    args = ap.parse_args()

    files = iter_parquet_files(args.source)
    if not files:
        print(f"ERROR: no .parquet files found in {args.source}", file=sys.stderr)
        print("Expected TrashBusters/combined shards, e.g.:", file=sys.stderr)
        print("  train-00000-of-00003.parquet (506 MB)", file=sys.stderr)
        print("  train-00001-of-00003.parquet (445 MB)", file=sys.stderr)
        print("  train-00002-of-00003.parquet (501 MB)", file=sys.stderr)
        print("  validation-00000-of-00001.parquet (322 MB)", file=sys.stderr)
        print("  test-00000-of-00001.parquet (295 MB)", file=sys.stderr)
        return 1

    print(f"Source directory: {args.source}")
    print(f"Files ({len(files)}): {[f.name for f in files]}")
    return import_files(files, args.raw, args.manifest, apply=args.apply)


if __name__ == "__main__":
    raise SystemExit(main())
