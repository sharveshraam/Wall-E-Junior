#include "classification_logic.h"

#include <cmath>

namespace {
bool is_valid_class(WejClass cls) {
  return cls == WEJ_CLASS_WET || cls == WEJ_CLASS_DRY ||
         cls == WEJ_CLASS_METAL || cls == WEJ_CLASS_PLASTIC;
}

WejDecision make_decision(WejClass route, WejDecisionStatus status,
                          const char* reason, bool safe_to_actuate) {
  return {route, status, reason, safe_to_actuate};
}
}  // namespace

WejDecisionPolicy wej_default_decision_policy(void) {
  return {WEJ_CONFIDENCE_THRESHOLD};
}

const char* wej_class_name(WejClass cls) {
  switch (cls) {
    case WEJ_CLASS_WET: return "wet";
    case WEJ_CLASS_DRY: return "dry";
    case WEJ_CLASS_METAL: return "metal";
    case WEJ_CLASS_PLASTIC: return "plastic";
    case WEJ_CLASS_UNKNOWN: return "unknown";
    default: return "invalid";
  }
}

const char* wej_decision_status_name(WejDecisionStatus status) {
  switch (status) {
    case WEJ_DECISION_OK: return "ok";
    case WEJ_DECISION_UNKNOWN_LOW_CONFIDENCE: return "unknown_low_confidence";
    case WEJ_DECISION_UNKNOWN_INVALID_INPUT: return "unknown_invalid_input";
    default: return "invalid_status";
  }
}

WejDecision wej_decide(const WejInputs* inputs, const WejDecisionPolicy* policy) {
  if (inputs == nullptr || policy == nullptr ||
      !is_valid_class(inputs->predicted_class) ||
      !std::isfinite(inputs->confidence) || inputs->confidence < 0.0f ||
      inputs->confidence > 1.0f || !std::isfinite(policy->confidence_threshold) ||
      policy->confidence_threshold < 0.0f || policy->confidence_threshold > 1.0f) {
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_INVALID_INPUT,
                         "Invalid camera/model class, confidence, or policy.", false);
  }

  if (inputs->confidence < policy->confidence_threshold) {
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_LOW_CONFIDENCE,
                         "AI confidence below threshold; no actuation.", false);
  }

  return make_decision(inputs->predicted_class, WEJ_DECISION_OK,
                       "Camera/AI classification accepted; no sensor override.", true);
}
