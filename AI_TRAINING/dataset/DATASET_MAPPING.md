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

## 4. Three-source approval (2026-12-17) and blocker

The user approved a three-source dataset: **RealWaste + TrashBusters Combined
(<https://huggingface.co/datasets/TrashBusters/combined>) + Waste Segregation
Images (<https://huggingface.co/datasets/manojgup/waste-segregation-dataset>)**,
with these mapping rules (ready to apply once the sources are reachable):

| Source | Rule |
|---|---|
| TrashBusters | cardboard/paper → `dry`; glass/metal → `metal`; plastic → `plastic`; ambiguous labels excluded; e-waste must NOT auto-map to `metal` |
| Waste Segregation | `Wet` → `wet`, `Dry` → `dry`, **only if labels and licence are valid**; ambiguous labels excluded |
| RealWaste | mapping in section 2 (material names do not prove moisture) |

Plus: deduplicate across ALL THREE sources, preserve attribution/source
metadata per image, and rebuild the leakage-safe train/val/test split.

**BLOCKER (this run):** `huggingface.co` (and `hf.co`) are not reachable
from the execution sandbox — outbound network is allow-listed to
github.com / codeload.github.com / api.github.com / pypi.org /
registry.npmjs.org only. Verified with direct HTTP requests (connection
failure, HTTP 000) for both dataset pages. No authoritative GitHub mirror
of either dataset was found (GitHub search, 2026-12-17). Therefore the two
Hugging Face datasets could not be downloaded, licence-checked, or merged
in this run, and the delivered baseline uses **RealWaste only**.

To lift the blocker later: download both datasets from a network that can
reach huggingface.co (or mirror them into the repo's allowed hosts), verify
each dataset's licence card and per-image provenance, then run the import +
dedup + split steps above.

## 5. Supplementary online images

Timeboxed search on 2026-12-17 (only allow-listed hosts reachable:
github.com/codeload/api.github.com + PyPI). **No supplementary images were
imported for this baseline** — nothing cleared license + provenance +
relevance quickly enough, and per the deadline instructions the run
proceeds with RealWaste alone. Candidates considered:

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
# RealWaste already extracted at AI_TRAINING/dataset/realwaste_original/...
.venv/bin/python AI_TRAINING/tools/import_realwaste.py --apply   # copies mapped subset only
.venv/bin/python AI_TRAINING/dataset_loader.py --report-only
.venv/bin/python AI_TRAINING/dataset_loader.py --prepare
```
