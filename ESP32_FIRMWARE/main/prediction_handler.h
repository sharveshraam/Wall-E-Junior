#ifndef WALL_E_JUNIOR_PREDICTION_HANDLER_H
#define WALL_E_JUNIOR_PREDICTION_HANDLER_H

#include <stdint.h>
#include "../config/model_config.h"
#include "classification_logic.h"

// Interprets raw model output probabilities into a visual prediction.
// This module does NOT read sensors and does NOT make final routing decisions.

typedef struct {
  WejClass top_class;
  float top_confidence;
  float probs[WEJ_MODEL_NUM_CLASSES];
  bool is_uncertain; // true when top_confidence < threshold
} WejVisualPrediction;

WejVisualPrediction wej_interpret_prediction(const float* probs, int num_classes, float confidence_threshold);

#endif  // WALL_E_JUNIOR_PREDICTION_HANDLER_H
