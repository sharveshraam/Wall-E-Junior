# Embedded AI model integration status

## Current result (assigned branch)

The actual trained INT8 deployment artifact was selectively copied from the fetched source ref into the assigned branch `arena/c6d46941-wall-e-junior`. The source branch `arena/52f9a5a2-wall-e-junior` was only read; it was not checked out, reset, merged, committed to, or otherwise modified.

- TFLite: `ESP32_FIRMWARE/model/wall_e_junior_int8.tflite` (307,200 bytes)
- Embedded C array: `ESP32_FIRMWARE/model/model_data.cc/.h`
- Labels/config/metadata and known-image diagnostic fixture: under `ESP32_FIRMWARE/model/`
- RGB source, expected quantized input, expected output probabilities: `ESP32_FIRMWARE/tests/fixtures/`
- Model input: `[1,96,96,3]`, int8 RGB; input scale `0.0078431377`, zero point `-1`
- Model output: `[1,4]`, int8; output scale `0.00390625`, zero point `-128`
- Output order: `wet`, `dry`, `metal`, `plastic`
- TFLite SHA-256: `f7675110409c282a39d8fff131c61ebd0c00d95c8de72a3267367491951a8bb9`

The source integration report says the checked-in deployment weights were retrained after a workspace reset using the same pipeline/config/dataset and therefore differ from the earlier delivered weights. Treat this as the reported retrained artifact, not as bit-identical to the prior model.

## Verified in this working tree

- Independently extracted the C-array hex bytes and compared all bytes with the `.tflite`: exact match, 307,200 bytes, same SHA-256.
- Ran firmware preprocessing against the committed 524×524 RGB fixture: 196/27,648 int8 values differed from desktop output, all by at most 2 LSB; fixture tolerance passed.
- Built Espressif `esp-tflite-micro` v1.4.4 for the host and initialized the actual embedded model. Host arena usage: 105,504 / 786,432 bytes.
- Real known-image host inference passed: class argmax `metal` matched; maximum output-probability delta from the committed fixture was 0.015626 (limit 0.05).
- Ran the complete host RGB888 → firmware resize/quantize → classifier → TFLM path on the committed source image; it returned `metal` and passed.
- Existing host camera protocol, classification, image-processing, Master Brain, and ultrasonic filter tests passed. Updated Master Brain coverage verifies high-confidence `dry` is not equated with the Paper/Other physical destination and produces no servo motion.

Commands used include the host-test commands described in `ESP32_FIRMWARE/README.md` and:

```sh
TFLM=/tmp/wej-tflm-1.4.4 OUT=/tmp/wej_model_infer \
  bash ESP32_FIRMWARE/tests/build_tflm_host.sh
```

## Integration and safety policy

- `ai_classifier.cpp` feeds camera RGB565/RGB888 frames through the model's RGB preprocessing contract and then local TFLM inference on the ESP32-S3. Failures remain explicit classification errors; they are not converted to low-confidence predictions.
- The Master Brain state machine remains the controller. The app has a known-image startup self-test; this tests a host/device model path only and never proves a camera capture or physical mechanism.
- Dataset label review: RealWaste Food Organics→`wet` and Cardboard/Paper→`dry` are weak category proxies, not ground-truth moisture labels. TrashBusters maps cardboard/paper→`dry`, glass/metal→`metal`, and plastic→`plastic`; it contributes no `wet` images. Therefore high-confidence `dry` remains unmapped to a physical destination and fails closed pending product-policy confirmation. The four class names/order remain unchanged.
- Servo PWM/API acceptance is not position feedback. The current MG90S adapter's confirmation callback always returns false. No claim of physical motion is made.

## Hardware/build limitations (not completed)

- `idf.py` is not installed/available in this environment. ESP-IDF compilation, link, flashing, and on-device TFLM inference were not run.
- The repository identifies an ESP32-S3-N16R8 module but not the exact carrier/breakout pinout. GPIO40 is reserved for the owner-specified rover-request output; all other S3 peripheral GPIOs remain `-1`. Required-pin and servo-feedback interlocks intentionally prevent standby.
- The S3 UART receiver and matching ESP32-CAM sender source are both present, along with protocol framing, bounded reassembly, timeouts, and ACK/NACK. Neither target has been built in this environment, and end-to-end UART/camera interoperability remains unverified.
- An optional OLED UI hook and four HC-SR04-style partition interfaces are present. In the safe-default AI diagnostic mode, optional peripherals are reported individually but not initialized; the four sensor pin pairs remain unassigned. The nominal 1.6-inch OLED controller, resolution, voltage/logic limits, address and wiring remain unverified, so the legacy SSD1306 backend is disabled. Sensor wiring, Echo level shifting, and reliable operation at 1 cm are unverified.
- Rover request output uses GPIO40 active-HIGH for 250 ms then LOW, but the checked-in safe defaults suppress actuation. The Arduino D7 receiver is only a tested adapter; no rover motor state machine/sketch exists in this repository.
- No physical inference, OLED output, ultrasonic read, UART exchange, servo movement, or sorting cycle has been observed.

See `ESP32_FIRMWARE/README.md` and `ESP32_FIRMWARE/reports/INTEGRATION_REPORT.md` for implementation and validation details. Their hardware/build claims remain limited to host evidence above.
