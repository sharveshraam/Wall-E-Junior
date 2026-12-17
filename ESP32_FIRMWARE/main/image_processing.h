#ifndef WALL_E_JUNIOR_IMAGE_PROCESSING_H
#define WALL_E_JUNIOR_IMAGE_PROCESSING_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

// Image preprocessing for ESP32-S3 inference.
// MUST match AI_TRAINING/preprocessing.py:
//   1) decode/convert source to RGB888
//   2) resize to model input size (bilinear)
//   3) normalize: (pixel / 127.5) - 1.0
//   4) quantize to int8 using model input scale/zero_point

typedef enum {
  WEJ_PIXEL_RGB888 = 0,   // 3 bytes/pixel, R,G,B
  WEJ_PIXEL_RGB565 = 1,   // 2 bytes/pixel, packed
  WEJ_PIXEL_GRAYSCALE = 2 // 1 byte/pixel
} WejPixelFormat;

// Convert a single RGB565 pixel to RGB888.
// big_endian=true means byte0 is high byte (common for camera buffers).
void wej_rgb565_to_rgb888(uint16_t pixel, uint8_t* r, uint8_t* g, uint8_t* b);

// Convert RGB565 buffer to RGB888 buffer.
// src_len_bytes must be src_width*src_height*2.
// dst must have room for src_width*src_height*3 bytes.
bool wej_convert_rgb565_to_rgb888(
    const uint8_t* src, size_t src_len_bytes,
    int src_width, int src_height,
    bool big_endian,
    uint8_t* dst, size_t dst_len_bytes);

// Bilinear resize for RGB888 images.
// src: HxWx3, dst: new_h x new_w x 3.
bool wej_resize_rgb888_bilinear(
    const uint8_t* src, int src_w, int src_h,
    uint8_t* dst, int dst_w, int dst_h);

// Full preprocessing: RGB888 source -> INT8 model input tensor.
// Applies bilinear resize to dst_width/dst_height, then normalize+quantize.
// Normalization: (pixel/127.5 - 1.0), then quantize with input_scale/zero_point.
bool wej_preprocess_rgb888_to_int8(
    const uint8_t* src_rgb, int src_width, int src_height,
    int8_t* dst, int dst_width, int dst_height, int dst_channels,
    float input_scale, int input_zero_point);

// Convenience: RGB565 source -> INT8 model input tensor.
bool wej_preprocess_rgb565_to_int8(
    const uint8_t* src, size_t src_len_bytes,
    int src_width, int src_height,
    bool big_endian,
    int8_t* dst, int dst_width, int dst_height, int dst_channels,
    float input_scale, int input_zero_point);

#endif  // WALL_E_JUNIOR_IMAGE_PROCESSING_H
