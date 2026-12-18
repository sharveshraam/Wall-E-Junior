# WALL-E Junior Master Brain architecture

## Scope and verification boundary

The ESP32-S3 firmware has a C++/ESP-IDF project scaffold, Master Brain state machine, embedded INT8 TFLite Micro inference, RGB image preprocessing, S3-side UART camera receiver, a 1.6-inch I2C OLED subsystem (driver + screens + UI task) integrated with the state machine, and four HC-SR04-style ultrasonic interfaces. The source branch containing the model was read and its files were selectively copied; that source branch was not modified.

Host verification in the assigned branch: C-array bytes equal the 307,200-byte `.tflite`; preprocessing parity passed within 2 LSB; a real TFLM v1.4.4 host build initialized the model and ran both the known INT8 input and the full RGB888→preprocess→classifier→TFLM path. Host tensor-arena usage was 105,504 / 786,432 bytes. Protocol, classification, image-processing, Master Brain, and ultrasonic filter host tests pass. This is **not** an ESP-IDF build or physical-board validation.

The exact ESP32-S3-N16R8 carrier pinout is unknown and all GPIO values remain `-1`. The matching ESP32-CAM sender firmware is absent. The OLED interface (4-pin I2C, 0x3C/0x3D) is confirmed from owner photos, but its controller/resolution are not, its two GPIOs are unassigned, and it has not been tested on hardware; sensor wiring has not been checked either. Servo position feedback is unavailable; PWM acceptance is not proof of mechanical movement. The app therefore fails closed at startup.

## Runtime state machine

`main/master_controller.*` drives a single tick-driven task through:

1. **Startup** — initialize model and required hardware; issue rest commands and require rest-position confirmation. The MG90S adapter cannot confirm position, so standby remains prohibited.
2. **Standby** — poll a debounced RCWL-0516 active edge.
3. **Object settle** — lock out triggers and wait the configured settling interval.
4. **Capture/classify** — camera capture, image validation/preprocessing, and local inference; transport, capture, invalid-image, model, inference, and malformed-result failures remain distinct and never become low-confidence predictions.
5. **Route** — known mapped classes route by policy; `dry` is deliberately unmapped to a physical destination pending confirmation. The current valid low-confidence fallback still routes to Paper/Other; it is separate from any direct `dry` class mapping and should be reviewed before hardware use.
6. **Actuate** — pan first, then tilt, with configured settling and feedback confirmation; return tilt then pan to rest. The present feedback adapter returns false, so physical sorting cannot be declared successful.
7. **Post-sort ultrasonic sweep** — only after both rest positions are confirmed; individual unavailable sensors remain unavailable.
8. **Re-arm** — quiet interval plus stable-low trigger input; busy arrivals are ignored, never queued.
9. **Handled error** — stop normal movement, report the failure, and use existing bounded recovery behavior.

## Model classes and dataset mapping

Model output order is `wet`, `dry`, `metal`, `plastic` (indices 0–3), input is 96×96 RGB int8 with the exported quantization, and preprocessing follows the training contract. The labels/order and weights are preserved.

Dataset provenance reviewed in `AI_TRAINING/dataset/DATASET_MAPPING.md`:

- RealWaste Food Organics→`wet` and Cardboard/Paper→`dry` are **weak material proxies**, not ground-truth moisture labels.
- TrashBusters maps cardboard/paper→`dry`, glass/metal→`metal`, and plastic→`plastic`; it supplies no `wet` examples.
- Waste Segregation was excluded because the wet/dry photo licensing condition was not met.

A model output called `dry` is not itself the Paper/Other destination. High-confidence `dry` is currently rejected as unmapped and does not actuate. The existing `plastic → Dry/Plastic`, `metal → Metal`, and `wet → Wet/Organic` routes follow the current application policy, with the above source-label caveat for `wet`. Valid low-confidence results still follow the existing Paper/Other fallback policy; inference and communication failures never use that fallback.

## Mechanism configuration

`config/servo_config.h` is the one source for supplied reference angles:

| Position | Pan | Tilt |
|---|---:|---:|
| Rest | 45° | 90° |
| Wet / Organic | 45° | 150° |
| Dry / Plastic | 135° | 150° |
| Metal | 45° | 30° |
| Paper / Other | 135° | 30° |

Delays in `config/master_config.h` are configurable settling values, not calibrated physical servo speeds. MG90S PWM has no built-in shaft-position telemetry, and `wej_servo_confirm_position()` returns false. A genuine feedback mechanism is required before the state machine can declare successful physical sorting.

## GPIO and electrical plan

`config/gpio_config.h` centralizes required pins, currently `-1`. The repository identifies the ESP32-S3 module but not the exact breakout schematic, so no GPIO map is guessed. Resolve pins against the exact board, including strapping, native USB, UART, flash/PSRAM, PWM/LEDC, I2C, and exposed headers. The firmware defines four fill-sensor interfaces; the recorded inventory previously listed three HC-SR04 sensors, so confirm/procure the fourth. Typical HC-SR04 Echo is 5 V and must be level-shifted/divided to <=3.3 V. Servo power needs a separate appropriately rated supply and common ground. No wiring has been verified.

## Camera transport

The S3-side UART1 receiver uses `camera_protocol.*`: `AA 55` framing, version/type/sequence, header check, CRC-16/CCITT-FALSE, bounded RGB565/RGB888 frame metadata/chunks, per-chunk ACK/NACK, and timeouts. It rejects mismatched sequences, malformed metadata, inconsistent dimensions/formats, bad chunk order/length, and incomplete frames. The camera must provide raw RGB data (RGB565 or RGB888) no larger than 524×524 within the frame limit. The corresponding ESP32-CAM sender and end-to-end link test are missing; camera capture is therefore not operationally verified. Inference remains local to the S3.

## Build and tests

ESP-IDF CMake configuration and the `espressif/esp-tflite-micro` dependency are present. `idf.py` is not available here, so no ESP-IDF build is claimed. Host software tests and TFLM model validation are documented in `ESP32_FIRMWARE/README.md`; they are not physical-hardware or mechanism tests.

## OLED display subsystem

`main/oled_display.*` is a profile-driven 1-bit monochrome I2C driver
(SSD1306 128x64, SH1106 128x64, SH1107 128x128; selected in
`config/display_config.h`). It owns a GDDRAM image, a 5x7 font, and per-page
dirty bits, so an unchanged screen costs no bus traffic.

`main/oled_ui.*` renders five screens (startup checklist, dashboard,
classification, operation, error/recovery) from a `WejUiState` snapshot. The
snapshot is filled from `wej_master_telemetry()` plus the live module status
queries, so the panel shows what the firmware actually did. A dedicated task on
core 1 (100 ms, priority 2) owns panel writes; inference continues on core 0.

The display is optional by construction: its pins are excluded from the
required GPIO map, init failure is a status rather than a fault, and a
disconnect mid-run only sets `DISCONNECTED` and starts a 10 s retry loop.
Details, wiring and limitations: [`oled_display.md`](oled_display.md).
