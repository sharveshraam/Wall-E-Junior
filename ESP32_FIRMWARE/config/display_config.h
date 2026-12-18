#ifndef WALL_E_JUNIOR_DISPLAY_CONFIG_H
#define WALL_E_JUNIOR_DISPLAY_CONFIG_H

// Facts captured from the current user-provided information:
// - Nominal physical size: 1.6 inches.
// - PCB header is marked GND, VCC, SCL, SDA (I2C is a reasonable interface
//   candidate, but controller/bus mode still needs the module datasheet).
// - PCB silkscreen shows ADD_SELECT and 0x78 / 0x7A markings. These do not
//   identify the selected 7-bit address without checking the jumper and the
//   manufacturer's address convention.
//
// Do not infer pixel dimensions or controller from the diagonal size. Keep all
// unresolved hardware facts explicit and the panel backend disabled until the
// exact module/controller is identified. GPIOs live in gpio_config.h.
#define WEJ_DISPLAY_SIZE_TENTHS_INCH 16
#define WEJ_DISPLAY_CONTROLLER_NAME "SSD1306 candidate (unverified)"
#define WEJ_DISPLAY_WIDTH_PIXELS 128
#define WEJ_DISPLAY_HEIGHT_PIXELS 64
#define WEJ_DISPLAY_INTERFACE_NAME "I2C_CANDIDATE"
#define WEJ_DISPLAY_I2C_ADDRESS_7BIT 0x3c
#define WEJ_DISPLAY_VCC_MIN_MV 0
#define WEJ_DISPLAY_VCC_MAX_MV 0
#define WEJ_DISPLAY_LOGIC_MAX_MV 0
#define WEJ_DISPLAY_DRIVER_CONFIGURED 1
// This legacy command implementation is SSD1306-specific. Keep its backend
// individually disabled as well; enabling only a generic configured flag must
// not send SSD1306 commands to an unidentified panel.
#define WEJ_DISPLAY_BACKEND_SSD1306 1

#endif  // WALL_E_JUNIOR_DISPLAY_CONFIG_H
