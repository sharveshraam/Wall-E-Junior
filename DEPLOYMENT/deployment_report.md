# Deployment Report (placeholder)

No model export has been run in this environment yet.

Generate the real report with:

```powershell
python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras
```

This will produce:
- `AI_TRAINING/models/deployment_report.md` (detailed)
- `DEPLOYMENT/model_artifacts/` (copied artifacts)
- `ESP32_FIRMWARE/model/` (C array + labels + metadata copy)

The real report must include:
- model size (float + int8)
- quantization params
- input/output tensor details
- representative-dataset comparison
- memory feasibility notes for the confirmed ESP32-S3 board
