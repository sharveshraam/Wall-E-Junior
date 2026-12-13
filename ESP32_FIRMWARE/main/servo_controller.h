#ifndef WALL_E_JUNIOR_SERVO_CONTROLLER_H
#define WALL_E_JUNIOR_SERVO_CONTROLLER_H

#include <stdbool.h>
#include "classification_logic.h"

// Servo sorting interface.
// SAFETY: actuation is disabled by default until hardware is confirmed.

bool wej_servo_init(void);
bool wej_servo_route(WejClass route_class, bool allow_physical_move);
void wej_servo_home(void);

#endif  // WALL_E_JUNIOR_SERVO_CONTROLLER_H
