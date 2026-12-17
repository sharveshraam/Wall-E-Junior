#include <cassert>
#include <cstdio>
#include <vector>
#include <cstdint>
#include <cmath>

#include "../main/image_processing.h"

static void test_rgb565_known_colors() {
  uint8_t r,g,b;
  // Pure red: 0xF800
  wej_rgb565_to_rgb888(0xF800, &r, &g, &b);
  assert(r == 255 && g == 0 && b == 0);

  // Pure green: 0x07E0
  wej_rgb565_to_rgb888(0x07E0, &r, &g, &b);
  assert(r == 0 && g == 255 && b == 0);

  // Pure blue: 0x001F
  wej_rgb565_to_rgb888(0x001F, &r, &g, &b);
  assert(r == 0 && g == 0 && b == 255);

  // White: 0xFFFF
  wej_rgb565_to_rgb888(0xFFFF, &r, &g, &b);
  assert(r == 255 && g == 255 && b == 255);

  // Black: 0x0000
  wej_rgb565_to_rgb888(0x0000, &r, &g, &b);
  assert(r == 0 && g == 0 && b == 0);

  std::printf("  rgb565 known colors: OK\n");
}

static void test_rgb565_buffer_conversion() {
  // 2x1 pixels: red, green (big endian)
  uint8_t src[4] = {0xF8, 0x00, 0x07, 0xE0};
  uint8_t dst[6] = {0};
  bool ok = wej_convert_rgb565_to_rgb888(src, sizeof(src), 2, 1, true, dst, sizeof(dst));
  assert(ok);
  assert(dst[0] == 255 && dst[1] == 0 && dst[2] == 0);
  assert(dst[3] == 0 && dst[4] == 255 && dst[5] == 0);
  std::printf("  rgb565 buffer conversion: OK\n");
}

static void test_resize_identity() {
  // 2x2 RGB888
  uint8_t src[12] = {
    255,0,0,  0,255,0,
    0,0,255,  255,255,255
  };
  uint8_t dst[12] = {0};
  bool ok = wej_resize_rgb888_bilinear(src, 2, 2, dst, 2, 2);
  assert(ok);
  for (int i = 0; i < 12; ++i) assert(dst[i] == src[i]);
  std::printf("  resize identity: OK\n");
}

static void test_resize_downscale_2x2_to_1x1() {
  // 2x2 RGB888 all white -> 1x1 white
  uint8_t src[12] = {
    100, 50, 0,  100, 50, 0,
    100, 50, 0,  100, 50, 0
  };
  uint8_t dst[3] = {0};
  bool ok = wej_resize_rgb888_bilinear(src, 2, 2, dst, 1, 1);
  assert(ok);
  // Uniform image should remain uniform
  assert(dst[0] == 100);
  assert(dst[1] == 50);
  assert(dst[2] == 0);
  std::printf("  resize downscale: OK\n");
}

static void test_preprocess_quantization() {
  // 1x1 white pixel, model expects 1x1x3
  uint8_t src[3] = {255, 255, 255};
  int8_t dst[3] = {0, 0, 0};
  // Typical MobileNet INT8 quant params: scale=1/127.5, zp=-1
  bool ok = wej_preprocess_rgb888_to_int8(src, 1, 1, dst, 1, 1, 3, 1.0f / 127.5f, -1);
  assert(ok);
  // (255/127.5 - 1.0) = 1.0; q ~= round(1.0 / (1/127.5)) - 1 ~= 126..127 depending on float rounding
  assert(dst[0] >= 126 && dst[0] <= 127);
  assert(dst[1] >= 126 && dst[1] <= 127);
  assert(dst[2] >= 126 && dst[2] <= 127);

  // Black pixel
  uint8_t black[3] = {0, 0, 0};
  int8_t dstb[3] = {0,0,0};
  ok = wej_preprocess_rgb888_to_int8(black, 1, 1, dstb, 1, 1, 3, 1.0f / 127.5f, -1);
  assert(ok);
  // (0/127.5 - 1.0) = -1.0; q = round(-127.5) + (-1) = -128
  assert(dstb[0] == -128);

  // Mid gray ~128
  uint8_t mid[3] = {128, 128, 128};
  int8_t dstm[3] = {0,0,0};
  ok = wej_preprocess_rgb888_to_int8(mid, 1, 1, dstm, 1, 1, 3, 1.0f / 127.5f, -1);
  assert(ok);
  // (128/127.5 - 1.0) = 0.0039216; q = round(0.5) + (-1) = 0  (approx)
  assert(dstm[0] >= -2 && dstm[0] <= 2);

  std::printf("  preprocess quantization: OK\n");
}

static void test_rgb565_end_to_end() {
  // 2x2 red image in RGB565 big-endian
  uint8_t src[8];
  // red pixel 0xF800 => bytes F8 00
  for (int i = 0; i < 4; ++i) { src[i*2] = 0xF8; src[i*2+1] = 0x00; }
  int8_t dst[3] = {0,0,0}; // 1x1 output
  bool ok = wej_preprocess_rgb565_to_int8(src, sizeof(src), 2, 2, true, dst, 1, 1, 3, 1.0f/127.5f, -1);
  assert(ok);
  assert(dst[0] >= 126 && dst[0] <= 127); // R (white-ish red channel)
  assert(dst[1] == -128); // G
  assert(dst[2] == -128); // B
  std::printf("  rgb565 end-to-end: OK\n");
}

int main() {
  std::printf("image_processing tests\n");
  test_rgb565_known_colors();
  test_rgb565_buffer_conversion();
  test_resize_identity();
  test_resize_downscale_2x2_to_1x1();
  test_preprocess_quantization();
  test_rgb565_end_to_end();
  std::printf("ALL IMAGE PROCESSING TESTS PASSED\n");
  return 0;
}
