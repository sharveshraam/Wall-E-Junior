# WALL-E Junior Master Brain architecture

## Scope and verification boundary

The ESP32-S3 firmware has a C++/ESP-IDF project scaffold, Master Brain state machine, embedded INT8 TFLite Micro inference, RGB image preprocessing, S3-side UART camera receiver, OLED UI hook with the panel-specific backend disabled pending module identification, and four HC-SR04-style partition ultrasonic interfaces. The safe-default AI diagnostic mode checks PSRAM, initializes the model, runs its classifier self-test, and reports peripherals without starting normal control. The source branch containing the model was read and its files were selectively copied; that source branch was not modified.

Host verification: preprocessing parity passes within 2 LSB; the camera protocol and simulated frame transfer tests pass; classification policy, image-processing, Master Brain, ultrasonic-filter, and OLED safe-default tests pass. This run did not build or execute TFLM itself, and did not compare embedded C-array bytes against the `.tflite`; those checks remain pending. No ESP-IDF target build or physical-board validation is claimed.

The exact ESP32-S3-N16R8 carrier pinout is unknown. GPIO40 is the owner-specified rover-request output; all other S3 peripheral GPIOs, including all four ultrasonic TRIG/ECHO pairs, remain `-1`. The ESP32-CAM sender project exists, but is not ESP-IDF-built or hardware-verified; its candidate DVP profile is explicitly unverified and its UART pins remain `-1`. The user-provided OLED is nominally 1.6 inches and its header is marked GND/VCC/SCL/SDA; controller, resolution, voltage, selected address, and GPIO wiring are unverified. The legacy SSD1306 command path is disabled and OLED failure is optional. Servo position feedback is unavailable; PWM acceptance is not proof of mechanical movement. Required core hardware remains fail-closed at startup.

## Runtime state machine

`main/master_controller.*` drives a single tick-driven task through:

1. **Startup** — initialize model and required hardware; issue rest commands and require rest-position confirmation. The MG90S adapter cannot confirm position, so standby remains prohibited.
2. **Standby** — poll a debounced RCWL-0516 active edge.
3. **Object settle** — lock out triggers and wait the configured settling interval.
4. **Capture/classify** — camera capture, image validation/preprocessing, and local inference; transport, capture, invalid-image, model, inference, and malformed-result failures remain distinct and never become low-confidence predictions.
5. **Route** — only known mapped classes above the confidence threshold route; `dry` is deliberately unmapped to a physical destination pending confirmation. Low-confidence/UNKNOWN output inhibits sorting and never defaults to Paper/Other.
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

A model output called `dry` is not itself the Paper/Other destination. High-confidence `dry` is currently rejected as unmapped and does not actuate. The existing `plastic → Dry/Plastic`, `metal → Metal`, and `wet → Wet/Organic` routes follow the current application policy, with the above source-label caveat for `wet`. The approved policy now lets a *reliable* raindrop reading override only Wet/Dry; Metal (including the existing dataset's glass-to-metal grouping) and Plastic ignore moisture. Wet/Dry is UNKNOWN if raindrop evidence is unavailable because the checked-in driver is still a hardware/calibration stub. Low-confidence/UNKNOWN results fail closed without actuation; inference and communication failures likewise never route to a bin. No severe-contamination detector is implemented.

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

`ESP32_FIRMWARE/config/gpio_config.h` centralizes S3 peripheral pins. GPIO40 is the owner-specified rover-request output; pan/tilt servos, RCWL, camera UART, OLED and all four HC-SR04 TRIG/ECHO pairs remain `-1` pending the exact carrier schematic. No other S3 pin map is guessed. Resolve pins against the exact board, including strapping, native USB, UART, flash/PSRAM, PWM/LEDC, I2C, and exposed headers. The four HC-SR04 units are in the recorded inventory; only channels with configured, connected pairs and valid readings count. No ultrasonic driver is initialized in AI diagnostic mode. Typical HC-SR04 Echo is 5 V and must be level-shifted/divided to <=3.3 V. Servo power needs a separate appropriately rated supply and common ground. No wiring has been verified.

## Partition-full notification and rover request

Fill sensing is performed in the existing post-sort sweep only; the sensors are not continuously monitored. Any one configured channel with three consecutive valid readings <=1 cm raises the shared latched `PARTITION_FULL` event. The event sends exactly `Full` via the display callback and requests the GPIO40 active-HIGH 250 ms pulse through the existing safe-gated adapter. The OLED backend is disabled pending panel/electrical verification, so callback state is host-tested but physical rendering is not. The event stays latched to prevent duplicate requests until every partition in that event has three consecutive valid samples within 22–24 cm. The Arduino D7 code is a portable edge/re-arm adapter only; the repository has no Arduino movement state machine to invoke. GPIO40 starts LOW and movement actuation is disabled by the checked-in build flags.

## Camera transport

The S3-side UART1 receiver uses `camera_protocol.*`: `AA 55` framing, version/type/sequence, header check, CRC-16/CCITT-FALSE, bounded RGB565/RGB888 frame metadata/chunks, per-chunk ACK/NACK, and timeouts. It rejects mismatched sequences, malformed metadata, inconsistent dimensions/formats, bad chunk order/length, and incomplete frames. The camera must provide raw RGB data (RGB565 or RGB888) no larger than 524×524 within the frame limit. A corresponding ESP32-CAM sender is now present and a host simulated transfer passes, but neither endpoint has been ESP-IDF-built and no UART/camera hardware test has run; camera capture is therefore not operationally verified. Inference remains local to the S3.

## Build and tests

ESP-IDF CMake configuration and the `espressif/esp-tflite-micro` dependency are present. `idf.py` is not available here, so no ESP-IDF build is claimed. Host software tests and TFLM model validation are documented in `ESP32_FIRMWARE/README.md`; they are not physical-hardware or mechanism tests.
