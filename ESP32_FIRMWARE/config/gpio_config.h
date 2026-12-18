#ifndef WALL_E_JUNIOR_GPIO_CONFIG_H
#define WALL_E_JUNIOR_GPIO_CONFIG_H

// Pin allocation is intentionally unassigned (-1). The repository does not
// identify the exact ESP32-S3-N16R8 carrier/breakout, so selecting pin numbers
// here would be unsafe. Assign pins only after checking that board's schematic,
// strapping pins, native USB, flash/PSRAM reservations and exposed headers.
// Keep every physical GPIO assignment in this file once verified.
#define WEJ_GPIO_SERVO_PAN       (-1)
#define WEJ_GPIO_SERVO_TILT      (-1)
#define WEJ_GPIO_RCWL_INPUT      (-1)
#define WEJ_GPIO_CAMERA_UART_TX  (-1)
#define WEJ_GPIO_CAMERA_UART_RX  (-1)
#define WEJ_GPIO_OLED_SDA        (-1)
#define WEJ_GPIO_OLED_SCL        (-1)

// Owner-confirmed rover movement-request output; active HIGH, common ground
// required. This is the only newly assigned ESP32-S3 peripheral GPIO.
#define WEJ_GPIO_ROVER_MOVE_REQUEST 40

// Four physically inventoried partition sensors; actual ESP32-S3 pin wiring
// is unverified, so leave all pairs unassigned until schematic confirmation.
#define WEJ_GPIO_PARTITION_1_TRIG (-1)
#define WEJ_GPIO_PARTITION_1_ECHO (-1)
#define WEJ_GPIO_PARTITION_2_TRIG (-1)
#define WEJ_GPIO_PARTITION_2_ECHO (-1)
#define WEJ_GPIO_PARTITION_3_TRIG (-1)
#define WEJ_GPIO_PARTITION_3_ECHO (-1)
#define WEJ_GPIO_PARTITION_4_TRIG (-1)
#define WEJ_GPIO_PARTITION_4_ECHO (-1)

#endif // WALL_E_JUNIOR_GPIO_CONFIG_H
