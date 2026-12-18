#include "master_controller.h"

#if defined(ESP_PLATFORM)
#include <cstdio>
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "../config/board_config.h"
#include "../config/display_config.h"
#include "../config/gpio_config.h"
#include "../config/master_config.h"
#include "../config/sensor_config.h"
#include "ai_classifier.h"
#include "camera.h"
#include "oled_display.h"
#include "oled_ui.h"
#include "servo_controller.h"
#include "ultrasonic_driver.h"

namespace {

WejMasterController g_master;
WejUiState g_ui;

uint32_t now_ms() {
  return (uint32_t)(esp_timer_get_time() / 1000ULL);
}

// Only GPIO the Master Brain actually requires. The display is deliberately
// absent: a missing OLED must never stop the robot from running.
static bool required_pins_configured() {
  const int pins[] = {
      WEJ_GPIO_SERVO_PAN, WEJ_GPIO_SERVO_TILT, WEJ_GPIO_RCWL_INPUT,
      WEJ_GPIO_CAMERA_UART_TX, WEJ_GPIO_CAMERA_UART_RX,
      WEJ_GPIO_BIN_WET_TRIG, WEJ_GPIO_BIN_WET_ECHO,
      WEJ_GPIO_BIN_DRY_TRIG, WEJ_GPIO_BIN_DRY_ECHO,
      WEJ_GPIO_BIN_METAL_TRIG, WEJ_GPIO_BIN_METAL_ECHO,
      WEJ_GPIO_BIN_PAPER_TRIG, WEJ_GPIO_BIN_PAPER_ECHO};
  for (unsigned i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i) {
    if (pins[i] < 0) return false;
    for (unsigned j = i + 1; j < sizeof(pins) / sizeof(pins[0]); ++j)
      if (pins[i] == pins[j]) return false;
  }
  return true;
}

static WejUiStatus display_status_from_driver() {
  switch (wej_oled_status()) {
    case WEJ_OLED_OK: return WEJ_UI_STATUS_READY;
    case WEJ_OLED_NOT_CONFIGURED: return WEJ_UI_STATUS_NOT_CONFIGURED;
    case WEJ_OLED_NOT_FOUND: return WEJ_UI_STATUS_NOT_CONNECTED;
    case WEJ_OLED_DISCONNECTED: return WEJ_UI_STATUS_NOT_CONNECTED;
    case WEJ_OLED_BUS_ERROR:
    case WEJ_OLED_INIT_FAILED:
    default: return WEJ_UI_STATUS_ERROR;
  }
}

// Publish the boot checklist state and paint it synchronously. Only called
// before the UI task exists, so there is exactly one writer.
static void boot_step(const char* stage) {
  g_ui.boot_stage = stage;
  g_ui.uptime_ms = now_ms();
  g_ui.display.status = display_status_from_driver();
  g_ui.display.detail = wej_oled_status_name(wej_oled_status());
  wej_master_telemetry(&g_master, &g_ui.master);
  wej_ui_set_state(&g_ui);
  (void)wej_ui_show_now(&g_ui);
}

// Startup failure: freeze the failing stage, hand over to the error screen and
// let the Master Brain settle in NOT_READY. Never fatal to the display itself.
static bool boot_fail(const char* stage) {
  g_ui.boot_stage = stage;
  g_ui.boot_complete = true;
  g_ui.uptime_ms = now_ms();
  wej_master_telemetry(&g_master, &g_ui.master);
  wej_ui_set_state(&g_ui);
  (void)wej_ui_show_now(&g_ui);
  return false;
}

static bool init_hardware() {
  // --- Model (required: this is the AI brain) ------------------------------
  g_ui.ai.status = WEJ_UI_STATUS_INITIALIZING;
  boot_step("AI MODEL");
  if (!wej_classifier_init()) {
    std::printf("[startup] embedded TFLM/model init failed\n");
    g_ui.ai.status = WEJ_UI_STATUS_ERROR;
    g_ui.ai.detail = "MODEL INIT FAILED";
    return boot_fail("AI MODEL ERROR");
  }
  boot_step("AI SELF TEST");
  if (!wej_classifier_known_image_selftest(0.05f)) {
    std::printf("[startup] known-image local inference test failed\n");
    g_ui.ai.status = WEJ_UI_STATUS_ERROR;
    g_ui.ai.detail = "SELF TEST FAILED";
    return boot_fail("AI SELFTEST ERROR");
  }
  g_ui.ai.status = WEJ_UI_STATUS_READY;
  g_ui.ai.detail = "LOCAL INT8";

  // --- Required GPIO map ---------------------------------------------------
  boot_step("GPIO MAP");
  if (!required_pins_configured()) {
    std::printf("[startup] required GPIO map incomplete or conflicting; standby prohibited\n");
    return boot_fail("GPIO MAP INCOMPLETE");
  }
  const int rcwl_pin = WEJ_GPIO_RCWL_INPUT;
  if (rcwl_pin < 0 || rcwl_pin >= 64) return boot_fail("GPIO MAP INVALID");
  gpio_config_t trigger_cfg = {};
  trigger_cfg.pin_bit_mask = (uint64_t)1 << (unsigned)(rcwl_pin & 63);
  trigger_cfg.mode = GPIO_MODE_INPUT;
  trigger_cfg.pull_up_en = GPIO_PULLUP_DISABLE;
  trigger_cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
  trigger_cfg.intr_type = GPIO_INTR_DISABLE;
  if (gpio_config(&trigger_cfg) != ESP_OK) return boot_fail("TRIGGER GPIO ERROR");

  // --- Camera link ---------------------------------------------------------
  g_ui.camera.status = WEJ_UI_STATUS_INITIALIZING;
  boot_step("CAMERA LINK");
  if (!wej_camera_init()) {
    const WejCameraError err = wej_camera_last_error();
    std::printf("[startup] camera UART init failed: %s\n", wej_camera_error_name(err));
    g_ui.camera.status = WEJ_UI_STATUS_ERROR;
    g_ui.camera.detail = wej_camera_error_name(err);
    return boot_fail("CAMERA ERROR");
  }
  g_ui.camera.status = WEJ_UI_STATUS_READY;
  g_ui.camera.detail = "UART";

  // --- Bin fill sensors ----------------------------------------------------
  g_ui.fill_sensors.status = WEJ_UI_STATUS_INITIALIZING;
  boot_step("BIN SENSORS");
  if (!wej_ultrasonic_init()) {
    std::printf("[startup] four-bin ultrasonic init failed; standby prohibited\n");
    g_ui.fill_sensors.status = WEJ_UI_STATUS_ERROR;
    g_ui.fill_sensors.detail = "INIT FAILED";
    return boot_fail("SENSOR ERROR");
  }
  g_ui.fill_sensors.status = WEJ_UI_STATUS_READY;

  // --- Servo driver --------------------------------------------------------
  boot_step("SERVO DRIVER");
  if (!wej_servo_init()) {
    std::printf("[startup] servo driver not ready (actuation disabled or init failed)\n");
    return boot_fail("SERVO ERROR");
  }

  g_ui.boot_stage = nullptr;
  g_ui.boot_complete = true;
  g_ui.uptime_ms = now_ms();
  wej_ui_set_state(&g_ui);
  (void)wej_ui_show_now(&g_ui);
  return true;
}

static bool read_motion(bool* active) {
  if (!active || WEJ_GPIO_RCWL_INPUT < 0) return false;
  const int level = gpio_get_level((gpio_num_t)WEJ_GPIO_RCWL_INPUT);
  if (level < 0) return false;
  *active = (level == WEJ_RCWL_ACTIVE_LEVEL);
  return true;
}

static void refresh_camera_health() {
  // A capture failure is reported by the Master Brain; reflect the live link
  // state here so the dashboard does not keep claiming READY after an error.
  if (g_ui.camera.status == WEJ_UI_STATUS_READY &&
      wej_camera_last_error() != WEJ_CAMERA_ERROR_NONE) {
    g_ui.camera.status = WEJ_UI_STATUS_ERROR;
    g_ui.camera.detail = wej_camera_error_name(wej_camera_last_error());
  }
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
    g_ui.camera.status = WEJ_UI_STATUS_ERROR;
    g_ui.camera.detail = wej_camera_error_name(error);
    g_ui.moisture_override_possible = false;
    g_ui.moisture_override_applied = false;
    return {status, WEJ_CLASS_UNKNOWN, -1.0f};
  }
  g_ui.camera.status = WEJ_UI_STATUS_READY;
  g_ui.camera.detail = "UART";
  const WejClassification result = wej_classifier_classify_frame(&frame);
  wej_camera_release(&frame);
  return result;
}

static bool servo_write(WejServoAxis axis, uint8_t degrees) {
  const WejServoAxisId id = axis == WEJ_SERVO_PAN ? WEJ_SERVO_AXIS_PAN : WEJ_SERVO_AXIS_TILT;
  const bool ok = wej_servo_write(id, degrees);
  // Commanded angle only: neither value is a measured shaft position.
  if (axis == WEJ_SERVO_PAN) {
    g_ui.pan_cmd_deg = degrees;
    g_ui.pan_cmd_sent = ok;
  } else {
    g_ui.tilt_cmd_deg = degrees;
    g_ui.tilt_cmd_sent = ok;
  }
  return ok;
}

static bool confirm_servo_position(WejServoAxis axis, uint8_t degrees) {
  const WejServoAxisId id = axis == WEJ_SERVO_PAN ? WEJ_SERVO_AXIS_PAN : WEJ_SERVO_AXIS_TILT;
  const bool ok = wej_servo_confirm_position(id, degrees);
  if (axis == WEJ_SERVO_PAN)
    g_ui.pan_position_confirmed = ok;
  else
    g_ui.tilt_position_confirmed = ok;
  return ok;
}

static bool read_fill_levels(WejFillReading readings[4]) {
  const bool ok = wej_ultrasonic_read_all(readings);
  unsigned available = 0;
  for (unsigned i = 0; i < 4; ++i)
    if (readings[i].available) ++available;
  if (ok && available > 0) {
    g_ui.fill_sensors.status = WEJ_UI_STATUS_READY;
    g_ui.fill_sensors.detail = nullptr;
  } else {
    g_ui.fill_sensors.status = WEJ_UI_STATUS_ERROR;
    g_ui.fill_sensors.detail = "NO ECHO";
  }
  return ok;
}

// One-line events from the state machine. The UI task owns panel writes, so
// this only records the event and mirrors it to the serial log.
static void display_status(const char* line1, const char* line2) {
  std::printf("[display] %s | %s\n", line1 ? line1 : "", line2 ? line2 : "");
  g_ui.last_event = line2 ? line2 : line1;
}

static void log_message(const char* message) {
  std::printf("[master] %s\n", message ? message : "");
}

static void cycle_result(bool success, WejDestination destination, float confidence) {
  std::printf("[cycle] success=%d destination=%s confidence=%.3f\n",
              success ? 1 : 0, wej_destination_name(destination), (double)confidence);
}

static void publish_state() {
  const uint32_t t = now_ms();
  g_ui.uptime_ms = t;
  g_ui.display.status = display_status_from_driver();
  g_ui.display.detail = wej_oled_status_name(wej_oled_status());
  g_ui.panel_name = wej_oled_panel_name();
  g_ui.panel_confirmed = wej_oled_panel_confirmed();
  refresh_camera_health();
  wej_master_telemetry(&g_master, &g_ui.master);
  wej_ui_set_state(&g_ui);
}

}  // namespace

extern "C" void app_main(void) {
  wej_ui_state_init(&g_ui);
  g_ui.panel_name = wej_oled_panel_name();
  g_ui.panel_confirmed = wej_oled_panel_confirmed();
  g_ui.firmware_version = WEJ_FIRMWARE_VERSION;

  // Display first: it is the boot console. Failure is recorded, never fatal.
  g_ui.display.status = WEJ_UI_STATUS_INITIALIZING;
  g_ui.boot_stage = "DISPLAY";
  wej_ui_set_state(&g_ui);
  (void)wej_ui_begin();
  g_ui.display.status = display_status_from_driver();
  g_ui.display.detail = wej_oled_status_name(wej_oled_status());
  (void)wej_ui_show_now(&g_ui);
  std::printf("[startup] display %s (%s)\n", wej_oled_status_name(wej_oled_status()),
              wej_oled_config_hint() ? wej_oled_config_hint() : "-");

  const WejMasterOps ops = {
      init_hardware, read_motion, capture_and_classify, servo_write,
      confirm_servo_position, read_fill_levels, display_status, log_message,
      cycle_result};

  // Initialize hardware through the Master Brain, painting each boot step.
  wej_master_start(&g_master, &ops, now_ms());

  // The UI task takes over panel ownership from here on (single writer).
  wej_ui_start_task();
  publish_state();

  uint32_t last_publish = now_ms();
  for (;;) {
    const uint32_t tick = now_ms();
    wej_master_tick(&g_master, tick);
    if ((uint32_t)(tick - last_publish) >= WEJ_OLED_UI_PERIOD_MS) {
      last_publish = tick;
      publish_state();
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}
#endif  // ESP_PLATFORM
