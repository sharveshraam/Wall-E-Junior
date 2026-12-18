# Dataset Guide — Wall-E Junior

## 1) Canonical classes (exactly 4)

Use these folder names under `AI_TRAINING/dataset/raw/`:

- `wet/`
- `dry/`
- `metal/`
- `plastic/`

These are the only 4 project classes. Do **not** add `biodegradable`.

## 2) What the AI must learn

The camera model must visually classify **all four** classes.

This includes visually distinguishing:
- **Wet** waste (looks wet/damp/soiled with moisture cues)
- **Dry** waste (looks dry)

The camera image is the only runtime source for waste-category classification. No sensor reading is a label source, supporting category evidence, or decision-time override; RCWL and ultrasonic functions remain separate.

## 3) Collecting real images

For each class, collect diverse images:
- different objects/examples
- different lighting (bright/dim/shadows)
- different backgrounds
- different angles and distances
- different camera positions similar to the robot's real camera view

Recommended minimum for a real attempt (not a smoke test):
- at least 100+ images per class to start
- more is better (several hundred per class is much safer)

A tiny dataset will overfit and give misleading metrics.

## 4) Labeling rules (be consistent)

Because only 4 bins exist, ambiguous items must be labeled consistently by the **project's final sorting policy**.

Until the policy is finalized, do **not** guess silently. Keep a note of ambiguous cases.

Examples to decide as a team/policy:
- wet metal (metal can with water) -> ?
- wet plastic bottle -> ?
- food-soiled plastic -> ?
- damp paper/cardboard-looking waste (if present) -> which of the 4 bins?

The config/decision layer is designed so these rules can be set explicitly later.

## 5) Folder layout

```text
AI_TRAINING/
  dataset/
    raw/
      wet/
      dry/
      metal/
      plastic/
```

Supported image formats: `.jpg`, `.jpeg`, `.png`, `.bmp`

## 6) Validate and split

After adding images:

```powershell
python AI_TRAINING/dataset_loader.py --report-only
python AI_TRAINING/dataset_loader.py --prepare
```

The loader will:
- check for corrupt/unreadable files
- report class counts
- detect exact duplicates
- warn about near-duplicates
- create a reproducible train/val/test split

## 7) Leakage / test integrity

Do NOT put near-identical photos of the same object in both train and test.

Bad example:
- taking 10 photos of the same bottle and letting them spread across train/test

Better:
- keep all photos of one physical object in the same split
- or photograph different objects for test

The loader detects exact/near duplicates, but it cannot perfectly understand "same physical object from a different angle".

## 8) Smoke test (no real dataset yet)

```powershell
python AI_TRAINING/tools/make_sample_dataset.py --per-class 24
python AI_TRAINING/dataset_loader.py --prepare
```

This is only for verifying the pipeline. Synthetic images are not real waste data.
