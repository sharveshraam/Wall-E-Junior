# ESP32-S3 Master Brain firmware

This ESP32-S3 owns camera-frame reception, local TFLite Micro inference, category routing, the two-axis Pan/Tilt sorter controller, RCWL motion triggering, four partition-fill channels, the OLED interface, and the existing gated movement-request pulse to the Arduino UNO. The UNO—not the S3—owns motor control. The repository contains a portable UNO receiver adapter, not its full motor-control sketch.

The deployed model and its four output labels are preserved: `wet`, `dry`, `metal`, `plastic`. All waste-category decisions use only camera-derived model class and confidence. RCWL is only a motion trigger; the four HC-SR04 sensors are only for partition-fill monitoring. No raindrop, moisture, inductive, or other sensor can override classification. Glass follows the existing dataset/category policy into the Metal route; it is not a fifth model output. `dry` remains intentionally unmapped to a destination pending explicit product-policy approval.

## Confirmed ESP32-S3 pin map

| Function | GPIO |
|---|---:|
| Pan servo | 5 |
| Tilt servo | 6 |
| RCWL-0516 OUT | 7 |
| OLED SDA / SCL | 8 / 9 |
| HC-SR04 1 TRIG / ECHO | 10 / 11 |
| HC-SR04 2 TRIG / ECHO | 12 / 13 |
| HC-SR04 3 TRIG / ECHO | 14 / 15 |
| HC-SR04 4 TRIG / ECHO | 16 / 21 |
| Camera link | Wi-Fi/TCP; no S3 GPIO pins |

`WEJ_GPIO_ROVER_MOVE_REQUEST` remains GPIO40 because it is the existing S3-to-UNO request signal; GPIO40 → UNO D7 is not a motor output. The UNO controls the motor driver. GPIO40 shares the optional JTAG group and must be checked against the actual carrier/debug configuration. The listed mapping is unique and avoids the ESP32-S3 strapping, native USB GPIO19/20, and typical flash/PSRAM-reserved pin range; verify carrier routing before wiring.

The camera link is a direct 2.4 GHz Wi-Fi/TCP connection: the S3 hosts the WPA2 SoftAP at `192.168.4.1`, and the ESP32-CAM joins as a station and connects to TCP port `3333`. Both builds share `CAMERA_LINK_PROTOCOL/wifi_config.h`; keep its SSID/password/channel settings in sync and replace the development password before deployment. UART0 remains available for local monitor/programming; it is no longer the inter-board image transport.

## Safe peripheral initialization mode

Current defaults in `config/board_config.h` set `WEJ_AI_DIAGNOSTIC_MODE=0` and `WEJ_SAFE_PERIPHERAL_INIT_MODE=1`. Startup initializes the existing model/classifier and known-image self-test, configures RCWL GPIO7 as input, starts the S3 Wi-Fi SoftAP/TCP listener, prepares all four HC-SR04 TRIG/ECHO GPIO pairs with TRIG held LOW, and reports each peripheral. An RCWL rising edge requests one raw RGB565 frame over Wi-Fi/TCP and runs S3-side inference. HC-SR04 measurements remain hard-locked by `WEJ_ULTRASONIC_MEASUREMENTS_ENABLED=0`. OLED initialization is attempted only if a verified backend exists; the controller remains unidentified, so it currently reports unavailable without issuing panel commands.

This safe monitor path does not start the normal controller, servo outputs, rover movement requests, or motor control. It logs camera/transfer and classifier outcomes to the S3 console. `WEJ_DEBUG_NO_ACTUATION=1` and `WEJ_ENABLE_ACTUATION=0` remain unchanged; GPIO40 is held LOW and never raised. Servo and rover-control code remains in place for a later validated normal-controller transition; motor control remains assigned to the Arduino UNO.

## Main components

- `main/camera.*`, `camera_protocol.*`, `wifi_transport.*`: Wi-Fi/TCP server on the S3 SoftAP, preserving the existing bounded RGB565 image protocol with chunk ACKs and CRC. No physical link test is claimed.
- `main/ai_classifier.*`, `ai_inference.*`, `image_processing.*`, `classification_logic.*`: RGB image preprocessing, preserved embedded INT8 model, and AI-only confidence/category decisions. No peripheral sensor state is present in the classification API.
- `main/master_controller.*`, `trigger_controller.*`: single-cycle state machine and debounced RCWL motion trigger. RCWL never influences category.
- `main/servo_controller.*`: exactly two Pan/Tilt axes behind explicit actuation gates. MG90S position feedback is unavailable; PWM acceptance is not position confirmation.
- `main/ultrasonic_controller.*`, `ultrasonic_driver.*`: four independent HC-SR04 partition-fill channels. Safe startup only configures GPIOs with TRIG LOW; measurement calls remain compile-time locked until wiring and ECHO voltage compatibility are verified. These readings never classify waste.
- `main/oled_display.*`, `config/display_config.h`: one optional I²C display at SDA 8/SCL 9. The backend stays disabled until controller, resolution, selected address, supply and logic limits are verified.
- `main/rover_request_signal.*`: existing active-HIGH 250 ms event request (GPIO40 → UNO D7), LOW outside the pulse. It is not a motor-control signal; the UNO owns the motor controller.

## Classification and destination policy

Model output order remains `wet`, `dry`, `metal`, `plastic` (indices 0–3). Accepted decisions require the existing confidence threshold (`WEJ_CONFIDENCE_THRESHOLD`). Inference errors, malformed outputs and low confidence fail closed. The classifier has no RCWL, fill-sensor, moisture or inductive input.

Current established destinations are `wet → Wet/Organic`, `plastic → Dry/Plastic`, and `metal → Metal`. Existing dataset mapping groups Glass with Metal, so visually classified Glass follows the Metal route; there is no separate Glass output label. `dry` does not become Paper/Other by assumption and remains unmapped. Sensor state cannot alter any of these results.

## Electrical and mechanical safety

- HC-SR04 ECHO is typically 5 V. Use a properly sized, verified level shifter/divider to <=3.3 V at every S3 ECHO input; never connect a typical raw 5 V ECHO directly.
- Confirm RCWL output voltage and supply requirements before connection.
- Do not power servos or UNO motors from ESP32 GPIO or board logic rails. Review dedicated supplies, current, grounding, fuse/emergency isolation and decoupling.
- Confirm the OLED controller and electrical limits before selecting a driver/backend.
- Verify exact S3 carrier/module routing. GPIO40 may conflict with active JTAG. Assigned pins have not been physically measured.
- Keep both safe actuation macros unchanged. Add and validate servo position feedback and mechanical stops before any actuation review.

## Host verification

From the repository root:

```sh
bash ESP32_FIRMWARE/tests/run_rover_request_host_tests.sh
bash ESP32_FIRMWARE/tests/run_camera_host_tests.sh
```

The first script covers rover-request pulse, portable UNO receiver, Master Brain state machine, diagnostic sequencing, four-channel ultrasonic logic, AI-only classification, and static GPIO mapping/conflicts. The second covers camera protocol and simulated transfer. These are software-only tests, not ESP-IDF builds, Wi-Fi/TCP connectivity tests, carrier pin checks, physical sensor tests, servo tests or motor tests.

The preprocessing/TFLM host test is separate and requires the pinned external Espressif TFLM source archive; see `tests/build_tflm_host.sh` and `tests/test_preprocessing_parity.cpp`.

## Target builds and remaining hardware checks

With the documented ESP-IDF toolchain installed:

```sh
cd ESP32_FIRMWARE
idf.py set-target esp32s3
idf.py build
```

Before integration, verify the exact S3 carrier and all assigned GPIOs, GPIO40/JTAG coexistence, HC-SR04 ECHO level shifters, RCWL electrical levels, OLED controller/logic, servo power and feedback, shared SoftAP credentials/channel and TCP connectivity, and UNO D7 input compatibility. Integrate the portable request adapter with the real UNO motor state machine. No physical component or full robot test is claimed.
