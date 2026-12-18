# Firmware deployment status and bring-up

The repository contains three complementary software areas: ESP32-S3 Master Brain (`ESP32_FIRMWARE/`), ESP32-CAM frame sender (`ESP32_CAM_FIRMWARE/`), and a portable Arduino D7 movement-request receiver adapter (`ARDUINO_ROVER/`). The S3 owns local AI/classification, its sorting state machine, post-sort partition fill checks, OLED callback, and the gated rover-request output. The camera sends raw frames over the shared UART protocol; it does not classify or command motors. The Arduino directory does not contain a rover sketch or movement state machine.

**Not deployment-ready:** ESP-IDF and Arduino target builds have not been completed in this environment; no physical board behavior is validated. GPIO40 is the owner-specified S3 movement-request output, while the other S3 peripheral pins remain unassigned (`-1`). Camera DVP GPIO values are only an explicitly unverified candidate profile, and both camera UART pins are unassigned. OLED backend remains disabled, HC-SR04 sensor GPIO pairs are unassigned, and servo-position feedback is unavailable. The checked-in actuation defaults remain safe (`WEJ_DEBUG_NO_ACTUATION=1`, `WEJ_ENABLE_ACTUATION=0`).

## Ultrasonic full-event behavior

The four HC-SR04 partition channels are sampled only in the normal-mode post-sort sweep, not continuously; AI diagnostic mode never initializes or samples them. Unassigned channels and invalid samples do not count. Any one configured channel reporting three consecutive valid readings <=1 cm raises the latched `PARTITION_FULL` event. That same event requests exactly `Full` through the asynchronous display callback and calls the GPIO40 pulse adapter. If the safe build gates are explicitly enabled after owner review, the output is active HIGH for 250 ms and returns LOW. Further requests are suppressed while the event remains latched; re-arm requires three consecutive valid readings in 22–24 cm for every partition latched in that event. No reliable 1 cm physical HC-SR04 performance or OLED output is claimed.

The Arduino receiver accepts one rising edge, ignores requests while its real movement-busy input is true, and rearms only after observing LOW and movement completion. It is an adapter only: connect it to a supplied real rover controller; do not add guessed motor commands.

## Target build and flash commands

The toolchains were unavailable during the final audit (`idf.py`, `arduino-cli`, and PlatformIO are not installed). Install the documented versions and dependencies before attempting the following. Hardware configuration must be verified before any flash/connection:

```sh
cd ESP32_FIRMWARE
idf.py set-target esp32s3
idf.py build
idf.py -p <S3_PORT> flash monitor
```

```sh
cd ESP32_CAM_FIRMWARE
idf.py set-target esp32
idf.py build
idf.py -p <CAMERA_PORT> flash monitor
```

The Arduino target cannot be built from this repository alone: first integrate `ARDUINO_ROVER/movement_request_receiver.*` into the actual rover sketch, connect its accepted-edge result and busy state to the real movement state machine, then build and flash with that board's installed Arduino core. The portable C++ host test is not an Arduino-core build.

## Pre-deployment checklist

1. Confirm exact revisions/schematics for the ESP32-S3 carrier, ESP32-CAM/sensor, and Arduino board. Verify all candidate pins and conflicts; configure only verified assignments.
2. Obtain the real Arduino rover sketch/state machine and identify its nonblocking start entry point and busy flag; integrate the receiver adapter without duplicating motor logic.
3. Verify battery/BMS, fusing, current ratings, DC motor and servo supplies, regulator margins, common ground, and emergency disconnect. Keep actuation gates unchanged during wiring checks.
4. Verify GPIO40→D7 voltage compatibility, input LOW behavior at reset, and common ground. Measure active-HIGH pulse duration and LOW return with an instrument before connecting powered motors.
5. Connect only configured HC-SR04s after confirming Echo level shifting to <=3.3 V; map each sensor to a partition and test range/repeatability (especially near 1 cm) with the mechanism safe.
6. Identify the OLED controller, resolution, voltage, logic, address, and interface; configure a matching display backend and test `Full` plus restore behavior.
7. Identify the ESP32-CAM sensor and confirm DVP mapping. Assign safe crossed 3.3 V UART pins on both boards; then build both ESP-IDF apps and test link before inference integration.
8. Add/verify servo-position feedback and mechanical limits. Keep motors disconnected or wheels lifted for initial tests; use current-limited supplies and record measured behavior.
9. Only after all checks pass, have the project owner review any explicit actuation-gate change. A successful compile or API return is not proof of physical operation.

For the complete architecture and test commands, see the root [`README.md`](../README.md), [`ESP32_FIRMWARE/README.md`](../ESP32_FIRMWARE/README.md), and [`DOCUMENTATION/hardware_requirements.md`](../DOCUMENTATION/hardware_requirements.md).
