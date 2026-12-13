#include "classification_logic.h"

static bool is_valid_class(WejClass c) {
  return c == WEJ_CLASS_WET || c == WEJ_CLASS_DRY || c == WEJ_CLASS_METAL || c == WEJ_CLASS_PLASTIC;
}

WejDecisionPolicy wej_default_decision_policy(void) {
  WejDecisionPolicy p;
  p.confidence_threshold = WEJ_CONFIDENCE_THRESHOLD;
  p.high_confidence_threshold = 0.85f;

  // SAFE DEFAULTS: disagreement => UNKNOWN (no silent override).
  p.allow_camera_wet_when_sensor_dry = false;
  p.allow_camera_dry_when_sensor_wet = false;

  // SAFE DEFAULT: sensor unreliable => UNKNOWN.
  p.allow_ai_only_when_sensor_unreliable = false;

  // SAFE DEFAULT: if sensor says WET but AI says metal/plastic, do not guess.
  // This is conservative because the final project policy is not confirmed.
  p.allow_non_wet_class_when_sensor_wet = false;
  return p;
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

const char* wej_sensor_state_name(WejSensorState state) {
  switch (state) {
    case WEJ_SENSOR_DRY: return "dry";
    case WEJ_SENSOR_WET: return "wet";
    case WEJ_SENSOR_UNKNOWN: return "unknown";
    case WEJ_SENSOR_FAULT: return "fault";
    default: return "invalid";
  }
}

const char* wej_decision_status_name(WejDecisionStatus status) {
  switch (status) {
    case WEJ_DECISION_OK: return "ok";
    case WEJ_DECISION_UNKNOWN_LOW_CONFIDENCE: return "unknown_low_confidence";
    case WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT: return "unknown_sensor_disagreement";
    case WEJ_DECISION_UNKNOWN_SENSOR_UNRELIABLE: return "unknown_sensor_unreliable";
    case WEJ_DECISION_UNKNOWN_INVALID_INPUT: return "unknown_invalid_input";
    default: return "invalid_status";
  }
}

static WejDecision make_decision(WejClass route, WejDecisionStatus status, const char* reason, bool safe) {
  WejDecision d;
  d.route_class = route;
  d.status = status;
  d.reason = reason;
  d.safe_to_actuate = safe;
  return d;
}

WejDecision wej_decide(const WejInputs* in, const WejDecisionPolicy* policy) {
  if (in == nullptr || policy == nullptr) {
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_INVALID_INPUT,
                         "Null input/policy.", false);
  }

  if (!is_valid_class(in->predicted_class)) {
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_INVALID_INPUT,
                         "Invalid predicted class.", false);
  }

  if (in->confidence < policy->confidence_threshold) {
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_LOW_CONFIDENCE,
                         "AI confidence below threshold; no actuation.", false);
  }

  const bool sensor_ok = in->sensor_reliable &&
                         (in->sensor_state == WEJ_SENSOR_DRY || in->sensor_state == WEJ_SENSOR_WET);

  // Sensor unreliable/fault/unknown.
  if (!sensor_ok) {
    if (policy->allow_ai_only_when_sensor_unreliable &&
        in->confidence >= policy->high_confidence_threshold) {
      return make_decision(in->predicted_class, WEJ_DECISION_OK,
                           "Sensor unreliable but AI confidence high; AI-only allowed by policy.", true);
    }
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_UNRELIABLE,
                         "Sensor unreliable/unknown/fault; conservative policy returns UNKNOWN.", false);
  }

  // --- Sensor is reliable (DRY or WET) ---
  // Camera/sensor wet-vs-dry agreement and disagreement cases.
  if (in->predicted_class == WEJ_CLASS_WET && in->sensor_state == WEJ_SENSOR_WET) {
    return make_decision(WEJ_CLASS_WET, WEJ_DECISION_OK,
                         "Camera=WET and sensor=WET (agreement).", true);
  }

  if (in->predicted_class == WEJ_CLASS_DRY && in->sensor_state == WEJ_SENSOR_DRY) {
    return make_decision(WEJ_CLASS_DRY, WEJ_DECISION_OK,
                         "Camera=DRY and sensor=DRY (agreement).", true);
  }

  // Disagreement: camera says WET, sensor says DRY.
  if (in->predicted_class == WEJ_CLASS_WET && in->sensor_state == WEJ_SENSOR_DRY) {
    if (policy->allow_camera_wet_when_sensor_dry) {
      return make_decision(WEJ_CLASS_WET, WEJ_DECISION_OK,
                           "Camera=WET but sensor=DRY; camera allowed by policy.", true);
    }
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                         "Camera=WET but sensor=DRY; disagreement -> UNKNOWN by policy.", false);
  }

  // Disagreement: camera says DRY, sensor says WET (explicitly required case).
  if (in->predicted_class == WEJ_CLASS_DRY && in->sensor_state == WEJ_SENSOR_WET) {
    if (policy->allow_camera_dry_when_sensor_wet) {
      return make_decision(WEJ_CLASS_DRY, WEJ_DECISION_OK,
                           "Camera=DRY but sensor=WET; camera allowed by policy.", true);
    }
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                         "Camera=DRY but sensor=WET; disagreement -> UNKNOWN by policy.", false);
  }

  // Camera predicts METAL or PLASTIC.
  if (in->predicted_class == WEJ_CLASS_METAL || in->predicted_class == WEJ_CLASS_PLASTIC) {
    if (in->sensor_state == WEJ_SENSOR_WET && !policy->allow_non_wet_class_when_sensor_wet) {
      return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                           "Camera=METAL/PLASTIC but sensor=WET; conservative policy returns UNKNOWN.", false);
    }
    // Sensor dry (or wet allowed by policy) does not contradict metal/plastic routing.
    return make_decision(in->predicted_class, WEJ_DECISION_OK,
                         "Camera=METAL/PLASTIC; sensor evidence logged; routing by AI class per policy.", true);
  }

  // Fallback (should not be reachable).
  return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_INVALID_INPUT,
                       "Unhandled decision state; defaulting to UNKNOWN.", false);
}
