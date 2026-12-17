# Deployment Guide — ESP32-S3 (Wall-E Junior)

## Target

- **MCU:** ESP32-S3-N16R8 (16 MB flash, 8 MB PSRAM) — confirmed
- **AI inference:** local on ESP32-S3 (no internet)
- **Camera:** separate ESP32-CAM (RHYX M21-45 marking; exact sensor unverified) — image transfer to ESP32-S3 required
- **Model:** INT8 TFLite Micro (fully quantized)

## 1) Export the model (laptop)

After training:

```powershell
python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras
```

This produces:
- `AI_TRAINING/models/wall_e_junior_float32.tflite` (reference)
- `AI_TRAINING/models/wall_e_junior_int8.tflite` (for MCU)
- `AI_TRAINING/models/model_data.cc` / `model_data.h` (C array for firmware)
- `AI_TRAINING/models/labels.h`
- `AI_TRAINING/models/model_meta.json`
- `AI_TRAINING/models/deployment_report.md`

Copies are also placed in:
- `DEPLOYMENT/model_artifacts/`
- `ESP32_FIRMWARE/model/` (convenience copy)

## 2) Model replacement process (future retraining)

When you collect new data and retrain, you do **not** need to rewrite firmware logic.

1. Retrain and export: `python AI_TRAINING/export_model.py --model AI_TRAINING/models/best_model.keras`
2. Copy these files into `ESP32_FIRMWARE/model/`:
   - `model_data.cc`
   - `model_data.h`
   - `labels.h` (only if class names/order changed — should not change)
3. Confirm `ESP32_FIRMWARE/config/model_config.h` matches export metadata:
   - input size (96x96x3)
   - class count/order (`wet,dry,metal,plastic`)
   - normalization/quantization expectations
4. Rebuild and flash firmware.

If the model input shape or class count changes, update `model_config.h` and re-test the decision logic.

## 3) ESP32-S3 inference integration (firmware)

The real inference code is in `ESP32_FIRMWARE/main/ai_inference.cpp`.
It compiles for ESP-IDF when `esp-tflite-micro` is available and `model_data.h` is present.

Required ESP-IDF components:
- `esp-tflite-micro` (TensorFlow Lite Micro)
- `esp-nn` (optimized kernels, used by esp-tflite-micro)

### What the firmware does

- loads embedded INT8 model (`g_wall_e_junior_model`)
- allocates tensor arena
- validates input/output tensor shape and type
- runs inference
- dequantizes output to probabilities
- applies confidence threshold / UNKNOWN
- logs inference time and arena usage

### Memory notes (ESP32-S3 N16R8)

- 16 MB flash: plenty for model + firmware
- 8 MB PSRAM: available; use for tensor arena / camera buffers when needed
- Do **not** assume fit without measuring. The firmware prints:
  - `arena used / arena size`
  - input/output tensor details
  - inference time

If the model does not fit:
- reduce input size (e.g. 96x96 -> 64x64) and retrain
- use `tiny_cnn` fallback
- keep camera buffer strategy minimal (single frame, no double buffer)

## 4) Camera communication (separate ESP32-CAM -> ESP32-S3)

The ESP32-CAM is a separate MCU. ESP32-S3 performs AI inference.

Recommended bring-up (practical):
- **UART** link (simple, deterministic, no Wi-Fi dependency) for first working demo
- ESP32-CAM captures frame, resizes/converts to required format, sends framed packets
- ESP32-S3 receives, verifies CRC, reconstructs frame, preprocesses, runs inference

Alternatives considered:
- **Wi-Fi (TCP/UDP/HTTP):** flexible but adds stack complexity, latency jitter, power use; useful later.
- **SPI:** fast, but wiring/protocol complexity higher for this stage.

Protocol implemented in firmware: `ESP32_FIRMWARE/main/camera_protocol.*`
- sync bytes + header + payload + CRC16
- frame meta + chunk transfer
- NACK/retry capable
- host-side tests: `ESP32_FIRMWARE/tests/test_camera_protocol.cpp`

### Camera format

- Do not assume JPEG is available (sensor identity unverified: RHYX M21-45 marking).
- Prefer capturing/resizing on ESP32-CAM and sending RGB565 or grayscale chunks.
- Firmware includes host-tested RGB565->RGB888->int8 preprocessing (`image_processing.*`).

## 5) Sensor wiring safety (before hardware test)

- Raindrop sensor AO to ESP32-S3 ADC: **3.3V only**.
- Inductive proximity sensor (LJ12A3 NPN): **do not connect NPN output directly to ESP32 GPIO** without confirming voltage/level shifting. Use proper interface (optocoupler/divider/transistor stage) per datasheet.
- Servos/Motors: separate power, common ground, adequate current.
- Keep `WEJ_DEBUG_NO_ACTUATION=1` and `WEJ_ENABLE_ACTUATION=0` until verified.

## 6) First hardware bring-up order

1. Build/flash ESP32-S3 firmware (no actuation)
2. Confirm serial logs + model init + arena usage
3. Run inference on a built-in/static test frame
4. Bring up ESP32-CAM capture separately
5. Transfer one frame over UART using protocol
6. Run end-to-end inference on received frame
7. Add raindrop sensor calibration
8. Add inductive sensor (with safe level interface)
9. Enable servo routing only after safe tests pass
