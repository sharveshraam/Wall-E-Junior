# Flash / Deployment Instructions (SKELETON)

This project is **not yet hardware-validated** on a specific ESP32-S3 board.

## Before flashing

Confirm:
- exact ESP32-S3 board + flash + PSRAM
- exact camera module/wiring
- raindrop sensor pin + calibration
- servo pins/power/angles (actuation remains disabled)

## Model artifacts

After running:

```powershell
python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras
```

Artifacts are written to:
- `AI_TRAINING/models/`
- `DEPLOYMENT/model_artifacts/`
- `ESP32_FIRMWARE/model/` (convenience copy)

## Firmware status

Current firmware is an architecture skeleton:
- decision logic is implemented and host-tested
- camera/AI runtime/sensor/servo hardware integration are stubs
- no pin assumptions

## Safe bring-up order

1. Compile firmware skeleton (host test already passes for decision logic)
2. Integrate ESP-IDF + board config
3. Integrate TFLite Micro and confirm tensor arena
4. Run inference on a static test input
5. Add camera capture
6. Add raindrop sensor calibration mode
7. Add servo commands (no physical actuation)
8. Enable actuation only after mechanical/electrical verification

## Do not claim

- no "works on ESP32-S3" claim until flashed and measured on real board
- no real-world accuracy claim from synthetic smoke tests
