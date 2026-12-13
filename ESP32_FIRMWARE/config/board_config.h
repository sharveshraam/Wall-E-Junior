#ifndef WALL_E_JUNIOR_BOARD_CONFIG_H
#define WALL_E_JUNIOR_BOARD_CONFIG_H

// ---------------------------------------------------------------------------
// BOARD CONFIGURATION — MUST BE CONFIRMED BEFORE FLASHING
// ---------------------------------------------------------------------------
// The exact ESP32-S3 board model, flash size, PSRAM, and pinout are UNKNOWN.
// Do NOT flash this firmware until the values below are verified for your board.
//
// Confirm and set:
// - Board model (e.g. ESP32-S3-DevKitC-1 N8R2, Freenove ESP32-S3, XIAO ESP32S3 Sense)
// - Flash size
// - PSRAM: present? size? mode (QSPI/OPI)?
// - Serial baud rate
// - LED/status pin (optional)
// ---------------------------------------------------------------------------

#define WEJ_FIRMWARE_VERSION "0.1.0-dev"
#define WEJ_MODEL_VERSION "unexported"

#define WEJ_SERIAL_BAUD 115200

// Debug mode: when 1, actuators are NEVER moved. Commands are printed only.
#define WEJ_DEBUG_NO_ACTUATION 1

// Set to 1 only after board + servo wiring + power are confirmed.
#define WEJ_ENABLE_ACTUATION 0

// Placeholder — confirm for your board. -1 means "not configured".
#define WEJ_STATUS_LED_PIN -1

#endif  // WALL_E_JUNIOR_BOARD_CONFIG_H
