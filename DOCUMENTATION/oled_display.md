# OLED Display Subsystem — 1.6-Inch Panel

Status: **implemented and host-verified; not yet tested on hardware.**
Owner-supplied photos (2026-12-18) confirm the interface and I2C address. The
controller and resolution are **not** established, and the panel profile used
by default is an explicit, configurable assumption (see
[What is confirmed](#1-what-is-confirmed-and-what-is-not)).

This document replaces every earlier "1.3-inch DST-013" statement in this
repository. The DST-013 record described the previous 1.3-inch part and is
superseded by the 1.6-inch module described here.

---

## 1. What is confirmed and what is not

| Property | Value in the firmware | Evidence | Status |
|---|---|---|---|
| Physical size | 1.6 inch | Project owner, 2026-12-18 | **Confirmed** |
| Interface | I2C (4-wire: GND/VCC/SCL/SDA) | Owner photos: silkscreen `GND VCC SCL SDA` on the 4-pin header | **Confirmed** |
| I2C 7-bit address | `0x3C` default, `0x3D` alternate | Owner photo: silkscreen `ADD_SELECT 0X78 / 0X7A` (those are the 8-bit forms of 0x3C / 0x3D) | **Confirmed** |
| Module VCC | 3.3 V recommended (module regulator unverified) | Not measurable from photos | **Unverified** |
| Logic level | 3.3 V | Not measured; drive the bus from 3.3 V only | **Unverified** |
| I2C pull-ups | Module-provided (typical) plus ESP32 internal pull-ups as fallback | Not measured | **Unverified** |
| SDA / SCL GPIO | unassigned (`-1`) | Board pinout unknown in this repo | **Unverified** |
| Controller | `SSD1306` profile by default | Photos show the PCB, never the controller die; the same PCB markings appear on SSD1306 **and** SH1106 modules | **Not established** |
| Resolution | 128 x 64 by default | Photos show no lit pixel grid | **Not established** |
| Panel model | not recorded | FPC marking `HX116-074` (mirrored in the photo) could not be matched to a published datasheet | **Not established** |

Physical size is deliberately **not** treated as evidence for controller or
resolution: identical 4-pin I2C modules of this class ship with SSD1306,
SSD1306-clone (SSD1315), SH1106 or SH1107 controllers at 128x64 or 128x128.

### How the assumption is surfaced

* `config/display_config.h` → `WEJ_OLED_PANEL_PROFILE` selects the profile.
* `WEJ_OLED_PANEL_CONFIRMED` is `0`. Until you flip it to `1`, the boot screen
  prints `PANEL: ASSUMED` and the serial log repeats
  `panel status: OK (panel profile is an assumption)`.
* After a flash, check the panel: with the wrong profile you will see a
  2-column horizontal shift (SH1106 on the SSD1306 profile), garbage/partial
  update, or only the top half of the screen used (128x64 profile on a 128x128
  panel). Change **one** macro and rebuild.

---

## 2. Wiring

### Module pinout (from the owner's photos, silkscreen order)

The header is printed `GND VCC SCL SDA` (GND is pin 1 on this module — many
other modules reverse VCC/GND, so always read the silkscreen).

| Module pin | Connect to | Notes |
|---|---|---|
| GND | ESP32-S3 GND (same star ground as the logic rail) | Common ground is mandatory for I2C |
| VCC | **3.3 V** | Preferred, and the only option that cannot damage the bus. A module regulator input of 5 V is **not** verified for this part. |
| SCL | chosen ESP32-S3 GPIO (`WEJ_GPIO_OLED_SCL`) | Open-drain, pulled up (module pull-ups; ESP32 internal pull-ups enabled as fallback) |
| SDA | chosen ESP32-S3 GPIO (`WEJ_GPIO_OLED_SDA`) | Same |

### GPIO selection

Both pins are `-1` in `config/gpio_config.h`, exactly like every other
peripheral in this repository: **the ESP32-S3-N16R8 carrier variant is not
identified, so no pin can be chosen safely here.** The display is optional, so
an unassigned pin blocks only the display (`DISP: NOT CFG`), never the robot.

To enable the display, set both values in
[`ESP32_FIRMWARE/config/gpio_config.h`](../ESP32_FIRMWARE/config/gpio_config.h):

```c
#define WEJ_GPIO_OLED_SDA  (8)   // example only - verify on your board
#define WEJ_GPIO_OLED_SCL  (9)   // example only - verify on your board
```

Before you pick numbers, validate all of the following against **your**
board's schematic (this is the electrical validation the firmware cannot do):

- [ ] The pins are actually broken out on your board.
- [ ] They are not strapping pins (GPIO0, GPIO3, GPIO45, GPIO46 on ESP32-S3).
- [ ] They are not the native USB pins (GPIO19 = D-, GPIO20 = D+).
- [ ] They are not used by the flash/PSRAM. On N16R8 modules with **octal**
      PSRAM, additional GPIOs (commonly 33-37) are consumed internally — confirm
      for your exact module.
- [ ] They do not collide with any assigned servo, ultrasonic, RCWL or camera
      UART pin. `main.cpp` rejects duplicate assignments at startup.
- [ ] No other device on the bus uses 0x3C (or move the display to 0x3D by
      re-soldering the `ADD_SELECT` link and set `WEJ_OLED_I2C_ADDR`).
- [ ] The bus is short (< 30 cm at 400 kHz) and the module's pull-ups are
      fitted; add 4.7 kOhm pull-ups to **3.3 V** only if they are not.
- [ ] VCC is 3.3 V, and nothing on SDA/SCL is pulled to 5 V. The SSD1306-family
      inputs are not 5 V tolerant.

### Electrical summary

| Item | Requirement |
|---|---|
| Supply | 3.3 V logic rail, low current (tens of mA) |
| Logic | 3.3 V; no level shifting needed when both sides are 3.3 V |
| Bus speed | 400 kHz (`WEJ_OLED_I2C_CLOCK_HZ`) |
| Address | 0x3C (default) or 0x3D (moved link) |
| Pull-ups | Module-provided; ESP32 internal pull-ups enabled as a fallback, no 5 V pull-ups |

---

## 3. Driver architecture

```
config/display_config.h     panel profile, address, GPIO source, timing
main/oled_display.h/.cpp    controller driver: init, font, framebuffer,
                            dirty-page transfer, status/error reporting
main/oled_ui.h/.cpp         screen model: renders real application state into
                            an 8x21 character screen, owns the UI task
main/main.cpp               publishes telemetry, paints the boot checklist,
                            starts the UI task
main/master_controller.*    adds a read-only telemetry snapshot (state, class,
                            confidence, destination, counters, last error)
```

The display subsystem has **no dependency on the AI/inference layer**. It reads
a plain struct; nothing in `ai_inference.cpp` or `ai_classifier.cpp` includes
display code.

### Driver properties

| Property | Implementation |
|---|---|
| Initialisation | probe 0x3C, then 0x3D; per-profile command sequence; display RAM blanked once; failures reported as a status, never as a hang |
| Communication | I2C transport behind a `WejOledTransport` struct; ESP-IDF implementation uses `driver/i2c.h` at 400 kHz |
| Text | 5x7 font in 6 px cells, 21 columns, ASCII 0x20-0x5F with lowercase folded to uppercase |
| Framebuffer | `128 x 16` bytes of GDDRAM image (one byte per column, bit 0 = top row of the page) |
| Refreshing | per-page dirty bits; only changed pages are transmitted; a repeat flush with no changes sends **zero** bytes |
| Update scheduling | UI task, 100 ms period, core 1, priority 2 — inference keeps core 0 |
| Failure handling | `NOT CONFIGURED`, `NOT FOUND`, `BUS ERROR`, `INIT FAILED`, `DISCONNECTED`; the UI task retries every 10 s and the robot keeps running |
| Re-entrancy | one writer (the UI task) after boot; boot screens are painted synchronously before the task exists |

### Panel profiles

| Macro | Controller class | Resolution | RAM column offset | Notes |
|---|---|---|---|---|
| `WEJ_OLED_PROFILE_SSD1306_128X64` | SSD1306 / SSD1315 | 128x64 | 0 | default assumption |
| `WEJ_OLED_PROFILE_SH1106_128X64` | SH1106 | 128x64 | 2 | 132-column RAM |
| `WEJ_OLED_PROFILE_SH1107_128X128` | SH1107 | 128x128 | 0 | top 8 text rows used |
| `WEJ_OLED_PROFILE_UNCONFIRMED` | — | — | — | refuses to touch the bus |

SSD1327 (4-bit greyscale) panels are **not supported**: the framebuffer model
here is 1 bit per pixel. If your 1.6-inch panel turns out to be a 128x128
SSD1327, the driver needs a new pixel format before it can work.

---

## 4. Screens

Eight rows of 21 characters. Row 0 is inverse video on every screen. Screens
are selected from the real state machine — there is no demo cycle.

### A. Startup (boot checklist)

```
+---------------------+
|WALL-E JUNIOR        |   always, with firmware version below
|FW 0.2.0             |
|AI  : INIT           |   model init / self-test state
|CAM : INIT           |   camera UART state
|SENS: INIT           |   bin ultrasonic state
|DISP: READY          |   this panel's own state
|> AI MODEL           |   current boot step (or the failing step)
|PANEL: ASSUMED       |   unverified panel profile (or "UNAVAILABLE")
+---------------------+
```

### B. Main dashboard (standby / idle)

```
|WALL-E JR  READY     |   READY / STARTING / BUSY / FAULT / NOT READY
|AI:READY CAM:READY   |
|FILL:4/4  MOIST:N/A  |   bins actually read / raindrop not implemented
|IND:N/A   IR:N/A     |   inductive + IR not implemented
|STATE:STANDBY        |   Master Brain state
|LAST:PLASTIC 92%     |   last real model result, or "---"
|SORT:DRY/PLASTIC     |   last destination, or PENDING
|UP 00:12:33 OK3 E1   |   uptime, completed cycles, failed cycles
```

### C. Waste classification (settle / capture / decision)

```
|AI CLASSIFICATION    |
|CLASS :PLASTIC       |   wet / dry / metal / plastic, "---" if none
|CONF  :92.4%         |   model confidence, "N/A" if no valid result
|RESULT:OK            |   OK / CAM LINK / CAPTURE / BAD IMAGE / INFERENCE / NO MODEL / BAD RESULT
|MOIST :N/A           |   raindrop state, N/A while unimplemented
|OVERRIDE:N/A         |   YES / NO only when a moisture sensor can decide
|FINAL :DRY/PLASTIC   |   routing decision, PENDING before a decision
|MODEL:LOCAL INT8     |   inference runs on the ESP32-S3
```

### D. Robot operation (sorting)

```
|SORTING:METAL        |
|STEP  :PAN SETTLE    |   current Master Brain step
|CMD P045 T030        |   COMMANDED angles - never a measured position
|CONFIRM:NO FB        |   PASS / FAIL / NO FB (this build has no feedback)
|BIN METAL:42%        |   only after a real ultrasonic reading, else "N/A"
|DRIVE :N/A           |   L298N drive not implemented in firmware
|SORT  :CONFIRMED     |   post-sort sweep done, else IN PROGRESS
|STATE :BIN CHECK     |
```

### E. Error / recovery

```
|SYSTEM ERROR         |
|Pan position not conf|   real Master Brain error text (clipped to 21 cols)
|AI:READY CAM:ERROR   |
|SENS:READY DISP:OK   |
|RECOVERY:RE-ARM      |   SAFE HOLD / RE-ARM / STOPPED
|ACTUATION:LOCKED     |
|SEE SERIAL LOG       |
|UP 00:03:21          |
```

The error screen holds for 5 s after a recoverable failure, then the dashboard
returns. With `WEJ_MASTER_NOT_READY` (startup blocked) it stays up
indefinitely and shows `RECOVERY:STOPPED`.

---

## 5. How the display is wired into the ESP32-S3 application

### Boot order (all stages visible on the panel)

1. `app_main` publishes an initial boot state and initialises the display first,
   so it can act as the boot console.
2. `wej_master_start()` → `init_hardware()` walks and paints each step:
   `AI MODEL` → `AI SELF TEST` → `GPIO MAP` → `CAMERA LINK` →
   `BIN SENSORS` → `SERVO DRIVER`. A failure paints the failing step and the
   Master Brain enters `NOT_READY`.
3. The UI task starts and becomes the only writer of the panel.
4. The main loop ticks the Master Brain every 20 ms and publishes a telemetry
   snapshot every 100 ms.

### Data flow

```
capture_and_classify() ─┐
servo_write/confirm    ─┼─→ g_ui (WejUiState) ─→ wej_ui_set_state() [mutex]
ultrasonic readings    ─┤                               │
module status queries  ─┘                               ▼
                                          UI task (core 1, 100 ms)
                                          wej_ui_render() → WejScreen
                                          wej_oled_render_screen() → GDDRAM
                                          wej_oled_flush() → dirty pages only
```

`wej_master_telemetry()` copies the state machine's own record
(state, model class, confidence, classification status, destination,
low-confidence flag, per-bin fill readings, cycle counters, last error and its
timestamp). Nothing on the panel is generated by the UI.

### Real workflow → displayed state

| Real event | Screen / field |
|---|---|
| startup stages | boot checklist rows 2-6 |
| model loaded and known-image self-test passed | `AI: READY` |
| camera UART initialised | `CAM: READY` |
| trigger accepted, object settling | classification screen, `CLASS :---` |
| image received, preprocessed, inferred | `CLASS`, `CONF`, `RESULT:OK` |
| sensor-based adjustment | `MOIST` / `OVERRIDE` (currently `N/A`, see limitations) |
| final routing decision | `FINAL` / `SORTING:` |
| servo commands issued | `CMD P…T…`, `CONFIRM:…` |
| post-sort ultrasonic sweep | `BIN <name>:<n>%` or `BIN :N/A` |
| cycle confirmed / return to idle | dashboard `OK<n>`, `LAST:`, `SORT:` |
| any failure | error screen with the real message, recovery state, counters |

### Failure isolation

The display is an output peripheral:

- a missing/absent panel never prevents model init, camera init, sensor init or
  sorting;
- `required_pins_configured()` deliberately **excludes** the two OLED pins;
- the UI task never blocks the main loop (it owns its own buffer and task);
- if the panel disappears mid-run, `wej_oled_flush()` returns false, the status
  becomes `DISCONNECTED`, the UI keeps rendering into RAM, the same screen is
  mirrored to the serial log, and re-init is retried every 10 s.

---

## 6. Build, flash and verify

### Build (ESP-IDF 5.x, ESP32-S3)

```bash
cd ESP32_FIRMWARE
idf.py set-target esp32s3
idf.py build
idf.py -p <PORT> flash monitor
```

Dependencies: `espressif/esp-tflite-micro ^1.4.4` (already in
`main/idf_component.yml`); the display uses `driver/i2c.h` from the bundled
`driver` component — no extra component is required.

### Wiring bring-up order

1. Power the module at 3.3 V with GND, display disconnected from the ESP32.
2. Set `WEJ_GPIO_OLED_SDA` / `WEJ_GPIO_OLED_SCL`, rebuild, flash.
3. Watch the serial log:
   - `panel status: OK` → the panel ACKed and accepted its init sequence.
   - `NOT CONNECTED` → no ACK at 0x3C/0x3D: check SDA/SCL, VCC, ADD_SELECT link.
   - `NOT CONFIGURED` → pins still `-1` (or profile set to UNCONFIRMED).
   - `BUS ERROR` → the I2C peripheral could not be configured.
4. Confirm the boot checklist appears, then confirm the panel profile using the
   symptoms in [section 1](#1-what-is-confirmed-and-what-is-not).
5. Only then set `WEJ_OLED_PANEL_CONFIRMED 1`.

### Host verification (no hardware needed)

```bash
cd ESP32_FIRMWARE/tests
./run_host_tests.sh              # 9 passing suites (4 of them OLED)
./build_app_sources_host_check.sh # compiles every app source as ESP_PLATFORM
```

`run_host_tests.sh` covers: init sequence bytes, page addressing, glyph pixels,
inverse rows, separators, dirty-page suppression (no repeated full refresh),
clipping, alternate address, absent panel, bus error, mid-run disconnect and
recovery, SH1106 column offset, the unconfigured-pins path, every screen's text,
screen-selection priority, and a closed loop against the real Master Brain.

`build_app_sources_host_check.sh` type-checks the ESP-IDF code paths with the
shims in `tests/mock_idf`. **Neither replaces an `idf.py build`, and neither
proves the physical panel works.**

---

## 7. Known limitations

1. **Panel controller and resolution are unconfirmed.** The default
   `SSD1306 128x64` profile is an assumption. Verify against the module's
   datasheet or seller listing and set `WEJ_OLED_PANEL_CONFIRMED 1`.
2. **No physical test has been performed.** Nothing in this repository proves
   the panel lights up, that 0x3C is the address on your unit, or that the
   module tolerates 3.3 V VCC (it is the safe choice in any case).
3. **GPIOs remain unassigned.** The display cannot work until you set the two
   pins after validating them against your board.
4. **SSD1327 (4-bit greyscale) is unsupported**, as is any SPI variant. A 1.6"
   panel can be either, so confirm the controller before assuming the current
   driver applies.
5. **The layout is designed for 64 px height (8 rows).** On a 128x128 profile
   the top 8 rows are used and the rest is cleared.
6. **Moisture override is displayed as `N/A`.** The raindrop and inductive
   drivers in `main/raindrop_sensor.cpp` / `main/inductive_sensor.cpp` are
   stubs and their pins are unassigned, so no moisture override can occur. The
   conservative decision layer in `main/classification_logic.cpp`
   (`wej_decide()`) exists but is **not** in the Master Brain's path; the
   current path is camera → classifier → confidence gate → destination mapping.
   The display therefore reports `MOIST :N/A` and `OVERRIDE:N/A` instead of
   inventing a sensor value.
7. **Bin levels show `N/A` until a sweep succeeds.** They are only rendered from
   `WejFillReading` data produced by the real ultrasonic driver.
8. **`DRIVE :N/A`** — the L298N/BO-motor drive is not implemented in firmware.
9. **Servo `CONFIRM:NO FB`** — this design has no position feedback, so
   confirmation always fails; the panel shows the commanded angle, and the
   Master Brain refuses to claim a confirmed position.
10. **`driver/i2c.h` (legacy API)** is used, matching the rest of the firmware.
    ESP-IDF 5.x emits a deprecation warning; migrating to `driver/i2c_master.h`
    is a separate change.
11. **`tests/fixtures/known_image.rgb` is corrupt** (pre-existing, unrelated to
    the display): a UTF-8 text round-trip replaced binary bytes with `EF BF BD`,
    so `test_preprocessing_parity` cannot pass. Regenerating it needs the
    original source JPEG.
