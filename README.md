# Wall-E Junior — project handoff

Wall-E Junior is a camera-and-edge-AI waste sorter. The repository contains firmware for one ESP32-S3 Master Brain, one separate ESP32-CAM image sender, and a portable Arduino UNO movement-request receiver adapter. The UNO owns motor control; the S3 sends only the already-defined movement-request signal and does not drive motor-controller GPIOs. **The system is not physically validated or ready for actuation.**

## Confirmed hardware and roles

| Hardware | Quantity | Role / status |
|---|---:|---|
| ESP32-S3 | 1 | Camera-frame receiver, local AI inference, classification/sort decisions, Pan/Tilt control, RCWL motion trigger, four partition sensors and OLED interface. |
| Separate ESP32-CAM | 1 | Captures/transfers image frames; does not classify waste. Its board/sensor profile and UART-side GPIOs still need physical verification. |
| Arduino UNO | 1 | Owns motor control. Existing S3 movement-request interface is GPIO40 → UNO D7; it is a request input, not a motor output. The repository contains only the portable receiver adapter, not the complete UNO motor-control sketch. |
| MG90S servo | 2 | Pan and Tilt only. Actuation remains disabled pending full electrical/mechanical validation and position feedback. |
| HC-SR04 | 4 | Independent partition-fill channels; ECHO must be level-shifted to a safe ESP32-S3 input. |
| RCWL-0516 | 1 | Motion trigger only; it never affects waste category. |
| OLED | 1 | S3 display on the assigned I²C pins. Display controller, resolution, voltage and selected address remain to be checked; the backend is disabled until verified. |

Raindrop and inductive sensors and Servo 3/4 are **not installed** and are removed from the firmware's application path and inventory. The project does not use moisture, inductive, or any other sensor to classify waste.

## Confirmed ESP32-S3 GPIO assignments

| Signal | GPIO |
|---|---:|
| Pan servo signal | 5 |
| Tilt servo signal | 6 |
| RCWL-0516 OUT | 7 |
| OLED SDA / SCL | 8 / 9 |
| HC-SR04 1 TRIG / ECHO | 10 / 11 |
| HC-SR04 2 TRIG / ECHO | 12 / 13 |
| HC-SR04 3 TRIG / ECHO | 14 / 15 |
| HC-SR04 4 TRIG / ECHO | 16 / 21 |
| ESP32-S3 UART RX / TX for ESP32-CAM | 17 / 18 |

The established separate inter-board request line remains GPIO40 → Arduino UNO D7. It does not connect to a motor driver; the UNO's motor-control pins remain UNO-owned and are not assigned in S3 firmware. GPIO40 is in the ESP32-S3 JTAG-capable group, so the actual carrier/debug configuration must be checked before wiring it.

The mapping has no duplicate S3 assignments and avoids ESP32-S3 strapping pins, native USB GPIO19/20, and the common flash/PSRAM-reserved GPIO range. The exact carrier routing still must be verified. S3 UART direction is **S3 TX GPIO18 → CAM RX**, and **CAM TX → S3 RX GPIO17**. ESP32-CAM-side TX/RX pins are deliberately unassigned; do not infer them from candidate profiles. The UART endpoints must share ground and compatible 3.3 V logic.

## AI classification and destination policy

The camera supplies the image; the ESP32-S3 model is the only source of waste-category decisions. The deployed model and label order are preserved: `wet`, `dry`, `metal`, `plastic`. RCWL is used only to trigger a cycle, and HC-SR04 readings are used only for partition-fill monitoring after a sort. No raindrop/moisture/inductive input or sensor-based override exists in classification.

Existing destination policy remains: **Wet → Wet/Organic**, **Plastic → Dry/Plastic**, and **Metal → Metal**. Glass examples are grouped with the model's Metal material category by the existing dataset policy and use the Metal route; the model does not add a separate Glass output class. `dry` remains unmapped to a physical destination rather than being guessed as Paper/Other. Low-confidence, invalid, or unmapped outputs do not actuate.

## Safe startup and control boundaries

`WEJ_AI_DIAGNOSTIC_MODE=1` remains the default. Diagnostic mode configures the existing movement-request output LOW, checks initialized PSRAM, initializes the embedded model and runs its known-image classifier self-test, then reports the peripherals that it deliberately does not initialize. It never starts normal control, servo outputs, camera UART, ultrasonic drivers, or the movement-request pulse path.

Normal mode remains fail-closed. `WEJ_DEBUG_NO_ACTUATION=1` and `WEJ_ENABLE_ACTUATION=0` remain unchanged. Do not enable physical actuation until all pin routes, voltage levels, power, servo mechanics, position feedback, camera link, UNO interface, and emergency/power safeguards have been verified. The S3 has no motor-control implementation; motor control stays on the UNO.

## Electrical and integration dependencies

- Typical HC-SR04 ECHO is 5 V; use a properly designed, verified level shifter/divider so the S3 sees no more than 3.3 V. Do not connect ECHO directly.
- Do not power MG90S servos or motors from ESP32 pins. Servo and motor supplies need appropriate ratings, grounding, decoupling and power review.
- Verify RCWL module supply and OUT voltage before connection.
- Verify the OLED controller, resolution, supply/logic levels, I²C address and selected backend before enabling its driver.
- Confirm the ESP32-S3 carrier exposes the assigned GPIOs and that GPIO40 is not needed for active JTAG debugging.
- ESP32-CAM UART pins remain a hardware dependency. Cross TX/RX, share ground, verify logic levels and then test the link.
- The Arduino adapter needs integration with the actual UNO nonblocking motor state machine and busy signal; the repository has no full rover sketch.

## Build and host tests

The intended S3 build is `cd ESP32_FIRMWARE && idf.py set-target esp32s3 && idf.py build`. The ESP32-CAM has a separate ESP-IDF project. Neither target build nor physical operation should be inferred from host tests. See `ESP32_FIRMWARE/README.md` for detailed test/build notes.

```sh
bash ESP32_FIRMWARE/tests/run_rover_request_host_tests.sh
bash ESP32_FIRMWARE/tests/run_camera_host_tests.sh
```

The host tests cover software behavior and simulated protocol traffic only. They do not validate board pin exposure, electrical compatibility, sensor accuracy, OLED output, camera/UART interoperability, servo position, UNO motor control, or physical sorting.
