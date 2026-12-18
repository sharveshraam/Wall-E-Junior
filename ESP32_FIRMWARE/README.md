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
| S3 UART RX / TX to separate ESP32-CAM | 17 / 18 |

`WEJ_GPIO_ROVER_MOVE_REQUEST` remains GPIO40 because it is the existing S3-to-UNO request signal; GPIO40 → UNO D7 is not a motor output. The UNO controls the motor driver. GPIO40 shares the optional JTAG group and must be checked against the actual carrier/debug configuration. The listed mapping is unique and avoids the ESP32-S3 strapping, native USB GPIO19/20, and typical flash/PSRAM-reserved pin range; verify carrier routing before wiring.

UART is crossed: **S3 TX GPIO18 → ESP32-CAM RX**, **ESP32-CAM TX → S3 RX GPIO17**. The CAM-side UART pins remain unassigned because the supplied confirmed map specifies only S3 pins. Do not use candidate CAM GPIOs as though verified. Confirm pin exposure, 3.3 V logic, common ground, cable routing and baud reliability before enabling the link.

## Safe AI diagnostic mode

`config/board_config.h` sets `WEJ_AI_DIAGNOSTIC_MODE=1` by default. ESP-IDF initializes configured PSRAM at boot; diagnostic startup verifies the SPIRAM heap, initializes the existing embedded model, and runs its known-image classifier self-test. It first configures the established UNO request output LOW. Then it reports the camera UART, RCWL, each servo, OLED, and each of the four ultrasonic channels as not initialized in diagnostic mode, and remains in a delay-only loop. It does not start the normal controller, initialize peripheral drivers, or invoke servo/movement operations.

Set `WEJ_AI_DIAGNOSTIC_MODE=0` only to select normal mode. Existing fail-closed startup/interlocks and safe actuation flags are retained. `WEJ_DEBUG_NO_ACTUATION=1`, `WEJ_ENABLE_ACTUATION=0`; servo position confirmation remains unavailable, and physical actuation must not be enabled before complete hardware validation.

## Main components

- `main/camera.*`, `camera_protocol.*`: UART1 camera receiver and bounded image-frame/protocol handling. S3 UART pins are 17/18 as above; ESP32-CAM-side pins and physical link remain to be verified.
- `main/ai_classifier.*`, `ai_inference.*`, `image_processing.*`, `classification_logic.*`: RGB image preprocessing, preserved embedded INT8 model, and AI-only confidence/category decisions. No peripheral sensor state is present in the classification API.
- `main/master_controller.*`, `trigger_controller.*`: single-cycle state machine and debounced RCWL motion trigger. RCWL never influences category.
- `main/servo_controller.*`: exactly two Pan/Tilt axes behind explicit actuation gates. MG90S position feedback is unavailable; PWM acceptance is not position confirmation.
- `main/ultrasonic_controller.*`, `ultrasonic_driver.*`: four independent HC-SR04 partition-fill channels. Sampling is limited to the existing post-sort sweep; these readings never classify waste.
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

The first script covers rover-request pulse, portable UNO receiver, Master Brain state machine, diagnostic sequencing, four-channel ultrasonic logic, AI-only classification, and static GPIO mapping/conflicts. The second covers camera protocol and simulated transfer. These are software-only tests, not ESP-IDF builds, carrier pin checks, camera UART tests, physical sensor tests, servo tests or motor tests.

The preprocessing/TFLM host test is separate and requires the pinned external Espressif TFLM source archive; see `tests/build_tflm_host.sh` and `tests/test_preprocessing_parity.cpp`.

## Target builds and remaining hardware checks

With the documented ESP-IDF toolchain installed:

```sh
cd ESP32_FIRMWARE
idf.py set-target esp32s3
idf.py build
```

Before integration, verify the exact S3 carrier and all assigned GPIOs, GPIO40/JTAG coexistence, HC-SR04 ECHO level shifters, RCWL electrical levels, OLED controller/logic, servo power and feedback, crossed 3.3 V UART with actual ESP32-CAM pins, and UNO D7 input compatibility. Integrate the portable request adapter with the real UNO motor state machine. No physical component or full robot test is claimed.
