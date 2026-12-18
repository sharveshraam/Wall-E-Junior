# Wall-E Junior — project handoff

Wall-E Junior is an edge-AI waste-sorting robot project. This repository contains training/deployment artifacts and firmware sources for three distinct roles: ESP32-S3 Master Brain, ESP32-CAM image sender, and a portable Arduino rover-request receiver adapter. **The software is not yet a physically integrated or operational robot.** Firmware targets have not been built with ESP-IDF or Arduino, GPIO/electrical mappings remain unverified, and the repository does not contain the rover's motor-control sketch/state machine.

## Architecture and responsibilities

| Board / subsystem | Responsibility | Current status |
|---|---|---|
| **ESP32-S3 Master Brain** (`ESP32_FIRMWARE/`) | Receives camera frames; validates/preprocesses RGB; runs local INT8 TFLite Micro inference and decision logic; handles RCWL-triggered sorting state machine; controls two servo axes when explicitly enabled; reads partition fill sensors after a sort; queues OLED status; emits a rover request. | Source and host-tested logic are present. GPIO map is incomplete, servo position feedback is absent, safe actuation defaults prohibit operation, and no ESP-IDF target build or board test has run. |
| **ESP32-CAM** (`ESP32_CAM_FIRMWARE/`) | Captures a raw RGB565 frame and transfers it to the S3 over the shared framed UART protocol. It does not classify or control the rover. | Sender source and host protocol simulation exist. Camera sensor/pin profile and UART pins are unverified/unassigned; no target build or physical link test. |
| **Arduino rover receiver** (`ARDUINO_ROVER/`) | Samples Arduino D7 and accepts a request on a rising edge, subject to movement-busy and LOW re-arm rules. | Portable adapter and host tests exist. There is no Arduino sketch or rover movement state machine in this repository; no motor commands are implemented here. |
| **AI training** (`AI_TRAINING/`) | Trains/exports the four-class model (`wet`, `dry`, `metal`, `plastic`). | Pipeline and artifacts are present. Synthetic smoke-test metrics are not real-world accuracy. |

The shared camera protocol is in `CAMERA_LINK_PROTOCOL/`. Detailed implementation notes are in [`DOCUMENTATION/architecture.md`](DOCUMENTATION/architecture.md), [`DOCUMENTATION/hardware_requirements.md`](DOCUMENTATION/hardware_requirements.md), and each firmware directory's README.

## Current software workflow

The steps below describe the normal Master Brain path after explicitly setting `WEJ_AI_DIAGNOSTIC_MODE=0`. The checked-in default is AI-only diagnostic mode, which keeps the rover request LOW and does not start the workflow below.

1. The S3 state machine waits for a debounced RCWL-0516 motion edge, captures/classifies an item, and only routes valid, mapped decisions. Busy triggers are discarded. `dry` remains unmapped rather than being guessed as Paper/Other.
2. After the servo sequence returns to rest and position confirmation succeeds, the S3 performs a **post-sort** ultrasonic sweep; this is not continuous background monitoring. Four HC-SR04 partition channels are represented. Their eight GPIO assignments remain `-1`; unassigned channels are skipped and invalid measurements do not count.
3. Any one valid channel reporting **three consecutive readings ≤1 cm** raises a latched `PARTITION_FULL` event. That same controller event requests the exact display text `Full` through the existing asynchronous display path and requests the existing GPIO40 rover pulse. Repeated requests are suppressed while the affected partition remains latched. A partition clears only after **three consecutive valid readings in 22–24 cm** (23 cm reference ±1 cm). HC-SR04 behavior at 1 cm has not been validated.
4. The existing S3 signal adapter is active-HIGH for 250 ms, then LOW. The Arduino adapter accepts a rising edge once, ignores requests while moving, and re-arms after LOW and completion of movement. It must still be connected to a real rover state's start/busy signals.

The SSD1306 OLED backend is disabled by default because the nominal 1.6-inch panel's controller, resolution, address, and electrical limits are unverified. The display callback/queue path exists, but no physical `Full` output has been seen. GPIO40 is the only assigned S3 peripheral signal in the checked-in map; it remains subject to safe actuation gates.

## Hardware inventory and assignment status

Owner-recorded hardware: ESP32-S3-N16R8; separate ESP32-CAM plus ESP32-CAM-MB; 4 × HC-SR04; RCWL-0516 (verify final use); raindrop sensor; LJ12A3 NPN inductive sensor; Einstronic IR obstacle module; nominal 1.6-inch OLED; 4 × MG90S servos; L298N and 4 × BO motors; nominal 12 V NMC battery with current rating, cell configuration, capacity, BMS and wiring still to verify. See the hardware requirements document for power/electrical precautions.

| Interface | Current software assignment |
|---|---|
| S3 rover request | GPIO40 → Arduino D7; active HIGH; common ground and 3.3 V logic compatibility must be verified before connection. |
| S3 pan/tilt servos, RCWL, camera UART, OLED I²C, and all four HC-SR04 TRIG/ECHO pairs | `-1` / unassigned in `ESP32_FIRMWARE/config/gpio_config.h`. No sensor or peripheral pin map is inferred. |
| ESP32-CAM camera DVP profile | Candidate profile is centralized in `ESP32_CAM_FIRMWARE/main/config/camera_board_config.h`, marked unverified and must be checked against the actual board/sensor. Camera UART TX/RX remain `-1`. |
| Arduino request input | D7 is centralized in `ARDUINO_ROVER/movement_request_receiver.h`; this is only an adapter pin, not a complete rover application. |

The raindrop and inductive sensor paths remain uncalibrated/unavailable; the IR obstacle sensor is not part of the current Master Brain workflow. Four servos and four drive motors are in the reported inventory, but the current S3 application represents only pan/tilt sorting axes and has no rover motor-control implementation.

## Safe defaults and integration boundary

- `WEJ_DEBUG_NO_ACTUATION=1` and `WEJ_ENABLE_ACTUATION=0` remain the defaults. Do not disable these to test wiring.
- `WEJ_AI_DIAGNOSTIC_MODE=1` is the safe default: S3 configures the rover-request output LOW, verifies boot-initialized PSRAM, initializes the embedded model, runs its classifier self-test, reports uninitialized peripherals individually, and remains in an AI-only diagnostic loop. It does not start the Master Brain or initialize camera, sensor, OLED, or servo peripherals.
- Set `WEJ_AI_DIAGNOSTIC_MODE=0` only to select the normal mode. That path retains required-pin checks, sensor initialization checks, servo-position confirmation, and fail-closed behavior; unassigned required pins still prohibit standby.
- OLED is optional and backend-disabled; camera UART is unassigned; motor/servo rails and sensor interfaces are not physically validated.
- HC-SR04 ECHO is typically 5 V and must be level shifted to a safe S3 input. Never power servos or motors from MCU GPIO. Verify each sensor's output voltage and power distribution before wiring.
- No ESP32-S3, ESP32-CAM, Arduino, OLED, sensor, servo, or motor physical test is claimed. The Arduino movement state machine and its nonblocking start/busy interface must be supplied by the rover firmware owner; do not invent motor commands.

## Build and flash references

These are the intended target commands after installing the pinned ESP-IDF 5.5.x toolchain and verifying the target board configuration. **They have not been executed successfully in this environment.** Do not flash or connect hardware until the checklist below is complete.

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

The camera's actual sensor/driver and UART pins must be confirmed before the camera app can function. Arduino target build/flash instructions depend on the missing rover sketch: integrate the receiver adapter into that sketch first, then build/flash with the actual board package and project settings. Do not treat the portable host test as an Arduino-core build.

## Host tests

From the repository root, the combined host script runs the S3 pulse, portable Arduino receiver, master-controller, AI diagnostic-mode, and four-sensor ultrasonic tests; the camera script runs protocol and simulated-link tests:

```sh
bash ESP32_FIRMWARE/tests/run_rover_request_host_tests.sh
bash ESP32_FIRMWARE/tests/run_camera_host_tests.sh
```

The Python training/data/preprocessing suite runs with the project dependencies installed:

```sh
python -m pytest -q AI_TRAINING/tests
```

Other strict C++ host tests and preprocessing parity are documented in `ESP32_FIRMWARE/README.md`. Host tests validate software logic only, not target builds, GPIO electrical behavior, physical display output, sensor accuracy, or motor motion. The TFLite Micro known-image host test additionally requires the pinned external TFLM source archive; it is not standalone.

## Hardware integration checklist — before enabling actuation

1. **Identify exact boards:** record S3 carrier revision and pinout; identify the ESP32-CAM board and image sensor; confirm the Arduino board and its D7 voltage threshold. Do not use candidate GPIOs without schematic verification.
2. **Close the rover firmware dependency:** locate/provide the existing nonblocking movement-state start function and real busy flag; integrate the receiver adapter into the actual sketch and build it for the exact Arduino board. Confirm repeated-HIGH, LOW re-arm, busy-motion, reset, and timeout behavior before motor tests.
3. **Power/electrical review:** verify battery chemistry/range, BMS/current rating, fuse, regulators, motor/servo ratings, return paths, and common ground. Keep servo and motor power separate from MCU GPIO/logic supplies.
4. **Assign and review pins:** fill only verified S3 GPIOs in `ESP32_FIRMWARE/config/gpio_config.h`; resolve conflicts and board-reserved pins. Confirm the GPIO40→D7 connection accepts S3 3.3 V HIGH and has a defined LOW/reset state.
5. **Wire sensors safely:** verify HC-SR04 models and ECHO dividers/level shifters; record which physical partition each sensor watches and configure only connected pairs. Separately verify RCWL, raindrop and LJ12A3 interface levels. Do not count unconnected channels.
6. **Identify/configure OLED:** confirm controller, resolution, I²C address, supply and logic levels; verify wiring, then select/configure a matching backend instead of assuming SSD1306 compatibility. Test the asynchronous `Full` and normal-status restore on the actual panel.
7. **Bring up camera link:** verify camera sensor/driver and DVP pins; select safe UART pins on both boards, cross TX/RX and share ground at compatible 3.3 V logic. Build both IDF apps and run the protocol simulation before an instrumented board link test.
8. **Build with safe gates:** install ESP-IDF 5.5.x and the pinned components; build S3 and camera apps. Build the integrated Arduino sketch using its exact board core. Keep actuation disabled.
9. **Commission incrementally:** validate idle GPIO levels and pulse width with a logic analyzer; verify each sensor outside the 1 cm boundary before testing near 1 cm; verify OLED rendering; bench-test the receiver with motors disconnected; then test motion with wheels lifted and a current-limited/safe supply.
10. **Enable only after review:** add the required servo position-feedback mechanism, verify mechanical stops/angles and emergency power cutoff, and only then have the owner explicitly review any actuation-gate change. Record measured results; do not infer success from a successful PWM or GPIO API call.

## AI training quick start

See [`AI_TRAINING/training_guide.md`](AI_TRAINING/training_guide.md). Training and exported-model outputs based on generated synthetic samples are smoke tests, not real-world accuracy measurements.
