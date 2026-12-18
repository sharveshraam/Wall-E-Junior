#ifndef WALL_E_JUNIOR_CAMERA_H
#define WALL_E_JUNIOR_CAMERA_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef enum {
  WEJ_CAMERA_ERROR_NONE = 0,
  WEJ_CAMERA_ERROR_NOT_INITIALIZED,
  WEJ_CAMERA_ERROR_UART,
  WEJ_CAMERA_ERROR_TIMEOUT,
  WEJ_CAMERA_ERROR_REMOTE,
  WEJ_CAMERA_ERROR_PROTOCOL,
  WEJ_CAMERA_ERROR_INVALID_IMAGE,
  WEJ_CAMERA_ERROR_NO_MEMORY
} WejCameraError;

typedef struct {
  uint8_t* data;
  size_t width;
  size_t height;
  size_t bytes;
  int format; // WejPixelFormat from image_processing.h
} WejFrame;

bool wej_camera_init(void);
bool wej_camera_capture(WejFrame* frame);
bool wej_camera_ping(void);
void wej_camera_release(WejFrame* frame);
void wej_camera_deinit(void);
WejCameraError wej_camera_last_error(void);
const char* wej_camera_error_name(WejCameraError error);

#endif  // WALL_E_JUNIOR_CAMERA_H
