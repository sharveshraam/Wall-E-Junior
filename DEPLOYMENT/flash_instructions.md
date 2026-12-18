# Wall-E Junior deployment status and bring-up

The assembly uses one ESP32-S3 Master Brain, one separate ESP32-CAM, two MG90S Pan/Tilt servos, four HC-SR04 partition sensors, one RCWL-0516 motion trigger, one OLED, and an Arduino UNO that owns motor control. Raindrop/inductive sensors and Servo 3/4 are removed/not installed. Waste categories come only from camera input plus the S3 model. The S3 does not implement motor control.

The existing separate request interface is GPIO40 → UNO D7. It is a request pulse, not a motor-controller signal; keep its safe default LOW. GPIO40 is JTAG-capable and must be checked against the physical carrier/debug setup. The ESP32-CAM side's UART GPIOs are still unassigned.

## Confirmed S3 GPIO map

- Pan 5; Tilt 6; RCWL OUT 7.
- OLED SDA 8; OLED SCL 9.
- HC-SR04 1 TRIG/ECHO 10/11; sensor 2 12/13; sensor 3 14/15; sensor 4 16/21.
- S3 camera UART RX/TX 17/18. Wire S3 TX18 → CAM RX and CAM TX → S3 RX17 only after verifying actual CAM pins; common ground and compatible 3.3 V UART logic are required.

## Safety and hardware dependencies

- HC-SR04 ECHO is typically 5 V: level-shift/divide all ECHO signals to <=3.3 V before S3 inputs. Never connect raw typical ECHO directly.
- Verify exact S3 carrier GPIO exposure, GPIO40/JTAG coexistence, RCWL output voltage, OLED controller/address/logic, servo supply and feedback, and camera-side UART pins.
- Keep `WEJ_DEBUG_NO_ACTUATION=1`, `WEJ_ENABLE_ACTUATION=0`, and `WEJ_AI_DIAGNOSTIC_MODE=1` unchanged until a complete hardware/safety review authorizes otherwise.
- UNO motor-control wiring and software belong to the UNO project. Integrate the existing receiver adapter with the real nonblocking movement controller and busy signal; do not add guessed S3 motor outputs.

## Build commands

With the documented ESP-IDF installation:

```sh
cd ESP32_FIRMWARE
idf.py set-target esp32s3
idf.py build
```

The separate camera project has its own ESP-IDF build. Build/flash success does not verify physical connectivity or authorize actuation. The repository does not contain the complete UNO motor-control sketch; the portable receiver host test is not an Arduino-core build.

## Bring-up order

1. Inspect the exact ESP32-S3 carrier/module and ESP32-CAM board/sensor; verify assigned S3 pin exposure and CAM UART availability.
2. Run the safe-default S3 diagnostic, check PSRAM/model/self-test, and keep movement request LOW.
3. Verify power/current/grounding and safe sensor voltage levels; validate HC-SR04 ECHO shifting before connection.
4. Test camera transfer with crossed UART lines (S3 TX18→CAM RX, CAM TX→S3 RX17), compatible logic and common ground.
5. Validate RCWL only as motion input, ultrasonic only as post-sort fill monitoring, and OLED only after controller/electrical identification.
6. Verify two servo supplies, mechanics, stops and position feedback. Integrate GPIO40/D7 with the actual UNO motion state machine.
7. Have the owner review full electrical/mechanical safety before considering physical actuation.

No ESP32-S3/ESP32-CAM target build, physical camera link, sensor measurement, display output, servo movement, UNO motor movement or complete sorting cycle is claimed until separately observed and recorded.
