"""
Find byte-identical images that appear under MORE THAN ONE class folder in
AI_TRAINING/dataset/raw/ and QUARANTINE them (move, never delete) because their
label is unresolvable from the data itself.

Policy (user rules: "Exclude ambiguous labels", "do not silently discard"):
  - every quarantined file is MOVED to AI_TRAINING/dataset/raw_quarantine/<class>/
  - every exclusion is RECORDED in outputs/cross_class_dup_quarantine.csv with
    sha256, all conflicting paths/classes, and group size
  - same-class duplicates are LEFT ALONE (dataset_loader's near-duplicate
    grouping keeps them inside a single split)

Default is DRY-RUN (counts only). Use --apply to move files.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import sys
from collections import defaultdict
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
RAW = REPO_ROOT / "AI_TRAINING" / "dataset" / "raw"
QUARANTINE = REPO_ROOT / "AI_TRAINING" / "dataset" / "raw_quarantine"
MANIFEST = REPO_ROOT / "AI_TRAINING" / "outputs" / "cross_class_dup_quarantine.csv"
CLASSES = ["wet", "dry", "metal", "plastic"]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--apply", action="store_true", help="Move conflicting files.")
    ap.add_argument("--dry-run", action="store_true", default=True)
    args = ap.parse_args()

    by_sha: dict[str, list[tuple[str, Path]]] = defaultdict(list)
    total = 0
    for cls in CLASSES:
        d = RAW / cls
        if not d.is_dir():
            continue
        for p in sorted(d.iterdir()):
            if not p.is_file():
                continue
            total += 1
            sha = hashlib.sha256(p.read_bytes()).hexdigest()
            by_sha[sha].append((cls, p))

    cross = {sha: members for sha, members in by_sha.items()
             if len({c for c, _ in members}) > 1}
    same = sum(1 for sha, members in by_sha.items()
               if len(members) > 1 and sha not in cross)

    n_files = sum(len(m) for m in cross.values())
    print(f"scanned images      : {total}")
    print(f"same-class dup grps : {same} (left alone; grouping handles splits)")
    print(f"cross-class groups  : {len(cross)}")
    print(f"files to quarantine : {n_files}")

    per_cls_removed: dict[str, int] = defaultdict(int)
    for sha, members in sorted(cross.items()):
        for cls, _ in members:
            per_cls_removed[cls] += 1
    for cls in CLASSES:
        print(f"  {cls:8s} loses {per_cls_removed.get(cls, 0)}")

    if not cross:
        print("nothing to do")
        return 0

    # Show a few examples for the record.
    print("\nexamples:")
    for sha, members in list(sorted(cross.items()))[:5]:
        classes = sorted({c for c, _ in members})
        print(f"  sha={sha[:12]} classes={classes} n={len(members)}")
        for cls, p in members[:3]:
            print(f"    {cls}/{p.name}")

    if not args.apply:
        print("\nDRY-RUN — re-run with --apply to move files.")
        return 0

    QUARANTINE.mkdir(parents=True, exist_ok=True)
    MANIFEST.parent.mkdir(parents=True, exist_ok=True)
    rows = []
    for sha, members in sorted(cross.items()):
        group_classes = "|".join(sorted({c for c, _ in members}))
        for cls, p in members:
            dest_dir = QUARANTINE / cls
            dest_dir.mkdir(parents=True, exist_ok=True)
            dest = dest_dir / p.name
            if dest.exists():
                dest = dest_dir / f"{p.stem}__{sha[:8]}{p.suffix}"
            p.rename(dest)
            rows.append({
                "sha256": sha, "class": cls, "original_path": f"{cls}/{p.name}",
                "quarantined_path": str(dest.relative_to(REPO_ROOT)),
                "group_size": len(members), "group_classes": group_classes,
                "reason": "byte-identical images with conflicting class labels",
            })
    with MANIFEST.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        w.writeheader()
        w.writerows(rows)
    print(f"\nAPPLY: moved {len(rows)} files to {QUARANTINE}")
    print(f"manifest: {MANIFEST}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
