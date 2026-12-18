#ifndef WALL_E_JUNIOR_DISPLAY_CONFIG_H
#define WALL_E_JUNIOR_DISPLAY_CONFIG_H

// ===========================================================================
// OLED DISPLAY CONFIGURATION — 1.6-INCH MODULE
// ===========================================================================
// Every property below is kept separate on purpose. Physical size is NOT
// evidence of controller identity, resolution, address or interface.
//
// Property          | Value in this repo                | Evidence / status
// ------------------+----------------------------------+----------------------
// Physical size     | 1.6 inch                         | Owner-confirmed 2026-12-18
// Interface         | I2C, 4-pin header                | CONFIRMED by owner photos:
//                   |                                  | silkscreen "GND VCC SCL SDA"
// I2C 7-bit address | 0x3C default, 0x3D alternate     | CONFIRMED by owner photo:
//                   |                                  | silkscreen "ADD_SELECT 0X78 0X7A"
//                   |                                  | (0x78/0x7A are the 8-bit forms)
// Module VCC        | 3.3 V (recommended)              | NOT measured. Many such
//                   |                                  | modules accept 3.3-5 V through an
//                   |                                  | onboard regulator; unverified here.
// Logic level       | 3.3 V                            | NOT measured. Feed the bus from
//                   |                                  | 3.3 V only; do not add 5 V pull-ups.
// SDA / SCL GPIO    | unassigned (-1)                  | Board pinout unverified; see
//                   |                                  | gpio_config.h. Display is optional,
//                   |                                  | so this never blocks the robot.
// Controller        | NOT ESTABLISHED                  | Photos show the PCB, not the
//                   |                                  | controller die. One profile below
//                   |                                  | must be picked deliberately.
// Resolution        | NOT ESTABLISHED                  | Photos show no pixel grid.
// Panel model       | NOT RECORDED                     | "DST-013" referred to the old
//                   |                                  | 1.3-inch part and is superseded.
// ===========================================================================
// DO NOT treat the defaults below as confirmed specifications. They are the
// most probable configuration for a 4-pin I2C module of this class, and the
// firmware reports the assumption on-screen and over the serial log until
// WEJ_OLED_PANEL_CONFIRMED is flipped to 1 after you check the panel.
// ===========================================================================

#define WEJ_OLED_ENABLE 1

// --- Panel profiles --------------------------------------------------------
// Select exactly one. Each profile fixes controller family + resolution +
// RAM column offset. Switching profiles requires no other code change.
#define WEJ_OLED_PROFILE_UNCONFIRMED   0
#define WEJ_OLED_PROFILE_SSD1306_128X64 1  // SSD1306 / SSD1315, 128x64, offset 0
#define WEJ_OLED_PROFILE_SH1106_128X64  2  // SH1106, 128x64, 132-column RAM, offset 2
#define WEJ_OLED_PROFILE_SH1107_128X128 3  // SH1107, 128x128, offset 0

#ifndef WEJ_OLED_PANEL_PROFILE
#define WEJ_OLED_PANEL_PROFILE WEJ_OLED_PROFILE_SSD1306_128X64
#endif

// Set to 1 ONLY after the panel model/datasheet (or a verified seller listing)
// confirms the controller and resolution selected above.
//   0 => the UI shows "PANEL ASSUMED" and the boot log states the profile is
//        unverified. The display still runs so bring-up can proceed.
#ifndef WEJ_OLED_PANEL_CONFIRMED
#define WEJ_OLED_PANEL_CONFIRMED 0
#endif

// --- Interface -------------------------------------------------------------
#define WEJ_OLED_I2C_PORT      0
#define WEJ_OLED_I2C_ADDR      0x3C  // 7-bit; silkscreen 0x78
#define WEJ_OLED_I2C_ADDR_ALT  0x3D  // 7-bit; silkscreen 0x7A (moved ADD_SELECT link)
#define WEJ_OLED_I2C_CLOCK_HZ  400000

// GPIO numbers come from gpio_config.h only — one source of pin truth.
// With either pin left at -1 the driver reports "NOT CONFIGURED" and the rest
// of the robot keeps running.

// --- Display behaviour -----------------------------------------------------
#define WEJ_OLED_CONTRAST      0x7F
#define WEJ_OLED_FONT_WIDTH    5
#define WEJ_OLED_FONT_HEIGHT   7
#define WEJ_OLED_CELL_WIDTH    6                 // 5 px glyph + 1 px spacing
#define WEJ_OLED_TEXT_ROWS     8                 // UI layout budget (64 px)
#define WEJ_OLED_TEXT_COLS     21                // 21 * 6 = 126 px of 128
#define WEJ_OLED_PAGE_BYTES    128
#define WEJ_OLED_MAX_PAGES     16                // covers 128x128 panels

// --- Scheduling ------------------------------------------------------------
// The UI task is only woken this often; it transmits nothing unless the
// rendered screen actually changed. Inference runs in the main task on the
// other core, so display I2C traffic does not extend an inference pass.
#define WEJ_OLED_UI_PERIOD_MS      100
#define WEJ_OLED_RETRY_PERIOD_MS  10000
#define WEJ_OLED_TASK_STACK_BYTES  4096
#define WEJ_OLED_TASK_PRIORITY        2
#define WEJ_OLED_TASK_CORE            1

#endif  // WALL_E_JUNIOR_DISPLAY_CONFIG_H
