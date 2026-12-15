# Hardware Requirements — Wall-E Junior

## Confirmed hardware (from project owner)

### Main AI controller
- **ESP32-S3-N16R8**
  - 16 MB flash
  - 8 MB PSRAM
- Arduino IDE installed on development computer
- ESP32 Arduino board package **not installed yet**

### Camera subsystem (separate from ESP32-S3)
- Separate **ESP32-CAM** board
- **ESP32-CAM-MB** USB programming adapter
- Camera marking: **RHYX M21-45**
- Exact image sensor identity **not independently verified**
- Camera is **not connected** to ESP32-S3 yet

**Do not assume** the camera is OV2640 or GC2145 based only on marking. Verify sensor identity and supported driver before finalizing capture format.

### Other hardware
- 1 × L298N motor driver
- 4 × BO motors
- 6 × MG905 servos (2 intended for sorting)
- 4 × HC-SR04 ultrasonic sensors
- 4 × IR sensors
- 1 × raindrop sensor (plate + comparator module)
- 1 × inductive proximity sensor, **LJ12A3... NPN**
- 1 × RCWL-0516
- 1 × 1.3-inch OLED display
- Battery-powered system; **exact battery voltage unknown**

## Pin / wiring status

**No physical pin assignments are finalized in this repo.**

Do not finalize pin assignments or power wiring until actual board variants and electrical specifications are verified.

## Electrical safety notes (must follow)

- ESP32-S3 GPIO/ADC is **3.3V** logic. Do not feed 5V signals.
- Raindrop sensor: power at **3.3V** when reading AO with ESP32-S3 ADC.
- Inductive sensor (LJ12A3 NPN, typical 6-36V supply): **do not connect NPN output directly to ESP32-S3 GPIO** without confirming signal level. Use a safe interface (optocoupler / level shifting / transistor stage) per verified datasheet.
- MG905 servos draw significant current; use separate servo power supply with common ground.
- L298N/BO motors require motor supply; keep logic and motor power properly managed.
- Battery voltage is unknown — verify before connecting regulators/servos/motors.

## AI deployment implications

- ESP32-S3-N16R8 is suitable for INT8 TFLite Micro inference (16MB flash, 8MB PSRAM).
- Tensor arena and camera buffers should be measured on-device; do not assume fit.
- Separate ESP32-CAM means image transfer protocol is required (UART recommended for first bring-up).
- Camera format (RGB565/JPEG/grayscale) depends on actual sensor/driver verification.

## Still required before hardware deployment

1. Verify exact camera sensor/driver (RHYX M21-45)
2. Confirm ESP32-S3 board pinout and available GPIOs
3. Confirm raindrop sensor module variant and calibrate (dry/wet/unknown/fault)
4. Confirm inductive sensor datasheet and safe GPIO interface
5. Confirm servo model voltage/current and mechanical angles
6. Confirm battery voltage and power regulation plan
7. Confirm motor wiring and L298N enable/pin mapping
