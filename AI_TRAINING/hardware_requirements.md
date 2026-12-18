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

### Power source (partially confirmed)
- Battery chemistry: **Lithium-ion NMC**
- Nominal voltage: **12 V** (confirmed)
- Reported current rating: **4–4.5 A** — **meaning not yet verified** (could be discharge rating, pack limit, BMS limit, or something else; do not assume continuous/peak capability)
- Cell configuration: **unknown**
- Capacity (Ah/Wh): **unknown**
- BMS specifications: **unknown**
- Connector/wire gauge: **unknown**

### Actuators / drive
- 1 × **L298N** motor driver
- 4 × **BO motors**
- 4 × **MG90S** micro servos (total confirmed; sorting-mechanism assignment pending confirmation)

### Sensors / display
- 3 × **HC-SR04** ultrasonic sensors
- 1 × **Einstronic infrared obstacle sensor module** (IR) — https://einstronic.com/product/infrared-obstacle-sensor-module/
- 1 × **Raindrop sensor module** (common type, separate detection plate + comparator board) — https://ai.thestempedia.com/example/introduction-to-raindrop-sensor/
- 1 × **Inductive proximity sensor, LJ12A3... NPN** (exact variant/datasheet pending)
- 1 × **RCWL-0516** microwave motion sensor (retained from previous project spec; verify if still in final build)
- 1 × **1.6-inch I2C OLED module** — 4-pin header `GND/VCC/SCL/SDA`, `ADD_SELECT` 0x78/0x7A (7-bit 0x3C/0x3D). Controller and resolution **not established**; see [`oled_display.md`](../DOCUMENTATION/oled_display.md). This supersedes the earlier 1.3-inch DST-013 record.

> Note: previous drafts listed 4 HC-SR04, 4 IR sensors, 6 MG905 servos, a generic 1.3" OLED and later a "DST-013" OLED. The display is now the 1.6-inch I2C module above (owner photos, 2026-12-18); the 1.3-inch DST-013 record is obsolete. Inductive sensor and RCWL-0516 retained as previously documented.

## Pin / wiring status

**No physical pin assignments are finalized in this repo.**

Do not finalize pin assignments or power wiring until actual board variants and electrical specifications are verified.

## Electrical / power-system investigation (planning — NOT validated)

### Power rails needed (functional)

| Rail / load | Typical need | Notes |
|---|---|---|
| Battery input | 12 V nominal NMC (actual range unknown without cell config) | Verify full-charge/max voltage and cutoff; NMC pack voltage can exceed nominal. |
| ESP32-S3 logic | 3.3 V logic; board input usually 5V (USB/5V pin) or 3.3V depending on board | Confirm exact ESP32-S3-N16R8 board regulator/input pins. |
| ESP32-CAM | 5V input typical (onboard regulator to 3.3V) | Confirm board variant; avoid powering from weak L298N 5V rail. |
| 4 × MG90S servos | ~4.8–6 V supply; current peaks much higher than idle | Must use dedicated servo-capable 5–6V regulator/BEC; do NOT power from ESP32 3.3V/5V pin. |
| L298N + 4 BO motors | Motor supply from battery/regulated motor rail | L298N has voltage drop and heating; confirm motor voltage rating. |
| 3 × HC-SR04 | 5V VCC typical | Echo output is 5V — needs level shifting/divider to 3.3V before ESP32-S3 GPIO. |
| Raindrop module | 3.3V preferred for ESP32 ADC compatibility | If powered at 5V, AO/DO may exceed 3.3V — unsafe for ESP32-S3. |
| IR obstacle sensor (Einstronic) | Verify module voltage (many 3.3–5V) | Verify output voltage before GPIO connection. |
| Inductive LJ12A3 NPN | Typically 6–36V sensor supply | NPN open-collector output is NOT GPIO-safe by default; needs proper interface. |
| 1.6-inch I2C OLED | I2C confirmed (4-pin GND/VCC/SCL/SDA); supply 3.3 V recommended | Controller/resolution unconfirmed; VCC tolerance, pull-ups and logic level not measured. Feed VCC from 3.3 V and do not pull SDA/SCL to 5 V. |
| RCWL-0516 | Typically 4–28V supply, 3.3V logic output (module-dependent) | Verify actual module before wiring. |

### Recommended power architecture (to validate)

1. **12V NMC battery** → main power input with fuse/switch and appropriate BMS protection (BMS unknown — verify).
2. **Buck regulator #1 (12V → 5V/6V, servo-rated, high current margin)** → MG90S servo rail only. Size for peak servo current with margin (do not use 4–4.5A battery label as proof of servo margin).
3. **Buck regulator #2 (12V → 5V, logic-rated)** → ESP32-S3 board 5V input, ESP32-CAM 5V input, HC-SR04 VCC, OLED/IR/raindrop if 5V variants (only after level checks).
4. **3.3V** → from ESP32-S3 board regulator / dedicated regulator for sensors that need 3.3V (raindrop AO reference, OLED if 3.3V).
5. **L298N motor supply** → from 12V battery rail (or appropriate motor rail) with common ground; do not power logic from L298N 5V regulator unless specifically validated under load.
6. **Common ground** across battery, buck regulators, ESP32-S3, ESP32-CAM, sensors, servos, and motor driver.

### Critical constraints

- Never power servos or DC motors directly from ESP32 GPIO / 3.3V pin.
- Do not rely on the battery's reported 4–4.5A figure without confirming what it means (continuous? peak? BMS?).
- Do not connect 5V sensor outputs directly to ESP32-S3 GPIO.
- HC-SR04 Echo **must** be level-shifted/divided to 3.3V.
- Einstronic IR module and raindrop DO/AO output voltages **must be measured** before GPIO connection.
- LJ12A3 NPN output must use a safe interface (pull-up to 3.3V with proper transistor/optocoupler wiring as per datasheet) — not direct connection.
- Keep motor and servo actuation disabled by default in firmware (`WEJ_DEBUG_NO_ACTUATION=1`, `WEJ_ENABLE_ACTUATION=0`).
- Add bulk/decoupling capacitors near servo rail and motor driver as appropriate (values pending design).
- Separate noisy motor/servo ground paths as much as practical; star ground preferred.

## AI deployment implications

- ESP32-S3-N16R8 is suitable for INT8 TFLite Micro inference (16MB flash, 8MB PSRAM).
- Tensor arena and camera buffers should be measured on-device; do not assume fit.
- Separate ESP32-CAM means image transfer protocol is required (UART recommended for first bring-up).
- Camera format (RGB565/JPEG/grayscale) depends on actual sensor/driver verification.

## Still required before hardware deployment

1. Verify exact camera sensor/driver (RHYX M21-45)
2. Confirm ESP32-S3-N16R8 board pinout and available GPIOs
3. Confirm battery cell config, capacity, BMS, connector, and true current rating
4. Select/validate 12V->5V/6V buck regulators with sufficient current margin
5. Confirm MG90S servo current draw (idle/moving/stall) and mechanical assignment
6. Confirm HC-SR04 echo level-shifter design
7. Confirm Einstronic IR output voltage and wiring
8. Confirm raindrop module variant and calibrate (dry/wet/unknown/fault)
9. Confirm LJ12A3 datasheet and safe GPIO interface
10. Confirm OLED controller + resolution (set `WEJ_OLED_PANEL_PROFILE`), supply voltage, pull-ups, and assign its two GPIOs
11. Confirm motor voltage rating and L298N wiring
12. Measure real power draw before untethered operation
