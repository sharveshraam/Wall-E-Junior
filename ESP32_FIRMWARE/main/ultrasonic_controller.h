#ifndef WALL_E_JUNIOR_ULTRASONIC_CONTROLLER_H
#define WALL_E_JUNIOR_ULTRASONIC_CONTROLLER_H

#include <stdbool.h>
#include <stdint.h>
#include "../config/master_config.h"

typedef enum {
  WEJ_FILL_UNAVAILABLE = 0,
  WEJ_FILL_OK = 1,
  WEJ_FILL_NEAR_FULL = 2,
  WEJ_FILL_PARTITION_FULL = 3
} WejFillStatus;

typedef struct {
  bool available;
  uint16_t distance_cm;
  uint8_t fill_percent;
  WejFillStatus status;
  bool empty_confirmed; // 3 consecutive valid readings near the 23 cm reference
} WejFillReading;

// Median-filter a set of samples and estimate fill percentage using the
// configured 23 cm empty reference. A channel is PARTITION_FULL only after
// three consecutive valid readings <= 1 cm. Invalid readings break the streak;
// fewer than three valid samples makes the channel unavailable.
WejFillReading wej_ultrasonic_evaluate(const uint16_t* samples_cm, uint8_t count);

#endif
