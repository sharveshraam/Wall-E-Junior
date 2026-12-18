# Wall-E Junior hardware context for AI deployment

The AI model is deployed on one ESP32-S3 and receives images from a separate ESP32-CAM. The model's four output labels remain `wet`, `dry`, `metal`, `plastic`; the camera plus S3 model are the only source of waste-category decisions. Do not add raindrop, moisture, inductive, RCWL, ultrasonic, or other sensor values as category evidence or override.

Current material/destination policy: Wet → Wet/Organic, Plastic → Dry/Plastic, Metal → Metal; dataset-mapped Glass is grouped with Metal and follows the Metal route. Glass is not a separate model output. `dry` remains unmapped to a physical destination rather than being assumed Paper/Other. The existing model artifacts are retained; this hardware-documentation correction does not request retraining.

Confirmed installed hardware quantities are two MG90S servos (Pan and Tilt), four HC-SR04 partition-fill sensors, one RCWL-0516 motion trigger, one OLED, one ESP32-S3, one separate ESP32-CAM, and one Arduino UNO responsible for motor control. The S3's existing GPIO40→UNO D7 line is only a movement request, not a motor-controller output. Raindrop and inductive sensors and Servo 3/4 are not installed.

Use [`DOCUMENTATION/hardware_requirements.md`](../DOCUMENTATION/hardware_requirements.md) as the authoritative GPIO/power/electrical checklist. Especially verify HC-SR04 ECHO level shifting to <=3.3 V, RCWL output level, OLED logic/controller, crossed UART direction (S3 TX18→CAM RX; CAM TX→S3 RX17; CAM-side pins still unspecified), and the actual UNO interface. Do not enable physical actuation based only on host tests or firmware compilation.
