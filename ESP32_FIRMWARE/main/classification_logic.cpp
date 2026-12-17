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
  p.allow_ai_only_when_raindrop_unreliable = false;

  // SAFE DEFAULT: if raindrop says WET but AI says metal/plastic, do not guess.
  // (Project policy for wet-metal / wet-plastic is not finalized.)
  p.allow_non_wet_class_when_sensor_wet = false;

  // Inductive sensor (supplementary metal evidence). Conservative defaults.
  p.allow_camera_metal_when_inductive_no_metal = false;
  p.allow_camera_non_metal_when_inductive_detects_metal = false;
  p.allow_ai_only_when_inductive_unreliable = false;

  // Disabled by default until the sensor is installed/calibrated.
  p.inductive_sensor_enabled = false;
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

const char* wej_inductive_state_name(WejInductiveState state) {
  switch (state) {
    case WEJ_INDUCTIVE_NO_METAL: return "no_metal";
    case WEJ_INDUCTIVE_METAL_DETECTED: return "metal_detected";
    case WEJ_INDUCTIVE_UNKNOWN: return "unknown";
    case WEJ_INDUCTIVE_FAULT: return "fault";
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

static WejDecision make_decision(WejClass route, WejDecisionStatus status, const char* reason, bool safe, bool sensor_fault) {
  WejDecision d;
  d.route_class = route;
  d.status = status;
  d.reason = reason;
  d.safe_to_actuate = safe;
  d.sensor_fault = sensor_fault;
  return d;
}

static bool raindrop_is_ok(const WejInputs* in) {
  return in->sensor_reliable &&
         (in->sensor_state == WEJ_SENSOR_DRY || in->sensor_state == WEJ_SENSOR_WET);
}

static bool inductive_is_ok(const WejInputs* in) {
  return in->inductive_reliable &&
         (in->inductive_state == WEJ_INDUCTIVE_NO_METAL || in->inductive_state == WEJ_INDUCTIVE_METAL_DETECTED);
}

static bool raindrop_has_fault(const WejInputs* in) {
  return in->sensor_state == WEJ_SENSOR_FAULT;
}

static bool inductive_has_fault(const WejInputs* in) {
  return in->inductive_state == WEJ_INDUCTIVE_FAULT;
}

WejDecision wej_decide(const WejInputs* in, const WejDecisionPolicy* policy) {
  if (in == nullptr || policy == nullptr) {
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_INVALID_INPUT,
                         "Null input/policy.", false, false);
  }

  if (!is_valid_class(in->predicted_class)) {
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_INVALID_INPUT,
                         "Invalid predicted class.", false, false);
  }

  if (in->confidence < policy->confidence_threshold) {
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_LOW_CONFIDENCE,
                         "AI confidence below threshold; no actuation.", false,
                         raindrop_has_fault(in) || inductive_has_fault(in));
  }

  const bool any_sensor_fault = raindrop_has_fault(in) || (policy->inductive_sensor_enabled && inductive_has_fault(in));
  const bool rain_ok = raindrop_is_ok(in);
  const bool ind_ok = inductive_is_ok(in);

  // --- Raindrop reliability gate ---
  if (!rain_ok) {
    if (policy->allow_ai_only_when_raindrop_unreliable &&
        in->confidence >= policy->high_confidence_threshold) {
      // allowed to continue to inductive checks below
    } else {
      return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_UNRELIABLE,
                           "Raindrop sensor unreliable/unknown/fault; conservative policy returns UNKNOWN.",
                           false, any_sensor_fault);
    }
  }

  // --- Inductive reliability gate (only when enabled) ---
  if (policy->inductive_sensor_enabled && !ind_ok) {
    if (policy->allow_ai_only_when_inductive_unreliable &&
        in->confidence >= policy->high_confidence_threshold) {
      // allowed to continue
    } else {
      return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_UNRELIABLE,
                           "Inductive sensor unreliable/unknown/fault; conservative policy returns UNKNOWN.",
                           false, any_sensor_fault);
    }
  }

  // --- Wet/Dry camera predictions: raindrop is supporting evidence ---
  if (in->predicted_class == WEJ_CLASS_WET) {
    if (rain_ok && in->sensor_state == WEJ_SENSOR_WET) {
      // agreement on wetness; also check inductive is not contradicting as metal
      if (policy->inductive_sensor_enabled && ind_ok &&
          in->inductive_state == WEJ_INDUCTIVE_METAL_DETECTED &&
          !policy->allow_camera_non_metal_when_inductive_detects_metal) {
        return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                             "Camera=WET, raindrop=WET, but inductive detects metal; disagreement -> UNKNOWN.",
                             false, any_sensor_fault);
      }
      return make_decision(WEJ_CLASS_WET, WEJ_DECISION_OK,
                           "Camera=WET and raindrop=WET (agreement).", true, any_sensor_fault);
    }
    if (rain_ok && in->sensor_state == WEJ_SENSOR_DRY) {
      if (policy->allow_camera_wet_when_sensor_dry) {
        // camera allowed through; still respect inductive disagreement policy
        if (policy->inductive_sensor_enabled && ind_ok &&
            in->inductive_state == WEJ_INDUCTIVE_METAL_DETECTED &&
            !policy->allow_camera_non_metal_when_inductive_detects_metal) {
          return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                               "Camera=WET allowed despite dry sensor, but inductive detects metal; UNKNOWN.",
                               false, any_sensor_fault);
        }
        return make_decision(WEJ_CLASS_WET, WEJ_DECISION_OK,
                             "Camera=WET but raindrop=DRY; camera allowed by policy.", true, any_sensor_fault);
      }
      return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                           "Camera=WET but raindrop=DRY; disagreement -> UNKNOWN by policy.",
                           false, any_sensor_fault);
    }
    // raindrop not ok but was allowed through by ai-only policy above
    if (policy->inductive_sensor_enabled && ind_ok &&
        in->inductive_state == WEJ_INDUCTIVE_METAL_DETECTED &&
        !policy->allow_camera_non_metal_when_inductive_detects_metal) {
      return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                           "Camera=WET (raindrop unreliable, AI-only allowed) but inductive detects metal; UNKNOWN.",
                           false, any_sensor_fault);
    }
    return make_decision(WEJ_CLASS_WET, WEJ_DECISION_OK,
                         "Camera=WET; raindrop unreliable but AI-only allowed by policy.", true, any_sensor_fault);
  }

  if (in->predicted_class == WEJ_CLASS_DRY) {
    if (rain_ok && in->sensor_state == WEJ_SENSOR_DRY) {
      if (policy->inductive_sensor_enabled && ind_ok &&
          in->inductive_state == WEJ_INDUCTIVE_METAL_DETECTED &&
          !policy->allow_camera_non_metal_when_inductive_detects_metal) {
        return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                             "Camera=DRY, raindrop=DRY, but inductive detects metal; disagreement -> UNKNOWN.",
                             false, any_sensor_fault);
      }
      return make_decision(WEJ_CLASS_DRY, WEJ_DECISION_OK,
                           "Camera=DRY and raindrop=DRY (agreement).", true, any_sensor_fault);
    }
    if (rain_ok && in->sensor_state == WEJ_SENSOR_WET) {
      if (policy->allow_camera_dry_when_sensor_wet) {
        if (policy->inductive_sensor_enabled && ind_ok &&
            in->inductive_state == WEJ_INDUCTIVE_METAL_DETECTED &&
            !policy->allow_camera_non_metal_when_inductive_detects_metal) {
          return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                               "Camera=DRY allowed despite wet sensor, but inductive detects metal; UNKNOWN.",
                               false, any_sensor_fault);
        }
        return make_decision(WEJ_CLASS_DRY, WEJ_DECISION_OK,
                             "Camera=DRY but raindrop=WET; camera allowed by policy.", true, any_sensor_fault);
      }
      return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                           "Camera=DRY but raindrop=WET; disagreement -> UNKNOWN by policy.",
                           false, any_sensor_fault);
    }
    // raindrop not ok but allowed through
    if (policy->inductive_sensor_enabled && ind_ok &&
        in->inductive_state == WEJ_INDUCTIVE_METAL_DETECTED &&
        !policy->allow_camera_non_metal_when_inductive_detects_metal) {
      return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                           "Camera=DRY (raindrop unreliable, AI-only allowed) but inductive detects metal; UNKNOWN.",
                           false, any_sensor_fault);
    }
    return make_decision(WEJ_CLASS_DRY, WEJ_DECISION_OK,
                         "Camera=DRY; raindrop unreliable but AI-only allowed by policy.", true, any_sensor_fault);
  }

  // --- Camera predicts METAL ---
  if (in->predicted_class == WEJ_CLASS_METAL) {
    // Inductive evidence check (supplementary metal evidence)
    if (policy->inductive_sensor_enabled && ind_ok) {
      if (in->inductive_state == WEJ_INDUCTIVE_NO_METAL &&
          !policy->allow_camera_metal_when_inductive_no_metal) {
        return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                             "Camera=METAL but inductive sensor detects NO metal; disagreement -> UNKNOWN.",
                             false, any_sensor_fault);
      }
      // inductive agrees (metal detected) -> continue
    }

    // Raindrop wetness check (conservative: wet-metal policy not finalized)
    if (rain_ok && in->sensor_state == WEJ_SENSOR_WET && !policy->allow_non_wet_class_when_sensor_wet) {
      return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                           "Camera=METAL but raindrop=WET; conservative policy returns UNKNOWN (wet-metal rule not finalized).",
                           false, any_sensor_fault);
    }

    return make_decision(WEJ_CLASS_METAL, WEJ_DECISION_OK,
                         "Camera=METAL; sensors consistent or allowed by policy.", true, any_sensor_fault);
  }

  // --- Camera predicts PLASTIC ---
  if (in->predicted_class == WEJ_CLASS_PLASTIC) {
    // Inductive should not detect metal for plastic
    if (policy->inductive_sensor_enabled && ind_ok) {
      if (in->inductive_state == WEJ_INDUCTIVE_METAL_DETECTED &&
          !policy->allow_camera_non_metal_when_inductive_detects_metal) {
        return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                             "Camera=PLASTIC but inductive sensor detects METAL; disagreement -> UNKNOWN.",
                             false, any_sensor_fault);
      }
    }

    if (rain_ok && in->sensor_state == WEJ_SENSOR_WET && !policy->allow_non_wet_class_when_sensor_wet) {
      return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                           "Camera=PLASTIC but raindrop=WET; conservative policy returns UNKNOWN (wet-plastic rule not finalized).",
                           false, any_sensor_fault);
    }

    return make_decision(WEJ_CLASS_PLASTIC, WEJ_DECISION_OK,
                         "Camera=PLASTIC; sensors consistent or allowed by policy.", true, any_sensor_fault);
  }

  return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_INVALID_INPUT,
                       "Unhandled decision state; defaulting to UNKNOWN.", false, any_sensor_fault);
}
