#ifndef WALL_E_JUNIOR_CAMERA_H
#define WALL_E_JUNIOR_CAMERA_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

// Camera interface (ESP32-S3 + compatible camera module).
// HARDWARE IS NOT CONFIRMED. Do not assume pins or camera model.
//
// Supported integration targets (to be selected after confirmation):
// - OV2640 DVP camera connected directly to ESP32-S3 camera interface
// - ESP32-S3 board with built-in camera connector
// - (Fallback) image streamed from separate ESP32-CAM over UART

typedef struct {
  uint8_t* data;
  size_t width;
  size_t height;
  size_t bytes;      // buffer size in bytes
  int format;        // implementation-defined (e.g. RGB565/GRAYSCALE/JPEG)
} WejFrame;

bool wej_camera_init(void);
bool wej_camera_capture(WejFrame* frame);
void wej_camera_release(WejFrame* frame);
void wej_camera_deinit(void);

#endif  // WALL_E_JUNIOR_CAMERA_H
