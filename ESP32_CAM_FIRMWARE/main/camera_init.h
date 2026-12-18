#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "esp_camera.h"

typedef enum {
  WEJ_CAM_OK = 0,
  WEJ_CAM_ERR_NOT_READY,
  WEJ_CAM_ERR_BAD_PIN_CONFIG,
  WEJ_CAM_ERR_DRIVER_INIT,
  WEJ_CAM_ERR_SENSOR_NOT_FOUND,
  WEJ_CAM_ERR_NO_FRAME,
  WEJ_CAM_ERR_INVALID_FRAME,
  WEJ_CAM_STATUS_FRAME_TOO_LARGE
} WejCamStatus;

bool wej_cam_camera_init(void);
void wej_cam_camera_deinit(void);
bool wej_cam_is_initialized(void);
WejCamStatus wej_cam_last_status(void);
esp_err_t wej_cam_last_esp_error(void);
const char* wej_cam_status_name(WejCamStatus status);
