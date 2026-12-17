#include "prediction_handler.h"

WejVisualPrediction wej_interpret_prediction(const float* probs, int num_classes, float confidence_threshold) {
  WejVisualPrediction out;
  out.top_class = WEJ_CLASS_UNKNOWN;
  out.top_confidence = 0.0f;
  out.is_uncertain = true;
  for (int i = 0; i < WEJ_MODEL_NUM_CLASSES; ++i) out.probs[i] = 0.0f;

  if (probs == nullptr || num_classes != WEJ_MODEL_NUM_CLASSES) {
    return out;
  }

  int top_idx = 0;
  for (int i = 0; i < WEJ_MODEL_NUM_CLASSES; ++i) {
    out.probs[i] = probs[i];
    if (probs[i] > probs[top_idx]) top_idx = i;
  }

  out.top_class = (WejClass)top_idx;
  out.top_confidence = out.probs[top_idx];
  out.is_uncertain = out.top_confidence < confidence_threshold;
  if (out.is_uncertain) {
    // Keep top_class for diagnostics but caller must treat as UNKNOWN for routing.
    // (We leave top_class populated for logging; safe_to_actuate is enforced in decision layer.)
  }
  return out;
}
