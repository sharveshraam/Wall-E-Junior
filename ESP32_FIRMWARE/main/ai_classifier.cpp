#include "ai_classifier.h"

#include <cmath>
#include <cstdio>
#include "../config/master_config.h"
#include "../config/model_config.h"
#include "ai_inference.h"
#include "image_processing.h"
#include "prediction_handler.h"
#include "../model/known_image_input.h"

namespace {
bool g_ready = false;
alignas(16) static int8_t g_input_tensor[
    WEJ_MODEL_INPUT_WIDTH * WEJ_MODEL_INPUT_HEIGHT * WEJ_MODEL_INPUT_CHANNELS];

WejClassification error_result(WejClassificationStatus status) {
  WejClassification r{};
  r.status = status;
  r.model_class = WEJ_CLASS_UNKNOWN;
  r.confidence = 0.0f;
  return r;
}
}

bool wej_classifier_init(void) {
  g_ready = wej_ai_init();
  if (!g_ready) std::printf("[classifier] model/runtime unavailable\n");
  return g_ready;
}

WejClassification wej_classifier_classify_frame(const WejFrame* frame) {
  if (!g_ready) return error_result(WEJ_CLASSIFY_MODEL_UNAVAILABLE);
  if (!frame || !frame->data || frame->width == 0 || frame->height == 0 ||
      frame->width > WEJ_CAMERA_MAX_WIDTH || frame->height > WEJ_CAMERA_MAX_HEIGHT ||
      frame->width > (size_t)INT32_MAX || frame->height > (size_t)INT32_MAX)
    return error_result(WEJ_CLASSIFY_INVALID_IMAGE);

  const size_t w = frame->width, h = frame->height;
  const size_t bpp = frame->format == WEJ_PIXEL_RGB565 ? 2U :
                     frame->format == WEJ_PIXEL_RGB888 ? 3U : 0U;
  if (bpp == 0 || w > SIZE_MAX / h || w * h > SIZE_MAX / bpp ||
      frame->bytes != w * h * bpp)
    return error_result(WEJ_CLASSIFY_INVALID_IMAGE);

  bool preprocessed = false;
  if (frame->format == WEJ_PIXEL_RGB565) {
    preprocessed = wej_preprocess_rgb565_to_int8(
        frame->data, frame->bytes, (int)w, (int)h, true,
        g_input_tensor, WEJ_MODEL_INPUT_WIDTH, WEJ_MODEL_INPUT_HEIGHT,
        WEJ_MODEL_INPUT_CHANNELS, WEJ_INPUT_QUANT_SCALE, WEJ_INPUT_QUANT_ZERO);
  } else {
    preprocessed = wej_preprocess_rgb888_to_int8(
        frame->data, (int)w, (int)h, g_input_tensor,
        WEJ_MODEL_INPUT_WIDTH, WEJ_MODEL_INPUT_HEIGHT, WEJ_MODEL_INPUT_CHANNELS,
        WEJ_INPUT_QUANT_SCALE, WEJ_INPUT_QUANT_ZERO);
  }
  if (!preprocessed) return error_result(WEJ_CLASSIFY_INVALID_IMAGE);

  const WejInferenceResult inference = wej_ai_run(g_input_tensor, sizeof(g_input_tensor));
  if (!inference.ok) {
    std::printf("[classifier] inference error: %s\n", inference.error ? inference.error : "unknown");
    return error_result(WEJ_CLASSIFY_INFERENCE_FAILED);
  }
  if (inference.num_classes != WEJ_MODEL_NUM_CLASSES) {
    return error_result(WEJ_CLASSIFY_MALFORMED_RESULT);
  }
  float sum = 0.0f;
  for (int i = 0; i < WEJ_MODEL_NUM_CLASSES; ++i) {
    const float p = inference.probs[i];
    if (!std::isfinite(p) || p < 0.0f || p > 1.0f)
      return error_result(WEJ_CLASSIFY_MALFORMED_RESULT);
    sum += p;
  }
  if (!std::isfinite(sum) || std::fabs(sum - 1.0f) > 0.02f)
    return error_result(WEJ_CLASSIFY_MALFORMED_RESULT);

  const WejVisualPrediction prediction =
      wej_interpret_prediction(inference.probs, inference.num_classes, WEJ_CONFIDENCE_THRESHOLD);
  if (prediction.top_class == WEJ_CLASS_UNKNOWN || !std::isfinite(prediction.top_confidence))
    return error_result(WEJ_CLASSIFY_MALFORMED_RESULT);
  WejClassification result{};
  result.status = WEJ_CLASSIFY_OK;
  result.model_class = prediction.top_class;
  result.confidence = prediction.top_confidence;
  return result;
}

bool wej_classifier_known_image_selftest(float max_probability_diff) {
  if (!g_ready || !std::isfinite(max_probability_diff) || max_probability_diff < 0.0f)
    return false;
  if (wej_known_image_input_len !=
      WEJ_MODEL_INPUT_WIDTH * WEJ_MODEL_INPUT_HEIGHT * WEJ_MODEL_INPUT_CHANNELS)
    return false;
  const WejInferenceResult result = wej_ai_run(
      wej_known_image_input, (size_t)wej_known_image_input_len);
  if (!result.ok || result.num_classes != WEJ_MODEL_NUM_CLASSES) return false;
  int actual_top = 0, expected_top = 0;
  float max_diff = 0.0f;
  for (int i = 0; i < WEJ_MODEL_NUM_CLASSES; ++i) {
    if (!std::isfinite(result.probs[i]) || !std::isfinite(wej_known_image_expected_probs[i]))
      return false;
    if (result.probs[i] > result.probs[actual_top]) actual_top = i;
    if (wej_known_image_expected_probs[i] > wej_known_image_expected_probs[expected_top])
      expected_top = i;
    const float d = std::fabs(result.probs[i] - wej_known_image_expected_probs[i]);
    if (d > max_diff) max_diff = d;
  }
  std::printf("[classifier-selftest] image=%s got=%s expected=%s max_delta=%.5f\n",
              wej_known_image_name, wej_class_name((WejClass)actual_top),
              wej_class_name((WejClass)expected_top), (double)max_diff);
  return actual_top == expected_top && max_diff <= max_probability_diff;
}
