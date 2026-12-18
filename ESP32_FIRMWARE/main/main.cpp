#include "master_controller.h"

#if defined(ESP_PLATFORM)
#include <cstdio>
#include <cstring>
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "../config/board_config.h"
#include "../config/display_config.h"
#include "../config/gpio_config.h"
#include "../config/master_config.h"
#include "../config/sensor_config.h"
#include "ai_classifier.h"
#include "camera.h"
#include "oled_display.h"
#include "servo_controller.h"
#include "ultrasonic_driver.h"

namespace {
WejMasterController g_master;
constexpr size_t kDisplayLineBytes = 32;
struct DisplayUpdate { char line1[kDisplayLineBytes]; char line2[kDisplayLineBytes]; };
QueueHandle_t g_display_queue = nullptr;

static bool pins_configured() {
  const int pins[] = {
    WEJ_GPIO_SERVO_PAN, WEJ_GPIO_SERVO_TILT, WEJ_GPIO_RCWL_INPUT,
    WEJ_GPIO_CAMERA_UART_TX, WEJ_GPIO_CAMERA_UART_RX,
    WEJ_GPIO_BIN_WET_TRIG, WEJ_GPIO_BIN_WET_ECHO,
    WEJ_GPIO_BIN_DRY_TRIG, WEJ_GPIO_BIN_DRY_ECHO,
    WEJ_GPIO_BIN_METAL_TRIG, WEJ_GPIO_BIN_METAL_ECHO,
    WEJ_GPIO_BIN_PAPER_TRIG, WEJ_GPIO_BIN_PAPER_ECHO
  };
  for (unsigned i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i) {
    if (pins[i] < 0) return false;
    for (unsigned j = i + 1; j < sizeof(pins) / sizeof(pins[0]); ++j)
      if (pins[i] == pins[j]) return false;
  }
  return true;
}

static bool init_hardware() {
  // Initialize and exercise the real local model before any hardware interlock.
  // The known-image self-test never actuates a servo.
  if (!wej_classifier_init()) {
    std::printf("[startup] embedded TFLM/model init failed\n");
    return false;
  }
  if (!wej_classifier_known_image_selftest(0.05f)) {
    std::printf("[startup] known-image local inference test failed\n");
    return false;
  }
  if (!pins_configured()) {
    std::printf("[startup] GPIO map incomplete or conflicting; standby prohibited\n");
    return false;
  }
  gpio_config_t trigger_cfg = {};
  trigger_cfg.pin_bit_mask = 1ULL << WEJ_GPIO_RCWL_INPUT;
  trigger_cfg.mode = GPIO_MODE_INPUT;
  trigger_cfg.pull_up_en = GPIO_PULLUP_DISABLE;
  trigger_cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
  trigger_cfg.intr_type = GPIO_INTR_DISABLE;
  if (gpio_config(&trigger_cfg) != ESP_OK) return false;
  if (!wej_camera_init()) {
    std::printf("[startup] camera UART init failed: %s\n",
                wej_camera_error_name(wej_camera_last_error()));
    return false;
  }
  if (!wej_ultrasonic_init()) {
    std::printf("[startup] four-bin ultrasonic init failed; standby prohibited\n");
    return false;
  }
  if (!wej_servo_init()) {
    std::printf("[startup] servo driver not ready (actuation disabled or init failed)\n");
    return false;
  }
  return true;
}
static bool read_motion(bool* active) {
  if (!active || WEJ_GPIO_RCWL_INPUT < 0) return false;
  const int level = gpio_get_level((gpio_num_t)WEJ_GPIO_RCWL_INPUT);
  if (level < 0) return false;
  *active = (level == WEJ_RCWL_ACTIVE_LEVEL);
  return true;
}
static WejClassification capture_and_classify() {
  WejFrame frame{};
  if (!wej_camera_capture(&frame)) {
    const WejCameraError error = wej_camera_last_error();
    WejClassificationStatus status = WEJ_CLASSIFY_CAMERA_COMMUNICATION;
    if (error == WEJ_CAMERA_ERROR_REMOTE || error == WEJ_CAMERA_ERROR_NO_MEMORY)
      status = WEJ_CLASSIFY_CAPTURE_FAILED;
    else if (error == WEJ_CAMERA_ERROR_INVALID_IMAGE)
      status = WEJ_CLASSIFY_INVALID_IMAGE;
    else if (error == WEJ_CAMERA_ERROR_PROTOCOL)
      status = WEJ_CLASSIFY_MALFORMED_RESULT;
    std::printf("[camera] capture failed: %s\n", wej_camera_error_name(error));
    return {status, WEJ_CLASS_UNKNOWN, 0.0f};
  }
  const WejClassification result = wej_classifier_classify_frame(&frame);
  wej_camera_release(&frame);
  return result;
}
static bool servo_write(WejServoAxis axis, uint8_t degrees) {
  return wej_servo_write(axis == WEJ_SERVO_PAN ? WEJ_SERVO_AXIS_PAN : WEJ_SERVO_AXIS_TILT, degrees);
}
static bool confirm_servo_position(WejServoAxis axis, uint8_t degrees) {
  return wej_servo_confirm_position(axis == WEJ_SERVO_PAN ? WEJ_SERVO_AXIS_PAN : WEJ_SERVO_AXIS_TILT,
                                    degrees);
}
static bool read_fill_levels(WejFillReading readings[4]) {
  return wej_ultrasonic_read_all(readings);
}
#if WEJ_DISPLAY_DRIVER_CONFIGURED && WEJ_DISPLAY_BACKEND_SSD1306
static void display_task(void*) {
  DisplayUpdate update{};
  DisplayUpdate latest{};
  bool have_latest = false;
  bool ready = false;
  bool init_logged = false;
  TickType_t last_init = 0;
  for (;;) {
    const BaseType_t received = xQueueReceive(g_display_queue, &update, pdMS_TO_TICKS(250));
    if (received == pdTRUE) { latest = update; have_latest = true; }
    const TickType_t now = xTaskGetTickCount();
    if (!ready && (!init_logged || (now - last_init) >= pdMS_TO_TICKS(3000))) {
      last_init = now;
      init_logged = true;
      ready = wej_oled_init();
      if (!ready) std::printf("[display] panel init/retry failed; core continues\n");
      else if (have_latest && !wej_oled_show(latest.line1, latest.line2)) ready = false;
    } else if (ready && received == pdTRUE &&
               !wej_oled_show(update.line1, update.line2)) {
      std::printf("[display] write failed; marking panel unavailable for retry\n");
      wej_oled_deinit();
      ready = false;
      last_init = now;
    }
  }
}
#endif

static void start_display_task() {
#if WEJ_DISPLAY_DRIVER_CONFIGURED && WEJ_DISPLAY_BACKEND_SSD1306
  g_display_queue = xQueueCreate(1, sizeof(DisplayUpdate));
  if (!g_display_queue) {
    std::printf("[display] queue allocation failed; continuing headless\n");
    return;
  }
  if (xTaskCreate(display_task, "wej_oled", 4096, nullptr, 2, nullptr) != pdPASS) {
    vQueueDelete(g_display_queue);
    g_display_queue = nullptr;
    std::printf("[display] task start failed; continuing headless\n");
  }
#else
  std::printf("[display] no verified panel backend configured; continuing headless\n");
#endif
}

static void display_status(const char* line1, const char* line2) {
  if (!g_display_queue) return;
  DisplayUpdate update{};
  std::snprintf(update.line1, sizeof(update.line1), "%s", line1 ? line1 : "");
  std::snprintf(update.line2, sizeof(update.line2), "%s", line2 ? line2 : "");
  // Queue length one keeps only the newest view; the application loop never
  // waits for I2C, panel retries or framebuffer writes.
  (void)xQueueOverwrite(g_display_queue, &update);
}
static void log_message(const char* message) {
  std::printf("[master] %s\n", message ? message : "");
}
static void cycle_result(bool success, WejDestination destination, float confidence) {
  std::printf("[cycle] success=%d destination=%s confidence=%.3f\n",
              success ? 1 : 0, wej_destination_name(destination), (double)confidence);
}
} // namespace

extern "C" void app_main(void) {
  // Optional peripheral task; all display I/O and retry delays stay off the
  // inference/control loop. The unverified panel backend remains disabled.
  start_display_task();

  const WejMasterOps ops = {
    init_hardware, read_motion, capture_and_classify, servo_write,
    confirm_servo_position, read_fill_levels, display_status, log_message, cycle_result
  };
  const uint32_t now = (uint32_t)(esp_timer_get_time() / 1000ULL);
  wej_master_start(&g_master, &ops, now);
  for (;;) {
    const uint32_t tick = (uint32_t)(esp_timer_get_time() / 1000ULL);
    wej_master_tick(&g_master, tick);
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}
#endif
