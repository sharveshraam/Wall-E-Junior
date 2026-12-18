#ifndef WALL_E_JUNIOR_SENSOR_CONFIG_H
#define WALL_E_JUNIOR_SENSOR_CONFIG_H

#include "gpio_config.h"
#include "master_config.h"

// Master Brain input sensors only. RCWL-0516 is the cycle trigger; it detects
// motion, not object presence/removal. Its level must be electrically verified.
#define WEJ_RCWL_ACTIVE_LEVEL 1

// Four HC-SR04-compatible fill sensors: wet/organic, dry/plastic, metal,
// paper/other. Echo voltage must be reduced/level-shifted to <=3.3 V before an
// ESP32-S3 input. Do not wire a typical 5 V Echo pin directly.
#define WEJ_ULTRASONIC_COUNT 4

// No raindrop, inductive, IR obstacle or removed MQ/proximity sensor participates
// in this Master Brain workflow. Older experimental drivers remain unused.

#endif // WALL_E_JUNIOR_SENSOR_CONFIG_H
