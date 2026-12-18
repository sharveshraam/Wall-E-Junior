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

## 5) Confirmed hardware wiring safety (before test)

- Four HC-SR04 ECHO signals are commonly 5 V: level-shift/divide each to <=3.3 V before the S3; do not connect raw ECHO.
- Verify RCWL OUT voltage and supply before connecting its motion-trigger input.
- Verify OLED controller and supply/logic compatibility before enabling its display backend.
- Servos and motors need appropriately rated separate supplies and common-ground review; the Arduino UNO owns motor control.
- Keep `WEJ_DEBUG_NO_ACTUATION=1` and `WEJ_ENABLE_ACTUATION=0` until the complete assembly has been validated.
- Camera UART mapping on S3 is RX17/TX18; cross to actual CAM TX/RX after verifying CAM-side pin availability. Do not infer CAM pins.

## 6) First hardware bring-up order

1. Build/flash ESP32-S3 firmware with actuation disabled.
2. Confirm diagnostic logs, PSRAM, model init and known-image self-test.
3. Verify board pin exposure and safe levels before connecting mapped peripherals.
4. Bring up ESP32-CAM capture separately and verify its actual board/sensor.
5. Cross UART endpoints (S3 TX18 -> CAM RX, CAM TX -> S3 RX17) and test a frame transfer.
6. Run end-to-end camera-frame inference on the S3; category output must be AI-only.
7. Verify RCWL as a motion trigger and HC-SR04s as fill sensors only.
8. Validate Pan/Tilt power, mechanical limits and position feedback.
9. Integrate the existing S3 GPIO40 -> UNO D7 request with the real UNO motor controller; do not implement motor control on the S3.
10. Enable servo routing only after the full safety review passes.
