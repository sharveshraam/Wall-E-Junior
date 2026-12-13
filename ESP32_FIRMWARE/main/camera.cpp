#include "camera.h"

#include <cstdio>

// STUB: hardware not confirmed. Implement using esp32-camera component after
// board + camera wiring are verified.

bool wej_camera_init(void) {
  std::printf("[camera] init: NOT IMPLEMENTED (camera/board not confirmed)\n");
  return false;
}

bool wej_camera_capture(WejFrame* frame) {
  if (frame == nullptr) return false;
  frame->data = nullptr;
  frame->width = 0;
  frame->height = 0;
  frame->bytes = 0;
  frame->format = 0;
  std::printf("[camera] capture: NOT IMPLEMENTED\n");
  return false;
}

void wej_camera_release(WejFrame* frame) {
  // Release frame buffer when esp32-camera fb is used.
  (void)frame;
}

void wej_camera_deinit(void) {
  std::printf("[camera] deinit\n");
}
