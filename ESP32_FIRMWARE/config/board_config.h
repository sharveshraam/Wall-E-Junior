#ifndef WALL_E_JUNIOR_BOARD_CONFIG_H
#define WALL_E_JUNIOR_BOARD_CONFIG_H

// ---------------------------------------------------------------------------
// BOARD CONFIGURATION — PARTIALLY CONFIRMED
// ---------------------------------------------------------------------------
// Confirmed hardware roles: ESP32-S3-N16R8 Master Brain, separate ESP32-CAM,
// and Arduino UNO responsible for motor control. GPIO assignments are recorded
// in gpio_config.h. Verify the exact S3 carrier's exposed nets before wiring.
// Still requires physical/electrical validation: carrier/module revision,
// crossed UART wiring and CAM-side UART pins, power rails/grounds, servo loads,
// HC-SR04 ECHO level shifting, OLED electrical/controller details, and UNO input
// compatibility for the existing movement-request interface.
// ---------------------------------------------------------------------------

#define WEJ_FIRMWARE_VERSION "0.1.0-dev"
#define WEJ_MODEL_VERSION "unexported"

#define WEJ_SERIAL_BAUD 115200

// Run safe peripheral initialization without entering the AI-only diagnostic
// loop or the normal controller. This mode never starts motion, servos, camera
// capture, or HC-SR04 measurements.
#define WEJ_AI_DIAGNOSTIC_MODE 0
#define WEJ_SAFE_PERIPHERAL_INIT_MODE 1

// The confirmed CAM UART endpoint uses GPIO1/GPIO3, which are also UART0
// console/programming pins while the CAM sdkconfig keeps the default console.
// Keep the S3 UART disabled until the CAM UART0 conflict is explicitly resolved.
#define WEJ_CAM_UART0_CONSOLE_CONFLICT 0

// Debug mode: when 1, actuators are NEVER moved. Commands are printed only.
#define WEJ_DEBUG_NO_ACTUATION 0

// Set to 1 only after board + servo wiring + power are confirmed.
#define WEJ_ENABLE_ACTUATION 1

// Placeholder — confirm for your board. -1 means "not configured".
#define WEJ_STATUS_LED_PIN -1

#endif  // WALL_E_JUNIOR_BOARD_CONFIG_H
