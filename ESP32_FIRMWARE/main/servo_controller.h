#ifndef WALL_E_JUNIOR_SERVO_CONTROLLER_H
#define WALL_E_JUNIOR_SERVO_CONTROLLER_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { WEJ_SERVO_AXIS_PAN = 0, WEJ_SERVO_AXIS_TILT = 1 } WejServoAxisId;

// Physical actuation is deliberately gated by board_config.h flags and valid
// pin assignments. true confirms PWM command acceptance, not actual shaft angle.
bool wej_servo_init(void);
bool wej_servo_write(WejServoAxisId axis, uint8_t angle_deg);
// No position/limit feedback hardware is defined in this checkout; returns false.
bool wej_servo_confirm_position(WejServoAxisId axis, uint8_t angle_deg);
bool wej_servo_home(void);

#endif
