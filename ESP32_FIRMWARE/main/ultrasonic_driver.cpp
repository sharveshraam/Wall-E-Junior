#include "ultrasonic_driver.h"
#include "../config/gpio_config.h"
#include "../config/master_config.h"
#include "../config/sensor_config.h"
#if defined(ESP_PLATFORM)
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

namespace {
bool g_ready = false;
bool g_channel_ready[WEJ_PARTITION_SENSOR_COUNT] = {};
#if defined(ESP_PLATFORM)
const int kTrig[WEJ_PARTITION_SENSOR_COUNT] = {
    WEJ_GPIO_PARTITION_1_TRIG, WEJ_GPIO_PARTITION_2_TRIG,
    WEJ_GPIO_PARTITION_3_TRIG, WEJ_GPIO_PARTITION_4_TRIG};
const int kEcho[WEJ_PARTITION_SENSOR_COUNT] = {
    WEJ_GPIO_PARTITION_1_ECHO, WEJ_GPIO_PARTITION_2_ECHO,
    WEJ_GPIO_PARTITION_3_ECHO, WEJ_GPIO_PARTITION_4_ECHO};

bool valid_pin_map() {
  unsigned configured = 0;
  for (unsigned i = 0; i < WEJ_PARTITION_SENSOR_COUNT; ++i) {
    if (kTrig[i] < 0 || kEcho[i] < 0 || kTrig[i] >= 64 || kEcho[i] >= 64 ||
        kTrig[i] == kEcho[i]) return false;
    ++configured;
    for (unsigned j = i + 1; j < WEJ_PARTITION_SENSOR_COUNT; ++j) {
      if (kTrig[i] == kTrig[j] || kTrig[i] == kEcho[j] ||
          kEcho[i] == kTrig[j] || kEcho[i] == kEcho[j]) return false;
    }
  }
  return configured == WEJ_PARTITION_SENSOR_COUNT;
}

#if WEJ_ULTRASONIC_MEASUREMENTS_ENABLED
uint16_t measure_cm(unsigned i) {
  gpio_set_level((gpio_num_t)kTrig[i], 0);
  esp_rom_delay_us(3);
  gpio_set_level((gpio_num_t)kTrig[i], 1);
  esp_rom_delay_us(10);
  gpio_set_level((gpio_num_t)kTrig[i], 0);
  const int64_t deadline = esp_timer_get_time() + WEJ_ULTRASONIC_TIMEOUT_US;
  while (gpio_get_level((gpio_num_t)kEcho[i]) == 0 && esp_timer_get_time() < deadline) {}
  if (gpio_get_level((gpio_num_t)kEcho[i]) == 0) return 0;
  const int64_t start = esp_timer_get_time();
  while (gpio_get_level((gpio_num_t)kEcho[i]) == 1 && esp_timer_get_time() < deadline) {}
  const int64_t end = esp_timer_get_time();
  if (gpio_get_level((gpio_num_t)kEcho[i]) == 1 || end <= start) return 0;
  const uint32_t cm = (uint32_t)(end - start) / 58U;
  return cm >= WEJ_ULTRASONIC_MIN_CM && cm <= WEJ_ULTRASONIC_MAX_CM
             ? (uint16_t)cm : 0;
}
#endif
#endif
}

bool wej_ultrasonic_init(void) {
  g_ready = false;
  for (unsigned i = 0; i < WEJ_PARTITION_SENSOR_COUNT; ++i)
    g_channel_ready[i] = false;
#if defined(ESP_PLATFORM)
  if (!valid_pin_map()) return false;
  bool all_ready = true;
  for (unsigned i = 0; i < WEJ_PARTITION_SENSOR_COUNT; ++i) {
    gpio_config_t out{};
    out.pin_bit_mask = 1ULL << kTrig[i]; out.mode = GPIO_MODE_OUTPUT;
    out.pull_up_en = GPIO_PULLUP_DISABLE; out.pull_down_en = GPIO_PULLDOWN_DISABLE;
    out.intr_type = GPIO_INTR_DISABLE;
    if (gpio_config(&out) != ESP_OK ||
        gpio_set_level((gpio_num_t)kTrig[i], 0) != ESP_OK) {
      all_ready = false;
      continue;
    }
    gpio_config_t in{};
    in.pin_bit_mask = 1ULL << kEcho[i]; in.mode = GPIO_MODE_INPUT;
    in.pull_up_en = GPIO_PULLUP_DISABLE; in.pull_down_en = GPIO_PULLDOWN_DISABLE;
    in.intr_type = GPIO_INTR_DISABLE;
    if (gpio_config(&in) != ESP_OK) {
      all_ready = false;
      continue;
    }
    g_channel_ready[i] = true;
  }
  g_ready = all_ready;
#endif
  return g_ready;
}

bool wej_ultrasonic_channel_ready(unsigned index) {
  return index < WEJ_PARTITION_SENSOR_COUNT && g_channel_ready[index];
}

bool wej_ultrasonic_read_all(WejFillReading readings[WEJ_PARTITION_SENSOR_COUNT]) {
  if (!readings) return false;
  for (unsigned i = 0; i < WEJ_PARTITION_SENSOR_COUNT; ++i)
    readings[i] = {false, 0, 0, WEJ_FILL_UNAVAILABLE, false};
#if defined(ESP_PLATFORM)
  if (!g_ready) return false;
#if WEJ_ULTRASONIC_MEASUREMENTS_ENABLED
  for (unsigned sensor = 0; sensor < WEJ_PARTITION_SENSOR_COUNT; ++sensor) {
    uint16_t samples[WEJ_ULTRASONIC_SAMPLES]{};
    for (unsigned n = 0; n < WEJ_ULTRASONIC_SAMPLES; ++n) {
      samples[n] = measure_cm(sensor);
      if (n + 1 < WEJ_ULTRASONIC_SAMPLES)
        vTaskDelay(pdMS_TO_TICKS(WEJ_ULTRASONIC_SAMPLE_GAP_MS));
    }
    readings[sensor] = wej_ultrasonic_evaluate(samples, WEJ_ULTRASONIC_SAMPLES);
  }
  return true;
#else
  // Keep every reading explicitly unavailable until wiring and ECHO voltage
  // compatibility are verified and the safety gate is deliberately changed.
  return false;
#endif
#else
  return false;
#endif
}

void wej_ultrasonic_deinit(void) { g_ready = false; }
