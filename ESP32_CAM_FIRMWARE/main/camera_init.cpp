#include "camera_init.h"

#include <cstdio>
#include "config/camera_board_config.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

namespace {
constexpr char kTag[] = "wej-cam";
bool g_initialized = false;
WejCamStatus g_status = WEJ_CAM_ERR_NOT_READY;
esp_err_t g_esp_error = ESP_OK;

bool pin_profile_valid() {
  const int pins[] = {
      WEJ_CAM_PIN_PWDN, WEJ_CAM_PIN_RESET, WEJ_CAM_PIN_XCLK,
      WEJ_CAM_PIN_SCCB_SDA, WEJ_CAM_PIN_SCCB_SCL,
      WEJ_CAM_PIN_D0, WEJ_CAM_PIN_D1, WEJ_CAM_PIN_D2, WEJ_CAM_PIN_D3,
      WEJ_CAM_PIN_D4, WEJ_CAM_PIN_D5, WEJ_CAM_PIN_D6, WEJ_CAM_PIN_D7,
      WEJ_CAM_PIN_VSYNC, WEJ_CAM_PIN_HREF, WEJ_CAM_PIN_PCLK};
  for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i) {
    if (pins[i] < -1 || pins[i] >= GPIO_NUM_MAX) return false;
    if (pins[i] == -1) continue;
    for (size_t j = i + 1; j < sizeof(pins) / sizeof(pins[0]); ++j) {
      if (pins[i] == pins[j]) return false;
    }
  }
  return WEJ_CAM_PIN_XCLK >= 0 && WEJ_CAM_PIN_SCCB_SDA >= 0 &&
         WEJ_CAM_PIN_SCCB_SCL >= 0 && WEJ_CAM_PIN_D0 >= 0 &&
         WEJ_CAM_PIN_D1 >= 0 && WEJ_CAM_PIN_D2 >= 0 &&
         WEJ_CAM_PIN_D3 >= 0 && WEJ_CAM_PIN_D4 >= 0 &&
         WEJ_CAM_PIN_D5 >= 0 && WEJ_CAM_PIN_D6 >= 0 &&
         WEJ_CAM_PIN_D7 >= 0 && WEJ_CAM_PIN_VSYNC >= 0 &&
         WEJ_CAM_PIN_HREF >= 0 && WEJ_CAM_PIN_PCLK >= 0;
}
}

bool wej_cam_camera_init(void) {
  if (g_initialized) return true;
  g_status = WEJ_CAM_ERR_NOT_READY;
  g_esp_error = ESP_OK;
  ESP_LOGI(kTag, "profile: %s", WEJ_CAM_BOARD_PROFILE);
  ESP_LOGW(kTag, "camera GPIO profile is explicitly UNVERIFIED; validate sensor detection on board");
  ESP_LOGI(kTag, "sensor marking: %s", WEJ_CAM_SENSOR_MARKING);
  if (!pin_profile_valid()) {
    g_status = WEJ_CAM_ERR_BAD_PIN_CONFIG;
    ESP_LOGE(kTag, "candidate camera pin profile has invalid or colliding GPIO values");
    return false;
  }

  const size_t psram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
  const size_t psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  ESP_LOGI(kTag, "PSRAM detected: total=%u free=%u bytes", (unsigned)psram_total,
           (unsigned)psram_free);

  camera_config_t config{};
  config.pin_pwdn = WEJ_CAM_PIN_PWDN;
  config.pin_reset = WEJ_CAM_PIN_RESET;
  config.pin_xclk = WEJ_CAM_PIN_XCLK;
  config.pin_sccb_sda = WEJ_CAM_PIN_SCCB_SDA;
  config.pin_sccb_scl = WEJ_CAM_PIN_SCCB_SCL;
  config.pin_d0 = WEJ_CAM_PIN_D0;
  config.pin_d1 = WEJ_CAM_PIN_D1;
  config.pin_d2 = WEJ_CAM_PIN_D2;
  config.pin_d3 = WEJ_CAM_PIN_D3;
  config.pin_d4 = WEJ_CAM_PIN_D4;
  config.pin_d5 = WEJ_CAM_PIN_D5;
  config.pin_d6 = WEJ_CAM_PIN_D6;
  config.pin_d7 = WEJ_CAM_PIN_D7;
  config.pin_vsync = WEJ_CAM_PIN_VSYNC;
  config.pin_href = WEJ_CAM_PIN_HREF;
  config.pin_pclk = WEJ_CAM_PIN_PCLK;
  config.xclk_freq_hz = WEJ_CAM_XCLK_HZ;
  config.ledc_timer = LEDC_TIMER_0;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.pixel_format = PIXFORMAT_RGB565;
  config.frame_size = FRAMESIZE_QVGA;
  config.jpeg_quality = 12;  // ignored for RGB565
  config.fb_count = WEJ_CAM_FRAME_BUFFERS;
  config.fb_location = psram_total ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;

  g_esp_error = esp_camera_init(&config);
  if (g_esp_error != ESP_OK) {
    g_status = WEJ_CAM_ERR_DRIVER_INIT;
    ESP_LOGE(kTag, "esp_camera_init failed: 0x%x (%s); candidate map/sensor/PSRAM may not match",
             (unsigned)g_esp_error, esp_err_to_name(g_esp_error));
    return false;
  }

  sensor_t* sensor = esp_camera_sensor_get();
  if (sensor == nullptr) {
    g_status = WEJ_CAM_ERR_SENSOR_NOT_FOUND;
    g_esp_error = ESP_ERR_NOT_FOUND;
    ESP_LOGE(kTag, "camera driver initialized but sensor handle is null");
    (void)esp_camera_deinit();
    return false;
  }
  ESP_LOGI(kTag, "sensor detected: PID=0x%04x MID=0x%02x:0x%02x VER=0x%02x",
           (unsigned)sensor->id.PID, (unsigned)sensor->id.MIDH,
           (unsigned)sensor->id.MIDL, (unsigned)sensor->id.VER);
  ESP_LOGI(kTag, "capture configured: %dx%d RGB565, fb_count=%u in %s",
           WEJ_CAM_CAPTURE_WIDTH, WEJ_CAM_CAPTURE_HEIGHT,
           (unsigned)WEJ_CAM_FRAME_BUFFERS,
           psram_total ? "PSRAM" : "internal DRAM fallback");
  g_initialized = true;
  g_status = WEJ_CAM_OK;
  return true;
}

void wej_cam_camera_deinit(void) {
  if (g_initialized) {
    g_esp_error = esp_camera_deinit();
    if (g_esp_error != ESP_OK) ESP_LOGW(kTag, "camera deinit returned 0x%x", (unsigned)g_esp_error);
  }
  g_initialized = false;
  g_status = WEJ_CAM_ERR_NOT_READY;
}

bool wej_cam_is_initialized(void) { return g_initialized; }
WejCamStatus wej_cam_last_status(void) { return g_status; }
esp_err_t wej_cam_last_esp_error(void) { return g_esp_error; }

const char* wej_cam_status_name(WejCamStatus status) {
  switch (status) {
    case WEJ_CAM_OK: return "ok";
    case WEJ_CAM_ERR_NOT_READY: return "not_ready";
    case WEJ_CAM_ERR_BAD_PIN_CONFIG: return "bad_pin_config";
    case WEJ_CAM_ERR_DRIVER_INIT: return "camera_driver_init";
    case WEJ_CAM_ERR_SENSOR_NOT_FOUND: return "sensor_not_found";
    case WEJ_CAM_ERR_NO_FRAME: return "no_frame";
    case WEJ_CAM_ERR_INVALID_FRAME: return "invalid_frame";
    case WEJ_CAM_STATUS_FRAME_TOO_LARGE: return "frame_too_large";
    default: return "unknown";
  }
}
