# ESP32-CAM firmware (ESP-IDF)

This is an independent ESP-IDF application for a separate ESP32-CAM board. It captures raw RGB565 frames and sends them to the existing ESP32-S3 over the shared `CAMERA_LINK_PROTOCOL`. It does not classify objects or control motors/servos; image preprocessing, model inference and AI-only waste-category policy stay on the S3.

## Confidence and hardware assumptions

- Board labels seen in photos: `ESP32-CAM`, `V1.0.1`, `ESP-32S`; camera-flex marking `RHYX M21-45`.
- Exact board schematic, sensor silicon identity, and DVP wiring remain **unverified**. `GC2145` is only a driver candidate. The standard AI-Thinker-compatible DVP map is centralized in `main/config/camera_board_config.h` and clearly marked unverified/easy to replace.
- ESP32-CAM UART TX/RX have **no assigned GPIOs** (`-1`); the confirmed S3 endpoint is RX GPIO17 / TX GPIO18. CAM pins remain unset until the actual board routing and camera-bus conflicts are verified.
- No successful build, flash, camera capture, or physical transfer is claimed. Confirm the actual pinout/sensor, UART wiring, and power/ground before enabling the link.

## Toolchain / build

The project declares ESP-IDF `>=5.5,<5.6` and pins the managed `espressif/esp32-camera` component to `2.2.0`. The S3 firmware pins ESP-IDF to the same 5.5.x range and TFLM to `1.4.4`; inspected manifests indicate these component versions declare IDF >=5.1, but the pair has not been verified by target build in this environment. `idf.py` is unavailable here.

With a matching ESP-IDF installation:

```sh
cd ESP32_CAM_FIRMWARE
idf.py set-target esp32
idf.py build
idf.py -p <CAMERA_PORT> flash monitor
```

Camera init reports GPIO/config, driver, sensor-handle and PSRAM status. It requests QVGA RGB565, one frame buffer, and uses PSRAM when available; the capture path checks dimensions, pixel format, length, and releases every frame buffer. Actual support depends on the unidentified sensor/driver combination. There is no silent conversion or model preprocessing on this board.

## UART wiring (CAM endpoint not yet assigned)

The S3 mapping is confirmed as RX GPIO17 and TX GPIO18. After verifying the actual ESP32-CAM board's available pins and DVP/SD conflicts, configure only its verified TX/RX in `main/config/camera_board_config.h`. Cross the signals: **CAM TX -> S3 RX GPIO17**, **CAM RX <- S3 TX GPIO18**. Share ground and use compatible 3.3 V UART logic; do not connect 5 V UART signals. Do not infer CAM GPIO numbers from a candidate profile. Both endpoints use 921600 baud, 8-N-1, no hardware flow control; no wire-level link test has been run.

## Wire protocol and receiver compatibility

The camera and S3 include the same implementation from `CAMERA_LINK_PROTOCOL/`. Packets use sync `AA 55`, version 1, sequence u16 LE, payload length u16 LE, flags, header XOR check, payload, and CRC16/CCITT-FALSE (poly `1021`, init `FFFF`, CRC stored little-endian). Maximum payload is 1024 bytes. Frame metadata is 13 bytes; chunks include index and data length followed by up to 1020 RGB565 bytes.

Transaction sequence:

1. S3 sends `PING` or `CAPTURE_REQ`; camera replies to PING or captures on request.
2. Camera sends `FRAME_META`, then `FRAME_CHUNK` packets; S3 replies `FRAME_ACK` / `FRAME_NACK` per index. Camera retries on timeout/NACK and sends abort/error if exhausted.
3. Camera sends `FRAME_DONE` with total byte count and whole-frame CRC16. S3 validates the reassembled frame and CRC, sends `FRAME_DONE_ACK`, then camera confirms with `FRAME_COMMIT` carrying the CRC. The S3 must not expose an image to inference before commit.
4. Sequence IDs, packet CRC, bounds checks, timeouts, retry limits, explicit errors, and buffer cleanup apply throughout.

**Receiver compatibility is not complete until this branch's S3 receiver is built and exercised against the simulation/hardware.** The existing receiver accepted RGB565/RGB888 (not JPEG), limits frames to 524x524, and owns preprocessing. Defaults on the camera are QVGA (320x240) RGB565, 153,600 image bytes, one frame buffer. The S3 model path remains responsible for the existing bilinear 96x96 RGB preprocessing and model-specific quantization.

## Tests

Host tests use the shared transport-agnostic protocol and do not prove ESP-IDF compilation, UART timing/electrical correctness, sensor compatibility, or real camera operation. From the repository root:

```sh
ESP32_FIRMWARE/tests/run_camera_host_tests.sh
```

The simulated test covers metadata, chunk round trips, ACKs, full-frame CRC, finalize ACK, commit, and corrupt-CRC rejection. It does not emulate concurrent UART scheduling, packet loss/retry timing, FreeRTOS, camera drivers, or hardware. Run existing S3 regression tests as well and add hardware loopback/camera tests after wiring and sensor identification.
