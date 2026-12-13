# ESP32-S3 Firmware (skeleton)

This folder contains the **modular firmware architecture** for Wall-E Junior.

## Status

- ✅ Classification/decision logic implemented and host-tested (`tests/test_classification_logic.cpp`)
- ✅ Safe defaults: UNKNOWN on low confidence, sensor disagreement, or sensor fault
- ✅ Actuation disabled by default
- ⚠️ Camera capture: stub (hardware not confirmed)
- ⚠️ Image preprocessing on-device: stub
- ⚠️ TFLite Micro inference: stub (model/runtime not wired yet)
- ⚠️ Raindrop sensor ADC/calibration: stub
- ⚠️ Servo PWM control: stub

## Confirm before hardware work

- exact ESP32-S3 board model / flash / PSRAM
- exact camera module type and pin mapping
- raindrop sensor wiring (3.3V ADC-safe) and calibration
- servo model/power/angles

## Host smoke test (decision logic)

From repo root on Linux/macOS (or WSL):

```bash
g++ -std=c++17 -Wall -Wextra -pedantic -I. \
  ESP32_FIRMWARE/tests/test_classification_logic.cpp \
  ESP32_FIRMWARE/main/classification_logic.cpp \
  -o /tmp/test_classification_logic
/tmp/test_classification_logic
```

## Build note

The real firmware build target is ESP-IDF/PlatformIO for ESP32-S3. Pin mappings and the TFLite Micro component must be configured after the board is confirmed.
