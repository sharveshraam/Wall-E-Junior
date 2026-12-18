#ifndef WALL_E_JUNIOR_SENSOR_CONFIG_H
#define WALL_E_JUNIOR_SENSOR_CONFIG_H

#include "master_config.h"

// The sole event trigger: RCWL-0516 motion output. This is not an input to
// waste-category inference. Verify output level before connecting to the S3.
#define WEJ_RCWL_ACTIVE_LEVEL 1

// Four HC-SR04 partition-fill channels, wired as assigned in gpio_config.h.
// Typical ECHO is 5 V: use a verified divider/level shifter to <=3.3 V.
// GPIO interfaces may be configured with TRIG held LOW, but no measurement
// pulse/read is permitted until the wiring and ECHO voltage path are verified.
#define WEJ_ULTRASONIC_COUNT WEJ_PARTITION_SENSOR_COUNT
#define WEJ_ULTRASONIC_MEASUREMENTS_ENABLED 0

#endif // WALL_E_JUNIOR_SENSOR_CONFIG_H
