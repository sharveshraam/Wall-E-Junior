# Hardware Requirements / Status (Wall-E Junior)

## Confirmed by project direction

- 4 classes only: `wet`, `dry`, `metal`, `plastic`
- Camera + AI must visually classify all 4 classes
- Raindrop sensor is supporting evidence only (not sole wet/dry decider)
- 2 servo motors for sorting mechanism
- ESP32-S3 is the target MCU

## Not confirmed yet (do not assume)

### ESP32-S3 board
- exact model (DevKitC-1? Freenove? XIAO? other)
- flash size
- PSRAM present? size/mode
- available GPIOs

### Camera
- is the ESP32-CAM module a full AI-Thinker ESP32-CAM board, or a bare OV2640 sensor module?
- wiring/pin mapping to ESP32-S3
- frame format (JPEG/RGB565/...)

### Raindrop sensor
- exact module variant (FC-37/YL-83 style assumed)
- output voltage at chosen supply
- ADC pin mapping
- calibration values (dry/slightly wet/wet)

### Servos
- model (SG90/MG90S/etc.)
- voltage/current supply
- control pins
- safe angle limits and mechanical mapping

## Safety rules

- Do not feed 5V signals into ESP32-S3 GPIO/ADC pins.
- Power raindrop sensor at 3.3V when reading with ESP32-S3 ADC.
- Keep servo power separate/adequate (do not brown out MCU).
- Keep actuation disabled until verified.
- Protect electronics from water during sensor calibration.
