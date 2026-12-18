#pragma once
#include <stdbool.h>
#include "esp_camera.h"
#include "camera_init.h"

// This structure borrows the driver-owned framebuffer. Always return it through
// wej_cam_release_frame(); never free fb->buf directly.
typedef struct {
  camera_fb_t* fb;
  WejCamStatus status;
} WejCapturedFrame;

bool wej_cam_capture_frame(WejCapturedFrame* captured);
void wej_cam_release_frame(WejCapturedFrame* captured);
