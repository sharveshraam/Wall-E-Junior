#ifndef WALL_E_JUNIOR_INDUCTIVE_SENSOR_H
#define WALL_E_JUNIOR_INDUCTIVE_SENSOR_H

#include <stdbool.h>
#include "classification_logic.h"

// Inductive proximity sensor module (e.g. LJ12A3-4-Z/BX NPN).
// This is SUPPLEMENTARY metal-detection evidence only.
// It must NOT replace the camera's metal classification.
//
// IMPORTANT ELECTRICAL NOTE:
// - The exact sensor variant is not confirmed in this repo.
// - Many LJ12A3 NPN variants are powered from 6-36V and have an NPN open-collector output.
// - Do NOT connect sensor output directly to an ESP32-S3 GPIO unless the signal level
//   is verified to be 3.3V-safe. Use an appropriate level-shift/optocoupler/divider
//   or a 3.3V-compatible sensor variant as confirmed by datasheet.
// - Do not assume NPN output voltage is compatible with ESP32 GPIO.

typedef struct {
  bool ok;
  WejInductiveState state; // METAL_DETECTED / NO_METAL / UNKNOWN / FAULT
  bool reliable;
  int raw_level;           // digital reading (0/1) or diagnostic value
  int stable_count;        // consecutive consistent samples
  const char* note;
} WejInductiveReading;

bool wej_inductive_init(void);
WejInductiveReading wej_inductive_read(void);
void wej_inductive_log_calibration(void);

#endif  // WALL_E_JUNIOR_INDUCTIVE_SENSOR_H
