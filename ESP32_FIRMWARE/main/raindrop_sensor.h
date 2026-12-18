#ifndef WALL_E_JUNIOR_RAINDROP_SENSOR_H
#define WALL_E_JUNIOR_RAINDROP_SENSOR_H

#include <stdbool.h>
#include "classification_logic.h"

// Raindrop sensor module (e.g. FC-37 / YL-83 style).
// - AO (analog) preferred for richer signal
// - DO (digital) optional
//
// IMPORTANT:
// - Detects water on the exposed plate, NOT moisture content of the whole waste item.
// - Supporting evidence only; does NOT replace camera wet/dry classification.
// - Calibrate thresholds on real hardware. Do not hardcode universal values.
// - Power at 3.3V for ESP32-S3 ADC safety.

typedef struct {
  bool ok;
  WejSensorState state;   // DRY / WET / UNKNOWN / SENSOR_FAULT
  bool reliable;
  int raw_adc;            // averaged raw reading
  int min_adc;
  int max_adc;
  int samples;
  const char* note;
} WejSensorReading;

bool wej_raindrop_init(void);
WejSensorReading wej_raindrop_read(void);
void wej_raindrop_log_calibration(void); // prints raw readings for calibration mode

#endif  // WALL_E_JUNIOR_RAINDROP_SENSOR_H
