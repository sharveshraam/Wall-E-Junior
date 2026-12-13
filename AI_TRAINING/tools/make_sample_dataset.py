"""
Generate a tiny SYNTHETIC sample dataset for pipeline smoke tests.

This is NOT real waste data. It creates simple, visually distinct placeholder
images for each configured class so you can verify the full pipeline
(dataset loading -> preprocessing -> training -> evaluation -> prediction ->
export) before collecting real photos.

Real model quality depends on real, diverse, correctly labeled photos.
See DOCUMENTATION/dataset_guide.md for collection guidance.

Usage (from repo root):
    python AI_TRAINING/tools/make_sample_dataset.py
    python AI_TRAINING/tools/make_sample_dataset.py --per-class 30 --out AI_TRAINING/dataset/raw
"""

from __future__ import annotations

import argparse
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

# Allow running from repo root or AI_TRAINING/
THIS_DIR = Path(__file__).resolve().parent
AI_ROOT = THIS_DIR.parent
sys.path.insert(0, str(AI_ROOT))
import config  # noqa: E402


def _make_metal(rng: random.Random, size: int) -> Image.Image:
    # Gray/silver gradient with some "scratches"
    base = rng.randint(120, 170)
    img = Image.new("RGB", (size, size), (base, base, base))
    draw = ImageDraw.Draw(img)
    for i in range(0, size, 4):
        shade = max(0, min(255, base + rng.randint(-40, 40)))
        draw.line([(0, i), (size, i)], fill=(shade, shade, shade + 5))
    for _ in range(rng.randint(5, 15)):
        x1, y1 = rng.randint(0, size), rng.randint(0, size)
        x2 = x1 + rng.randint(-60, 60)
        y2 = y1 + rng.randint(-20, 20)
        c = rng.randint(180, 240)
        draw.line([(x1, y1), (x2, y2)], fill=(c, c, c), width=rng.randint(1, 2))
    return img.filter(ImageFilter.SMOOTH)


def _make_plastic(rng: random.Random, size: int) -> Image.Image:
    # Bright solid-ish color with a glossy highlight
    colors = [(220, 40, 40), (40, 160, 220), (60, 200, 90), (240, 220, 50), (240, 140, 40)]
    r, g, b = rng.choice(colors)
    # Add small variation
    r = max(0, min(255, r + rng.randint(-20, 20)))
    g = max(0, min(255, g + rng.randint(-20, 20)))
    b = max(0, min(255, b + rng.randint(-20, 20)))
    img = Image.new("RGB", (size, size), (r, g, b))
    draw = ImageDraw.Draw(img)
    # Highlight ellipse
    x0 = rng.randint(10, size // 3)
    y0 = rng.randint(10, size // 3)
    x1 = x0 + rng.randint(size // 4, size // 2)
    y1 = y0 + rng.randint(size // 6, size // 3)
    draw.ellipse([x0, y0, x1, y1], fill=(min(255, r + 60), min(255, g + 60), min(255, b + 60)))
    # A dark edge/border to suggest an object
    margin = rng.randint(10, 30)
    draw.rectangle([margin, margin, size - margin, size - margin], outline=(max(0, r - 60), max(0, g - 60), max(0, b - 60)), width=3)
    return img


def _make_dry(rng: random.Random, size: int) -> Image.Image:
    # Brown/tan/beige paper-like texture
    base_r = rng.randint(160, 210)
    base_g = rng.randint(130, 180)
    base_b = rng.randint(90, 140)
    img = Image.new("RGB", (size, size), (base_r, base_g, base_b))
    draw = ImageDraw.Draw(img)
    for _ in range(200):
        x = rng.randint(0, size - 1)
        y = rng.randint(0, size - 1)
        dr = rng.randint(-25, 25)
        c = (max(0, min(255, base_r + dr)), max(0, min(255, base_g + dr)), max(0, min(255, base_b + dr)))
        draw.point((x, y), fill=c)
    # A few crease lines
    for _ in range(rng.randint(2, 6)):
        x1, y1 = rng.randint(0, size), rng.randint(0, size)
        x2, y2 = rng.randint(0, size), rng.randint(0, size)
        draw.line([(x1, y1), (x2, y2)], fill=(base_r - 30, base_g - 30, base_b - 20), width=1)
    return img.filter(ImageFilter.GaussianBlur(radius=0.5))


def _make_wet(rng: random.Random, size: int) -> Image.Image:
    # Darker blue/green base with droplet-like circles
    base = (rng.randint(30, 70), rng.randint(60, 100), rng.randint(90, 140))
    img = Image.new("RGB", (size, size), base)
    draw = ImageDraw.Draw(img)
    for _ in range(rng.randint(8, 20)):
        cx = rng.randint(10, size - 10)
        cy = rng.randint(10, size - 10)
        rad = rng.randint(5, max(6, size // 8))
        color = (
            min(255, base[0] + rng.randint(20, 70)),
            min(255, base[1] + rng.randint(20, 70)),
            min(255, base[2] + rng.randint(30, 90)),
        )
        draw.ellipse([cx - rad, cy - rad, cx + rad, cy + rad], outline=color, width=2)
        # Small highlight
        hr = max(1, rad // 3)
        draw.ellipse([cx - hr - rad // 3, cy - hr - rad // 3, cx - hr - rad // 3 + hr * 2, cy - hr - rad // 3 + hr * 2],
                     fill=(min(255, color[0] + 40), min(255, color[1] + 40), min(255, color[2] + 30)))
    # A darker wet patch
    for _ in range(rng.randint(1, 3)):
        x0 = rng.randint(0, size // 2)
        y0 = rng.randint(0, size // 2)
        x1 = x0 + rng.randint(size // 3, size // 2)
        y1 = y0 + rng.randint(size // 3, size // 2)
        draw.ellipse([x0, y0, x1, y1], fill=(max(0, base[0] - 20), max(0, base[1] - 15), min(255, base[2] + 10)))
    return img.filter(ImageFilter.SMOOTH)


GENERATORS = {
    "metal": _make_metal,
    "plastic": _make_plastic,
    "dry": _make_dry,
    "wet": _make_wet,
}


def _make_generic(rng: random.Random, size: int, label: str) -> Image.Image:
    """Fallback generator for unknown/custom class names."""
    # Deterministic color from label name.
    h = sum(ord(c) for c in label)
    r = (h * 37) % 200 + 30
    g = (h * 73) % 200 + 30
    b = (h * 113) % 200 + 30
    img = Image.new("RGB", (size, size), (r, g, b))
    draw = ImageDraw.Draw(img)
    for _ in range(30):
        x0 = rng.randint(0, size)
        y0 = rng.randint(0, size)
        x1 = rng.randint(0, size)
        y1 = rng.randint(0, size)
        draw.line([(x0, y0), (x1, y1)], fill=(min(255, r + 40), min(255, g + 40), min(255, b + 40)), width=2)
    draw.text((10, size // 2 - 5), label[:12], fill=(255, 255, 255))
    return img


def generate_sample_dataset(
    out_dir: Path,
    class_names: list[str],
    per_class: int = 24,
    image_size: int = 224,
    seed: int = 1234,
    clean: bool = False,
) -> dict:
    out_dir = Path(out_dir)
    rng = random.Random(seed)
    stats: dict[str, int] = {}

    for class_name in class_names:
        class_dir = out_dir / class_name
        if clean and class_dir.exists():
            for p in class_dir.glob("*"):
                if p.is_file():
                    p.unlink()
        class_dir.mkdir(parents=True, exist_ok=True)

        gen = GENERATORS.get(class_name.lower(), None)
        count = 0
        for i in range(per_class):
            # Per-image deterministic RNG so adding images doesn't change earlier ones.
            img_rng = random.Random(rng.randint(0, 2**31 - 1))
            if gen is not None:
                img = gen(img_rng, image_size)
            else:
                img = _make_generic(img_rng, image_size, class_name)
            # Add slight per-image variation so hashes differ.
            draw = ImageDraw.Draw(img)
            draw.rectangle([0, 0, 8, 8], fill=(i % 255, (i * 7) % 255, (i * 13) % 255))
            filename = f"{class_name}_synthetic_{i:03d}.jpg"
            img.save(class_dir / filename, format="JPEG", quality=90)
            count += 1
        stats[class_name] = count

    return stats


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate synthetic sample dataset for smoke tests.")
    parser.add_argument("--out", type=Path, default=config.RAW_DATASET_DIR, help="Output raw dataset directory.")
    parser.add_argument("--per-class", type=int, default=24, help="Number of images per class.")
    parser.add_argument("--image-size", type=int, default=224, help="Generated image size (square).")
    parser.add_argument("--seed", type=int, default=1234, help="Random seed.")
    parser.add_argument("--clean", action="store_true", help="Delete existing files in class folders first.")
    args = parser.parse_args()

    print("=" * 60)
    print("WALL-E JUNIOR — SYNTHETIC SAMPLE DATASET GENERATOR")
    print("=" * 60)
    print("WARNING: This creates SYNTHETIC placeholder images for pipeline")
    print("smoke tests only. They are NOT real waste photos and MUST NOT be")
    print("used as evidence of real-world model accuracy.")
    print()
    print(f"Output dir : {args.out}")
    print(f"Classes    : {config.CLASS_NAMES}")
    print(f"Per class  : {args.per_class}")
    print(f"Image size : {args.image_size}x{args.image_size}")
    print()

    stats = generate_sample_dataset(
        out_dir=args.out,
        class_names=config.CLASS_NAMES,
        per_class=args.per_class,
        image_size=args.image_size,
        seed=args.seed,
        clean=args.clean,
    )

    total = 0
    for name, count in stats.items():
        print(f"  {name:15s}: {count} images")
        total += count
    print(f"  {'TOTAL':15s}: {total} images")
    print()
    print("Next step:")
    print("  python AI_TRAINING/dataset_loader.py --prepare")
    print()
    print("After smoke testing, replace these with real photos in:")
    print(f"  {args.out}/<class_name>/")


if __name__ == "__main__":
    main()
