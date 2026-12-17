#include "raindrop_sensor.h"

#include <cstdio>
#include "../config/sensor_config.h"

// STUB: implement with ESP-IDF ADC oneshot driver after pin confirmation.
// Responsibilities:
// - configure ADC1 channel for WEJ_RAINDROP_AO_PIN
// - take N samples, average/filter
// - detect stuck/fault readings
// - map to DRY/WET/UNKNOWN using calibrated thresholds
// - expose raw values for calibration

bool wej_raindrop_init(void) {
  std::printf("[sensor] raindrop init: NOT IMPLEMENTED (pin/ADC not confirmed)\n");
  std::printf("[sensor] NOTE: power sensor at 3.3V; do NOT feed 5V to ESP32-S3 ADC pin\n");
  return false;
}

WejSensorReading wej_raindrop_read(void) {
  WejSensorReading r;
  r.ok = false;
  r.state = WEJ_SENSOR_UNKNOWN;
  r.reliable = false;
  r.raw_adc = -1;
  r.min_adc = -1;
  r.max_adc = -1;
  r.samples = 0;
  r.note = "Sensor not implemented / not calibrated";
  return r;
}

void wej_raindrop_log_calibration(void) {
  std::printf("[sensor] calibration mode: NOT IMPLEMENTED\n");
  std::printf("[sensor] collect readings for: dry plate, slightly wet, heavily wet, dry-after-wipe\n");
}
