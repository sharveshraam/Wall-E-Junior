from __future__ import annotations

import json
import sys
from pathlib import Path

from PIL import Image

AI_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(AI_ROOT))

import config
import dataset_loader


def _make_image(path: Path, color=(255, 0, 0), size=(64, 64)) -> Path:
    path.parent.mkdir(parents=True, exist_ok=True)
    img = Image.new("RGB", size, color)
    img.save(path, format="JPEG", quality=90)
    return path


def _make_class_images(raw_dir: Path, class_name: str, count: int, base_color=(10, 20, 30)) -> list[Path]:
    paths = []
    for i in range(count):
        # Vary color so images are not identical.
        color = ((base_color[0] + i * 10) % 256, (base_color[1] + i * 5) % 256, (base_color[2] + i * 3) % 256)
        p = raw_dir / class_name / f"{class_name}_{i:03d}.jpg"
        _make_image(p, color=color, size=(64, 64))
        paths.append(p)
    return paths


def _make_valid_raw_dataset(raw_dir: Path, class_names: list[str], per_class: int = 10) -> None:
    palettes = {
        "metal": (120, 120, 130),
        "plastic": (200, 30, 30),
        "dry": (170, 140, 90),
        "wet": (30, 80, 160),
    }
    for i, name in enumerate(class_names):
        _make_class_images(raw_dir, name, per_class, base_color=palettes.get(name, (i * 40, 50, 60)))


def test_scan_raw_dataset_finds_valid_images(tmp_path: Path):
    raw = tmp_path / "raw"
    _make_valid_raw_dataset(raw, ["metal", "plastic"], per_class=5)
    records = dataset_loader.scan_raw_dataset(raw_dir=raw, class_names=["metal", "plastic"])
    assert len(records) == 10
    assert all(r.status == "ok" for r in records)
    assert {r.class_name for r in records} == {"metal", "plastic"}


def test_scan_detects_corrupt_image(tmp_path: Path):
    raw = tmp_path / "raw"
    _make_class_images(raw, "metal", 3)
    # Write a corrupt file
    bad = raw / "metal" / "broken.jpg"
    bad.write_bytes(b"this is not a jpeg")
    records = dataset_loader.scan_raw_dataset(raw_dir=raw, class_names=["metal"])
    statuses = {Path(r.relative_path).name: r.status for r in records}
    assert statuses["broken.jpg"] == "corrupt"
    assert sum(1 for r in records if r.status == "ok") == 3


def test_exact_duplicate_detection(tmp_path: Path):
    raw = tmp_path / "raw"
    _make_class_images(raw, "plastic", 3)
    # Create an exact byte-for-byte duplicate
    src = raw / "plastic" / "plastic_000.jpg"
    dup = raw / "plastic" / "plastic_000_copy.jpg"
    dup.write_bytes(src.read_bytes())

    records = dataset_loader.scan_raw_dataset(raw_dir=raw, class_names=["plastic"])
    dup_groups = dataset_loader.find_exact_duplicates(records)
    assert len(dup_groups) == 1
    group = next(iter(dup_groups.values()))
    names = {Path(r.relative_path).name for r in group}
    assert "plastic_000.jpg" in names
    assert "plastic_000_copy.jpg" in names


def test_near_duplicate_detection(tmp_path: Path):
    raw = tmp_path / "raw"
    # Two identical-looking images saved separately (same pixels) -> aHash distance 0.
    img = Image.new("RGB", (64, 64), (100, 100, 100))
    (raw / "dry").mkdir(parents=True)
    img.save(raw / "dry" / "a.jpg", format="JPEG", quality=95)
    img.save(raw / "dry" / "b.jpg", format="JPEG", quality=95)
    # Different image
    Image.new("RGB", (64, 64), (10, 200, 30)).save(raw / "dry" / "c.jpg")

    records = dataset_loader.scan_raw_dataset(raw_dir=raw, class_names=["dry"])
    near = dataset_loader.find_near_duplicates([r for r in records if r.status == "ok"], max_distance=4)
    # a and b should be near-duplicates (likely distance 0)
    pairs = {(Path(a.relative_path).name, Path(b.relative_path).name) for a, b, _ in near}
    assert ("a.jpg", "b.jpg") in pairs or ("b.jpg", "a.jpg") in pairs


def test_stratified_split_is_deterministic_and_disjoint(tmp_path: Path):
    raw = tmp_path / "raw"
    class_names = ["wet", "dry", "metal", "plastic"]
    _make_valid_raw_dataset(raw, class_names, per_class=10)
    records = dataset_loader.scan_raw_dataset(raw_dir=raw, class_names=class_names)

    s1 = dataset_loader.stratified_split(records, seed=42, class_names=class_names)
    s2 = dataset_loader.stratified_split(records, seed=42, class_names=class_names)

    # Deterministic
    assert [(r.relative_path, r.split) for r in s1] == [(r.relative_path, r.split) for r in s2]

    # Disjoint
    paths = [r.relative_path for r in s1]
    assert len(paths) == len(set(paths))

    # No overlap across splits
    by_split = {name: {r.relative_path for r in s1 if r.split == name} for name in ("train", "val", "test")}
    assert by_split["train"].isdisjoint(by_split["val"])
    assert by_split["train"].isdisjoint(by_split["test"])
    assert by_split["val"].isdisjoint(by_split["test"])

    # Every class present in every split (with 10 images/class this should hold)
    for split_name in ("train", "val", "test"):
        classes_in_split = {r.class_name for r in s1 if r.split == split_name}
        assert classes_in_split == set(class_names), f"{split_name} missing classes: {set(class_names) - classes_in_split}"


def test_stratified_split_sizes_sum_correctly():
    # Use fake records to test the math cleanly.
    records = []
    for cls_idx, cls in enumerate(["a", "b"]):
        for i in range(20):
            records.append(dataset_loader.ImageRecord(
                path=f"/tmp/{cls}/{i}.jpg",
                relative_path=f"{cls}/{i}.jpg",
                class_name=cls,
                label_index=cls_idx,
                width=64, height=64, mode="RGB",
                file_bytes=1000,
                sha256=f"{cls}-{i:04d}-{'x'*56}",  # unique fake hash
                ahash=f"{i:016x}",
                status="ok",
            ))
    splits = dataset_loader.stratified_split(records, train_ratio=0.7, val_ratio=0.15, test_ratio=0.15, seed=1, class_names=["a", "b"])
    assert len(splits) == 40
    assert sum(1 for s in splits if s.split == "train") == 28
    assert sum(1 for s in splits if s.split == "val") == 6
    assert sum(1 for s in splits if s.split == "test") == 6


def test_prepare_dataset_writes_manifest_and_summary(tmp_path: Path):
    raw = tmp_path / "raw"
    out = tmp_path / "processed"
    class_names = ["wet", "dry", "metal", "plastic"]
    _make_valid_raw_dataset(raw, class_names, per_class=10)

    result = dataset_loader.prepare_dataset(
        raw_dir=raw,
        output_dir=out,
        class_names=class_names,
        seed=42,
        clean=True,
        # The synthetic color-ramp images are perceptually near-identical by
        # construction (smooth ramps chain under pHash+RMSE grouping), so
        # grouping is disabled here to test exact manifest/summary mechanics.
        # Near-duplicate grouping has dedicated tests below.
        group_near_dups=False,
    )

    assert (out / "manifest.csv").exists()
    assert (out / "split_summary.json").exists()
    summary = json.loads((out / "split_summary.json").read_text())
    assert summary["total"] == 40
    assert summary["by_split"]["train"]["total"] == 28
    assert summary["by_split"]["val"]["total"] == 4  # 10*0.15 = 1 per class * 4 classes
    assert summary["by_split"]["test"]["total"] == 8

    # Files actually copied
    for split_name in ("train", "val", "test"):
        for cls in class_names:
            split_dir = out / split_name / cls
            assert split_dir.exists()
            assert any(split_dir.iterdir())


def test_prepare_dataset_rejects_missing_class(tmp_path: Path):
    raw = tmp_path / "raw"
    out = tmp_path / "processed"
    # Only create 3 of 4 classes
    _make_valid_raw_dataset(raw, ["metal", "plastic", "dry"], per_class=10)
    try:
        dataset_loader.prepare_dataset(raw_dir=raw, output_dir=out, class_names=["wet", "dry", "metal", "plastic"])
        assert False, "should have raised"
    except ValueError as e:
        assert "wet" in str(e)


def test_prepare_dataset_rejects_cross_class_exact_duplicate(tmp_path: Path):
    raw = tmp_path / "raw"
    out = tmp_path / "processed"
    class_names = ["metal", "plastic"]
    _make_class_images(raw, "metal", 6, base_color=(10, 10, 10))
    _make_class_images(raw, "plastic", 6, base_color=(200, 50, 50))
    # Copy a metal image into plastic (label conflict)
    src = raw / "metal" / "metal_000.jpg"
    (raw / "plastic" / "metal_000_copy.jpg").write_bytes(src.read_bytes())

    try:
        dataset_loader.prepare_dataset(raw_dir=raw, output_dir=out, class_names=class_names, seed=42)
        assert False, "should have raised"
    except ValueError as e:
        assert "cross-class" in str(e).lower() or "different classes" in str(e).lower()


def test_compute_class_distribution():
    records = [
        dataset_loader.ImageRecord("a", "a.jpg", "metal", 2, 1, 1, "RGB", 1, "h1", "a1", "ok"),
        dataset_loader.ImageRecord("b", "b.jpg", "metal", 2, 1, 1, "RGB", 1, "h2", "a2", "ok"),
        dataset_loader.ImageRecord("c", "c.jpg", "wet", 0, 1, 1, "RGB", 1, "h3", "a3", "ok"),
        dataset_loader.ImageRecord("d", "d.jpg", "wet", 0, 1, 1, "RGB", 1, "h4", "a4", "corrupt", "bad"),
    ]
    dist = dataset_loader.compute_class_distribution(records, ["wet", "dry", "metal", "plastic"])
    assert dist == {"wet": 1, "dry": 0, "metal": 2, "plastic": 0}


# ---------------------------------------------------------------------------
# Near-duplicate grouping (train/val/test leakage prevention)
# ---------------------------------------------------------------------------
def _make_pattern_image(path: Path, variant: int = 0, quality: int = 92, size: int = 96) -> Path:
    """Deterministic smooth patterned JPEG (structure for pHash, low JPEG noise)."""
    path.parent.mkdir(parents=True, exist_ok=True)
    img = Image.new("RGB", (size, size))
    px = []
    for y in range(size):
        for x in range(size):
            r = (x * 3 + variant * 60) % 256
            g = (y * 2 + variant * 40) % 256
            b = ((x + y) // 2 + variant * 90) % 256
            px.append((r, g, b))
    img.putdata(px)
    img.save(path, format="JPEG", quality=quality)
    return path


def _make_random_image(path: Path, seed: int, size: int = 96) -> Path:
    """Deterministic high-entropy RGB image (distinct from other random ones)."""
    import random as _random

    path.parent.mkdir(parents=True, exist_ok=True)
    rng = _random.Random(seed)
    img = Image.new("RGB", (size, size))
    img.putdata([(rng.randrange(256), rng.randrange(256), rng.randrange(256))
                 for _ in range(size * size)])
    img.save(path, format="JPEG", quality=90)
    return path


def test_near_duplicate_groups_pairs_recompressed_and_excludes_distinct(tmp_path: Path):
    raw = tmp_path / "raw"
    # Near-identical pair: same pattern, different JPEG compression (different bytes).
    _make_pattern_image(raw / "wet" / "wet_pair_a.jpg", variant=3, quality=92)
    _make_pattern_image(raw / "wet" / "wet_pair_b.jpg", variant=3, quality=70)
    # Distinct pattern (different structure) and random images.
    _make_pattern_image(raw / "wet" / "wet_other.jpg", variant=9, quality=92)
    _make_random_image(raw / "wet" / "wet_rand_0.jpg", seed=1)
    _make_random_image(raw / "wet" / "wet_rand_1.jpg", seed=2)

    records = dataset_loader.scan_raw_dataset(raw_dir=raw, class_names=["wet"])
    assert all(r.status == "ok" for r in records)

    # The recompressed pair must NOT be byte-identical (else exact dedup applies).
    shas = {r.sha256 for r in records}
    assert len(shas) == len(records)

    groups = dataset_loader.find_near_duplicate_groups(records, rmse_threshold=10.0)
    flat = [frozenset(r.relative_path for r in g) for g in groups]
    expected_pair = frozenset({"wet/wet_pair_a.jpg", "wet/wet_pair_b.jpg"})
    assert expected_pair in flat, f"near-identical pair not grouped: {flat}"
    # Distinct images must not be absorbed into the group.
    group_with_pair = next(g for g in groups if "wet/wet_pair_a.jpg" in {r.relative_path for r in g})
    paths_in_group = {r.relative_path for r in group_with_pair}
    assert "wet/wet_other.jpg" not in paths_in_group
    assert "wet/wet_rand_0.jpg" not in paths_in_group
    assert "wet/wet_rand_1.jpg" not in paths_in_group


def test_apply_near_duplicate_groups_forces_same_split():
    def rec(rel: str, split: str, cls: str = "wet") -> dataset_loader.SplitRecord:
        return dataset_loader.SplitRecord(
            path=f"/x/{rel}", relative_path=rel, class_name=cls, label_index=0,
            split=split, sha256="h" + rel, ahash="a" + rel,
        )

    splits = [
        rec("wet/a.jpg", "train"),
        rec("wet/b.jpg", "val"),
        rec("wet/c.jpg", "test"),
        rec("wet/d.jpg", "train"),
    ]
    # Group a + b (majority of group members: train=1, val=1 -> tie -> train priority)
    groups = [
        [dataset_loader.ImageRecord(path="/x/wet/a.jpg", relative_path="wet/a.jpg",
                                    class_name="wet", label_index=0, width=1, height=1,
                                    mode="RGB", file_bytes=1, sha256="h", ahash="a", status="ok"),
         dataset_loader.ImageRecord(path="/x/wet/b.jpg", relative_path="wet/b.jpg",
                                    class_name="wet", label_index=0, width=1, height=1,
                                    mode="RGB", file_bytes=1, sha256="h2", ahash="b", status="ok")],
    ]
    new_splits, applied = dataset_loader.apply_near_duplicate_groups(splits, groups)
    assert applied == 1
    by_path = {s.relative_path: s.split for s in new_splits}
    assert by_path["wet/a.jpg"] == by_path["wet/b.jpg"] == "train"
    # Untouched records keep their split.
    assert by_path["wet/c.jpg"] == "test"
    assert by_path["wet/d.jpg"] == "train"
    assert len(new_splits) == 4


def test_prepare_dataset_forces_near_dups_into_same_split(tmp_path: Path):
    raw = tmp_path / "raw"
    out = tmp_path / "processed"
    class_names = ["wet", "dry", "metal", "plastic"]

    # wet: one recompressed near-dup pair + distinct random images.
    _make_pattern_image(raw / "wet" / "wet_pair_a.jpg", variant=5, quality=92)
    _make_pattern_image(raw / "wet" / "wet_pair_b.jpg", variant=5, quality=70)
    for i in range(8):
        _make_random_image(raw / "wet" / f"wet_rand_{i}.jpg", seed=100 + i)
    # other classes: distinct random images only.
    for cls in ("dry", "metal", "plastic"):
        for i in range(10):
            _make_random_image(raw / cls / f"{cls}_{i}.jpg", seed=hash(cls) % 1000 + i)

    result = dataset_loader.prepare_dataset(
        raw_dir=raw, output_dir=out, class_names=class_names, seed=42, clean=True,
    )

    report = json.loads((out / "dataset_report.json").read_text())
    grouping = report["near_dup_grouping"]
    assert grouping["enabled"] is True
    assert grouping["groups_found"] >= 1
    assert grouping["groups_applied"] >= 1

    # Verify the pair landed in the same split via manifest.csv.
    import csv as _csv
    with (out / "manifest.csv").open() as f:
        rows = list(_csv.DictReader(f))
    pair_rows = [r for r in rows if r["relative_path"].endswith(("wet_pair_a.jpg", "wet_pair_b.jpg"))]
    assert len(pair_rows) == 2
    assert pair_rows[0]["split"] == pair_rows[1]["split"], "near-dup pair leaked across splits"

    # All images accounted for and splits disjoint.
    paths = [r["relative_path"] for r in rows]
    assert len(paths) == len(set(paths)) == result["total_split"]
