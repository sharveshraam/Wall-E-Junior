# Wall-E Junior — confirmed hardware and electrical requirements

## Confirmed inventory and ownership

| Component | Quantity | Confirmed role |
|---|---:|---|
| ESP32-S3 | 1 | Master Brain: receives camera frames, runs AI classification, controls Pan/Tilt sorting, handles RCWL trigger, partition fill sensing and display. |
| Separate ESP32-CAM | 1 | Image capture and frame sender only. Classification remains on the S3. |
| Arduino UNO | 1 | Owns motor control. S3 may send the existing GPIO40 movement-request pulse to UNO D7; it does not drive motor-controller GPIOs. |
| MG90S servo | Exactly 2 | Pan and Tilt. No Servo 3 or Servo 4. |
| HC-SR04 | Exactly 4 | Four partition-fill channels. |
| RCWL-0516 | 1 | Motion detection trigger only. Not a waste-category sensor. |
| OLED display | 1 | I²C candidate interface on S3 GPIO8/9. Controller and electrical details remain to verify. |

Raindrop and inductive sensors have been removed and are not installed. They must not be included in hardware setup, firmware startup or classification. The IR obstacle module and other unlisted peripherals are not part of the confirmed installed inventory. The precise motor driver/motor configuration is UNO-owned and must be confirmed against the actual UNO project; no motor GPIO mapping is defined here.

## Confirmed S3 GPIO map

| Component / signal | ESP32-S3 GPIO |
|---|---:|
| Servo 1 — Pan signal | 5 |
| Servo 2 — Tilt signal | 6 |
| RCWL-0516 OUT | 7 |
| OLED SDA | 8 |
| OLED SCL | 9 |
| HC-SR04 1 TRIG | 10 |
| HC-SR04 1 ECHO | 11 |
| HC-SR04 2 TRIG | 12 |
| HC-SR04 2 ECHO | 13 |
| HC-SR04 3 TRIG | 14 |
| HC-SR04 3 ECHO | 15 |
| HC-SR04 4 TRIG | 16 |
| HC-SR04 4 ECHO | 21 |
| Camera UART — S3 RX | 17 |
| Camera UART — S3 TX | 18 |

The code mapping is unique and each listed GPIO is in the ESP32-S3 range. These assignments avoid the common strapping GPIOs (0, 3, 45, 46), native USB (19/20), and flash/PSRAM pin ranges used on common S3 module variants. Still confirm the exact carrier/module net exposure and board revision before wiring. The existing UNO request signal remains S3 GPIO40 → UNO D7; GPIO40 is in the JTAG-capable group and needs explicit carrier/debug conflict review. This is an inter-board request, not a motor-driver output.

## UART direction and open dependency

The S3 uses UART1. Connect the lines crossed:

- ESP32-S3 TX GPIO18 → ESP32-CAM RX (CAM GPIO not yet specified; do not guess).
- ESP32-CAM TX (CAM GPIO not yet specified) → ESP32-S3 RX GPIO17.
- Common ground and compatible 3.3 V UART logic are required.

The provided confirmation specifies only the S3 endpoint. ESP32-CAM UART pins remain `-1` in its board configuration until the actual board's available pins and camera-bus conflicts are checked. Candidate pins in code/documentation are not confirmed assignments. Link baud, cable integrity and protocol interoperability require target builds and hardware tests.

## Voltage, power and connection precautions

- HC-SR04 modules are commonly powered at 5 V and their ECHO output is commonly 5 V. **Every ECHO signal must be level shifted/divided to a verified <=3.3 V before reaching an ESP32-S3 input.** Do not wire raw 5 V ECHO to GPIO. Verify actual module versions and divider behavior under load.
- Confirm RCWL-0516 supply requirements and OUT logic level for the actual board before wiring GPIO7.
- Confirm the OLED's controller, resolution, selected I²C address, supply and logic limits. GPIO8/9 assignment does not prove the panel is 3.3 V safe. Firmware display backend remains disabled pending identification.
- MG90S servos require an appropriately rated separate supply; do not power them from ESP32 GPIO or assume the S3 regulator can supply servo stall current. Verify rail voltage, peak current, common-ground topology, decoupling, linkage limits and position feedback.
- UNO motors/motor driver must use the UNO-controlled power/interface design. Never connect motor loads to S3 GPIO. Keep motor/servo power appropriately separated from logic supplies and add fuse/emergency disconnect as designed.
- Verify battery chemistry, cell count, BMS, current limits, fusing, wire gauge, regulators, connectors and grounding before powering the assembly. Existing nominal battery details are not a substitute for measured ratings.

## AI and sensor responsibilities

The ESP32-S3 model classifies camera images into the preserved four labels: `wet`, `dry`, `metal`, `plastic`. No raindrop/moisture/inductive reading, RCWL state, or ultrasonic measurement can alter a category. RCWL-0516 is exclusively the motion trigger. The four HC-SR04 sensors are exclusively for post-sort partition-fill monitoring.

Existing destination policy is retained: Wet → Wet/Organic, Plastic → Dry/Plastic, Metal → Metal, and dataset-mapped Glass is grouped into the Metal route. Glass is not a separate model output class. `dry` remains unmapped to a physical destination until a product policy explicitly maps it; do not infer Paper/Other.

## Actuation and bring-up gate

AI diagnostic mode remains the safe default and does not initialize peripherals or actuate anything. Normal firmware actuation flags remain disabled. GPIO40 is held LOW outside an explicitly gated pulse; preserve the existing request protocol unless the UNO interface is deliberately redesigned and tested. The S3 only requests movement; motor control belongs to the UNO.

Before enabling any physical actuation, review: exact board revisions, all listed S3 nets, GPIO40/JTAG use, S3-to-CAM crossed UART and CAM-side pins, sensor level shifting, RCWL/OLED levels, power budget and grounding, servo feedback/mechanics, UNO motor-state integration, and emergency stop. Record measured results. A host test or successful build is not physical validation.
