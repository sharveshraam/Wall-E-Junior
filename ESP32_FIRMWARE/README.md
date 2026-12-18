# ESP32-S3 Master Brain firmware

This directory contains the state-machine-based ESP32-S3 Master Brain, local TFLite Micro inference, a UART camera receiver, an optional OLED abstraction (panel backend disabled until the 1.6-inch module is identified), and four HC-SR04 partition-sensor interfaces. The checked-in `WEJ_AI_DIAGNOSTIC_MODE=1` default enters a safe AI-only PSRAM/model self-test loop; it does not initialize optional peripherals or start normal control. To select normal mode, set the macro to 0; that path remains fail-closed unless required GPIOs and hardware checks are satisfied. **The firmware is not ready to operate the robot:** GPIO40 is reserved for the owner-specified rover request, all other S3 peripheral pins remain unassigned, OLED and sensor wiring are unverified, camera sender interoperability is untested, and servo position feedback is unavailable.

## Repository inspection findings

- Existing model taxonomy/order, verified from `AI_TRAINING/config.py`, `AI_TRAINING/reports/labels.txt`, and `model_meta.json`: `wet`, `dry`, `metal`, `plastic` (indices 0–3), 96×96 RGB input, MobileNetV1 normalization, confidence threshold 0.60.
- The embedded model C array, labels, metadata, and known-image fixture are tracked, but the source `.tflite` file is absent from `AI_TRAINING/models/` in this checkout. Therefore C-array-vs-`.tflite` byte identity, model tensor metadata, and actual TFLM inference were not re-verified in this release-readiness run; only the configured class/quantization contract and preprocessing fixture were checked. The camera-board ESP-IDF sender is in `../ESP32_CAM_FIRMWARE/`; neither firmware has been ESP-IDF-built or proven interoperable on hardware. No mechanical simulation file is present.
- `camera.*` provides an S3 UART1 receiver, bounded packet parsing, sequence validation, RGB565/RGB888 frame reassembly, per-chunk ACK/NACK/retries, whole-frame CRC finalize/commit, timeouts, and cleanup. A matching ESP32-CAM ESP-IDF sender now exists in `../ESP32_CAM_FIRMWARE/`, but wire-level interoperability and camera capture are not established until builds and hardware tests pass.
- The requested mechanical reference angles are now centralized in `config/servo_config.h`. They match the supplied specification; a mechanical simulation was not found in the repository. The simulation's 220°/s is not used as a physical speed guarantee.
- ESP-IDF is not installed in this environment (`idf.py` unavailable). The project wrapper targets ESP32-S3 but has not been built by ESP-IDF.

With ESP-IDF 5.5.x installed, the intended S3 commands are:

```sh
cd ESP32_FIRMWARE
idf.py set-target esp32s3
idf.py build
idf.py -p <S3_PORT> flash monitor
```

These are reference commands only. Do not connect/flash/operate until board pinout, power, sensor electrical levels, camera UART, and all interlocks are verified. GPIO40 is reserved for the gated rover-request output; the other S3 peripheral pins remain `-1`. Required-pin and servo-feedback interlocks therefore prevent operation, and servo actuation remains disabled.

## Application architecture

- `main/master_controller.*`: startup interlock and explicit state machine. Startup requires every dependency callback; busy states never poll/queue another trigger. Cycle errors are separate from low-confidence results.
- `main/trigger_controller.*`: debounced motion edge, trigger lock, stable-low plus quiet-time rearm. RCWL-0516 indicates motion only; it is not a removal/presence detector.
- `main/servo_controller.*`: two-axis (pan/tilt) LEDC PWM command implementation for ESP-IDF, behind explicit `WEJ_ENABLE_ACTUATION` / `WEJ_DEBUG_NO_ACTUATION` gates and configured pins. User-reported hardware has four MG90S servos; only two axes are represented in the current application, with no confirmed linkage/pin mapping. The state machine requires a separate position-confirmation callback after settling; the included MG90S adapter returns unavailable because no position feedback is defined. Actuation remains disabled, and real hardware cannot enter standby or report a successful sort until the mechanism and confirmation path are validated.
- `main/ultrasonic_controller.*` and `ultrasonic_driver.*`: four independent HC-SR04 partition channels, with unassigned/unconnected pairs skipped and invalid measurements marked unavailable. Each sweep collects five samples per configured channel; a full event requires three consecutive valid samples at or below 1 cm. Echo inputs require external 5 V-to-3.3 V level shifting where applicable.
- `main/oled_display.*`, `main/main.cpp`, and `config/display_config.h`: optional display hook; when a verified panel backend is selected, the latest status is sent through a one-entry queue to a separate low-priority task with retries. Nominal size is 1.6 inches; photos show GND/VCC/SCL/SDA and ADD_SELECT markings, but controller, resolution, voltage/logic limits and selected address are unknown. The SSD1306 backend is disabled; display failure is not a startup interlock. No physical screen rendering is claimed.
- `main/camera_protocol.*`, `camera.*`, `ai_classifier.*`, `ai_inference.*`, `image_processing.*`: shared camera wire protocol, S3 receiver, local TFLM inference, and RGB preprocessing. Host preprocessing and transport tests are available; an actual TFLM host inference check is not counted as passing in this release-readiness run. ESP-IDF firmware builds, board runtime, and camera sender interoperability are unverified.
- `config/master_config.h`, `gpio_config.h`, `servo_config.h`, `model_config.h`: operational timing, thresholds, pin placeholders, angles, and model contract.

## Safe AI diagnostic mode

`config/board_config.h` sets `WEJ_AI_DIAGNOSTIC_MODE=1` by default. ESP-IDF initializes configured PSRAM during system startup; diagnostic startup verifies the SPIRAM heap, initializes the embedded model (which allocates its arena PSRAM-first), and runs the existing known-image classifier self-test. It first configures GPIO40 as output LOW. Then it reports each deliberately uninitialized peripheral separately and remains in a delay-only diagnostic loop. It does not start `wej_master_tick`, initialize the camera/UART, initialize ultrasonic/raindrop/inductive/OLED/servo drivers, or invoke movement-request code. If GPIO40 cannot be held LOW, PSRAM is absent, or model/self-test fails, diagnostic mode still reports status and remains safely out of normal operation.

Set `WEJ_AI_DIAGNOSTIC_MODE=0` only to select the normal Master Brain path. That path is unchanged and still requires configured mandatory GPIOs, working hardware initialization, and servo position confirmation before standby. `WEJ_DEBUG_NO_ACTUATION=1` and `WEJ_ENABLE_ACTUATION=0` remain unchanged; diagnostic mode cannot call servo or rover-start operations by design. See `tests/test_diagnostic_mode.cpp` for host coverage.

## Model-class to destination mapping

The four existing output labels/order are preserved: `wet`, `dry`, `metal`, `plastic`. Dataset provenance shows RealWaste Food Organics→`wet` and Cardboard/Paper→`dry` are weak proxies (not ground-truth moisture labels); TrashBusters has no `wet` source class and maps cardboard/paper→`dry`, glass/metal→`metal`, plastic→`plastic`. The decision layer now allows a reliable raindrop reading to override only Wet/Dry; it does not alter Metal or Plastic. These sensors are not wired/calibrated in the checked-in configuration, so Wet/Dry decisions return UNKNOWN when raindrop evidence is unavailable. `dry` remains unmapped to a physical bin; `plastic → Dry/Plastic`, `metal → Metal`, and `wet → Wet/Organic` remain the mapped routes where policy permits. Low-confidence/UNKNOWN, sensor-unavailable moisture decisions, capture/inference errors, and malformed results inhibit actuation. No severe-contamination detector exists; none is claimed.

## Servo and bin configuration

| State/destination | Pan | Tilt |
|---|---:|---:|
| Rest | 45° | 90° |
| Wet / Organic | 45° | 150° |
| Dry / Plastic | 135° | 150° |
| Metal | 45° | 30° |
| Paper / Other | 135° | 30° |

Movement order is pan → pan settle → tilt → release hold → tilt rest → tilt settle → pan rest → pan settle → post-sort partition-ultrasonic sweep (not continuous background monitoring). The sweep reads each configured sensor independently; unassigned or invalid channels are not counted. A `PARTITION_FULL` event is raised when any one channel reports three consecutive valid readings <=1 cm; 23 cm is the configured empty reference, not the full threshold. The asynchronous display callback queues exactly `Full` while any partition remains latched; the existing OLED backend remains disabled pending panel/electrical verification. The 80% near-full display warning remains informational and does not request rover motion. GPIO40 requests one pulse for the OR-event. Re-arm requires three consecutive valid readings within 22–24 cm on every partition latched in that event. Distances and sensor geometry still require physical calibration; 1 cm HC-SR04 performance has not been validated.

## Rover movement request signal

`config/gpio_config.h` defines the owner-specified `WEJ_GPIO_ROVER_MOVE_REQUEST` as GPIO40. The S3 configures it as output and writes LOW during hardware startup. When the existing `WEJ_ENABLE_ACTUATION && !WEJ_DEBUG_NO_ACTUATION` gates permit it, the event starts a nonblocking active-HIGH 250 ms pulse, then the regular loop drives the output LOW. Current defaults suppress the physical request and leave the output LOW. Do not change those safe defaults for a GPIO test. Wire GPIO40 to Arduino D7 and common ground only after checking the Arduino input accepts the S3's 3.3 V HIGH. The firmware now models the four inventoried HC-SR04 partitions, but their GPIO wiring and physical mapping remain unverified; no target/hardware reading is available.

## GPIO and electrical safety

All peripheral GPIOs other than the user-assigned rover request output GPIO40 remain `-1` (unassigned) in `config/gpio_config.h`. The repository identifies an ESP32-S3-N16R8 module but not its carrier/breakout schematic or exposed header mapping, so no other provisional GPIO map is claimed. Before wiring, verify strapping pins, native USB/UART use, flash/PSRAM reservations, GPIO capability, PWM/I2C/UART conflicts, and exposed headers against the exact board schematic. Confirm Arduino D7's HIGH threshold accepts the ESP32-S3's 3.3 V output and connect common ground. Connect RCWL output only after voltage verification. Typical HC-SR04 Echo is 5 V: level-shift/divide it to a safe <=3.3 V before GPIO. Use a separate appropriately rated servo supply and common ground; never power servos from GPIO. Physical wiring is not verified. Servo PWM acceptance is not proof of linkage movement; this MG90S adapter has no position feedback, and confirmation returns false.

## UART camera protocol integration status

The shared framing uses sync `AA 55`, protocol version, type, 16-bit sequence, payload length, flags, XOR header check, payload, and CRC-16/CCITT-FALSE. The S3 receiver sends `CAPTURE_REQ`; it expects `FRAME_META` followed by indexed `FRAME_CHUNK` packets and returns per-chunk ACK/NACK. After all chunks, it verifies whole-frame CRC and requires `FRAME_DONE` → `FRAME_DONE_ACK` → `FRAME_COMMIT` before returning the frame to classification. The transaction sequence must match the request; invalid metadata, size, format, ordering, checksum, and timeouts fail capture without classification. The receiver accepts RGB565 and RGB888, max 524x524, and chunks up to 1020 bytes. The companion sender is in `../ESP32_CAM_FIRMWARE/`; however neither project has been built with ESP-IDF here, and no UART/camera hardware interoperability test has been performed. AI preprocessing/inference remains local to the S3. See the camera project's README for unverified board/pin assumptions and bring-up steps.

## Bring-up checklist and external dependencies

Before enabling any hardware:

1. Verify the exact S3 carrier schematic and assign only safe, conflict-free pins in `config/gpio_config.h`; document physical sensor-to-partition mapping.
2. Verify HC-SR04 supply and Echo level-shifting to <=3.3 V. Confirm distance performance and noise at the 1 cm threshold; do not infer practical accuracy from host tests.
3. Verify OLED controller, resolution, supply/logic levels, I2C address, and SCL/SDA pins before selecting a backend. Confirm actual `Full` rendering and normal-status restoration.
4. Identify the ESP32-CAM sensor and DVP map; verify its board profile and cross-connected 3.3 V UART pins against the S3 before enabling its link.
5. Provide the missing Arduino rover sketch/state machine. Wire GPIO40 to D7 only after verifying the input threshold, common ground, and LOW/reset state; connect the adapter's return value to the existing movement-start function and its real busy flag. The repository has no motor commands or Arduino target project.
6. Verify power rails, fusing, motor/servo supply, common ground, linkage and servo feedback. Keep all actuation defaults unchanged during initial board tests.
7. Install the pinned ESP-IDF 5.5.x and dependencies, then build S3 and camera projects; build the actual integrated Arduino sketch using its board core. Perform staged, instrumented hardware tests before enabling actuation.

The S3-to-Arduino contract is active-HIGH GPIO40 for 250 ms followed by LOW. The adapter accepts one rising edge per pulse, ignores while moving, and re-arms only after LOW plus movement completion. This is not a movement controller.

## Host validation

The rover request pulse, full-bin latch, and portable Arduino rising-edge/re-arm logic can be checked with:

```sh
bash ESP32_FIRMWARE/tests/run_rover_request_host_tests.sh
```

This does not compile against the Arduino core, invoke an actual rover state machine, test GPIO electrical behavior, or move motors.

```sh
g++ -std=c++17 -Wall -Wextra -Werror -pedantic \
  ESP32_FIRMWARE/tests/test_master_controller.cpp \
  ESP32_FIRMWARE/main/master_controller.cpp \
  ESP32_FIRMWARE/main/trigger_controller.cpp \
  ESP32_FIRMWARE/main/ultrasonic_controller.cpp \
  -o /tmp/test_master && /tmp/test_master

g++ -std=c++17 -Wall -Wextra -Werror -pedantic \
  ESP32_FIRMWARE/tests/test_ultrasonic_controller.cpp \
  ESP32_FIRMWARE/main/ultrasonic_controller.cpp \
  -o /tmp/test_ultrasonic && /tmp/test_ultrasonic

g++ -std=c++17 -Wall -Wextra -Werror -pedantic \
  ESP32_FIRMWARE/tests/test_classification_logic.cpp \
  ESP32_FIRMWARE/main/classification_logic.cpp \
  -o /tmp/test_classification && /tmp/test_classification
```

These tests use fake operations and validate the application logic only. They are not a simulation of the physical mechanism and are not hardware validation.

The separate preprocessing fixture and actual TFLM model can be checked with:

```sh
# Exact TFLM source archive required at TFLM (downloaded from Espressif v1.4.4)
TFLM=/path/to/esp-tflite-micro OUT=/tmp/wej_model_test \
  bash ESP32_FIRMWARE/tests/build_tflm_host.sh
```

This host test initializes the embedded model, allocates its tensor arena, runs the committed known-image INT8 input, and compares all four outputs to the fixture. It does not test ESP-IDF integration or board performance. The preprocessing parity test uses the reconciled 524×524 RGB888 fixture (823,728 bytes) and passes within its documented 2-LSB tolerance; this is still host-only, not OLED or board validation.
