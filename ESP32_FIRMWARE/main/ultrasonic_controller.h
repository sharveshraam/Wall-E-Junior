#ifndef WALL_E_JUNIOR_ULTRASONIC_CONTROLLER_H
#define WALL_E_JUNIOR_ULTRASONIC_CONTROLLER_H

#include <stdbool.h>
#include <stdint.h>
#include "../config/master_config.h"

typedef enum {
  WEJ_FILL_UNAVAILABLE = 0,
  WEJ_FILL_OK = 1,
  WEJ_FILL_NEAR_FULL = 2
} WejFillStatus;

typedef struct {
  bool available;
  uint16_t distance_cm;
  uint8_t fill_percent;
  WejFillStatus status;
} WejFillReading;

// Median-filter a set of valid distance samples, then estimate fill percentage.
// Invalid/missing samples are excluded; fewer than 3 valid samples => unavailable.
WejFillReading wej_ultrasonic_evaluate(const uint16_t* samples_cm, uint8_t count,
                                        uint16_t empty_cm, uint16_t full_cm,
                                        uint8_t near_full_percent);

#endif
