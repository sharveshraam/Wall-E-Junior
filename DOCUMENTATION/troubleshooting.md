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

### OLED shows nothing
Check the serial log first; the display reports its own state:
- `DISP: NOT CFG` / `panel status: NOT CONFIGURED` — `WEJ_GPIO_OLED_SDA` and
  `WEJ_GPIO_OLED_SCL` are still `-1`, or `WEJ_OLED_PANEL_PROFILE` is
  `WEJ_OLED_PROFILE_UNCONFIRMED`. Set the pins in
  `ESP32_FIRMWARE/config/gpio_config.h` after validating them against your board.
- `panel status: NOT CONNECTED` — no I2C ACK at 0x3C or 0x3D. Check GND, VCC
  (3.3 V), that SDA/SCL are not swapped, and whether the `ADD_SELECT` link sits
  on 0x78 or 0x7A.
- `panel status: BUS ERROR` — the I2C peripheral could not be configured on the
  chosen pins (invalid GPIO number or a pin owned by another peripheral).
- `panel status: DISCONNECTED` — the panel stopped acknowledging mid-run;
  wiring/power is intermittent. The robot keeps running and re-init is retried
  every 10 s.

### OLED image is shifted or garbled
Wrong panel profile. A 2-column horizontal shift means an SH1106 panel is being
driven with the SSD1306 profile: set
`WEJ_OLED_PANEL_PROFILE WEJ_OLED_PROFILE_SH1106_128X64`. Only the top half of
the screen in use means a 128x128 panel (SH1107 profile). If it stays dark or
shows noise on any profile, the controller may be an SSD1327 greyscale part,
which this 1-bit driver does not support — confirm the panel model first. See
[`oled_display.md`](oled_display.md).

### Not all rows appear
The layout is 8 rows x 21 columns for a 64 px panel. If fewer rows appear, the
configured profile's height is wrong (or the panel is a 128x128 part using the
128x64 profile). Confirm the resolution, then set the matching profile.
