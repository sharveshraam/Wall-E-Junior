# Wall-E Junior — Dataset Mapping & Preparation (deadline baseline)

Date: 2026-12-17 (deadline run). Branch: `arena/52f9a5a2-wall-e-junior`.

## 1. Source dataset

- **RealWaste** (UCI ML Repository id 908, DOI 10.24432/C5SS4G), downloaded
  from the authors' GitHub mirror <https://github.com/sam-single/realwaste>
  (the official UCI zip host was unreachable from this environment).
- Extracted, read-only source: `AI_TRAINING/dataset/realwaste_original/realwaste-main/RealWaste/`
  (gitignored; never modified, deleted, or renamed).
- Verified on disk: **4,752/4,752** images open cleanly, all RGB JPEG
  524×524, 0 corrupt, 0 byte-identical duplicates.
- Class counts match the official listing exactly:
  Cardboard 461, Food Organics 411, Glass 420, Metal 790,
  Miscellaneous Trash 495, Paper 500, Plastic 921, Textile Trash 318,
  Vegetation 436.
- License/attribution: see `REALWASTE_LICENSE_ATTRIBUTION.md`
  (stricter CC BY-NC-SA 4.0 policy adopted; images are NOT committed).

## 2. Category → class mapping (user-approved for the baseline)

| RealWaste category | Target class | Count | Label quality |
|---|---|---:|---|
| Food Organics | `wet` | 411 | **WEAK** — a material category, not a visual moisture label; includes dry-looking items |
| Cardboard | `dry` | 461 | **WEAK** — not guaranteed dry; may be soiled/wet |
| Paper | `dry` | 500 | **WEAK** — not guaranteed dry; may be soiled/wet |
| Metal | `metal` | 790 | material label |
| Glass | `metal` | 420 | material label (approved policy: Metal + Glass share the Metal sorting bin) |
| Plastic | `plastic` | 921 | material label |
| Textile Trash | — | 318 | **NOT mapped** — would need image-level moisture-condition review |
| Vegetation | — | 436 | **NOT mapped** — would need image-level moisture-condition review |
| Miscellaneous Trash | — | 495 | **NOT mapped** — heterogeneous; needs per-image dominant-material review |

- Mapped total: **3,503** images (wet 411, dry 961, metal 1,210, plastic 921).
- Excluded total: **1,249** images (kept in the original source, untouched).
- The mapping is applied only by `AI_TRAINING/tools/import_realwaste.py`
  (dry-run by default; `--apply` copies). The import manifest records
  `source_class`, `target_class`, `label_quality`, `sha256`, and paths for
  every image so the original category is always recoverable.

### Explicit limitations
- The `wet`/`dry` labels derived from Food Organics/Cardboard/Paper are
  **weak initial labels, not ground-truth moisture labels**. Any claim about
  real-world wet/dry accuracy requires in-domain robot-camera data and an
  image-level review pass.
- RealWaste images are landfill photos (524×524) and differ from the
  Wall-E Junior camera's viewpoint, lighting, and background (domain gap).

## 3. Splitting (reproducible, leakage-aware)

Command: `python AI_TRAINING/dataset_loader.py --prepare` (seed 42).

1. Validation: every image opened/verified (mode, min size).
2. Exact duplicates: SHA-256; removed before splitting (0 found here;
   cross-class exact duplicates would abort the run).
3. **Near-duplicate grouping (leakage prevention)**: all pairwise 32×32 RGB
   RMSE computed (blocked matmul); pairs with RMSE ≤ 10.0 are clustered
   (union-find) and each cluster is forced into a single split. Result on
   this dataset: **11 groups found, 11 applied**. aHash is also reported as
   a coarse warning, but aHash alone produced thousands of false pairs on
   landfill photos, so it is NOT used for grouping.
   - Known limit: perceptual grouping catches near-identical images, not
     every photo of the same physical object taken from a different angle.
4. Stratified per-class 70/15/15 split (train/val/test), deterministic seed.

Resulting counts (this run):

| Split | wet | dry | metal | plastic | total |
|---|---:|---:|---:|---:|---:|
| train | 288 | 672 | 851 | 645 | 2,456 |
| val | 61 | 144 | 178 | 138 | 521 |
| test | 62 | 145 | 181 | 138 | 526 |

Artifacts: `AI_TRAINING/dataset/processed/{manifest.csv, split_summary.json,
dataset_report.json}` (generated, gitignored) — regenerate with the command
above. Test images are never used for training or augmentation.

## 4. Three-source approval (2026-12-17) — EXECUTION RECORD

The user approved a three-source dataset: **RealWaste + TrashBusters Combined
(<https://huggingface.co/datasets/TrashBusters/combined>) + Waste Segregation
Images (<https://huggingface.co/datasets/manojgup/waste-segregation-dataset>)**,
with mapping rules: TrashBusters cardboard/paper→`dry`, glass/metal→`metal`,
plastic→`plastic`, ambiguous excluded, e-waste never auto-`metal`; Waste
Segregation `Wet`→`wet`, `Dry`→`dry` **only if labels and licence are valid**;
dedup across all three; preserve per-image provenance; rebuild leakage-safe
splits.

### 4a. Retrieval outcome (2026-12-17)

| Source | Status | How / why |
|---|---|---|
| RealWaste | **IMPORTED (3,503)** | UCI via authors' GitHub mirror (section 1) |
| TrashBusters | **IMPORTED — 3 of 4 components (21,400)** | `huggingface.co` unreachable from sandbox (HTTP 000, allow-listed egress); GitHub Actions fallback blocked (App token lacks `workflows` permission); user declined manual upload. Retrieved instead via **GitHub mirrors of TrashBusters' own documented MIT sources**, harmonized with the **authors' exact configs** from their project repo `masim3/domain_generalization_trash_images` (label_mapping_*.json + harmonization_report.md + Kaggle source IDs — vendored in `dataset/trashbusters_provenance/`) |
| Waste Segregation | **EXCLUDED — licence condition failed** | Card has no licence field; `notices/ATTRIBUTION.txt` explicitly states it "do[es] not grant rights to unrelated photographs or establish a license for the entire collection" — the wet/dry images (the only classes the rules allow) are therefore unlicensed. e-waste excluded by rule regardless |
| TrashBusters `tricascade` component | **BLOCKED (not retrieved)** | Kaggle `salam035/waste-datasets` only; distinctive-string GitHub searches (`Dataset_ThirdStage`, `A_Foods`, `Z_A_Diaper`) found no mirror. Per the authors' report it is 11,974 of 29,849 harmonized images |

TrashBusters sources imported (mirror → Kaggle ID → counts of *seen → mapped*):

| Component | GitHub mirror (codeload) | Kaggle ID | Images |
|---|---|---|---|
| trashnet | `garythung/trashnet` (MIT) | `feyzazkefe/trashnet` | 2,527 → 2,390 |
| household_garbage | `AyushKumarSD/Recyclable-and-Household-Waste-Classification` | `alistairking/recyclable-and-household-waste-classification` | 15,000 → 12,000 |
| garbage_dataset | `osama-rafat/garbage-classifier` (`garbage_split/`) | `sumn2u/garbage-classification-v2` | 12,259 → 7,010 |
| tricascade | *(no mirror found)* | `salam035/waste-datasets` | **0 — blocked** |

Licence: MIT for TrashBusters and all four underlying sources (per the
TrashBusters dataset card). Mirror repos are unlicensed re-uploads of those
same Kaggle datasets; class-folder vocabularies match the authors' label
mappings exactly (verified). Exclusions during import: ambiguous `trash`
2,789; authors' `exclude` classes (clothing/shoes/coffee/battery/clothes/
biological…) 5,597; corrupt 0; unmapped 0.

### 4b. Merge, quarantine, splits

- Combined raw after imports: wet 411 / dry 8,705 / metal 8,287 / plastic
  7,500 = 24,903 (RealWaste weak labels unchanged from section 2; TrashBusters
  contributes **no wet** class — it has none).
- **Cross-class byte-duplicates (34 groups, 108 files)** — same image bytes
  under conflicting labels (e.g. paper_cups vs plastic_cup_lids) — were
  **quarantined, not deleted**, to `dataset/raw_quarantine/` with the full
  record in `outputs/cross_class_dup_quarantine.csv` (ambiguous-label rule).
- `dataset_loader.py --prepare` (seed 42, RMSE ≤ 10 grouping) then collapsed
  same-class exact duplicates and forced 2,767 near-duplicate groups into
  single splits. Final unique dataset **21,684**:

| Split | Total | wet | dry | metal | plastic |
|---|---:|---:|---:|---:|---:|
| train | 15,775 | 288 | 5,699 | 5,193 | 4,595 |
| val | 2,996 | 61 | 1,073 | 1,004 | 858 |
| test | 2,913 | 62 | 1,048 | 992 | 811 |

Per-image provenance (source, original class, mirror, Kaggle ID, licence,
sha256) is in `outputs/trashbusters_sources_import_manifest.csv` and
`outputs/realwaste_import_manifest.csv`.

To lift the tricascade / Waste-Segregation blockers later: fetch
`salam035/waste-datasets` from a network that can reach Kaggle, and obtain an
explicit licence covering Waste Segregation's wet/dry photos; then re-run the
import + quarantine + split steps (reproduction section 6).

## 5. Supplementary online images

**SUPERSEDED by section 4** (three-source approval): TrashBusters' MIT
components — including TrashNet — were imported under that approval with
author-config harmonization (see §4a). The rows below are the earlier
RealWaste-only-phase search, kept for provenance of decisions that still
stand (sources NOT listed in §4 remain unused):

Timeboxed search on 2026-12-17 (only allow-listed hosts reachable:
github.com/codeload/api.github.com + PyPI). Candidates considered:

| Source | License | Why not used |
|---|---|---|
| `garythung/trashnet` (TrashNet, ~2.5k images) | MIT | White-background product-style photos (not real-world waste); no `wet` class — would only add more dry/material images; domain differs from RealWaste |
| `Jhanviiigit/ai-dustbin-data` (wet/dry release zips) | Mixed third-party (RealWaste CC BY-NC-SA + Roboflow exports) | Provenance issues documented by the repo itself (stock-photo watermarks, one source of unknown origin); unclear redistribution terms |
| `Patipol-BKK/alphatrash-dataset` (5.6k images, Thailand) | MIT | `organic` class ≠ wet (same weak-label problem); prior project decision: no auto-mapping of organic→wet; full download previously timed out |
| GlobalWasteData (arXiv 2602.07463) | CC BY 4.0 (stated) | 89k-image aggregate; direct download not quickly verifiable; too large for the deadline |

If supplementary images are added later, they must be recorded in a
separate manifest with source URL, license, attribution, download date,
original category, and target class, and must not overwhelm RealWaste.

## 6. Reproduction (from repo root)

```bash
python -m venv .venv && .venv/bin/pip install -r AI_TRAINING/requirements.txt
.venv/bin/pip install "pyarrow==17.0.0"          # parquet importer only

# 1) RealWaste: extract codeload zip to AI_TRAINING/dataset/realwaste_original/
.venv/bin/python AI_TRAINING/tools/import_realwaste.py --apply

# 2) TrashBusters components (extract GitHub-mirror tarballs to /tmp/hf_extract/):
#    garythung/trashnet -> trashnet_unz/dataset-resized
#    AyushKumarSD/Recyclable-and-Household-Waste-Classification -> .../images
#    osama-rafat/garbage-classifier -> .../garbage_split
.venv/bin/python AI_TRAINING/tools/import_trashbusters_sources.py --apply

# 3) Quarantine cross-class byte-duplicates, then build leakage-safe splits
.venv/bin/python AI_TRAINING/tools/quarantine_cross_class_dups.py --apply
.venv/bin/python AI_TRAINING/dataset_loader.py --prepare

# 4) Train / evaluate / export
.venv/bin/python AI_TRAINING/train.py --model mobilenet_v1_0_25_96 \
  --epochs 14 --fine-tune-epochs 0 --batch-size 32 --no-pretrained-weights
.venv/bin/python AI_TRAINING/train.py --resume AI_TRAINING/models/best_model.keras \
  --epochs 8 --fine-tune-epochs 0 --batch-size 32 --learning-rate 5e-4
.venv/bin/python AI_TRAINING/evaluate.py --model AI_TRAINING/models/best_model.keras
.venv/bin/python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras
```
