# Troubleshooting

## Python / install

### `python` not found (Windows)
- Install Python 3.10/3.11 from python.org
- Or use `py -3.11` launcher

### venv activation blocked (PowerShell)
```powershell
Set-ExecutionPolicy -ExecutionPolicy RemoteSigned -Scope CurrentUser
.\.venv\Scripts\Activate.ps1
```

### `No module named PIL` / `tensorflow` / etc.
Activate venv and install requirements:
```powershell
.\.venv\Scripts\Activate.ps1
pip install -r AI_TRAINING/requirements.txt
```

## Dataset

### "No valid images found for class(es)..."
- put images under `AI_TRAINING/dataset/raw/<class>/`
- classes must be: `wet`, `dry`, `metal`, `plastic`
- run `python AI_TRAINING/dataset_loader.py --report-only` to see what was detected

### Corrupt image reported
- remove/replace the file
- re-run `dataset_loader.py --report-only`

### Near-duplicate warnings
- review the pairs
- remove duplicates or ensure same-object photos do not leak across splits

## Training

### GPU not detected
- not fatal; CPU works
- check:
```powershell
python -c "import tensorflow as tf; print(tf.config.list_physical_devices('GPU'))"
```

### Training accuracy is high but real-world fails
- likely small/non-diverse dataset or leakage
- collect more real images
- keep test set genuinely unseen

## Export

### INT8 export fails
- ensure representative images exist (processed/train)
- check TensorFlow version
- float TFLite may still be produced for reference

## Firmware

### Camera not working
- board/camera type/pins are not confirmed yet
- do not assume AI-Thinker ESP32-CAM board is directly pluggable as an ESP32-S3 camera peripheral

### Sensor readings unstable
- calibrate dry/slightly wet/wet plate readings
- keep electronics dry
- use 3.3V supply for ADC safety
- treat sensor as plate-wetness evidence only
