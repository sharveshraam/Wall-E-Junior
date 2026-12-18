#ifndef WALL_E_JUNIOR_SENSOR_CONFIG_H
#define WALL_E_JUNIOR_SENSOR_CONFIG_H

#include "gpio_config.h"
#include "master_config.h"

// Master Brain input sensors only. RCWL-0516 is the cycle trigger; it detects
// motion, not object presence/removal. Its level must be electrically verified.
#define WEJ_RCWL_ACTIVE_LEVEL 1

// Four physically inventoried HC-SR04 partition sensors. Their GPIO pairs remain
// unassigned until wiring is verified. Echo voltage must be reduced/level-
// shifted to <=3.3 V before an ESP32-S3 input; never wire typical 5 V Echo raw.
#define WEJ_ULTRASONIC_COUNT WEJ_PARTITION_SENSOR_COUNT

// No raindrop, inductive, IR obstacle or removed MQ/proximity sensor participates
// in this Master Brain workflow. Older experimental drivers remain unused.

#endif // WALL_E_JUNIOR_SENSOR_CONFIG_H
