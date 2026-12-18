#include "oled_display.h"
#include <cctype>
#include <cstring>
#include "../config/display_config.h"
#include "../config/gpio_config.h"
#if defined(ESP_PLATFORM) && WEJ_DISPLAY_DRIVER_CONFIGURED && WEJ_DISPLAY_BACKEND_SSD1306
#include "driver/i2c.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#endif

namespace {
bool g_ready = false;
#if defined(ESP_PLATFORM) && WEJ_DISPLAY_DRIVER_CONFIGURED && WEJ_DISPLAY_BACKEND_SSD1306
constexpr i2c_port_t kPort = I2C_NUM_0;
constexpr uint8_t kAddress = WEJ_DISPLAY_I2C_ADDRESS_7BIT; // common SSD1306 module address; confirm module datasheet
bool write_bytes(uint8_t control, const uint8_t* data, size_t len) {
  if (len > 128) return false;
  uint8_t packet[129]; packet[0] = control;
  if (len) std::memcpy(packet + 1, data, len);
  return i2c_master_write_to_device(kPort, kAddress, packet, len + 1, pdMS_TO_TICKS(100)) == ESP_OK;
}
bool command(uint8_t c) { return write_bytes(0x00, &c, 1); }
const uint8_t* glyph(char c) {
  static const uint8_t blank[5] = {0,0,0,0,0};
  static const uint8_t font[36][5] = {
    {0x3e,0x51,0x49,0x45,0x3e},{0x00,0x42,0x7f,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4b,0x31},
    {0x18,0x14,0x12,0x7f,0x10},{0x27,0x45,0x45,0x45,0x39},
    {0x3c,0x4a,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1e},
    {0x7e,0x11,0x11,0x11,0x7e},{0x7f,0x49,0x49,0x49,0x36},
    {0x3e,0x41,0x41,0x41,0x22},{0x7f,0x41,0x41,0x22,0x1c},
    {0x7f,0x49,0x49,0x49,0x41},{0x7f,0x09,0x09,0x09,0x01},
    {0x3e,0x41,0x49,0x49,0x7a},{0x7f,0x08,0x08,0x08,0x7f},
    {0x00,0x41,0x7f,0x41,0x00},{0x20,0x40,0x41,0x3f,0x01},
    {0x7f,0x08,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},
    {0x7f,0x02,0x0c,0x02,0x7f},{0x7f,0x04,0x08,0x10,0x7f},
    {0x3e,0x41,0x41,0x41,0x3e},{0x7f,0x09,0x09,0x09,0x06},
    {0x3e,0x41,0x51,0x21,0x5e},{0x7f,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7f,0x01,0x01},
    {0x3f,0x40,0x40,0x40,0x3f},{0x1f,0x20,0x40,0x20,0x1f},
    {0x3f,0x40,0x38,0x40,0x3f},{0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43}
  };
  static const uint8_t dash[5] = {0x08,0x08,0x08,0x08,0x08};
  static const uint8_t lower_a[5] = {0x20,0x54,0x54,0x54,0x78};
  static const uint8_t lower_l[5] = {0x00,0x41,0x7f,0x40,0x00};
  static const uint8_t lower_r[5] = {0x7c,0x08,0x04,0x04,0x08};
  if (c == '-') return dash;
  if (c == 'a') return lower_a;
  if (c == 'l') return lower_l;
  if (c == 'r') return lower_r;
  c = (char)std::toupper((unsigned char)c);
  if (c >= '0' && c <= '9') return font[c - '0'];
  if (c >= 'A' && c <= 'Z') return font[10 + c - 'A'];
  return blank;
}
bool draw_line(uint8_t page, const char* text) {
  if (!command((uint8_t)(0xb0 | page)) || !command(0x00) || !command(0x10)) return false;
  uint8_t data[128]; std::memset(data, 0, sizeof(data));
  for (unsigned i = 0; i < 21 && text && text[i]; ++i) {
    const uint8_t* g = glyph(text[i]);
    std::memcpy(data + i * 6, g, 5);
  }
  for (size_t offset = 0; offset < sizeof(data); offset += 32)
    if (!write_bytes(0x40, data + offset, 32)) return false;
  return true;
}
#endif
}

bool wej_oled_init(void) {
  g_ready = false;
#if !WEJ_DISPLAY_DRIVER_CONFIGURED || !WEJ_DISPLAY_BACKEND_SSD1306
  return false;
#elif defined(ESP_PLATFORM)
  if (WEJ_GPIO_OLED_SDA < 0 || WEJ_GPIO_OLED_SCL < 0 ||
      WEJ_GPIO_OLED_SDA == WEJ_GPIO_OLED_SCL) return false;
  i2c_config_t cfg{}; cfg.mode = I2C_MODE_MASTER;
  cfg.sda_io_num = (gpio_num_t)WEJ_GPIO_OLED_SDA; cfg.scl_io_num = (gpio_num_t)WEJ_GPIO_OLED_SCL;
  cfg.sda_pullup_en = GPIO_PULLUP_ENABLE; cfg.scl_pullup_en = GPIO_PULLUP_ENABLE;
  cfg.master.clk_speed = 100000; cfg.clk_flags = 0;
  if (i2c_param_config(kPort, &cfg) != ESP_OK) return false;
  esp_err_t install = i2c_driver_install(kPort, I2C_MODE_MASTER, 0, 0, 0);
  if (install != ESP_OK && install != ESP_ERR_INVALID_STATE) return false;
  const uint8_t init[] = {0xae,0xd5,0x80,0xa8,0x3f,0xd3,0x00,0x40,0x8d,0x14,
                          0x20,0x02,0xa1,0xc8,0xda,0x12,0x81,0x7f,0xd9,0xf1,
                          0xdb,0x40,0xa4,0xa6,0xaf};
  for (uint8_t c : init) if (!command(c)) return false;
  g_ready = true;
  return wej_oled_show("Wall-E Jr", "");
#else
  return false;
#endif
}

bool wej_oled_show(const char* line1, const char* line2) {
#if defined(ESP_PLATFORM) && WEJ_DISPLAY_DRIVER_CONFIGURED && WEJ_DISPLAY_BACKEND_SSD1306
  if (!g_ready) return false;
  for (uint8_t page = 0; page < 8; ++page)
    if (!draw_line(page, "")) return false;
  return draw_line(3, line1) && (!line2 || !line2[0] || draw_line(5, line2));
#else
  (void)line1; (void)line2; return false;
#endif
}
void wej_oled_deinit(void) {
#if defined(ESP_PLATFORM) && WEJ_DISPLAY_DRIVER_CONFIGURED && WEJ_DISPLAY_BACKEND_SSD1306
  if (g_ready) (void)command(0xae);
  (void)i2c_driver_delete(kPort);
#endif
  g_ready = false;
}
