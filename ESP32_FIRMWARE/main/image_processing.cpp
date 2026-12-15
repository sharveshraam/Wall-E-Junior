#include "image_processing.h"

#include <cstdio>
#include <cmath>
#include <algorithm>
#include <vector>

void wej_rgb565_to_rgb888(uint16_t pixel, uint8_t* r, uint8_t* g, uint8_t* b) {
  uint8_t r5 = (pixel >> 11) & 0x1F;
  uint8_t g6 = (pixel >> 5) & 0x3F;
  uint8_t b5 = pixel & 0x1F;
  // Expand to 8-bit (replicate high bits into low bits).
  *r = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
  *g = static_cast<uint8_t>((g6 << 2) | (g6 >> 4));
  *b = static_cast<uint8_t>((b5 << 3) | (b5 >> 2));
}

bool wej_convert_rgb565_to_rgb888(
    const uint8_t* src, size_t src_len_bytes,
    int src_width, int src_height,
    bool big_endian,
    uint8_t* dst, size_t dst_len_bytes) {
  if (src == nullptr || dst == nullptr) return false;
  if (src_width <= 0 || src_height <= 0) return false;
  const size_t pixel_count = static_cast<size_t>(src_width) * static_cast<size_t>(src_height);
  if (src_len_bytes < pixel_count * 2) return false;
  if (dst_len_bytes < pixel_count * 3) return false;

  for (size_t i = 0; i < pixel_count; ++i) {
    const uint8_t b0 = src[i * 2 + 0];
    const uint8_t b1 = src[i * 2 + 1];
    uint16_t pixel = big_endian ? (static_cast<uint16_t>(b0) << 8 | b1)
                                : (static_cast<uint16_t>(b1) << 8 | b0);
    uint8_t r, g, b;
    wej_rgb565_to_rgb888(pixel, &r, &g, &b);
    dst[i * 3 + 0] = r;
    dst[i * 3 + 1] = g;
    dst[i * 3 + 2] = b;
  }
  return true;
}

static inline uint8_t clamp_u8(float v) {
  if (v < 0.0f) return 0;
  if (v > 255.0f) return 255;
  return static_cast<uint8_t>(v + 0.5f);
}

bool wej_resize_rgb888_bilinear(
    const uint8_t* src, int src_w, int src_h,
    uint8_t* dst, int dst_w, int dst_h) {
  if (src == nullptr || dst == nullptr) return false;
  if (src_w <= 0 || src_h <= 0 || dst_w <= 0 || dst_h <= 0) return false;

  // Bilinear interpolation. Maps dst pixel centers to src coordinate space.
  for (int y = 0; y < dst_h; ++y) {
    float src_y = (static_cast<float>(y) + 0.5f) * (static_cast<float>(src_h) / static_cast<float>(dst_h)) - 0.5f;
    if (src_y < 0.0f) src_y = 0.0f;
    int y0 = static_cast<int>(std::floor(src_y));
    if (y0 > src_h - 1) y0 = src_h - 1;
    int y1 = std::min(y0 + 1, src_h - 1);
    float wy = src_y - static_cast<float>(y0);
    if (y1 == y0) wy = 0.0f;

    for (int x = 0; x < dst_w; ++x) {
      float src_x = (static_cast<float>(x) + 0.5f) * (static_cast<float>(src_w) / static_cast<float>(dst_w)) - 0.5f;
      if (src_x < 0.0f) src_x = 0.0f;
      int x0 = static_cast<int>(std::floor(src_x));
      if (x0 > src_w - 1) x0 = src_w - 1;
      int x1 = std::min(x0 + 1, src_w - 1);
      float wx = src_x - static_cast<float>(x0);
      if (x1 == x0) wx = 0.0f;

      for (int c = 0; c < 3; ++c) {
        float p00 = static_cast<float>(src[(y0 * src_w + x0) * 3 + c]);
        float p01 = static_cast<float>(src[(y0 * src_w + x1) * 3 + c]);
        float p10 = static_cast<float>(src[(y1 * src_w + x0) * 3 + c]);
        float p11 = static_cast<float>(src[(y1 * src_w + x1) * 3 + c]);
        float top = p00 * (1.0f - wx) + p01 * wx;
        float bot = p10 * (1.0f - wx) + p11 * wx;
        float val = top * (1.0f - wy) + bot * wy;
        dst[(y * dst_w + x) * 3 + c] = clamp_u8(val);
      }
    }
  }
  return true;
}

static inline int8_t clamp_i8(int v) {
  if (v < -128) return -128;
  if (v > 127) return 127;
  return static_cast<int8_t>(v);
}

bool wej_preprocess_rgb888_to_int8(
    const uint8_t* src_rgb, int src_width, int src_height,
    int8_t* dst, int dst_width, int dst_height, int dst_channels,
    float input_scale, int input_zero_point) {
  if (src_rgb == nullptr || dst == nullptr) return false;
  if (src_width <= 0 || src_height <= 0 || dst_width <= 0 || dst_height <= 0) return false;
  if (dst_channels != 3) {
    std::printf("[preprocess] ERROR: only 3-channel RGB supported (got %d)\n", dst_channels);
    return false;
  }
  if (input_scale == 0.0f) {
    std::printf("[preprocess] ERROR: input_scale is 0\n");
    return false;
  }

  // Resize to model input size.
  std::vector<uint8_t> resized(static_cast<size_t>(dst_width) * static_cast<size_t>(dst_height) * 3);
  bool ok = true;
  if (src_width == dst_width && src_height == dst_height) {
    // No resize needed; copy.
    std::copy(src_rgb, src_rgb + resized.size(), resized.begin());
  } else {
    ok = wej_resize_rgb888_bilinear(src_rgb, src_width, src_height, resized.data(), dst_width, dst_height);
  }
  if (!ok) return false;

  // Normalize (pixel/127.5 - 1.0) then quantize to int8 using model params.
  const size_t count = static_cast<size_t>(dst_width) * static_cast<size_t>(dst_height) * 3;
  for (size_t i = 0; i < count; ++i) {
    const double normalized = (static_cast<double>(resized[i]) / 127.5) - 1.0;
    const int q = static_cast<int>(std::lround(normalized / static_cast<double>(input_scale))) + input_zero_point;
    dst[i] = clamp_i8(q);
  }
  return true;
}

bool wej_preprocess_rgb565_to_int8(
    const uint8_t* src, size_t src_len_bytes,
    int src_width, int src_height,
    bool big_endian,
    int8_t* dst, int dst_width, int dst_height, int dst_channels,
    float input_scale, int input_zero_point) {
  if (src == nullptr || dst == nullptr) return false;
  const size_t pixel_count = static_cast<size_t>(src_width) * static_cast<size_t>(src_height);
  std::vector<uint8_t> rgb888(pixel_count * 3);
  if (!wej_convert_rgb565_to_rgb888(src, src_len_bytes, src_width, src_height, big_endian, rgb888.data(), rgb888.size())) {
    std::printf("[preprocess] ERROR: RGB565->RGB888 conversion failed\n");
    return false;
  }
  return wej_preprocess_rgb888_to_int8(rgb888.data(), src_width, src_height,
                                       dst, dst_width, dst_height, dst_channels,
                                       input_scale, input_zero_point);
}
