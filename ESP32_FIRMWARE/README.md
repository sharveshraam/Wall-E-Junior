# ESP32-S3 Firmware

Firmware for Wall-E Junior (ESP32-S3-N16R8 target).

## Status

- ✅ Classification/decision logic implemented + host-tested (camera + raindrop + inductive, safe UNKNOWN defaults)
- ✅ Camera transfer protocol implemented + host-tested (CRC16 framed packets, chunk/meta/ack)
- ✅ Image preprocessing implemented + host-tested (RGB565->RGB888, bilinear resize, int8 quantization)
- ✅ TFLite Micro inference code implemented for ESP-IDF (`ai_inference.cpp`, real TFLM path when headers+model present)
- ✅ Actuation disabled by default (`WEJ_DEBUG_NO_ACTUATION=1`, `WEJ_ENABLE_ACTUATION=0`)
- ⚠️ Camera capture driver integration: stub (depends on actual sensor/board)
- ⚠️ Raindrop/inductive ADC/GPIO wiring: stubs (pins/levels not confirmed)
- ⚠️ Servo PWM control: stub
- ⚠️ Not built/flashed on real ESP32-S3 in this environment

## Host tests

```bash
g++ -std=c++17 -Wall -Wextra -pedantic -I. \
  ESP32_FIRMWARE/tests/test_classification_logic.cpp \
  ESP32_FIRMWARE/main/classification_logic.cpp \
  -o /tmp/test_classification_logic && /tmp/test_classification_logic

g++ -std=c++17 -Wall -Wextra -pedantic -I. \
  ESP32_FIRMWARE/tests/test_camera_protocol.cpp \
  ESP32_FIRMWARE/main/camera_protocol.cpp \
  -o /tmp/test_camera_protocol && /tmp/test_camera_protocol

g++ -std=c++17 -Wall -Wextra -pedantic -I. \
  ESP32_FIRMWARE/tests/test_image_processing.cpp \
  ESP32_FIRMWARE/main/image_processing.cpp \
  -o /tmp/test_image_processing && /tmp/test_image_processing
```

## Safety

- No 5V to ESP32-S3 GPIO/ADC.
- Inductive LJ12A3 NPN output must be level-verified before GPIO connection.
- Keep actuation disabled until hardware is validated.
