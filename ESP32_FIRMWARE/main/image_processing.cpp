#include "image_processing.h"

#include <cstdio>
#include <cmath>
#include <algorithm>
#include <type_traits>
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

// One separable resample pass with PIL ImagingResample semantics: tent
// (bilinear) kernel, support = scale for downscale (0.5 minimum for
// upscaling), integer bounds x0 = floor(xx-support+0.5),
// x1 = floor(xx+support+0.5), weights w = 1-|xx-i| normalized, double
// accumulation, half-up rounding to uint8. Matches PIL's BILINEAR resize
// (the training pipeline's resize) within rounding, unlike a naive 2-tap
// blend which aliases badly on large downscales (524->96).
template <typename SrcT, typename DstT>
static bool resample_pass_tent(
    const SrcT* src, int src_len, int src_stride,
    DstT* dst, int dst_len, int dst_stride, int channels) {
  const double scale = static_cast<double>(src_len) / static_cast<double>(dst_len);
  double support = scale;               // bilinear filter support 1.0 * scale
  double use_scale = scale;
  if (support < 0.5) {                 // upscale: PIL clamps support/scale
    support = 0.5;
    use_scale = 1.0;
  }
  for (int x = 0; x < dst_len; ++x) {
    const double xx = (x + 0.5) * use_scale - 0.5;
    const int x0 = static_cast<int>(std::floor(xx - support + 0.5));
    const int x1 = static_cast<int>(std::floor(xx + support + 0.5));
    for (int c = 0; c < channels; ++c) {
      double acc = 0.0;
      double wsum = 0.0;
      for (int i = x0; i <= x1; ++i) {
        // PIL filter space: kernel((i-xx)/scale) => 1 - |i-xx|/scale.
        // (Using 1-|i-xx| would collapse to 2 taps and alias badly.)
        const double w = 1.0 - std::fabs(xx - static_cast<double>(i)) / use_scale;
        if (w <= 0.0) continue;
        int ii = i;
        if (ii < 0) ii = 0;
        if (ii >= src_len) ii = src_len - 1;
        acc += w * static_cast<double>(src[ii * src_stride + c]);
        wsum += w;
      }
      if (wsum <= 0.0) return false;
      double v = acc / wsum;
      if (v < 0.0) v = 0.0;
      if (v > 255.0) v = 255.0;
      dst[x * dst_stride + c] = static_cast<DstT>(
          std::is_same<DstT, uint8_t>::value ? v + 0.5 : v);
    }
  }
  return true;
}

bool wej_resize_rgb888_bilinear(
    const uint8_t* src, int src_w, int src_h,
    uint8_t* dst, int dst_w, int dst_h) {
  if (src == nullptr || dst == nullptr) return false;
  if (src_w <= 0 || src_h <= 0 || dst_w <= 0 || dst_h <= 0) return false;

  if (src_w == dst_w && src_h == dst_h) {
    std::copy(src, src + static_cast<size_t>(src_w) * src_h * 3, dst);
    return true;
  }

  // Pass 1: horizontal (src_w -> dst_w), per source row, uint8 intermediate
  // (empirically the closest match to PIL's BILINEAR on the quantized
  // output: 196/27648 int8 values differ by <=2 LSB vs 2405 for a double
  // intermediate - PIL rounds between passes too).
  std::vector<uint8_t> tmp(static_cast<size_t>(src_h) * dst_w * 3);
  for (int y = 0; y < src_h; ++y) {
    if (!resample_pass_tent<uint8_t, uint8_t>(
            src + static_cast<size_t>(y) * src_w * 3, src_w, 3,
            tmp.data() + static_cast<size_t>(y) * dst_w * 3, dst_w, 3, 3)) {
      return false;
    }
  }
  // Pass 2: vertical (src_h -> dst_h) column by column.
  std::vector<uint8_t> col(static_cast<size_t>(src_h) * 3);
  for (int x = 0; x < dst_w; ++x) {
    for (int y = 0; y < src_h; ++y) {
      col[y * 3 + 0] = tmp[(static_cast<size_t>(y) * dst_w + x) * 3 + 0];
      col[y * 3 + 1] = tmp[(static_cast<size_t>(y) * dst_w + x) * 3 + 1];
      col[y * 3 + 2] = tmp[(static_cast<size_t>(y) * dst_w + x) * 3 + 2];
    }
    if (!resample_pass_tent<uint8_t, uint8_t>(
            col.data(), src_h, 3, dst + static_cast<size_t>(x) * 3,
            dst_h, dst_w * 3, 3)) {
      return false;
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
  // EXACT desktop semantics (preprocessing.quantize_input_for_tflite):
  //   float32: norm = px/127.5 - 1.0;  q = norm/scale + zero_point
  //   then TRUNCATE toward zero (numpy .astype(np.int8)), clip to int8.
  const size_t count = static_cast<size_t>(dst_width) * static_cast<size_t>(dst_height) * 3;
  for (size_t i = 0; i < count; ++i) {
    const float normalized = (static_cast<float>(resized[i]) / 127.5f) - 1.0f;
    const float qv = normalized / input_scale + static_cast<float>(input_zero_point);
    const int q = static_cast<int>(qv); // truncate toward zero == astype(int8)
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
