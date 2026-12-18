# ESP32-S3 deployment status and bring-up

The firmware project now has an ESP-IDF CMake entry point and contains the trained INT8 model plus host-verified local TFLM inference, but it is **not deployment-ready**. `idf.py` is unavailable here, GPIOs are intentionally unassigned, the matching ESP32-CAM sender is absent, and servo position feedback is unavailable. The app intentionally fails closed rather than running demo inference or claiming physical motion. See [`DOCUMENTATION/AI_MODEL_INTEGRATION_STATUS.md`](../DOCUMENTATION/AI_MODEL_INTEGRATION_STATUS.md) for validation boundaries and remaining blockers.

## Required before building/flashing

1. Install/select the ESP-IDF version and add `idf.py`/`IDF_PATH`. The repository does not specify a verified version.
2. Confirm the exact ESP32-S3-N16R8 carrier board, schematic, flash/PSRAM configuration, and GPIOs. All pin values in `ESP32_FIRMWARE/config/gpio_config.h` remain `-1`.
3. Add/verify the ESP-IDF TFLite Micro component and the genuine exported INT8 model artifact plus labels/metadata. The AI pipeline and class ordering were intentionally not modified. Do not substitute generated/sample model data.
4. Implement the ESP32-CAM side and S3 UART driver using the existing framing in `main/camera_protocol.*`; add response sequence checks, bounded image reassembly, ACK/NACK and timeouts.
5. Confirm the OLED **controller and resolution** (interface I2C and address 0x3C/0x3D are already confirmed), set `WEJ_OLED_PANEL_PROFILE`, then assign `WEJ_GPIO_OLED_SDA`/`WEJ_GPIO_OLED_SCL` — see [`../DOCUMENTATION/oled_display.md`](../DOCUMENTATION/oled_display.md).
6. Resolve the requested four-bin ultrasonic count against the existing inventory's three HC-SR04 units; add the fourth sensor and implement timed sampling.
7. Provide servo position/movement confirmation. The included LEDC adapter can issue PWM but has no shaft feedback and the state machine will not enter standby/report success without confirmation.
8. Verify separate servo supply, common ground, HC-SR04 Echo level shifting, camera UART levels, RCWL level, and OLED voltage (3.3 V VCC, no 5 V pull-ups). These are not physically validated.
9. Keep high-confidence `dry` fail-closed unless the product owner explicitly approves a dataset- and destination-validated mapping; current code does not route it to Paper/Other.

## Build commands (once ESP-IDF is installed)

From an ESP-IDF command prompt:

```sh
idf.py -C ESP32_FIRMWARE set-target esp32s3
idf.py -C ESP32_FIRMWARE build
```

No build result is claimed until that command is run with the project's actual ESP-IDF and dependencies. The target wrapper may require the TFLite Micro component dependency to be added once its verified version is selected.

## Current safeguards

- `WEJ_DEBUG_NO_ACTUATION=1` and `WEJ_ENABLE_ACTUATION=0` remain safe defaults.
- GPIOs are unassigned.
- Firmware has no fake probabilities, fake camera capture, or fabricated fill values.
- Missing classification hardware/model keeps the unit out of standby.
- Servo movement is only considered complete after explicit position confirmation; the current adapter does not provide it.
- Do not claim physical sorting, camera, AI, display, fill monitoring, or board validation until measured on the assembled system.
