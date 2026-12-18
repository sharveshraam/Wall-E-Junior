# ESP32-S3 Master Brain firmware

This directory contains the state-machine-based Master Brain, a local TFLite Micro model path, an S3-side UART camera receiver, a 1.6-inch I2C OLED subsystem (driver + screens + UI task) wired into the Master Brain, and four HC-SR04-style ultrasonic interfaces. **It is not ready to operate hardware**: GPIOs remain intentionally unassigned, the OLED controller/resolution and the sensor wiring are not confirmed, matching ESP32-CAM sender firmware is absent, and servo position feedback is unavailable. The ESP-IDF app fails closed at startup while required configuration is incomplete; it does not run demo predictions or fake sorting.

## Repository inspection findings

- Existing model taxonomy/order, verified from `AI_TRAINING/config.py`, `AI_TRAINING/reports/labels.txt`, and `model_meta.json`: `wet`, `dry`, `metal`, `plastic` (indices 0–3), 96×96 RGB input, MobileNetV1 normalization, confidence threshold 0.60.
- The copied INT8 `.tflite`, embedded C array, labels, metadata, and known-image fixture are tracked under `model/`. Their SHA-256 / byte parity and host TFLM inference were checked in this session. No camera-board firmware, `sdkconfig`, or mechanical simulation file is present.
- `camera.*` now provides an S3 UART1 receiver, bounded packet parsing, sequence validation, RGB565/RGB888 frame reassembly, per-chunk ACK/NACK, timeouts, and cleanup. The matching ESP32-CAM sender is still absent, so end-to-end camera capture is not established.
- The requested mechanical reference angles are now centralized in `config/servo_config.h`. They match the supplied specification; a mechanical simulation was not found in the repository. The simulation's 220°/s is not used as a physical speed guarantee.
- ESP-IDF is not installed in this environment (`idf.py` unavailable). The project wrapper targets ESP32-S3 but has not been built by ESP-IDF.

## Application architecture

- `main/master_controller.*`: startup interlock and explicit state machine. Startup requires every dependency callback; busy states never poll/queue another trigger. Cycle errors are separate from low-confidence results.
- `main/trigger_controller.*`: debounced motion edge, trigger lock, stable-low plus quiet-time rearm. RCWL-0516 indicates motion only; it is not a removal/presence detector.
- `main/servo_controller.*`: dual LEDC PWM command implementation for ESP-IDF, behind explicit `WEJ_ENABLE_ACTUATION` / `WEJ_DEBUG_NO_ACTUATION` gates and configured pins. The state machine requires a separate position-confirmation callback after settling; the included MG90S adapter returns unavailable because no position feedback is defined. Consequently real hardware cannot enter standby or report a successful sort until a suitable feedback/confirmation mechanism is provided.
- `main/ultrasonic_controller.*` and `ultrasonic_driver.*`: median filter, bounded HC-SR04 pulse measurements, and configurable distance-to-fill conversion for four independently wired bins. The master requests the sweep only after homing; failed sensors remain unavailable. Echo inputs require external 5 V-to-3.3 V level shifting where applicable.
- `main/oled_display.*`: panel driver for the 1.6-inch I2C OLED — selectable SSD1306 128x64 / SH1106 128x64 / SH1107 128x128 profiles, 5x7 font, GDDRAM framebuffer with per-page dirty bits, status/error reporting, injectable transport for host tests. Interface and address are confirmed from owner photos; controller and resolution are not.
- `main/oled_ui.*`: five screens (startup checklist, dashboard, classification, operation, error/recovery) rendered from real Master Brain telemetry, plus the 100 ms UI task on core 1 that owns all panel writes. The display is optional: it never blocks startup, inference or sorting.
- `tests/run_host_tests.sh` / `tests/build_app_sources_host_check.sh`: host test suite (9 passing suites, 4 of them OLED) and a compile check of every ESP-IDF-only source.
- `main/camera_protocol.*`, `camera.*`, `ai_classifier.*`, `ai_inference.*`, `image_processing.*`: S3 camera receiver, local TFLM inference, and RGB preprocessing. Host TFLM inference is proven; board runtime and camera sender interoperability are not.
- `config/master_config.h`, `gpio_config.h`, `servo_config.h`, `model_config.h`, `display_config.h`: operational timing, thresholds, pin placeholders, angles, model contract, and the OLED panel profile/address/task settings.

## Model-class to destination mapping

The four existing output labels/order are preserved: `wet`, `dry`, `metal`, `plastic`. Dataset provenance shows RealWaste Food Organics→`wet` and Cardboard/Paper→`dry` are weak proxies (not ground-truth moisture labels); TrashBusters has no `wet` source class and maps cardboard/paper→`dry`, glass/metal→`metal`, plastic→`plastic`. Therefore `dry` is not treated as synonymous with the physical Paper/Other destination: high-confidence `dry` results currently fail closed as unmapped, with no servo motion. `plastic → Dry/Plastic` and `metal → Metal` are the current routes; `wet → Wet/Organic` follows the source mapping but remains limited by weak RealWaste labels. The existing valid low-confidence fallback policy still routes below-threshold model results to Paper/Other; this is distinct from a `dry` class mapping, and should be revisited before hardware use. Communication, capture, invalid-image, model, inference, or malformed-result failures never route to a bin.

## Servo and bin configuration

| State/destination | Pan | Tilt |
|---|---:|---:|
| Rest | 45° | 90° |
| Wet / Organic | 45° | 150° |
| Dry / Plastic | 135° | 150° |
| Metal | 45° | 30° |
| Paper / Other | 135° | 30° |

Movement order is pan → pan settle → tilt → release hold → tilt rest → tilt settle → pan rest → pan settle → post-sort four-bin ultrasonic attempt. Defaults are conservative configurable delays, not calibrated motor speeds. Fill warning defaults to 80%; empty/full sensor distances require calibration.

## GPIO and electrical safety

All GPIO names are centralized in `config/gpio_config.h` and are deliberately `-1` (unassigned). The repository identifies an ESP32-S3-N16R8 module but not its carrier/breakout schematic or exposed header mapping, so no provisional GPIO map is claimed. Before assigning pins, verify strapping pins, native USB/UART use, flash/PSRAM reservations, GPIO capability, PWM/I2C/UART conflicts, and exposed headers against the exact board schematic. Connect RCWL output only after voltage verification. Typical HC-SR04 Echo is 5 V: level-shift/divide it to a safe <=3.3 V before GPIO. Use a separate appropriately rated servo supply and common ground; never power servos from GPIO. Physical wiring is not verified. Servo PWM acceptance is not proof of linkage movement; this MG90S adapter has no position feedback, and confirmation returns false.

## UART camera protocol integration still required

The framing uses sync `AA 55`, protocol version, type, 16-bit sequence, payload length, flags, XOR header check, payload, and CRC-16/CCITT-FALSE. The S3 receiver sends `CAPTURE_REQ`; it expects `FRAME_META` followed by indexed `FRAME_CHUNK` packets and sends per-chunk ACK/NACK. The response sequence must match the request; invalid metadata, size, format, order, and timeouts fail capture without classification. The receiver supports RGB565 and RGB888 only; the ESP32-CAM sender must resize/encode to <=524x524 and send raw RGB data in chunks <=1020 bytes. No sender implementation or interoperability test is present. AI inference is local to the S3 and must not be replaced by a camera-side guessed result.

## Host validation

```sh
g++ -std=c++17 -Wall -Wextra -Werror -pedantic \
  ESP32_FIRMWARE/tests/test_master_controller.cpp \
  ESP32_FIRMWARE/main/master_controller.cpp \
  ESP32_FIRMWARE/main/trigger_controller.cpp \
  ESP32_FIRMWARE/main/ultrasonic_controller.cpp \
  -o /tmp/test_master && /tmp/test_master

g++ -std=c++17 -Wall -Wextra -Werror -pedantic \
  ESP32_FIRMWARE/tests/test_ultrasonic_controller.cpp \
  ESP32_FIRMWARE/main/ultrasonic_controller.cpp \
  -o /tmp/test_ultrasonic && /tmp/test_ultrasonic
```

These tests use fake operations and validate the application logic only. They are not a simulation of the physical mechanism and are not hardware validation.

The separate preprocessing fixture and actual TFLM model can be checked with:

```sh
# Exact TFLM source archive required at TFLM (downloaded from Espressif v1.4.4)
TFLM=/path/to/esp-tflite-micro OUT=/tmp/wej_model_test \
  bash ESP32_FIRMWARE/tests/build_tflm_host.sh
```

This host test initializes the embedded model, allocates its tensor arena, runs the committed known-image INT8 input, and compares all four outputs to the fixture. It does not test ESP-IDF integration or board performance. Preprocessing parity is independently run using `test_preprocessing_parity.cpp` and the committed RGB/quantized fixture; observed 196/27,648 values differed by at most 2 LSB and passed the fixture tolerance.
