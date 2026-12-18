#ifndef WALL_E_JUNIOR_ULTRASONIC_DRIVER_H
#define WALL_E_JUNIOR_ULTRASONIC_DRIVER_H
#include <stdbool.h>
#include "ultrasonic_controller.h"
// Configures TRIG outputs held LOW and ECHO inputs only; measurements are
// separately disabled until electrical verification is complete.
bool wej_ultrasonic_init(void);
bool wej_ultrasonic_channel_ready(unsigned index);
bool wej_ultrasonic_read_all(WejFillReading readings[WEJ_PARTITION_SENSOR_COUNT]);
void wej_ultrasonic_deinit(void);
#endif
