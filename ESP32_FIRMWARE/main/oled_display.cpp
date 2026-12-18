#include "oled_display.h"

#include <cstdio>
#include <cstring>

#include "../config/gpio_config.h"

#if defined(ESP_PLATFORM)
#include "driver/gpio.h"
#include "driver/i2c.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

#if defined(ESP_PLATFORM)
// Platform I2C transport, defined at the bottom of this file.
static bool esp_begin(void* ctx);
static void esp_end(void* ctx);
static bool esp_probe(void* ctx, uint8_t addr7);
static bool esp_write(void* ctx, uint8_t addr7, bool is_data,
                      const uint8_t* data, size_t len);
static void esp_delay(void* ctx, uint32_t ms);
#endif

namespace {

// ---------------------------------------------------------------------------
// Panel profiles (controller family + resolution + RAM column offset)
// ---------------------------------------------------------------------------
struct PanelProfile {
  const char* name;
  uint8_t width;
  uint8_t height;
  uint8_t col_offset;         // SH1106 RAM is 132 columns wide -> +2
  const uint8_t* init;
  uint8_t init_len;
};

const uint8_t kInitSsd1306[] = {
    0xAE,             // display off
    0xD5, 0x80,       // clock divide / oscillator
    0xA8, 0x3F,       // multiplex ratio 1/64
    0xD3, 0x00,       // display offset 0
    0x40,             // start line 0
    0x8D, 0x14,       // charge pump on
    0x20, 0x02,       // page addressing mode
    0xA1,             // segment remap (column 127 -> SEG0)
    0xC8,             // COM scan direction remapped
    0xDA, 0x12,       // COM pins configuration
    0x81, WEJ_OLED_CONTRAST,
    0xD9, 0xF1,       // pre-charge period
    0xDB, 0x40,       // VCOMH deselect level
    0xA4,             // output follows RAM content
    0xA6,             // normal (non-inverted) display
    0x2E,             // deactivate scroll
    0xAF              // display on
};

const uint8_t kInitSh1106[] = {
    0xAE,
    0xD5, 0x80,
    0xA8, 0x3F,
    0xD3, 0x00,
    0x40,
    0xAD, 0x8B,       // SH1106 DC-DC converter on
    0xA1,
    0xC8,
    0xDA, 0x12,
    0x81, WEJ_OLED_CONTRAST,
    0xD9, 0x22,
    0xDB, 0x35,
    0xA4,
    0xA6,
    0xAF
};

const uint8_t kInitSh1107[] = {
    0xAE,
    0xD5, 0x80,
    0xA8, 0x7F,       // multiplex ratio 1/128
    0xD3, 0x60,       // display offset 96
    0x40,
    0xAD, 0x8B,
    0xA1,
    0xC8,
    0xDA, 0x12,
    0x81, WEJ_OLED_CONTRAST,
    0xD9, 0x22,
    0xDB, 0x35,
    0xA4,
    0xA6,
    0xAF
};

const PanelProfile kProfiles[] = {
    {"UNCONFIRMED", 0, 0, 0, nullptr, 0},
    {"SSD1306 128x64", 128, 64, 0, kInitSsd1306, sizeof(kInitSsd1306)},
    {"SH1106 128x64", 128, 64, 2, kInitSh1106, sizeof(kInitSh1106)},
    {"SH1107 128x128", 128, 128, 0, kInitSh1107, sizeof(kInitSh1107)},
};

constexpr uint8_t kProfileIndex =
    (WEJ_OLED_PANEL_PROFILE >= 0 && WEJ_OLED_PANEL_PROFILE < 4)
        ? WEJ_OLED_PANEL_PROFILE
        : WEJ_OLED_PROFILE_UNCONFIRMED;
const PanelProfile& kPanel = kProfiles[kProfileIndex];

// 5x7 font, ASCII 0x20-0x5F, column-major, bit 0 = top row.
const uint8_t kFont[64][5] = {
  {0x00,0x00,0x00,0x00,0x00}, // 'SPACE'
  {0x00,0x00,0x5F,0x00,0x00}, // '!'
  {0x00,0x03,0x00,0x03,0x00}, // '"'
  {0x14,0x7F,0x14,0x7F,0x14}, // '#'
  {0x24,0x2A,0x7F,0x2A,0x12}, // '$'
  {0x23,0x13,0x08,0x64,0x62}, // '%'
  {0x36,0x49,0x55,0x22,0x50}, // '&'
  {0x00,0x00,0x03,0x00,0x00}, // '''
  {0x00,0x1C,0x22,0x41,0x00}, // '('
  {0x00,0x41,0x22,0x1C,0x00}, // ')'
  {0x14,0x08,0x3E,0x08,0x14}, // '*'
  {0x08,0x08,0x3E,0x08,0x08}, // '+'
  {0x00,0x50,0x30,0x00,0x00}, // ','
  {0x08,0x08,0x08,0x08,0x08}, // '-'
  {0x00,0x60,0x60,0x00,0x00}, // '.'
  {0x20,0x10,0x08,0x04,0x02}, // '/'
  {0x3E,0x51,0x49,0x45,0x3E}, // '0'
  {0x00,0x42,0x7F,0x40,0x00}, // '1'
  {0x42,0x61,0x51,0x49,0x46}, // '2'
  {0x21,0x41,0x45,0x4B,0x31}, // '3'
  {0x18,0x14,0x12,0x7F,0x10}, // '4'
  {0x27,0x45,0x45,0x45,0x39}, // '5'
  {0x3C,0x4A,0x49,0x49,0x30}, // '6'
  {0x01,0x71,0x09,0x05,0x03}, // '7'
  {0x36,0x49,0x49,0x49,0x36}, // '8'
  {0x06,0x49,0x49,0x29,0x1E}, // '9'
  {0x00,0x36,0x36,0x00,0x00}, // ':'
  {0x00,0x56,0x36,0x00,0x00}, // ';'
  {0x08,0x14,0x22,0x41,0x00}, // '<'
  {0x14,0x14,0x14,0x14,0x14}, // '='
  {0x00,0x41,0x22,0x14,0x08}, // '>'
  {0x02,0x01,0x51,0x09,0x06}, // '?'
  {0x32,0x49,0x79,0x41,0x3E}, // '@'
  {0x7E,0x11,0x11,0x11,0x7E}, // 'A'
  {0x7F,0x49,0x49,0x49,0x36}, // 'B'
  {0x3E,0x41,0x41,0x41,0x22}, // 'C'
  {0x7F,0x41,0x41,0x22,0x1C}, // 'D'
  {0x7F,0x49,0x49,0x49,0x41}, // 'E'
  {0x7F,0x09,0x09,0x09,0x01}, // 'F'
  {0x3E,0x41,0x49,0x49,0x7A}, // 'G'
  {0x7F,0x08,0x08,0x08,0x7F}, // 'H'
  {0x00,0x41,0x7F,0x41,0x00}, // 'I'
  {0x20,0x40,0x41,0x3F,0x01}, // 'J'
  {0x7F,0x08,0x14,0x22,0x41}, // 'K'
  {0x7F,0x40,0x40,0x40,0x40}, // 'L'
  {0x7F,0x02,0x0C,0x02,0x7F}, // 'M'
  {0x7F,0x04,0x08,0x10,0x7F}, // 'N'
  {0x3E,0x41,0x41,0x41,0x3E}, // 'O'
  {0x7F,0x09,0x09,0x09,0x06}, // 'P'
  {0x3E,0x41,0x51,0x21,0x5E}, // 'Q'
  {0x7F,0x09,0x19,0x29,0x46}, // 'R'
  {0x46,0x49,0x49,0x49,0x31}, // 'S'
  {0x01,0x01,0x7F,0x01,0x01}, // 'T'
  {0x3F,0x40,0x40,0x40,0x3F}, // 'U'
  {0x1F,0x20,0x40,0x20,0x1F}, // 'V'
  {0x3F,0x40,0x38,0x40,0x3F}, // 'W'
  {0x63,0x14,0x08,0x14,0x63}, // 'X'
  {0x07,0x08,0x70,0x08,0x07}, // 'Y'
  {0x61,0x51,0x49,0x45,0x43}, // 'Z'
  {0x00,0x7F,0x41,0x41,0x00}, // '['
  {0x02,0x04,0x08,0x10,0x20}, // '\'
  {0x00,0x41,0x41,0x7F,0x00}, // ']'
  {0x04,0x02,0x01,0x02,0x04}, // '^'
  {0x40,0x40,0x40,0x40,0x40}, // '_'
};

// ---------------------------------------------------------------------------
// Driver state
// ---------------------------------------------------------------------------
uint8_t g_fb[WEJ_OLED_MAX_PAGES * WEJ_OLED_PAGE_BYTES];
uint16_t g_dirty = 0;
WejOledStatus g_status = WEJ_OLED_NOT_CONFIGURED;
uint8_t g_addr = WEJ_OLED_I2C_ADDR;
uint16_t g_pages_sent = 0;
const WejOledTransport* g_transport_override = nullptr;
const char* g_hint = "display not initialised";

#if defined(ESP_PLATFORM)
const WejOledTransport kPlatformTransport = {
    nullptr, esp_begin, esp_end, esp_probe, esp_write, esp_delay};
#endif

const WejOledTransport* active_transport() {
  if (g_transport_override && g_transport_override->write) return g_transport_override;
#if defined(ESP_PLATFORM)
  return &kPlatformTransport;
#else
  return nullptr;
#endif
}

uint8_t panel_width() { return kPanel.width; }
uint8_t panel_height() { return kPanel.height; }
uint8_t panel_pages() { return (uint8_t)(kPanel.height / 8); }

bool send_cmd(const uint8_t* data, size_t len) {
  const WejOledTransport* t = active_transport();
  if (!t) return false;
  if (!t->write(t->ctx, g_addr, false, data, len)) {
    g_status = WEJ_OLED_DISCONNECTED;
    return false;
  }
  return true;
}

bool send_cmd1(uint8_t value) { return send_cmd(&value, 1); }

bool send_page(uint8_t page) {
  if (panel_width() == 0) return false;
  const uint8_t col = (uint8_t)(kPanel.col_offset);
  const uint8_t cmds[3] = {
      (uint8_t)(0xB0 | (page & 0x0F)),
      (uint8_t)(0x00 | (col & 0x0F)),
      (uint8_t)(0x10 | ((col >> 4) & 0x0F))};
  const WejOledTransport* t = active_transport();
  if (!t) return false;
  if (!t->write(t->ctx, g_addr, false, cmds, sizeof(cmds))) {
    g_status = WEJ_OLED_DISCONNECTED;
    return false;
  }
  if (!t->write(t->ctx, g_addr, true, g_fb + page * WEJ_OLED_PAGE_BYTES,
                (size_t)panel_width())) {
    g_status = WEJ_OLED_DISCONNECTED;
    return false;
  }
  ++g_pages_sent;
  return true;
}

const uint8_t* glyph(char c) {
  static const uint8_t blank[5] = {0, 0, 0, 0, 0};
  c = (char)((c >= 'a' && c <= 'z') ? c - 'a' + 'A' : c);
  if (c < 0x20 || c > 0x5F) return blank;
  return kFont[(unsigned char)c - 0x20];
}

// GDDRAM layout: one byte per column, bit 0 = top pixel of the page.
void set_pixel(uint8_t page, uint8_t x, uint8_t y, bool on) {
  if (page >= panel_pages() || x >= panel_width() || y > 7) return;
  uint8_t* cell = &g_fb[(size_t)page * WEJ_OLED_PAGE_BYTES + x];
  const uint8_t mask = (uint8_t)(1u << y);
  const uint8_t before = *cell;
  *cell = on ? (uint8_t)(before | mask) : (uint8_t)(before & ~mask);
  if (*cell != before) g_dirty = (uint16_t)(g_dirty | (1u << page));
}

void fill_page(uint8_t page, uint8_t value) {
  if (page >= panel_pages()) return;
  uint8_t* row = &g_fb[(size_t)page * WEJ_OLED_PAGE_BYTES];
  const uint8_t bytes = panel_width();
  bool changed = false;
  for (uint8_t i = 0; i < bytes; ++i) {
    if (row[i] != value) {
      row[i] = value;
      changed = true;
    }
  }
  if (changed) g_dirty = (uint16_t)(g_dirty | (1u << page));
}

void fill_page_bit(uint8_t page, uint8_t bit, bool on) {
  if (page >= panel_pages()) return;
  uint8_t* row = &g_fb[(size_t)page * WEJ_OLED_PAGE_BYTES];
  const uint8_t bytes = panel_width();
  const uint8_t mask = (uint8_t)(1u << bit);
  bool changed = false;
  for (uint8_t i = 0; i < bytes; ++i) {
    const uint8_t next = on ? (uint8_t)(row[i] | mask)
                            : (uint8_t)(row[i] & ~mask);
    if (next != row[i]) {
      row[i] = next;
      changed = true;
    }
  }
  if (changed) g_dirty = (uint16_t)(g_dirty | (1u << page));
}

}  // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
bool wej_oled_configured(void) {
  return WEJ_OLED_ENABLE &&
         kProfileIndex != WEJ_OLED_PROFILE_UNCONFIRMED &&
         WEJ_GPIO_OLED_SDA >= 0 && WEJ_GPIO_OLED_SCL >= 0 &&
         WEJ_GPIO_OLED_SDA != WEJ_GPIO_OLED_SCL;
}

WejOledStatus wej_oled_status(void) { return g_status; }

const char* wej_oled_status_name(WejOledStatus status) {
  switch (status) {
    case WEJ_OLED_OK: return "OK";
    case WEJ_OLED_NOT_CONFIGURED: return "NOT CONFIGURED";
    case WEJ_OLED_NOT_FOUND: return "NOT CONNECTED";
    case WEJ_OLED_BUS_ERROR: return "BUS ERROR";
    case WEJ_OLED_INIT_FAILED: return "INIT FAILED";
    case WEJ_OLED_DISCONNECTED: return "DISCONNECTED";
    default: return "UNKNOWN";
  }
}

bool wej_oled_available(void) { return g_status == WEJ_OLED_OK; }

const char* wej_oled_config_hint(void) { return g_hint; }

const char* wej_oled_panel_name(void) {
  static char name[40];
  if (kProfileIndex == WEJ_OLED_PROFILE_UNCONFIRMED) return "UNCONFIRMED";
  std::snprintf(name, sizeof(name), "%s I2C 0x%02X", kPanel.name, g_addr);
  return name;
}

bool wej_oled_panel_confirmed(void) { return WEJ_OLED_PANEL_CONFIRMED != 0; }

uint8_t wej_oled_width(void) { return panel_width(); }
uint8_t wej_oled_height(void) { return panel_height(); }
uint8_t wej_oled_pages(void) { return panel_pages(); }
uint8_t wej_oled_text_rows(void) {
  const uint8_t pages = panel_pages();
  return pages < WEJ_OLED_TEXT_ROWS ? pages : (uint8_t)WEJ_OLED_TEXT_ROWS;
}

void wej_oled_set_transport(const WejOledTransport* transport) {
  g_transport_override = transport;
}

const uint8_t* wej_oled_framebuffer(void) { return g_fb; }
bool wej_oled_page_dirty(uint8_t page) {
  return page < WEJ_OLED_MAX_PAGES && (g_dirty & (1u << page)) != 0;
}
uint16_t wej_oled_pages_sent(void) { return g_pages_sent; }

bool wej_oled_init(void) {
  g_hint = nullptr;
  if (!WEJ_OLED_ENABLE) {
    g_status = WEJ_OLED_NOT_CONFIGURED;
    g_hint = "display disabled by WEJ_OLED_ENABLE";
    return false;
  }
  if (kProfileIndex == WEJ_OLED_PROFILE_UNCONFIRMED) {
    g_status = WEJ_OLED_NOT_CONFIGURED;
    g_hint = "panel profile unconfirmed: set WEJ_OLED_PANEL_PROFILE";
    return false;
  }
  if (WEJ_GPIO_OLED_SDA < 0 || WEJ_GPIO_OLED_SCL < 0 ||
      WEJ_GPIO_OLED_SDA == WEJ_GPIO_OLED_SCL) {
    g_status = WEJ_OLED_NOT_CONFIGURED;
    g_hint = "OLED SDA/SCL unassigned: set WEJ_GPIO_OLED_SDA/WEJ_GPIO_OLED_SCL";
    return false;
  }
  const WejOledTransport* t = active_transport();
  if (!t) {
    g_status = WEJ_OLED_NOT_CONFIGURED;
    g_hint = "no I2C transport (host build without injected transport)";
    return false;
  }
  if (t->begin && !t->begin(t->ctx)) {
    g_status = WEJ_OLED_BUS_ERROR;
    g_hint = "I2C bus could not be configured";
    return false;
  }
  if (t->delay_ms) t->delay_ms(t->ctx, 50);  // panel power-up settle

  g_addr = WEJ_OLED_I2C_ADDR;
  bool found = t->probe ? t->probe(t->ctx, g_addr) : true;
  if (!found) {
    g_addr = WEJ_OLED_I2C_ADDR_ALT;
    found = t->probe ? t->probe(t->ctx, g_addr) : true;
    if (!found) {
      g_addr = WEJ_OLED_I2C_ADDR;
      g_status = WEJ_OLED_NOT_FOUND;
      g_hint = "no I2C ACK at 0x3C or 0x3D: check SDA/SCL, VCC, address link";
      return false;
    }
  }

  g_status = WEJ_OLED_OK;
  for (uint8_t i = 0; i < kPanel.init_len; ++i) {
    if (!send_cmd1(kPanel.init[i])) {
      g_status = WEJ_OLED_INIT_FAILED;
      g_hint = "panel did not accept the init sequence";
      return false;
    }
  }
  if (t->delay_ms) t->delay_ms(t->ctx, 20);

  // Blank the panel once so power-on RAM content never shows.
  wej_oled_clear();
  if (!wej_oled_flush()) {
    g_status = WEJ_OLED_INIT_FAILED;
    g_hint = "panel did not accept the clear frame";
    return false;
  }
  g_hint = WEJ_OLED_PANEL_CONFIRMED ? nullptr : "panel profile is an assumption";
  return true;
}

void wej_oled_deinit(void) {
  const WejOledTransport* t = active_transport();
  if (t) {
    if (g_status == WEJ_OLED_OK) (void)send_cmd1(0xAE);  // display off
    if (t->end) t->end(t->ctx);
  }
  g_status = WEJ_OLED_NOT_CONFIGURED;
  g_hint = "display deinitialised";
  g_dirty = 0;
}

void wej_oled_clear(void) {
  std::memset(g_fb, 0, sizeof(g_fb));
  for (uint8_t page = 0; page < panel_pages(); ++page)
    g_dirty = (uint16_t)(g_dirty | (1u << page));
}

void wej_oled_text(uint8_t page, uint8_t col, const char* text, bool inverse) {
  if (page >= panel_pages() || !text) return;
  if (inverse) {
    fill_page(page, 0xFF);
  } else {
    fill_page(page, 0x00);
  }
  uint8_t x = (uint8_t)(col * WEJ_OLED_CELL_WIDTH);
  for (unsigned i = 0; text[i] != '\0'; ++i) {
    const uint8_t* g = glyph(text[i]);
    for (uint8_t c = 0; c < WEJ_OLED_FONT_WIDTH; ++c) {
      const uint8_t bits = g[c];
      for (uint8_t r = 0; r < WEJ_OLED_FONT_HEIGHT; ++r) {
        const bool on = (bits >> r) & 1u;
        set_pixel(page, (uint8_t)(x + c), r, inverse ? !on : on);
      }
    }
    x = (uint8_t)(x + WEJ_OLED_CELL_WIDTH);
  }
}

void wej_oled_hline(uint8_t page, bool on) {
  fill_page_bit(page, 7, on);
}

void wej_oled_render_screen(const WejScreen* screen) {
  if (!screen || panel_pages() == 0) return;
  const uint8_t rows = wej_oled_text_rows();
  for (uint8_t row = 0; row < rows; ++row) {
    const bool inverse = (screen->inverse_mask & (1u << row)) != 0;
    wej_oled_text(row, 0, screen->line[row], inverse);
    if (screen->separator_mask & (1u << row)) {
      // Separator uses the font's blank 8th pixel row, so text stays readable.
      fill_page_bit(row, 7, true);
    }
  }
  // Never leave rows past the layout budget showing stale pixels.
  for (uint8_t page = rows; page < panel_pages(); ++page) fill_page(page, 0x00);
}

bool wej_oled_flush(void) {
  if (g_status != WEJ_OLED_OK) return false;
  for (uint8_t page = 0; page < panel_pages(); ++page) {
    if ((g_dirty & (1u << page)) == 0) continue;
    if (!send_page(page)) return false;
    g_dirty = (uint16_t)(g_dirty & ~(1u << page));
  }
  return true;
}

// ---------------------------------------------------------------------------
// ESP-IDF I2C transport
// ---------------------------------------------------------------------------
#if defined(ESP_PLATFORM)
namespace {

bool write_packet(uint8_t addr, uint8_t control, const uint8_t* data, size_t len) {
  if (len > WEJ_OLED_PAGE_BYTES) return false;
  uint8_t packet[WEJ_OLED_PAGE_BYTES + 1];
  packet[0] = control;
  if (len) std::memcpy(packet + 1, data, len);
  return i2c_master_write_to_device((i2c_port_t)WEJ_OLED_I2C_PORT, addr, packet,
                                    len + 1,
                                    pdMS_TO_TICKS(100)) == ESP_OK;
}

}  // namespace

static bool esp_begin(void*) {
  i2c_config_t cfg = {};
  cfg.mode = I2C_MODE_MASTER;
  cfg.sda_io_num = (gpio_num_t)WEJ_GPIO_OLED_SDA;
  cfg.scl_io_num = (gpio_num_t)WEJ_GPIO_OLED_SCL;
  // Internal pull-ups are a fallback only; the module normally provides its own.
  cfg.sda_pullup_en = GPIO_PULLUP_ENABLE;
  cfg.scl_pullup_en = GPIO_PULLUP_ENABLE;
  cfg.master.clk_speed = WEJ_OLED_I2C_CLOCK_HZ;
  cfg.clk_flags = 0;
  if (i2c_param_config((i2c_port_t)WEJ_OLED_I2C_PORT, &cfg) != ESP_OK) return false;
  const esp_err_t err = i2c_driver_install((i2c_port_t)WEJ_OLED_I2C_PORT,
                                           I2C_MODE_MASTER, 0, 0, 0);
  return err == ESP_OK || err == ESP_ERR_INVALID_STATE;
}

static void esp_end(void*) {
  (void)i2c_driver_delete((i2c_port_t)WEJ_OLED_I2C_PORT);
}

static bool esp_probe(void*, uint8_t addr) {
  return i2c_master_probe((i2c_port_t)WEJ_OLED_I2C_PORT, addr, 50) == ESP_OK;
}

static bool esp_write(void*, uint8_t addr, bool is_data, const uint8_t* data,
                      size_t len) {
  return write_packet(addr, is_data ? 0x40 : 0x00, data, len);
}

static void esp_delay(void*, uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }
#endif  // ESP_PLATFORM
