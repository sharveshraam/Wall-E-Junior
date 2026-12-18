#include <cmath>
#include <cstdio>
#include <cstdint>
#include <fstream>
#include <vector>
#include "../main/ai_classifier.h"
#include "../main/ai_inference.h"
#include "../main/image_processing.h"
#include "../config/model_config.h"
#include "../model/model_data.h"
#include "../model/labels.h"
#include "../model/known_image_input.h"
#ifndef WEJ_FIXTURE_DIR
#define WEJ_FIXTURE_DIR "ESP32_FIRMWARE/tests/fixtures"
#endif

int main() {
  if (g_wall_e_junior_model_len != 307200U) {
    std::fprintf(stderr, "FAIL: embedded model size is %u bytes, expected 307200\n",
                 g_wall_e_junior_model_len);
    return 1;
  }
  if (!wej_classifier_init()) {
    std::fprintf(stderr, "FAIL: TFLM classifier/model initialization failed\n");
    return 2;
  }
  if (wej_ai_arena_used_bytes() == 0 ||
      wej_ai_arena_used_bytes() > wej_ai_arena_size_bytes()) {
    std::fprintf(stderr, "FAIL: invalid tensor arena usage %u/%u\n",
                 (unsigned)wej_ai_arena_used_bytes(),
                 (unsigned)wej_ai_arena_size_bytes());
    return 3;
  }
  const WejInferenceResult result =
      wej_ai_run(wej_known_image_input, (size_t)wej_known_image_input_len);
  if (!result.ok || result.num_classes != WEJ_MODEL_NUM_CLASSES) {
    std::fprintf(stderr, "FAIL: inference: %s\n", result.error ? result.error : "bad class count");
    return 4;
  }

  int got_top = 0, expected_top = 0;
  float sum = 0.0f, max_abs_diff = 0.0f;
  for (int i = 0; i < WEJ_MODEL_NUM_CLASSES; ++i) {
    const float p = result.probs[i];
    if (!std::isfinite(p) || p < 0.0f || p > 1.0f) {
      std::fprintf(stderr, "FAIL: invalid output probability[%d]=%f\n", i, (double)p);
      return 5;
    }
    sum += p;
    if (p > result.probs[got_top]) got_top = i;
    if (wej_known_image_expected_probs[i] > wej_known_image_expected_probs[expected_top])
      expected_top = i;
    const float d = std::fabs(p - wej_known_image_expected_probs[i]);
    if (d > max_abs_diff) max_abs_diff = d;
    std::printf("%s actual=%.6f expected=%.6f\n",
                kWallEJuniorLabels[i], (double)p,
                (double)wej_known_image_expected_probs[i]);
  }
  std::printf("model=%u bytes arena=%u/%u inference=%lu ms\n",
              g_wall_e_junior_model_len,
              (unsigned)wej_ai_arena_used_bytes(),
              (unsigned)wej_ai_arena_size_bytes(), result.inference_ms);
  std::printf("sum=%.6f top=%s expected_top=%s max_abs_diff=%.6f\n",
              (double)sum, kWallEJuniorLabels[got_top],
              kWallEJuniorLabels[expected_top], (double)max_abs_diff);
  const bool ok = got_top == expected_top && std::fabs(sum - 1.0f) <= 0.02f &&
                  max_abs_diff <= 0.05f;
  std::printf("%s\n", ok ? "REAL TFLM MODEL TEST PASSED" : "REAL TFLM MODEL TEST FAILED");
  if (!ok) {
    wej_ai_deinit();
    return 6;
  }

  // Also exercise the complete firmware path: RGB888 source -> resize and
  // quantization -> local TFLM invocation -> class interpretation.
  const std::string rgb_path = std::string(WEJ_FIXTURE_DIR) + "/known_image.rgb";
  std::ifstream rgb_file(rgb_path, std::ios::binary);
  std::vector<uint8_t> rgb((std::istreambuf_iterator<char>(rgb_file)),
                           std::istreambuf_iterator<char>());
  if (!rgb_file.is_open() || rgb.size() != 524U * 524U * 3U) {
    std::fprintf(stderr, "FAIL: unable to read fixture RGB image %s (%zu bytes)\n",
                 rgb_path.c_str(), rgb.size());
    wej_ai_deinit();
    return 7;
  }
  WejFrame frame{};
  frame.data = rgb.data(); frame.width = 524; frame.height = 524;
  frame.bytes = rgb.size(); frame.format = WEJ_PIXEL_RGB888;
  const WejClassification classified = wej_classifier_classify_frame(&frame);
  std::printf("full pipeline status=%d class=%s confidence=%.6f\n",
              (int)classified.status, wej_class_name(classified.model_class),
              (double)classified.confidence);
  const bool pipeline_ok = classified.status == WEJ_CLASSIFY_OK &&
                            classified.model_class == WEJ_CLASS_METAL;
  std::printf("%s\n", pipeline_ok ? "RGB888-TO-TFLM PIPELINE PASSED"
                                   : "RGB888-TO-TFLM PIPELINE FAILED");
  wej_ai_deinit();
  return pipeline_ok ? 0 : 9;
}
