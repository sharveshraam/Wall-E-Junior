#ifndef WALL_E_JUNIOR_BOARD_CONFIG_H
#define WALL_E_JUNIOR_BOARD_CONFIG_H

// ---------------------------------------------------------------------------
// BOARD CONFIGURATION — PARTIALLY CONFIRMED
// ---------------------------------------------------------------------------
// Confirmed:
// - MCU: ESP32-S3-N16R8 (16 MB flash, 8 MB PSRAM)
// - Arduino IDE installed on dev PC; ESP32 Arduino board package NOT installed yet
// - Separate ESP32-CAM board for camera (not the same MCU)
//
// Still UNKNOWN / must confirm before flashing:
// - Exact ESP32-S3-N16R8 board breakout variant and pinout
// - GPIO assignments (all pins)
// - Serial/UART wiring to ESP32-CAM
// - Power rail wiring (12V NMC battery, regulators, grounds)
// - LED/status pin (optional)
// ---------------------------------------------------------------------------

#define WEJ_FIRMWARE_VERSION "0.1.0-dev"
#define WEJ_MODEL_VERSION "unexported"

#define WEJ_SERIAL_BAUD 115200

// Safe default: run only PSRAM/model diagnostics. Set to 0 to select the normal
// Master Brain, which still fails closed unless all required hardware is ready.
// Diagnostic mode never initializes sensors, camera, display or servo drivers.
#define WEJ_AI_DIAGNOSTIC_MODE 1

// Debug mode: when 1, actuators are NEVER moved. Commands are printed only.
#define WEJ_DEBUG_NO_ACTUATION 1

// Set to 1 only after board + servo wiring + power are confirmed.
#define WEJ_ENABLE_ACTUATION 0

// Placeholder — confirm for your board. -1 means "not configured".
#define WEJ_STATUS_LED_PIN -1

#endif  // WALL_E_JUNIOR_BOARD_CONFIG_H
