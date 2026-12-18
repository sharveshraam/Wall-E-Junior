#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_camera.h"

typedef enum {
  WEJ_TRANSFER_OK = 0,
  WEJ_TRANSFER_ERR_BAD_FRAME,
  WEJ_TRANSFER_ERR_TOO_LARGE,
  WEJ_TRANSFER_ERR_LINK,
  WEJ_TRANSFER_ERR_RETRIES,
  WEJ_TRANSFER_ERR_FINALIZE
} WejTransferStatus;

bool wej_cam_transfer_frame(const camera_fb_t* frame, uint16_t sequence);
WejTransferStatus wej_cam_transfer_last_status(void);
const char* wej_cam_transfer_status_name(WejTransferStatus status);
