# RealWaste Dataset — License & Attribution (Wall-E Junior)

## Source (official)
- **Dataset name:** RealWaste (RealWaste: A Novel Real-Life Data Set for Landfill Waste Classification Using Deep Learning)
- **UCI ML Repository page:** https://archive.ics.uci.edu/dataset/908/realwaste
- **DOI:** https://doi.org/10.24432/C5SS4G
- **Authors / creators:** Sam Single, Saeid Iranmanesh, Raad Raad (University of Wollongong / Whyte's Gully Waste and Resource Recovery facility context, Wollongong NSW, Australia)
- **Author repository:** https://github.com/sam-single/realwaste
- **Publication:** Single, S., Iranmanesh, S., & Raad, R. (2023). RealWaste: A Novel Real-Life Data Set for Landfill Waste Classification Using Deep Learning. *Information*, 14(12), 633. https://doi.org/10.3390/info14120633

## Citation (as requested by UCI page)
Single, S., Iranmanesh, S., & Raad, R. (2023). RealWaste [Dataset]. UCI Machine Learning Repository. https://doi.org/10.24432/C5SS4G.

## License (IMPORTANT: conflicting declarations — follow the stricter terms)
There is a license conflict in the public sources:
- The UCI ML Repository page states: **CC BY 4.0** (Creative Commons Attribution 4.0 International).
- The authors' GitHub repository README (`sam-single/realwaste`) states: **CC BY-NC-SA 4.0** (Attribution-NonCommercial-ShareAlike 4.0 International).
- Some downstream users also report the paper/README indicate CC BY-NC-SA 4.0.

**Project policy for Wall-E Junior:** treat RealWaste as **CC BY-NC-SA 4.0 (the stricter declared license)** unless/until the authors clarify otherwise. This means:
- **Non-commercial use only** (Wall-E Junior school/POC/research use is OK; do not use the dataset for commercial product training without clarification).
- **Attribution required** (cite the dataset/paper as above).
- **ShareAlike** applies to adapted material under CC BY-NC-SA terms.
- Do **not** redistribute the RealWaste images in this repository. The downloaded images are kept locally under `AI_TRAINING/dataset/realwaste_original/` and are gitignored.

## Dataset summary (from official sources)
- 4,752 color images (UCI page count; paper mentions 4,808 in one location — use official class counts below)
- 9 material classes, authentic landfill environment (Whyte's Gully, Wollongong NSW, Australia)
- 524x524 resolution (UCI release)
- Classes/counts (official): Cardboard 461, Food Organics 411, Glass 420, Metal 790, Miscellaneous Trash 495, Paper 500, Plastic 921, Textile Trash 318, Vegetation 436

## Wall-E Junior usage note
Only a mapped subset is used for Wall-E Junior's 4-class taxonomy (see `AI_TRAINING/` mapping docs/scripts). Excluded classes (Glass, Textile Trash, Vegetation, Miscellaneous Trash) are **not** auto-mapped; they are flagged for manual review because they do not cleanly correspond to the project's `wet/dry/metal/plastic` bin semantics.
