#include <cassert>
#include <cstdio>
#include "../config/gpio_config.h"
#include "../config/master_config.h"
#include "../config/servo_config.h"

static_assert(WEJ_GPIO_SERVO_PAN == 5 && WEJ_GPIO_SERVO_TILT == 6,
              "confirmed Pan/Tilt mapping");
static_assert(WEJ_GPIO_RCWL_INPUT == 7, "confirmed RCWL OUT mapping");
static_assert(WEJ_GPIO_OLED_SDA == 8 && WEJ_GPIO_OLED_SCL == 9,
              "confirmed OLED I2C mapping");
static_assert(WEJ_GPIO_PARTITION_1_TRIG == 10 && WEJ_GPIO_PARTITION_1_ECHO == 11 &&
              WEJ_GPIO_PARTITION_2_TRIG == 12 && WEJ_GPIO_PARTITION_2_ECHO == 13 &&
              WEJ_GPIO_PARTITION_3_TRIG == 14 && WEJ_GPIO_PARTITION_3_ECHO == 15 &&
              WEJ_GPIO_PARTITION_4_TRIG == 16 && WEJ_GPIO_PARTITION_4_ECHO == 21,
              "confirmed four HC-SR04 channel mapping");
static_assert(WEJ_GPIO_CAMERA_UART_RX == 17 && WEJ_GPIO_CAMERA_UART_TX == 18,
              "confirmed S3-side crossed UART mapping");
static_assert(WEJ_GPIO_ROVER_MOVE_REQUEST == 40,
              "preserve existing S3-to-UNO movement request interface");
static_assert(WEJ_SERVO_COUNT == 2U && WEJ_PARTITION_SENSOR_COUNT == 4U,
              "hardware inventory counts must match the confirmed assembly");

constexpr int kMappedPins[] = {
    WEJ_GPIO_SERVO_PAN, WEJ_GPIO_SERVO_TILT, WEJ_GPIO_RCWL_INPUT,
    WEJ_GPIO_OLED_SDA, WEJ_GPIO_OLED_SCL,
    WEJ_GPIO_PARTITION_1_TRIG, WEJ_GPIO_PARTITION_1_ECHO,
    WEJ_GPIO_PARTITION_2_TRIG, WEJ_GPIO_PARTITION_2_ECHO,
    WEJ_GPIO_PARTITION_3_TRIG, WEJ_GPIO_PARTITION_3_ECHO,
    WEJ_GPIO_PARTITION_4_TRIG, WEJ_GPIO_PARTITION_4_ECHO,
    WEJ_GPIO_CAMERA_UART_RX, WEJ_GPIO_CAMERA_UART_TX,
    WEJ_GPIO_ROVER_MOVE_REQUEST};

static bool is_reserved_or_invalid_s3_gpio(int pin) {
  if (pin < 0 || pin > 48) return true;
  // ESP32-S3 strapping pins, native USB, flash/PSRAM and module-reserved pins.
  if (pin == 0 || pin == 3 || pin == 19 || pin == 20 ||
      (pin >= 26 && pin <= 37) || pin == 45 || pin == 46) return true;
  // GPIO40 is retained from the existing UNO request interface; it shares the
  // optional JTAG group and must be checked against the actual carrier/debug use.
  if (pin >= 39 && pin <= 42 && pin != WEJ_GPIO_ROVER_MOVE_REQUEST) return true;
  return false;
}

int main() {
  for (unsigned i = 0; i < sizeof(kMappedPins) / sizeof(kMappedPins[0]); ++i) {
    assert(!is_reserved_or_invalid_s3_gpio(kMappedPins[i]));
    for (unsigned j = i + 1; j < sizeof(kMappedPins) / sizeof(kMappedPins[0]); ++j)
      assert(kMappedPins[i] != kMappedPins[j]);
  }
  std::puts("ALL CONFIRMED S3 GPIO MAP TESTS PASSED (16 unique signals; GPIO40 JTAG caveat retained)");
}
