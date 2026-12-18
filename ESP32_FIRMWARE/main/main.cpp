#include "master_controller.h"

#if defined(ESP_PLATFORM)
#include <cmath>
#include <cstdio>
#include <cstring>
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_heap_caps.h"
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
#include "diagnostic_mode.h"
#include "oled_display.h"
#include "rover_request_signal.h"
#include "servo_controller.h"
#include "ultrasonic_driver.h"

namespace {
WejMasterController g_master;
WejRoverRequestSignal g_rover_request_signal{};
constexpr size_t kDisplayLineBytes = 32;
struct DisplayUpdate { char line1[kDisplayLineBytes]; char line2[kDisplayLineBytes]; };
QueueHandle_t g_display_queue = nullptr;

static bool pins_configured() {
  const int pins[] = {
    WEJ_GPIO_SERVO_PAN, WEJ_GPIO_SERVO_TILT, WEJ_GPIO_RCWL_INPUT,
    WEJ_GPIO_OLED_SDA, WEJ_GPIO_OLED_SCL,
    WEJ_GPIO_CAMERA_UART_TX, WEJ_GPIO_CAMERA_UART_RX,
    WEJ_GPIO_PARTITION_1_TRIG, WEJ_GPIO_PARTITION_1_ECHO,
    WEJ_GPIO_PARTITION_2_TRIG, WEJ_GPIO_PARTITION_2_ECHO,
    WEJ_GPIO_PARTITION_3_TRIG, WEJ_GPIO_PARTITION_3_ECHO,
    WEJ_GPIO_PARTITION_4_TRIG, WEJ_GPIO_PARTITION_4_ECHO,
    WEJ_GPIO_ROVER_MOVE_REQUEST
  };
  const int required[] = {
    WEJ_GPIO_SERVO_PAN, WEJ_GPIO_SERVO_TILT, WEJ_GPIO_RCWL_INPUT,
    WEJ_GPIO_CAMERA_UART_TX, WEJ_GPIO_CAMERA_UART_RX,
    WEJ_GPIO_PARTITION_1_TRIG, WEJ_GPIO_PARTITION_1_ECHO,
    WEJ_GPIO_PARTITION_2_TRIG, WEJ_GPIO_PARTITION_2_ECHO,
    WEJ_GPIO_PARTITION_3_TRIG, WEJ_GPIO_PARTITION_3_ECHO,
    WEJ_GPIO_PARTITION_4_TRIG, WEJ_GPIO_PARTITION_4_ECHO,
    WEJ_GPIO_ROVER_MOVE_REQUEST
  };
  for (unsigned i = 0; i < sizeof(required) / sizeof(required[0]); ++i)
    if (required[i] < 0) return false;
  for (unsigned i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i) {
    if (pins[i] < -1 || pins[i] >= GPIO_NUM_MAX) return false;
    if (pins[i] == -1) continue; // OLED backend remains optional
    for (unsigned j = i + 1; j < sizeof(pins) / sizeof(pins[0]); ++j)
      if (pins[i] == pins[j]) return false;
  }
  return true;
}

static bool write_rover_request_level(bool high) {
  return gpio_set_level((gpio_num_t)WEJ_GPIO_ROVER_MOVE_REQUEST, high ? 1 : 0) == ESP_OK;
}

static bool initialize_rover_request_low() {
  gpio_config_t rover_request_cfg = {};
  rover_request_cfg.pin_bit_mask = 1ULL << WEJ_GPIO_ROVER_MOVE_REQUEST;
  rover_request_cfg.mode = GPIO_MODE_OUTPUT;
  rover_request_cfg.pull_up_en = GPIO_PULLUP_DISABLE;
  rover_request_cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
  rover_request_cfg.intr_type = GPIO_INTR_DISABLE;
  if (gpio_config(&rover_request_cfg) != ESP_OK ||
      !wej_rover_request_signal_init(&g_rover_request_signal,
                                     write_rover_request_level)) {
    std::printf("[startup] rover request GPIO init failed; keeping application fail-closed\n");
    return false;
  }
  std::printf("[startup] rover request GPIO%d output LOW (safe gate=%s)\n",
              WEJ_GPIO_ROVER_MOVE_REQUEST,
              (WEJ_ENABLE_ACTUATION && !WEJ_DEBUG_NO_ACTUATION) ? "enabled" : "disabled");
  return true;
}

static bool configure_motion_input(int pin) {
  // Validate before forming the bit mask: unassigned (-1) GPIOs must never be
  // shifted or passed to gpio_config. This keeps startup fail-closed without
  // requiring a guessed pin assignment.
  if (pin < 0 || pin >= GPIO_NUM_MAX) {
    std::printf("[startup] RCWL GPIO unassigned or invalid; standby prohibited\n");
    return false;
  }
  gpio_config_t trigger_cfg = {};
  trigger_cfg.pin_bit_mask = 1ULL << static_cast<unsigned>(pin);
  trigger_cfg.mode = GPIO_MODE_INPUT;
  trigger_cfg.pull_up_en = GPIO_PULLUP_DISABLE;
  trigger_cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
  trigger_cfg.intr_type = GPIO_INTR_DISABLE;
  return gpio_config(&trigger_cfg) == ESP_OK;
}

static bool request_rover_movement() {
#if WEJ_ENABLE_ACTUATION && !WEJ_DEBUG_NO_ACTUATION
  const uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
  return wej_rover_request_signal_start(&g_rover_request_signal, now_ms);
#else
  // Keep the existing safe/debug build gates: no rover movement signal is sent
  // until physical integration is explicitly enabled by the project owner.
  std::printf("[rover] full-bin event observed; request suppressed by safe build flags\n");
  return false;
#endif
}

static bool init_hardware() {
  // Normal production startup must establish the movement request LOW first.
  if (!initialize_rover_request_low()) return false;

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
  if (!configure_motion_input(WEJ_GPIO_RCWL_INPUT)) return false;

  if (!wej_camera_init()) {
    std::printf("[startup] camera UART init failed: %s\n",
                wej_camera_error_name(wej_camera_last_error()));
    return false;
  }
  if (!wej_ultrasonic_init()) {
    std::printf("[startup] no usable partition ultrasonic sensors; standby prohibited\n");
    return false;
  }
  if (!wej_servo_init()) {
    std::printf("[startup] servo driver not ready (actuation disabled or init failed)\n");
    return false;
  }
  return true;
}

#if WEJ_SAFE_PERIPHERAL_INIT_MODE
static void bench_control_task(void*) {
  if (!uart_is_driver_installed(UART_NUM_0)) {
    const esp_err_t err = uart_driver_install(UART_NUM_0, 256, 0, 0, nullptr, 0);
    if (err != ESP_OK) {
      std::printf("[control] console input unavailable: %d\n", (int)err);
      vTaskDelete(nullptr);
      return;
    }
  }
  const bool servo_ready = wej_servo_init();
  std::printf("[control] servo PWM=%s; commands: pan 45..135, tilt 30..150, rover\n",
              servo_ready ? "ready" : "failed");
  char line[48]{};
  size_t length = 0;
  for (;;) {
    uint8_t ch = 0;
    if (uart_read_bytes(UART_NUM_0, &ch, 1, pdMS_TO_TICKS(20)) == 1) {
      if (ch == '\r' || ch == '\n') {
        line[length] = 0;
        int angle = -1;
        if (length && std::sscanf(line, "pan %d", &angle) == 1 && angle >= 45 && angle <= 135)
          std::printf("[control] pan %d: %s\n", angle,
                      wej_servo_write(WEJ_SERVO_AXIS_PAN, angle) ? "PWM sent" : "failed");
        else if (length && std::sscanf(line, "tilt %d", &angle) == 1 && angle >= 30 && angle <= 150)
          std::printf("[control] tilt %d: %s\n", angle,
                      wej_servo_write(WEJ_SERVO_AXIS_TILT, angle) ? "PWM sent" : "failed");
        else if (std::strcmp(line, "rover") == 0) {
          const uint32_t now = (uint32_t)(esp_timer_get_time() / 1000ULL);
          std::printf("[control] rover request: %s\n",
                      wej_rover_request_signal_start(&g_rover_request_signal, now) ? "pulse sent" : "failed");
        } else if (length) std::printf("[control] unknown command or angle out of range\n");
        length = 0;
      } else if (length < sizeof(line) - 1) line[length++] = (char)ch;
      else length = 0;
    }
    wej_rover_request_signal_tick(&g_rover_request_signal,
                                  (uint32_t)(esp_timer_get_time() / 1000ULL));
  }
}
[[noreturn]] static void run_safe_peripheral_init_mode() {
  std::printf("[startup] SAFE PERIPHERAL INITIALIZATION mode; AI-only diagnostic startup disabled\n");
  std::printf("[startup] safety gates: WEJ_DEBUG_NO_ACTUATION=%d WEJ_ENABLE_ACTUATION=%d\n",
              WEJ_DEBUG_NO_ACTUATION, WEJ_ENABLE_ACTUATION);

  // Keep the UNO request line inactive before any subsystem initialization.
  const bool request_low = initialize_rover_request_low();
  if (!request_low)
    std::printf("[startup] rover movement request GPIO%d LOW init FAILED; no request will be sent\n",
                WEJ_GPIO_ROVER_MOVE_REQUEST);

  const bool model_ready = wej_classifier_init();
  std::printf("[startup] AI model/classifier initialization: %s\n",
              model_ready ? "SUCCESS" : "UNAVAILABLE");
  if (model_ready) {
    const bool selftest = wej_classifier_known_image_selftest(0.05f);
    std::printf("[startup] classifier known-image self-test: %s\n",
                selftest ? "PASS" : "FAIL");
  } else {
    std::printf("[startup] classifier self-test: SKIPPED (model init unavailable)\n");
  }

  const bool rcwl_ready = configure_motion_input(WEJ_GPIO_RCWL_INPUT);
  if (rcwl_ready) {
    const int initial_level = gpio_get_level((gpio_num_t)WEJ_GPIO_RCWL_INPUT);
    std::printf("[startup] RCWL-0516 motion input: INITIALIZED GPIO%d initial_level=%d; motion only\n",
                WEJ_GPIO_RCWL_INPUT, initial_level);
  } else {
    std::printf("[startup] RCWL-0516 motion input: UNAVAILABLE GPIO%d configuration failed\n",
                WEJ_GPIO_RCWL_INPUT);
  }

#if WEJ_DISPLAY_DRIVER_CONFIGURED && WEJ_DISPLAY_BACKEND_SSD1306
  const bool oled_ready = wej_oled_init();
  std::printf("[startup] OLED SSD1306 backend: %s SDA=GPIO%d SCL=GPIO%d\n",
              oled_ready ? "INITIALIZED" : "UNAVAILABLE (init failed)",
              WEJ_GPIO_OLED_SDA, WEJ_GPIO_OLED_SCL);
#else
  std::printf("[startup] OLED: UNAVAILABLE; no verified panel/controller backend configured (SDA=GPIO%d SCL=GPIO%d)\n",
              WEJ_GPIO_OLED_SDA, WEJ_GPIO_OLED_SCL);
#endif

  const bool ultrasonic_gpio_ready = wej_ultrasonic_init();
  const int trig[WEJ_PARTITION_SENSOR_COUNT] = {
      WEJ_GPIO_PARTITION_1_TRIG, WEJ_GPIO_PARTITION_2_TRIG,
      WEJ_GPIO_PARTITION_3_TRIG, WEJ_GPIO_PARTITION_4_TRIG};
  const int echo[WEJ_PARTITION_SENSOR_COUNT] = {
      WEJ_GPIO_PARTITION_1_ECHO, WEJ_GPIO_PARTITION_2_ECHO,
      WEJ_GPIO_PARTITION_3_ECHO, WEJ_GPIO_PARTITION_4_ECHO};
  for (unsigned i = 0; i < WEJ_PARTITION_SENSOR_COUNT; ++i) {
    const bool channel_ready = wej_ultrasonic_channel_ready(i);
    std::printf("[startup] HC-SR04 partition %u GPIO setup: %s TRIG=GPIO%d(LOW) ECHO=GPIO%d(input); measurement LOCKED (wiring/ECHO level unverified)\n",
                i + 1U, channel_ready ? "INITIALIZED" : "UNAVAILABLE",
                trig[i], echo[i]);
  }
  if (!ultrasonic_gpio_ready)
    std::printf("[startup] HC-SR04 GPIO setup incomplete; check per-channel status above\n");

#if WEJ_CAM_UART0_CONSOLE_CONFLICT
  std::printf("[startup] camera UART: BLOCKED; CAM GPIO1/GPIO3 conflict with CAM UART0 console/programming; S3 UART1 GPIO%d/GPIO%d not initialized\n",
              WEJ_GPIO_CAMERA_UART_TX, WEJ_GPIO_CAMERA_UART_RX);
#else
  const bool camera_uart_ready = wej_camera_init();
  std::printf("[startup] camera UART1: %s S3 TX=GPIO%d -> CAM RX; S3 RX=GPIO%d <- CAM TX baud=%u\n",
              camera_uart_ready ? "INITIALIZED" : "UNAVAILABLE",
              WEJ_GPIO_CAMERA_UART_TX, WEJ_GPIO_CAMERA_UART_RX,
              (unsigned)WEJ_CAMERA_UART_BAUD);
#endif

  if (request_low) xTaskCreate(bench_control_task, "bench_control", 4096, nullptr, 4, nullptr);
  std::printf("[startup] rover request waits for manual command\n");
  std::printf("[startup] motor control: NOT INITIALIZED here; remains assigned to Arduino UNO\n");
  std::printf("[startup] safe peripheral initialization complete; camera diagnostic enabled, actuation idle\n");
  bool last_motion = false;
  bool have_motion = false;
  for (;;) {
    if (rcwl_ready) {
      const bool motion = gpio_get_level((gpio_num_t)WEJ_GPIO_RCWL_INPUT) == WEJ_RCWL_ACTIVE_LEVEL;
      if (!have_motion || motion != last_motion) {
        std::printf("[rcwl] motion=%d GPIO%d\n", motion, WEJ_GPIO_RCWL_INPUT);
#if WEJ_DISPLAY_DRIVER_CONFIGURED && WEJ_DISPLAY_BACKEND_SSD1306
        if (oled_ready && !wej_oled_show(motion ? "MOTION DETECTED" : "Wall-E Jr",
                                         motion ? "CAMERA ACTIVE" : ""))
          std::printf("[oled] display update failed\n");
#endif
        last_motion = motion;
        have_motion = true;
      }
    }
    if (model_ready && camera_uart_ready && wej_camera_ping()) {
      WejFrame frame{};
      if (!wej_camera_capture(&frame)) {
        std::printf("[camera-test] capture failed: %s\n",
                    wej_camera_error_name(wej_camera_last_error()));
      } else {
        std::printf("[camera-test] frame %ux%u bytes=%u format=%d\n",
                    (unsigned)frame.width, (unsigned)frame.height,
                    (unsigned)frame.bytes, frame.format);
        const WejClassification result = wej_classifier_classify_frame(&frame);
        wej_camera_release(&frame);
        if (result.status == WEJ_CLASSIFY_OK && result.model_class < WEJ_MODEL_NUM_CLASSES)
          std::printf("[camera-test] class=%s confidence=%.3f\n",
                      wej_class_name(result.model_class), (double)result.confidence);
        else
          std::printf("[camera-test] classification failed status=%d\n", (int)result.status);
      }
    } else {
      std::printf("[camera-test] skipped: model=%d uart=%d or ping failed\n",
                  model_ready, camera_uart_ready);
    }
    vTaskDelay(pdMS_TO_TICKS(3000));
  }
  for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
}
#endif

#if WEJ_AI_DIAGNOSTIC_MODE
static bool diagnostic_hold_rover_request_low(void*) {
  return initialize_rover_request_low();
}

static bool diagnostic_psram_available(void*) {
  const size_t total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
  const size_t free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  std::printf("[diagnostic] PSRAM heap: total=%u free=%u bytes\n",
              (unsigned)total, (unsigned)free);
  return total > 0;
}

static bool diagnostic_initialize_model(void*) {
  return wej_classifier_init();
}

static bool diagnostic_run_classifier_selftest(void*) {
  return wej_classifier_known_image_selftest(0.05f);
}

static void diagnostic_report_peripheral(void*, WejDiagnosticPeripheral peripheral) {
  switch (peripheral) {
    case WEJ_DIAG_CAMERA_UART:
      std::printf("[diagnostic] camera UART not initialized in AI-only mode: S3 TX GPIO%d -> CAM RX; S3 RX GPIO%d <- CAM TX; CAM pins/wiring unverified\n",
                  WEJ_GPIO_CAMERA_UART_TX, WEJ_GPIO_CAMERA_UART_RX);
      break;
    case WEJ_DIAG_RCWL:
      std::printf("[diagnostic] RCWL motion input not initialized in AI-only mode: GPIO%d; motion sensing not active\n",
                  WEJ_GPIO_RCWL_INPUT);
      break;
    case WEJ_DIAG_SERVO_PAN:
      std::printf("[diagnostic] Pan servo not initialized in AI-only mode: GPIO%d; actuation gates remain disabled\n",
                  WEJ_GPIO_SERVO_PAN);
      break;
    case WEJ_DIAG_SERVO_TILT:
      std::printf("[diagnostic] Tilt servo not initialized in AI-only mode: GPIO%d; actuation gates remain disabled\n",
                  WEJ_GPIO_SERVO_TILT);
      break;
    case WEJ_DIAG_OLED:
      std::printf("[diagnostic] OLED not initialized in AI-only mode: SDA GPIO%d SCL GPIO%d; controller/backend verified=%d/%d\n",
                  WEJ_GPIO_OLED_SDA, WEJ_GPIO_OLED_SCL,
                  WEJ_DISPLAY_DRIVER_CONFIGURED, WEJ_DISPLAY_BACKEND_SSD1306);
      break;
    case WEJ_DIAG_PARTITION_1:
    case WEJ_DIAG_PARTITION_2:
    case WEJ_DIAG_PARTITION_3:
    case WEJ_DIAG_PARTITION_4: {
      const int trig[WEJ_PARTITION_SENSOR_COUNT] = {
          WEJ_GPIO_PARTITION_1_TRIG, WEJ_GPIO_PARTITION_2_TRIG,
          WEJ_GPIO_PARTITION_3_TRIG, WEJ_GPIO_PARTITION_4_TRIG};
      const int echo[WEJ_PARTITION_SENSOR_COUNT] = {
          WEJ_GPIO_PARTITION_1_ECHO, WEJ_GPIO_PARTITION_2_ECHO,
          WEJ_GPIO_PARTITION_3_ECHO, WEJ_GPIO_PARTITION_4_ECHO};
      const unsigned index = static_cast<unsigned>(peripheral - WEJ_DIAG_PARTITION_1);
      std::printf("[diagnostic] HC-SR04 partition %u not initialized in AI-only mode: TRIG GPIO%d ECHO GPIO%d; physical wiring/ECHO level shifting unverified\n",
                  index + 1U, trig[index], echo[index]);
      break;
    }
    case WEJ_DIAG_PERIPHERAL_COUNT:
      break;
  }
}

[[noreturn]] static void run_ai_diagnostic_mode() {
  const WejAiDiagnosticOps ops = {
      nullptr,
      diagnostic_hold_rover_request_low,
      diagnostic_psram_available,
      diagnostic_initialize_model,
      diagnostic_run_classifier_selftest,
      diagnostic_report_peripheral};
  const WejAiDiagnosticStatus status = wej_ai_diagnostic_start(&ops);
  std::printf("[diagnostic] request_low=%s psram=%s model=%s classifier_selftest=%s\n",
              status.rover_request_low ? "OK" : "FAILED",
              status.psram_available ? "OK" : "UNAVAILABLE",
              status.model_initialized ? "OK" : "FAILED/SKIPPED",
              status.classifier_selftest_passed ? "PASS" : "FAIL/SKIPPED");
  std::printf("[diagnostic] AI-only mode active; normal controller and peripherals are not started\n");
  for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
}
#endif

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
  WejClassification result = wej_classifier_classify_frame(&frame);
  wej_camera_release(&frame);
  if (result.status != WEJ_CLASSIFY_OK || result.model_class >= WEJ_MODEL_NUM_CLASSES ||
      !std::isfinite(result.confidence) || result.confidence < 0.0f || result.confidence > 1.0f) {
    if (result.status == WEJ_CLASSIFY_OK) result.status = WEJ_CLASSIFY_MALFORMED_RESULT;
    return result;
  }

  // Only the validated camera-derived model class and confidence enter category
  // policy. RCWL is the motion trigger only; fill ultrasonics are read later and
  // cannot override classification.
  const WejInputs inputs = {
      static_cast<WejClass>(result.model_class), result.confidence};
  const WejDecisionPolicy policy = wej_default_decision_policy();
  const WejDecision decision = wej_decide(&inputs, &policy);
  if (decision.route_class == WEJ_CLASS_UNKNOWN || !decision.safe_to_actuate) {
    result.status = WEJ_CLASSIFY_DECISION_UNKNOWN;
    std::printf("[decision] UNKNOWN: %s\n", decision.reason);
    return result;
  }
  result.model_class = decision.route_class;
  return result;
}
static bool servo_write(WejServoAxis axis, uint8_t degrees) {
  return wej_servo_write(axis == WEJ_SERVO_PAN ? WEJ_SERVO_AXIS_PAN : WEJ_SERVO_AXIS_TILT, degrees);
}
static bool confirm_servo_position(WejServoAxis axis, uint8_t degrees) {
  return wej_servo_confirm_position(axis == WEJ_SERVO_PAN ? WEJ_SERVO_AXIS_PAN : WEJ_SERVO_AXIS_TILT,
                                    degrees);
}
static bool read_fill_levels(WejFillReading readings[WEJ_PARTITION_SENSOR_COUNT]) {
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
#if WEJ_SAFE_PERIPHERAL_INIT_MODE
  run_safe_peripheral_init_mode();
#else
#if WEJ_AI_DIAGNOSTIC_MODE
  run_ai_diagnostic_mode();
#endif

  // Optional peripheral task; all display I/O and retry delays stay off the
  // inference/control loop. The unverified panel backend remains disabled.
  start_display_task();

  const WejMasterOps ops = {
    init_hardware, read_motion, capture_and_classify, servo_write,
    confirm_servo_position, read_fill_levels, display_status, log_message, cycle_result,
    request_rover_movement
  };
  const uint32_t now = (uint32_t)(esp_timer_get_time() / 1000ULL);
  wej_master_start(&g_master, &ops, now);
  for (;;) {
    const uint32_t tick = (uint32_t)(esp_timer_get_time() / 1000ULL);
    wej_master_tick(&g_master, tick);
    wej_rover_request_signal_tick(&g_rover_request_signal, tick);
    vTaskDelay(pdMS_TO_TICKS(20));
  }
#endif // WEJ_SAFE_PERIPHERAL_INIT_MODE
}
#endif
