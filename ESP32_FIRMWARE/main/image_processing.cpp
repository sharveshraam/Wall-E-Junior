#include "image_processing.h"

#include <cstdio>

// STUB: implement after camera format is confirmed.
// Required behavior:
// 1) Decode/convert source pixels to RGB.
// 2) Resize to dst_width x dst_height (bilinear recommended).
// 3) Normalize to [-1,1] then quantize using input_scale/input_zero_point
//    for INT8 TFLite Micro input.

bool wej_preprocess_frame_to_int8(
    const uint8_t* src,
    int src_width,
    int src_height,
    int src_format,
    int8_t* dst,
    int dst_width,
    int dst_height,
    int dst_channels,
    float input_scale,
    int input_zero_point
) {
  (void)src; (void)src_width; (void)src_height; (void)src_format;
  (void)dst; (void)dst_width; (void)dst_height; (void)dst_channels;
  (void)input_scale; (void)input_zero_point;
  std::printf("[preprocess] NOT IMPLEMENTED (camera format/board not confirmed)\n");
  return false;
}
