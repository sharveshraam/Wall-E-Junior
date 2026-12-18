#ifndef WALL_E_JUNIOR_CLASSIFICATION_LOGIC_H
#define WALL_E_JUNIOR_CLASSIFICATION_LOGIC_H

#include <stdbool.h>
#include "../config/model_config.h"

// Waste category decisions use only the camera-derived model class and its
// confidence. RCWL motion and partition-fill sensors have separate control
// purposes and are never classification inputs.
typedef enum {
  WEJ_CLASS_WET = 0,
  WEJ_CLASS_DRY = 1,
  WEJ_CLASS_METAL = 2,
  WEJ_CLASS_PLASTIC = 3,
  WEJ_CLASS_UNKNOWN = 255
} WejClass;

typedef enum {
  WEJ_DECISION_OK = 0,
  WEJ_DECISION_UNKNOWN_LOW_CONFIDENCE,
  WEJ_DECISION_UNKNOWN_INVALID_INPUT
} WejDecisionStatus;

typedef struct {
  WejClass predicted_class;
  float confidence;
} WejInputs;

typedef struct {
  WejClass route_class;
  WejDecisionStatus status;
  const char* reason;
  bool safe_to_actuate;
} WejDecision;

typedef struct {
  float confidence_threshold;
} WejDecisionPolicy;

WejDecisionPolicy wej_default_decision_policy(void);
WejDecision wej_decide(const WejInputs* inputs, const WejDecisionPolicy* policy);
const char* wej_class_name(WejClass cls);
const char* wej_decision_status_name(WejDecisionStatus status);

#endif  // WALL_E_JUNIOR_CLASSIFICATION_LOGIC_H
