#ifndef WALL_E_JUNIOR_SENSOR_CONFIG_H
#define WALL_E_JUNIOR_SENSOR_CONFIG_H

// ---------------------------------------------------------------------------
// RAINDROP / MOISTURE SENSOR CONFIG — MUST BE VERIFIED
// ---------------------------------------------------------------------------
// Sensor family: common raindrop module (e.g. FC-37 / YL-83 style)
// with separate detection plate + comparator board.
//
// IMPORTANT SAFETY / ELECTRICAL NOTES:
// - Confirm the exact module and its output voltage before wiring.
// - Power the module at 3.3V when connected to ESP32-S3 GPIO/ADC.
// - DO NOT feed 5V AO/DO into an ESP32-S3 pin unless level-shifted.
// - Prefer ADC1 GPIOs on ESP32-S3.
//
// IMPORTANT MEASUREMENT NOTE:
// - This sensor detects water on the exposed plate, NOT the moisture content
//   of the entire waste item.
// - It is SUPPORTING evidence only. It must NOT replace camera wet/dry
//   classification.
//
// Calibration is REQUIRED. Do not trust these placeholder thresholds.
// ---------------------------------------------------------------------------

// Pin assignments: set to actual GPIOs after board confirmation. -1 = unconfigured.
#define WEJ_RAINDROP_AO_PIN   -1  // ADC-capable GPIO (ADC1 preferred)
#define WEJ_RAINDROP_DO_PIN   -1  // optional digital output

// ADC settings (ESP32-S3). Confirm channel mapping for chosen GPIO.
#define WEJ_RAINDROP_ADC_SAMPLES     16
#define WEJ_RAINDROP_ADC_SAMPLE_MS   10

// Placeholder thresholds (raw ADC counts or mV depending on implementation).
// MUST be replaced by calibration values.
#define WEJ_RAINDROP_DRY_THRESHOLD     2800  // example placeholder only
#define WEJ_RAINDROP_WET_THRESHOLD     1600  // example placeholder only

// Reliability / fault detection
#define WEJ_RAINDROP_MIN_VALID_READING 50
#define WEJ_RAINDROP_MAX_VALID_READING 4090
#define WEJ_RAINDROP_STUCK_TOLERANCE   5      // identical readings => suspect stuck

// Sensor states used by decision logic:
//   DRY, WET, UNKNOWN, SENSOR_FAULT
// UNKNOWN means reading is ambiguous or unavailable.

// ---------------------------------------------------------------------------
// INDUCTIVE PROXIMITY SENSOR (SUPPLEMENTARY METAL EVIDENCE)
// ---------------------------------------------------------------------------
// Example family: LJ12A3-4-Z/BX (NPN). Exact variant MUST be confirmed.
// IMPORTANT:
// - NPN open-collector output is NOT automatically 3.3V GPIO-safe.
// - Confirm supply voltage and output behavior from datasheet before wiring.
// - Use level shifting / isolation as required.
// - This sensor is SUPPLEMENTARY evidence only; camera is primary metal classifier.
// Pin assignment: set after confirmation. -1 = unconfigured.
#define WEJ_INDUCTIVE_PIN             -1
#define WEJ_INDUCTIVE_ACTIVE_LOW      1   // typical NPN open-collector with pull-up; confirm
#define WEJ_INDUCTIVE_SAMPLE_COUNT    5
#define WEJ_INDUCTIVE_SAMPLE_MS       10

#endif  // WALL_E_JUNIOR_SENSOR_CONFIG_H
