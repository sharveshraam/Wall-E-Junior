#ifndef WALL_E_JUNIOR_ULTRASONIC_DRIVER_H
#define WALL_E_JUNIOR_ULTRASONIC_DRIVER_H
#include <stdbool.h>
#include "ultrasonic_controller.h"
bool wej_ultrasonic_init(void);
bool wej_ultrasonic_read_all(WejFillReading readings[4]);
void wej_ultrasonic_deinit(void);
#endif
