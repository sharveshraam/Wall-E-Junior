# Embedded AI and hardware integration status

## Preserved model

The existing embedded INT8 model, labels, class order and known-image fixture remain in place; this hardware correction does not retrain or replace them.

- Input: `[1,96,96,3]`, int8 RGB; input scale `0.0078431377`, zero point `-1`.
- Output: `[1,4]`, int8; output scale `0.00390625`, zero point `-128`.
- Output order: `wet`, `dry`, `metal`, `plastic`.
- Existing embedded TFLite SHA-256: `f7675110409c282a39d8fff131c61ebd0c00d95c8de72a3267367491951a8bb9`.

## Classification policy

The ESP32-CAM supplies camera frames; the ESP32-S3 model output and confidence alone determine category. The classification API has no raindrop/moisture, inductive, RCWL, or ultrasonic inputs. RCWL-0516 is motion-trigger-only; four HC-SR04s are partition-fill-only. No sensor-dependent category override is permitted.

Existing destinations remain Wet → Wet/Organic, Plastic → Dry/Plastic, and Metal → Metal. The existing dataset mapping groups Glass with Metal and uses the Metal destination; Glass is not an additional model label. `dry` remains unmapped to a physical route rather than being guessed as Paper/Other. Low-confidence/invalid predictions fail closed. The UNO, not the S3, controls motors.

## Confirmed hardware and S3 map

Inventory: one ESP32-S3, one separate ESP32-CAM, exactly two MG90S servos (Pan/Tilt), exactly four HC-SR04s, one RCWL-0516, one OLED, and one Arduino UNO for motor control. Raindrop/inductive sensors and Servo 3/4 are removed/not installed.

The confirmed S3 signals are Pan 5, Tilt 6, RCWL OUT 7, OLED SDA/SCL 8/9, HC-SR04 pairs 10/11, 12/13, 14/15, 16/21, S3 camera UART RX/TX 17/18. The existing movement-request interface remains GPIO40 → UNO D7; this requests movement but does not drive motors. GPIO40 is JTAG-capable and requires review against actual board/debug use. The map is unique and avoids common S3 strap, USB and flash/PSRAM pins, but board carrier routing is not physically verified.

UART direction: S3 TX18 → CAM RX; CAM TX → S3 RX17. CAM-side pins remain unassigned pending actual-board inspection; no candidate pin is a confirmed connection.

## Safe diagnostic and actuation state

`WEJ_AI_DIAGNOSTIC_MODE=1` remains the safe startup default. It holds the UNO request output LOW, verifies boot-initialized PSRAM, initializes the current model and runs the classifier self-test, reports peripherals it intentionally does not initialize, and loops without starting normal control. Safe actuation flags remain `WEJ_DEBUG_NO_ACTUATION=1`, `WEJ_ENABLE_ACTUATION=0`; no physical actuation is enabled.

## Unresolved hardware/build validation

- Verify actual ESP32-S3 carrier pin exposure, GPIO40/JTAG coexistence, and all assigned nets.
- Level-shift each typical 5 V HC-SR04 ECHO to <=3.3 V; validate RCWL OUT levels and supply.
- Confirm OLED controller, resolution, selected address, supply/logic levels and matching driver.
- Verify actual CAM-side UART pins and cross-connect at 3.3 V with common ground.
- Verify servo power/mechanics/position feedback and integrate GPIO40/D7 with the real UNO motor state machine. The repository has only the portable receiver adapter, not the complete UNO sketch.
- ESP-IDF target builds, board inference, physical sensor accuracy, OLED output, camera link, servo movement and UNO motor operation require separate verification. Host tests do not establish physical success.
