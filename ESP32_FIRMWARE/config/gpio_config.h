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
// The two OLED pins may be overridden at build time once verified (the host
// tests do this with -DWEJ_GPIO_OLED_SDA=8, or edit the values below).
// They are NOT part of the required-pin set: an unassigned display must never
// block the Master Brain.
#ifndef WEJ_GPIO_OLED_SDA
#define WEJ_GPIO_OLED_SDA        (-1)
#endif
#ifndef WEJ_GPIO_OLED_SCL
#define WEJ_GPIO_OLED_SCL        (-1)
#endif

#define WEJ_GPIO_BIN_WET_TRIG    (-1)
#define WEJ_GPIO_BIN_WET_ECHO    (-1)
#define WEJ_GPIO_BIN_DRY_TRIG    (-1)
#define WEJ_GPIO_BIN_DRY_ECHO    (-1)
#define WEJ_GPIO_BIN_METAL_TRIG  (-1)
#define WEJ_GPIO_BIN_METAL_ECHO  (-1)
#define WEJ_GPIO_BIN_PAPER_TRIG  (-1)
#define WEJ_GPIO_BIN_PAPER_ECHO  (-1)

#endif // WALL_E_JUNIOR_GPIO_CONFIG_H
