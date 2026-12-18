#ifndef WALL_E_JUNIOR_SERVO_CONFIG_H
#define WALL_E_JUNIOR_SERVO_CONFIG_H

// Exactly two installed MG90S servos: Pan and Tilt. Simulation speed
// (220 deg/s) is NOT a verified physical MG90S speed; use settle delays in
// master_config.h and calibrate under the real load.
#define WEJ_SERVO_COUNT          2U // exactly Pan and Tilt
#define WEJ_SERVO_FREQ_HZ       50U
#define WEJ_SERVO_MIN_PULSE_US  500U
#define WEJ_SERVO_MAX_PULSE_US 2500U
#define WEJ_SERVO_MAX_ANGLE_DEG 180U

#define WEJ_PAN_REST_DEG   45U
#define WEJ_TILT_REST_DEG  90U

#define WEJ_PAN_WET_DEG     45U
#define WEJ_TILT_WET_DEG   150U
#define WEJ_PAN_DRY_DEG    135U
#define WEJ_TILT_DRY_DEG   150U
#define WEJ_PAN_METAL_DEG   45U
#define WEJ_TILT_METAL_DEG  30U
#define WEJ_PAN_PAPER_DEG  135U
#define WEJ_TILT_PAPER_DEG  30U

#endif // WALL_E_JUNIOR_SERVO_CONFIG_H
