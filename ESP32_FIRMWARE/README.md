# ESP32-S3 Firmware

Firmware for Wall-E Junior (ESP32-S3-N16R8 target, 16MB flash / 8MB PSRAM confirmed).

## Status

- ✅ Classification/decision logic implemented + host-tested (camera + raindrop + inductive, safe UNKNOWN defaults)
- ✅ Camera transfer protocol implemented + host-tested (CRC16 framed packets, chunk/meta/ack)
- ✅ Image preprocessing implemented + host-tested (RGB565->RGB888, bilinear resize, int8 quantization)
- ✅ TFLite Micro inference code implemented for ESP-IDF (`ai_inference.cpp`, real TFLM path when headers+model present)
- ✅ Real inference pipeline wired in `main.cpp` (simulated prediction removed; known-image self-test = diagnostic mode)
- ✅ INT8 model artifacts committed in `model/` (model_data.cc/.h, tflite, labels, meta, known-image fixture)
- ✅ ESP-IDF project files present (`CMakeLists.txt`, `main/idf_component.yml` -> `espressif/esp-tflite-micro ^1.4.4`, `sdkconfig.defaults`)
- ✅ Quantization constants verified + enforced at runtime (input 0.0078431377/-1, output 0.00390625/-128)
- ✅ Tensor arena 768 KB, allocated in PSRAM at runtime (768 KB default; measured usage printed at init)
- ✅ Actuation disabled by default (`WEJ_DEBUG_NO_ACTUATION=1`, `WEJ_ENABLE_ACTUATION=0`)
- ⚠️ Camera capture driver integration: stub (depends on actual sensor/board)
- ⚠️ Raindrop/inductive ADC/GPIO wiring: stubs (pins/levels not confirmed)
- ⚠️ Servo PWM control: stub
- ⚠️ Not built/flashed on real ESP32-S3 in this environment (ESP-IDF toolchain download blocked in sandbox - see `reports/idf_build_attempt_*`)

## ESP-IDF build (target: ESP32-S3)

```bash
cd ESP32_FIRMWARE
idf.py set-target esp32s3        # requires ESP-IDF v5.x installed
idf.py build                     # fetches espressif/esp-tflite-micro ^1.4.4 via
                                 # main/idf_component.yml (needs internet once)
idf.py -p <PORT> flash monitor
```

On boot the firmware prints a banner with quantization constants, runs the
**known-image self-test** (real TFLite Micro inference on the committed
fixture, compared against desktop INT8 expected probabilities: `MATCH`/
`MISMATCH` per class), then runs the camera cycle (falls back to the
diagnostic when the camera is not present). Tensor-arena usage is printed at
init (`wej_ai_arena_used_bytes`).

### Model regeneration (training pipeline -> firmware artifacts)

```bash
# after AI_TRAINING/train.py + evaluate.py + export_model.py:
.venv/bin/python AI_TRAINING/tools/make_known_image_fixture.py \
    --image AI_TRAINING/dataset/processed/test/<class>/<file>
```

`export_model.py` already copies `model_data.cc/.h`, `labels.h/.txt`,
`model_meta.json` and `wall_e_junior_int8.tflite` into `ESP32_FIRMWARE/model/`
(all committed - required to reproduce the firmware build).

## Host tests

```bash
g++ -std=c++17 -Wall -Wextra -pedantic -I. \
  ESP32_FIRMWARE/tests/test_classification_logic.cpp \
  ESP32_FIRMWARE/main/classification_logic.cpp \
  -o /tmp/test_classification_logic && /tmp/test_classification_logic

g++ -std=c++17 -Wall -Wextra -pedantic -I. \
  ESP32_FIRMWARE/tests/test_camera_protocol.cpp \
  ESP32_FIRMWARE/main/camera_protocol.cpp \
  -o /tmp/test_camera_protocol && /tmp/test_camera_protocol

g++ -std=c++17 -Wall -Wextra -pedantic -I. \
  ESP32_FIRMWARE/tests/test_image_processing.cpp \
  ESP32_FIRMWARE/main/image_processing.cpp \
  -o /tmp/test_image_processing && /tmp/test_image_processing
```

## Confirmed hardware (update)

- ESP32-S3-N16R8 (16MB flash, 8MB PSRAM) main controller
- Separate ESP32-CAM + ESP32-CAM-MB (RHYX M21-45 marking, sensor unverified)
- 12V Li-ion NMC battery (nominal 12V confirmed; 4–4.5A rating meaning unverified)
- 4 × MG90S servos, L298N + 4 × BO motors
- 3 × HC-SR04 ultrasonic sensors
- 1 × Einstronic IR obstacle sensor module
- 1 × raindrop sensor module (separate plate)
- 1 × LJ12A3 NPN inductive proximity sensor
- 1 × DST-013 OLED
- RCWL-0516 (previously documented; verify if in final build)

## Safety

- No 5V to ESP32-S3 GPIO/ADC.
- HC-SR04 ECHO is typically 5V: level-shift/divide before ESP32-S3 GPIO.
- Inductive LJ12A3 NPN output must be level-verified before GPIO connection.
- Verify Einstronic IR and raindrop module output voltages before GPIO connection.
- Never power servos/DC motors from ESP32 GPIO. Use separate regulated servo rail + common ground.
- 12V NMC battery rating is not a verified continuous/peak guarantee; validate power budget.
- Keep actuation disabled until hardware is validated (`WEJ_DEBUG_NO_ACTUATION=1`, `WEJ_ENABLE_ACTUATION=0`).
