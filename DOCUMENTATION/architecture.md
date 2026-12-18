# Wall-E Junior architecture

## Hardware and ownership

The confirmed assembly contains one ESP32-S3 Master Brain, one separate ESP32-CAM, two MG90S servos (Pan and Tilt), four HC-SR04 partition sensors, one RCWL-0516 motion sensor, one OLED, and an Arduino UNO that owns motor control. Raindrop and inductive sensors and Servo 3/4 are removed/not installed.

The S3 receives camera frames, runs the embedded INT8 model, makes category decisions, controls its two sorting axes behind safety gates, monitors partition fill after sorting, and can issue the existing GPIO40 movement-request pulse to UNO D7. The UNO is responsible for motor control. GPIO40 is an inter-board request only; the S3 contains no motor-driver GPIO configuration or motor-control implementation. Repository code includes the portable UNO receiver adapter, not the actual UNO movement state machine.

## AI classification only

The camera frame is the sole category evidence. S3 model labels/order are preserved: `wet`, `dry`, `metal`, `plastic`. The classification API accepts only the camera/model class and confidence. No sensor inputs or sensor-dependent overrides remain. RCWL-0516 triggers the cycle only; HC-SR04 measurements are used only for partition-fill monitoring. Neither can affect a category.

Existing destination policy remains:

- `wet` → Wet/Organic.
- `plastic` → Dry/Plastic.
- `metal` → Metal.
- Glass examples use the established dataset mapping into the Metal material category and Metal destination; there is no separate Glass model output.
- `dry` remains unmapped to a physical destination; it is not guessed as Paper/Other.

Invalid classes, malformed confidence and low-confidence predictions fail closed. The model artifacts and four-class label order are preserved; no retraining is part of this hardware correction.

## S3 GPIO map and conflicts

`ESP32_FIRMWARE/config/gpio_config.h` carries the confirmed S3 assignments:

| S3 signal | GPIO |
|---|---:|
| Pan / Tilt servo signals | 5 / 6 |
| RCWL OUT | 7 |
| OLED SDA / SCL | 8 / 9 |
| HC-SR04 1 TRIG / ECHO | 10 / 11 |
| HC-SR04 2 TRIG / ECHO | 12 / 13 |
| HC-SR04 3 TRIG / ECHO | 14 / 15 |
| HC-SR04 4 TRIG / ECHO | 16 / 21 |
| UART RX / TX to camera | 17 / 18 |

These 15 component signals are unique and avoid common S3 strap pins, native USB GPIO19/20, and flash/PSRAM ranges used by common module variants. A host static test checks the assignments and uniqueness. Exact carrier/module routing has not been independently verified. The pre-existing movement-request signal is also retained at GPIO40 → UNO D7; GPIO40 belongs to the optional JTAG group and must be reviewed against actual carrier and debug use.

## Camera UART direction

The S3 endpoint is UART1, RX GPIO17 and TX GPIO18. Wire **S3 TX18 to ESP32-CAM RX** and **ESP32-CAM TX to S3 RX17**, with common ground and compatible 3.3 V logic. The ESP32-CAM side's TX/RX GPIOs are still unassigned because the confirmed hardware map only supplies S3 pins; do not adopt an unverified candidate. The protocol and simulated transport have host tests, but no target build or physical link validation is claimed.

## Runtime control and safe startup

The safe default is `WEJ_AI_DIAGNOSTIC_MODE=1`. Diagnostic startup holds the existing UNO request output LOW, checks boot-initialized PSRAM, initializes the existing embedded model, runs its known-image self-test, reports peripherals it deliberately does not initialize, and remains in a delay loop. It does not start camera UART, RCWL, OLED, ultrasonic or servo drivers and cannot invoke sorting or movement requests.

Normal mode remains behind its existing fail-closed hardware and servo confirmation checks. `WEJ_DEBUG_NO_ACTUATION=1` and `WEJ_ENABLE_ACTUATION=0` remain unchanged. No physical actuation is authorized by this configuration change. The MG90S adapter does not provide position feedback; PWM command acceptance is not position confirmation.

The normal-mode state machine continues to debounce RCWL motion, settle, capture/classify, route only mapped confident AI classes, and command Pan/Tilt only when safety gates/interlocks permit. Partition-fill sampling remains a post-sort task; the four channels do not participate in inference. Any active full-bin request uses the existing GPIO40→UNO D7 pulse, not motor control.

## Electrical and physical validation

- HC-SR04 ECHO is commonly 5 V. Every ECHO needs a verified level shifter/divider to <=3.3 V at the S3; never connect raw typical ECHO directly.
- Verify actual RCWL OUT levels and supply, OLED controller/resolution/address/voltage, servo supply/current/feedback, and the complete UNO motor power/interface.
- Verify GPIO40 availability if JTAG debugging is required and verify UNO D7 3.3 V input compatibility.
- Verify the ESP32-CAM UART pins, crossed endpoint wiring and common ground before link tests.
- Board pin exposure, electrical behavior, sensor accuracy, display behavior and mechanical performance have not been validated physically.

## Verification boundary

Host tests cover AI-only decision logic, master state-machine behavior, diagnostic sequencing, GPIO map, ultrasonic filtering, rover-request signal, UNO adapter behavior and camera protocol/simulation. They do not replace ESP-IDF builds or physical tests. No physical camera capture, UART link, GPIO voltage, ultrasonic read, OLED rendering, servo position or UNO motor motion is claimed.
