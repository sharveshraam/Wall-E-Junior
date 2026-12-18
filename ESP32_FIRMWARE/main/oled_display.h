#ifndef WALL_E_JUNIOR_OLED_DISPLAY_H
#define WALL_E_JUNIOR_OLED_DISPLAY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../config/display_config.h"

// ===========================================================================
// OLED subsystem — 1-bit monochrome I2C panel driver
// ===========================================================================
// Layering:
//   oled_ui.*      screen content, derived from real firmware state
//   oled_display.* panel driver: framebuffer, font, dirty-page transfer
//   transport      I2C on ESP-IDF, injectable fake for host tests
//
// Properties:
//   - never blocks the caller for longer than one page transfer
//   - only dirty pages are transmitted (no full-screen refresh per update)
//   - a dead or misconfigured panel is a STATUS, never a crash or a hang
//   - no dependency on the AI/inference layer
// ===========================================================================

typedef enum {
  WEJ_OLED_OK = 0,
  WEJ_OLED_NOT_CONFIGURED,  // enable/pins/profile missing; nothing was sent
  WEJ_OLED_NOT_FOUND,       // bus usable, no device ACK at 0x3C or 0x3D
  WEJ_OLED_BUS_ERROR,       // I2C driver could not be installed/configured
  WEJ_OLED_INIT_FAILED,     // device ACKed but the init sequence failed
  WEJ_OLED_DISCONNECTED     // panel worked earlier, a later write failed
} WejOledStatus;

// One text row = one 8-pixel page. 5x7 font with one blank row below.
typedef struct {
  char line[WEJ_OLED_TEXT_ROWS][WEJ_OLED_TEXT_COLS + 1];
  uint8_t inverse_mask;    // bit N set => row N drawn as inverse video
  uint8_t separator_mask;  // bit N set => 1-px line under row N
} WejScreen;

// Transport abstraction. Begin with the platform I2C implementation; the host
// tests bind a fake to exercise the real driver byte-for-byte.
typedef struct {
  void* ctx;
  bool (*begin)(void* ctx);   // configure and install the bus
  void (*end)(void* ctx);     // release the bus
  bool (*probe)(void* ctx, uint8_t addr7);
  bool (*write)(void* ctx, uint8_t addr7, bool is_data,
                const uint8_t* data, size_t len);
  void (*delay_ms)(void* ctx, uint32_t ms);
} WejOledTransport;

// --- lifecycle -------------------------------------------------------------
// Safe to call repeatedly (including after a failure): a failed init leaves
// status != WEJ_OLED_OK and the robot unaffected.
bool wej_oled_init(void);
void wej_oled_deinit(void);

// --- status ----------------------------------------------------------------
bool wej_oled_available(void);
WejOledStatus wej_oled_status(void);
const char* wej_oled_status_name(WejOledStatus status);
bool wej_oled_configured(void);
const char* wej_oled_config_hint(void);   // why it is not configured
const char* wej_oled_panel_name(void);    // "SSD1306 128x64 I2C 0x3C"
bool wej_oled_panel_confirmed(void);      // false => profile is an assumption
uint8_t wej_oled_width(void);
uint8_t wej_oled_height(void);
uint8_t wej_oled_pages(void);
uint8_t wej_oled_text_rows(void);

// --- test hooks ------------------------------------------------------------
void wej_oled_set_transport(const WejOledTransport* transport);  // NULL = platform
const uint8_t* wej_oled_framebuffer(void);
bool wej_oled_page_dirty(uint8_t page);
uint16_t wej_oled_pages_sent(void);   // diagnostics: total page transfers

// --- drawing ---------------------------------------------------------------
void wej_oled_clear(void);
void wej_oled_text(uint8_t page, uint8_t col, const char* text, bool inverse);
void wej_oled_hline(uint8_t page, bool on);
void wej_oled_render_screen(const WejScreen* screen);

// Push changed pages to the panel. Returns false when nothing could be sent
// (unconfigured, failed, or disconnected); status explains why.
bool wej_oled_flush(void);

#endif  // WALL_E_JUNIOR_OLED_DISPLAY_H
