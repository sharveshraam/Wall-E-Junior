#ifndef WALL_E_JUNIOR_MASTER_CONFIG_H
#define WALL_E_JUNIOR_MASTER_CONFIG_H

#include <stdint.h>

// Application timing/threshold configuration. Tune these on the mechanism.
#define WEJ_MOTION_DEBOUNCE_MS       80U
#define WEJ_OBJECT_SETTLE_MS         700U
#define WEJ_TRIGGER_QUIET_MS        1500U
#define WEJ_TRIGGER_LOW_REARM_MS     250U
#define WEJ_PAN_SETTLE_MS            800U
#define WEJ_RELEASE_HOLD_MS         1000U
#define WEJ_TILT_HOME_SETTLE_MS      700U
#define WEJ_PAN_HOME_SETTLE_MS       800U
#define WEJ_STARTUP_SERVO_SETTLE_MS  800U

// RCWL-0516 is exclusively a motion trigger, not an object classifier or
// continued-presence/removal sensor. A new event is accepted only after a quiet
// interval AND stable-low input. No objects are queued while a cycle is active.

#define WEJ_PARTITION_SENSOR_COUNT        4U
#define WEJ_ULTRASONIC_SAMPLES            5U
#define WEJ_PARTITION_FULL_STREAK_READINGS 3U
#define WEJ_PARTITION_EMPTY_STREAK_READINGS 3U
#define WEJ_PARTITION_EMPTY_TOLERANCE_CM    1U
#define WEJ_ULTRASONIC_SAMPLE_GAP_MS       60U
#define WEJ_ULTRASONIC_TIMEOUT_US     30000U
#define WEJ_ULTRASONIC_MIN_CM            1U
#define WEJ_ULTRASONIC_MAX_CM          400U
#define WEJ_BIN_NEAR_FULL_PERCENT       80U
#define WEJ_BIN_EMPTY_DISTANCE_CM       23U  // owner-confirmed empty reference
#define WEJ_PARTITION_FULL_DISTANCE_CM   1U  // owner-confirmed full threshold

// Maximum accepted source image size for the existing ESP32-CAM UART protocol.
// Choose a camera-side format/resolution that stays under this limit.
// Allow the model's documented 524x524 RGB training-frame scale (RGB888).
// Bound dimensions separately in the UART frame metadata validator.
#define WEJ_CAMERA_MAX_WIDTH  524U
#define WEJ_CAMERA_MAX_HEIGHT 524U
#define WEJ_CAMERA_MAX_IMAGE_BYTES (WEJ_CAMERA_MAX_WIDTH * WEJ_CAMERA_MAX_HEIGHT * 3U)
#define WEJ_CAMERA_RESPONSE_TIMEOUT_MS 5000U
#define WEJ_CAMERA_FRAME_TIMEOUT_MS   20000U
#define WEJ_CAMERA_CHUNK_ACK_TIMEOUT_MS 1500U
#define WEJ_CAMERA_FINALIZE_TIMEOUT_MS 1500U
#define WEJ_CAMERA_CHUNK_RETRY_LIMIT 3U
#define WEJ_CAMERA_UART_BAUD 921600U

#endif // WALL_E_JUNIOR_MASTER_CONFIG_H
