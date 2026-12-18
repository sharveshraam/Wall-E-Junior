// Host test for the safety default: a nominal 1.6-inch module is known, but
// its panel controller/electrical details are not. The unverified backend must
// stay disabled and the core must not issue panel commands.
#include <cassert>
#include <cstring>

#include "../config/display_config.h"
#include "../main/oled_display.h"

int main() {
  static_assert(WEJ_DISPLAY_SIZE_TENTHS_INCH == 16, "physical size is user supplied");
  static_assert(WEJ_DISPLAY_WIDTH_PIXELS == 0 && WEJ_DISPLAY_HEIGHT_PIXELS == 0,
                "unknown resolution must remain unknown");
  static_assert(WEJ_DISPLAY_I2C_ADDRESS_7BIT == -1,
                "silkscreen options do not establish selected 7-bit address");
  static_assert(WEJ_DISPLAY_DRIVER_CONFIGURED == 0 && WEJ_DISPLAY_BACKEND_SSD1306 == 0,
                "no controller-specific command set may be selected yet");
  assert(std::strcmp(WEJ_DISPLAY_CONTROLLER_NAME, "UNCONFIRMED") == 0);
  assert(!wej_oled_init());
  assert(!wej_oled_show("startup", "initializing"));
  wej_oled_deinit();
  return 0;
}
