#include "image_capture.h"

#include <cstring>
#include "config/camera_board_config.h"
#include "esp_log.h"

namespace { constexpr char kTag[] = "wej-capture"; }

bool wej_cam_capture_frame(WejCapturedFrame* captured) {
  if (!captured) return false;
  captured->fb = nullptr;
  captured->status = WEJ_CAM_ERR_NOT_READY;
  if (!wej_cam_is_initialized()) {
    ESP_LOGE(kTag, "capture requested before successful camera init");
    return false;
  }

  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) {
    captured->status = WEJ_CAM_ERR_NO_FRAME;
    ESP_LOGE(kTag, "esp_camera_fb_get returned null");
    return false;
  }

  const uint64_t expected = (uint64_t)fb->width * (uint64_t)fb->height * WEJ_CAM_CAPTURE_BPP;
  if (fb->format != PIXFORMAT_RGB565 || fb->width == 0 || fb->height == 0 ||
      expected != fb->len) {
    captured->status = WEJ_CAM_ERR_INVALID_FRAME;
    ESP_LOGE(kTag, "invalid frame: format=%d size=%ux%u bytes=%u expected=%llu",
             (int)fb->format, (unsigned)fb->width, (unsigned)fb->height,
             (unsigned)fb->len, (unsigned long long)expected);
    esp_camera_fb_return(fb);
    return false;
  }
  if (fb->len > WEJ_CAM_MAX_FRAME_BYTES) {
    captured->status = WEJ_CAM_STATUS_FRAME_TOO_LARGE;
    ESP_LOGE(kTag, "frame too large: %u > %u", (unsigned)fb->len,
             (unsigned)WEJ_CAM_MAX_FRAME_BYTES);
    esp_camera_fb_return(fb);
    return false;
  }

  captured->fb = fb;
  captured->status = WEJ_CAM_OK;
  ESP_LOGI(kTag, "captured %ux%u RGB565 (%u bytes)", (unsigned)fb->width,
           (unsigned)fb->height, (unsigned)fb->len);
  return true;
}

void wej_cam_release_frame(WejCapturedFrame* captured) {
  if (!captured) return;
  if (captured->fb) esp_camera_fb_return(captured->fb);
  captured->fb = nullptr;
  if (captured->status == WEJ_CAM_OK) captured->status = WEJ_CAM_ERR_NOT_READY;
}
