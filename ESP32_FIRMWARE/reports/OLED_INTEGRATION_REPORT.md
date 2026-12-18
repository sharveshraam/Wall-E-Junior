# 1.6-Inch OLED — Integration and Verification Report

Date: 2026-12-18
Branch: `arena/47928a00-wall-e-junior`
Scope: replace the outdated "1.3-inch DST-013" display record, implement a
modular OLED driver, and integrate it into the real ESP32-S3 Master Brain.

> **Verification boundary.** Everything below was verified on a host with the
> real firmware sources and a simulated I2C panel. **No ESP32-S3 hardware and no
> physical OLED were available.** An `idf.py build` could not be run in this
> sandbox because the Espressif toolchain hosts are unreachable (see
> [Build verification](#build-verification)). Nothing here proves that the
> physical panel lights up.

---

## 1. Display specifications — established vs. still unconfirmed

Source: two owner photographs (2026-12-18) of the module's front and back.

| Property | Result | Evidence |
|---|---|---|
| Physical size | **1.6 inch** | Owner statement; not measurable from the photo |
| Interface | **I2C, 4-wire** | Silkscreen `GND VCC SCL SDA` on the 4-pin header |
| I2C address | **0x3C default / 0x3D alternate** | Silkscreen `ADD_SELECT 0X78 / 0X7A` — the 8-bit forms of 0x3C / 0x3D |
| Controller | **Not established** | PCB carries no controller marking; identical markings exist on SSD1306 and SH1106 modules |
| Resolution | **Not established** | Display unpowered in the photo; no pixel grid or size reference |
| Module VCC | **Not measured** — 3.3 V used | No regulator marking legible |
| Logic level | **Not measured** — 3.3 V assumed safe | SSD1306-family inputs are 3.6 V max |
| Panel/FPC marking | `HX116-074` (mirrored) | No published datasheet match found |

Consequence: the firmware ships `SSD1306 128x64` as a **named assumption**
(`WEJ_OLED_PANEL_PROFILE`) with `WEJ_OLED_PANEL_CONFIRMED 0`. The boot screen
prints `PANEL: ASSUMED`, and the profile can be switched to SH1106 128x64 or
SH1107 128x128 by changing one macro.

The old "DST-013 / 1.3-inch" identification is removed everywhere except in
explicit historical notes.

---

## 2. Files created or modified

### Created

| File | Purpose |
|---|---|
| `config/display_config.h` | Panel profile, resolution, address, GPIO source, timing, task settings — every property separated |
| `main/oled_ui.h`, `main/oled_ui.cpp` | Screen model, five screens, screen selection, UI task and state publication |
| `tests/test_oled_display.cpp` | Driver test against a simulated panel (bytes on the wire) |
| `tests/test_oled_sh1106.cpp` | Proves the SH1106 profile changes the wire format |
| `tests/test_oled_unconfigured.cpp` | Unassigned pins ⇒ no bus traffic, robot unaffected |
| `tests/test_oled_ui.cpp` | Screen content + closed loop against the real state machine |
| `tests/run_host_tests.sh` | Runs all 9 host suites |
| `tests/build_app_sources_host_check.sh` | Compiles every app source as `ESP_PLATFORM` |
| `tests/mock_idf/**` | Compile-only ESP-IDF shims (never linked into firmware) |
| `DOCUMENTATION/oled_display.md` | Full subsystem documentation |
| `reports/OLED_INTEGRATION_REPORT.md` | This report |

### Modified

| File | Change |
|---|---|
| `main/oled_display.h`, `main/oled_display.cpp` | Rewritten: profiles, probe of both addresses, GDDRAM framebuffer, 5x7 font, dirty-page transfer, status model, injectable transport, `flush()`/`clear()`/`text()`/`hline()` API |
| `main/main.cpp` | Display initialised first as the boot console; staged boot checklist; telemetry publication; UI task start; **display failure is no longer fatal**; OLED pins removed from the required pin set; RCWL pin-mask shift made warning-clean |
| `main/master_controller.h/.cpp` | Added `WejMasterTelemetry` (state, class, confidence, classification status, destination, bin readings, cycle counters, last error + timestamp) and `wej_master_telemetry()`; counters updated in `report()`, errors recorded in `fail_cycle()` |
| `config/gpio_config.h` | OLED pin defaults kept at `-1` but made overridable for tests; documented that they are not required pins |
| `main/CMakeLists.txt` | Added `oled_ui.cpp` |
| `README.md`, `DOCUMENTATION/architecture.md`, `DOCUMENTATION/hardware_requirements.md`, `AI_TRAINING/hardware_requirements.md`, `DOCUMENTATION/AI_MODEL_INTEGRATION_STATUS.md`, `DEPLOYMENT/flash_instructions.md`, `ESP32_FIRMWARE/README.md` | 1.6-inch facts, corrected GPIO/electrical guidance, removed obsolete 1.3-inch/DST-013 claims, documented the integration |

### Deliberately unchanged

`ai_inference.cpp`, `ai_classifier.cpp`, `image_processing.cpp`,
`prediction_handler.cpp`, `classification_logic.cpp`, the model artifacts, the
camera protocol and the servo/ultrasonic drivers. Class order (wet, dry, metal,
plastic), 96x96 RGB preprocessing, INT8 quantisation parameters and the
confidence gate are untouched. The display reads state; it never changes it.

---

## 3. Outdated references removed

| Location | Before | After |
|---|---|---|
| `README.md` | "1 × DST-013 OLED display" | 1.6-inch I2C OLED, address confirmed, controller/resolution not established |
| `README.md` status | "OLED driver … still missing" | OLED subsystem implemented + host-tested, not hardware-tested |
| `DOCUMENTATION/hardware_requirements.md`, `AI_TRAINING/hardware_requirements.md` | "1 × DST-013 OLED display", "generic 1.3\" OLED", "Confirm DST-013 OLED voltage/interface" | 1.6-inch module + controller/resolution/pull-up/GPIO action item |
| `DOCUMENTATION/architecture.md` | "SSD1306-compatible OLED driver"; "OLED module/address … not checked" | OLED subsystem description; interface/address confirmed, controller/resolution and GPIOs not |
| `DOCUMENTATION/AI_MODEL_INTEGRATION_STATUS.md` | "SSD1306-compatible I2C display driver … exact display module/address unverified" | Display integrated + host-verified; interface/address confirmed; hardware unverified |
| `DEPLOYMENT/flash_instructions.md` | "Confirm OLED interface/controller and integrate its driver" | Profile selection + GPIO assignment steps, linked to the new doc |
| `ESP32_FIRMWARE/README.md` | "SSD1306-style I2C OLED driver" | Profile-driven driver + UI + tests |

---

## 4. GPIO and wiring

All pins remain **unassigned (`-1`)** because the ESP32-S3-N16R8 carrier
variant is still unknown. The display is optional, so its pins are excluded
from the required-pin set: unassigned OLED pins produce `DISP: NOT CFG` and
nothing else.

| Signal | Firmware symbol | Value |
|---|---|---|
| OLED SDA | `WEJ_GPIO_OLED_SDA` | `-1` (set after validating the board) |
| OLED SCL | `WEJ_GPIO_OLED_SCL` | `-1` |
| VCC | — | 3.3 V |
| Address | `WEJ_OLED_I2C_ADDR` / `_ALT` | 0x3C / 0x3D |
| Bus | `WEJ_OLED_I2C_PORT`, `WEJ_OLED_I2C_CLOCK_HZ` | I2C0, 400 kHz |

Validation required before assigning pins (documented as a checklist in
`DOCUMENTATION/oled_display.md`): broken out on the board, not strapping pins
(GPIO0/3/45/46), not USB (19/20), not consumed by octal PSRAM/flash, no
duplicate with servo/ultrasonic/RCWL/camera UART, no address clash at 0x3C.

---

## 5. Driver implementation summary

* **Layering**: `oled_display` (controller) ← `oled_ui` (screens) ← `main.cpp`
  (telemetry publisher). No AI code includes display code.
* **Init**: probe 0x3C, then 0x3D; per-profile command sequence; RAM blanked
  once; every failure is a status (`NOT CONFIGURED`, `NOT FOUND`,
  `BUS ERROR`, `INIT FAILED`, `DISCONNECTED`).
* **Framebuffer**: GDDRAM image (1 byte per column, bit 0 = top row),
  128x16 bytes, 5x7 font in 6 px cells, 21 columns × 8 rows.
* **Efficiency**: per-page dirty bits; an unchanged screen sends **zero**
  bytes; a full refresh is 8 pages × (3 command bytes + 128 data bytes).
* **Scheduling**: dedicated FreeRTOS task, 100 ms period, **core 1**, priority
  2, 4 KB stack — inference stays on core 0 in the main task.
* **Failure isolation**: init failure never blocks boot; a mid-run failure sets
  `DISCONNECTED`, keeps rendering into RAM, mirrors the screen to the serial
  log, and retries every 10 s.
* **Testability**: the I2C transport is injectable, so the host tests exercise
  the real driver against a simulated panel.

---

## 6. How the OLED is integrated into the brain

1. `app_main` initialises the display first and paints the boot screen.
2. `wej_master_start()` → `init_hardware()` walks `AI MODEL` → `AI SELF TEST`
   → `GPIO MAP` → `CAMERA LINK` → `BIN SENSORS` → `SERVO DRIVER`, painting each
   stage; a failure paints the failing step and the brain enters `NOT_READY`.
3. The UI task starts and becomes the single writer of the panel.
4. The main loop ticks the Master Brain every 20 ms and publishes telemetry
   every 100 ms under a mutex.
5. The UI selects a screen from the real state (boot → dashboard → classify →
   operation → error) and renders only changed pages.

### Real states displayed

| Source | Displayed as |
|---|---|
| `wej_classifier_init()` / known-image self-test | `AI: READY / INIT / ERROR` |
| `wej_camera_init()`, `wej_camera_last_error()` | `CAM: READY / NO LINK / ERROR` |
| `wej_ultrasonic_init()` + per-bin `WejFillReading` | `FILL:n/4`, `BIN <name>:<n>%` or `N/A` |
| `WejMasterState` | state name on dashboard/operation |
| `model_class`, `confidence`, `classification_status` | `CLASS`, `CONF`, `RESULT` |
| `destination`, `low_confidence_fallback` | `FINAL`, `SORT`, fallback marker |
| commanded servo angles + confirmation result | `CMD P…T…`, `CONFIRM:PASS/FAIL/NO FB` |
| cycle counters, last error | `OK<n> E<n>`, error screen text, recovery state |
| OLED driver status | `DISP:`, `PANEL: ASSUMED / UNAVAILABLE` |

Deliberately **not** displayed because no real source exists: moisture/inductive
readings (`N/A`), bin fill without a successful sweep (`N/A`), drive state
(`N/A`), servo position (`NO FB`), and the moisture override (`N/A`).

---

## 7. Tests performed

`cd ESP32_FIRMWARE/tests && ./run_host_tests.sh`

```
test_camera_protocol              PASS
test_classification_logic         PASS  (18 cases)
test_image_processing             PASS
test_master_controller            PASS
test_ultrasonic_controller        PASS
test_oled_display                 PASS  (10 cases)
test_oled_sh1106                  PASS
test_oled_unconfigured            PASS
test_oled_ui                      PASS  (screens + two closed-loop scenarios)
test_preprocessing_parity         KNOWN PRE-EXISTING FAILURE (corrupt fixture)

host tests: 9 passed, 0 failed, 1 known pre-existing
```

### OLED driver (`test_oled_display`)

| Case | Result |
|---|---|
| Init sequence emitted (display off → charge pump → … → display on), all to 0x3C, 8-page blanking | PASS |
| Glyph pixels match the font bit-for-bit; spacing column blank | PASS |
| Inverse header row and separator line | PASS |
| Overlong text clipped inside the panel width | PASS |
| Absent panel ⇒ `NOT CONNECTED`, **no bus traffic** | PASS |
| Alternate address 0x3D discovered and used | PASS |
| Bus install failure ⇒ `BUS ERROR`, no traffic | PASS |
| Mid-run disconnect ⇒ `DISCONNECTED`, no false recovery, re-init works | PASS |
| `clear()` marks all pages exactly once | PASS |
| Page addressing `0xB0|page`, column low/high nibbles | PASS |

### Profile and configuration

| Case | Result |
|---|---|
| SH1106: `0xAD 0x8B` DC-DC enable, 2-column RAM offset on every page | PASS |
| Repository default (OLED pins `-1`): `NOT CONFIGURED`, zero bus writes, UI still renders, no crash | PASS |

### UI (`test_oled_ui`)

| Case | Result |
|---|---|
| Boot checklist shows branding, AI/camera/sensor/display states, current stage, `PANEL: ASSUMED` / `UNAVAILABLE` | PASS |
| Dashboard shows state, AI/CAM, real fill count, `MOIST:N/A`, `IND:N/A`, `IR:N/A`, last result, destination, counters, uptime | PASS |
| Classification screen shows class/confidence/result/moisture/override/final decision | PASS |
| Operation screen shows step, commanded angles, confirmation, measured bin level or `N/A`, `DRIVE:N/A`, sort status | PASS |
| Error screen shows the real message, subsystem matrix, recovery state; 5 s hold; `NOT_READY` persists | PASS |
| Screen selection follows the state machine (classify vs operation vs dashboard) | PASS |
| **Closed loop**: startup → standby dashboard → trigger → classification with the real `capture_and_classify()` output → operation steps → completion `OK1` → dashboard | PASS |
| **Closed loop**: missing servo feedback (this hardware) ⇒ `NOT_READY` + `RECOVERY:STOPPED`, never "READY" | PASS |
| **Closed loop**: servo command failure ⇒ error screen with the real Master Brain message, failed cycle counted | PASS |

### Non-blocking behaviour

The UI task is separate from the inference task and shares state through a
mutex-protected snapshot, so no inference pass waits on I2C. On the host the
driver is also proven to send nothing when the screen has not changed, which is
the property that keeps bus traffic away from the inference path in practice.
This is a structural guarantee plus byte-level evidence — **not** a timing
measurement on an ESP32-S3.

---

## 8. Build verification

| Check | Result |
|---|---|
| `tests/build_app_sources_host_check.sh` (all 14 app sources compiled as `ESP_PLATFORM` against IDF shims, `-Wall -Wextra`) | **PASS, no warnings** |
| `tests/build_tflm_host.sh` with esp-tflite-micro v1.4.4 (AI path unchanged) | **PASS** — embedded model loads, quant params verified, argmax `metal` matches, max probability delta 0.015626 ≤ 0.05, arena 105,504 / 786,432 B. (Its separate known-image RGB preview step fails on the corrupt fixture documented below.) |
| `idf.py set-target esp32s3 && idf.py build` | **BLOCKED in this sandbox** |
| Evidence | `curl https://dl.espressif.com/dl/esp-idf/` → `SSL_ERROR_SYSCALL` (exit 35), re-checked 2026-12-18. Earlier session: `idf_tools.py install` failed on GitHub release-asset TLS EOF ×3, `install-python-env` failed on `dl.espressif.com` TLS EOF (`reports/idf_build_attempt_SUMMARY.txt`). |

The ESP-IDF code paths (I2C driver, FreeRTOS task, GPIO config) are therefore
type-checked but **not** linked by the real toolchain. On a machine with
ESP-IDF 5.x the build is:

```bash
cd ESP32_FIRMWARE && idf.py set-target esp32s3 && idf.py build
```

`ai_inference.cpp` is excluded from the shim check (it needs the real
esp-tflite-micro headers); it is unchanged and still covered by
`tests/build_tflm_host.sh`.

---

## 9. Still requiring physical hardware confirmation

1. **Controller and resolution** of the 1.6-inch panel — set
   `WEJ_OLED_PANEL_PROFILE`, then `WEJ_OLED_PANEL_CONFIRMED 1`.
2. **That the panel responds at 0x3C** on your unit (the `ADD_SELECT` link may
   be fitted on the 0x7A side ⇒ 0x3D; the driver probes both).
3. **Module VCC tolerance** and whether an onboard regulator exists. 3.3 V was
   chosen as the safe rail; confirm before considering 5 V.
4. **I2C pull-ups and signal integrity** at your wiring length.
5. **Two GPIO numbers** for SDA/SCL, validated against the actual board.
6. **The physical display content** (orientation, contrast, absence of the
   2-column SH1106 shift).
7. **OLED non-interference on target**: the task split and dirty-page scheme are
   designed for it, but real inference latency with the display active must be
   measured on the board.
