#include "inductive_sensor.h"

#include <cstdio>
#include "../config/sensor_config.h"

// STUB: implement after sensor variant, output level, and GPIO wiring are confirmed.
//
// Implementation checklist:
// - Confirm exact sensor datasheet (NPN/PNP, NO/NC, supply voltage range).
// - Confirm output is 3.3V-safe (or add level shifting).
// - Configure GPIO input (pull-up/down as required by circuit).
// - Debounce / require N consistent reads.
// - Map to METAL_DETECTED / NO_METAL / UNKNOWN / FAULT.
// - Record SENSOR_FAULT when signal is stuck or out of expected range.

bool wej_inductive_init(void) {
  std::printf("[sensor/inductive] init: NOT IMPLEMENTED (sensor wiring/level not confirmed)\n");
  std::printf("[sensor/inductive] WARNING: do NOT connect NPN output to ESP32 GPIO without level verification\n");
  return false;
}

WejInductiveReading wej_inductive_read(void) {
  WejInductiveReading r;
  r.ok = false;
  r.state = WEJ_INDUCTIVE_UNKNOWN;
  r.reliable = false;
  r.raw_level = -1;
  r.stable_count = 0;
  r.note = "Inductive sensor not implemented / not calibrated";
  return r;
}

void wej_inductive_log_calibration(void) {
  std::printf("[sensor/inductive] calibration: NOT IMPLEMENTED\n");
  std::printf("[sensor/inductive] record readings for: no metal, known metal sample, different metals/distances\n");
}
