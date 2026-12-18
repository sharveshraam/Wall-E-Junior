#include "classification_logic.h"

#include <cmath>

static bool is_valid_class(WejClass c) {
  return c == WEJ_CLASS_WET || c == WEJ_CLASS_DRY || c == WEJ_CLASS_METAL || c == WEJ_CLASS_PLASTIC;
}

WejDecisionPolicy wej_default_decision_policy(void) {
  WejDecisionPolicy p;
  p.confidence_threshold = WEJ_CONFIDENCE_THRESHOLD;
  p.high_confidence_threshold = 0.85f;

  // Approved policy: reliable raindrop data overrides only Wet/Dry moisture
  // decisions. It has no effect on Metal or Plastic.
  p.raindrop_overrides_moisture_class = true;
  p.allow_camera_wet_when_sensor_dry = false;
  p.allow_camera_dry_when_sensor_wet = false;

  // SAFE DEFAULT: sensor unreliable => UNKNOWN.
  p.allow_ai_only_when_raindrop_unreliable = false;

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
  if (!is_valid_class(in->predicted_class) || !std::isfinite(in->confidence) ||
      in->confidence < 0.0f || in->confidence > 1.0f) {
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_INVALID_INPUT,
                         "Invalid predicted class/confidence.", false, false);
  }
  const bool any_sensor_fault = raindrop_has_fault(in) ||
      (policy->inductive_sensor_enabled && inductive_has_fault(in));
  if (in->confidence < policy->confidence_threshold) {
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_LOW_CONFIDENCE,
                         "AI confidence below threshold; no actuation.", false,
                         any_sensor_fault);
  }

  const bool moisture_class = in->predicted_class == WEJ_CLASS_WET ||
                              in->predicted_class == WEJ_CLASS_DRY;
  const bool rain_ok = raindrop_is_ok(in);
  const bool ind_ok = inductive_is_ok(in);

  // The moisture instrument is relevant only to Wet/Dry. In particular, a wet
  // raindrop plate must never downgrade Metal or Plastic to UNKNOWN.
  WejClass decision_class = in->predicted_class;
  if (moisture_class) {
    if (!rain_ok) {
      if (!(policy->allow_ai_only_when_raindrop_unreliable &&
            in->confidence >= policy->high_confidence_threshold)) {
        return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_UNRELIABLE,
                             "Raindrop unavailable/unreliable for a moisture decision.",
                             false, any_sensor_fault);
      }
    } else {
      const WejClass sensor_class = in->sensor_state == WEJ_SENSOR_WET
                                        ? WEJ_CLASS_WET : WEJ_CLASS_DRY;
      if (policy->raindrop_overrides_moisture_class) {
        decision_class = sensor_class;
      } else if (sensor_class != in->predicted_class) {
        const bool permitted =
            (in->predicted_class == WEJ_CLASS_WET && policy->allow_camera_wet_when_sensor_dry) ||
            (in->predicted_class == WEJ_CLASS_DRY && policy->allow_camera_dry_when_sensor_wet);
        if (!permitted) {
          return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                               "Camera and raindrop disagree; policy denies camera override.",
                               false, any_sensor_fault);
        }
      }
    }
  }

  // Inductive metal sensing is optional and only gates material decisions when
  // explicitly enabled. Its unavailable/default state never fabricates a reading.
  const bool inductive_relevant = policy->inductive_sensor_enabled &&
      (decision_class == WEJ_CLASS_METAL || decision_class == WEJ_CLASS_PLASTIC ||
       in->predicted_class == WEJ_CLASS_METAL || in->predicted_class == WEJ_CLASS_PLASTIC);
  if (inductive_relevant && !ind_ok &&
      !(policy->allow_ai_only_when_inductive_unreliable &&
        in->confidence >= policy->high_confidence_threshold)) {
    return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_UNRELIABLE,
                         "Inductive sensor unavailable for an enabled material check.",
                         false, any_sensor_fault);
  }
  if (inductive_relevant && ind_ok) {
    if ((decision_class == WEJ_CLASS_METAL &&
         in->inductive_state == WEJ_INDUCTIVE_NO_METAL &&
         !policy->allow_camera_metal_when_inductive_no_metal) ||
        (decision_class != WEJ_CLASS_METAL &&
         in->inductive_state == WEJ_INDUCTIVE_METAL_DETECTED &&
         !policy->allow_camera_non_metal_when_inductive_detects_metal)) {
      return make_decision(WEJ_CLASS_UNKNOWN, WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT,
                           "Camera/model and enabled inductive metal evidence disagree.",
                           false, any_sensor_fault);
    }
  }

  const bool overrode = decision_class != in->predicted_class;
  return make_decision(decision_class, WEJ_DECISION_OK,
                       overrode ? "Reliable raindrop state overrode Wet/Dry model class."
                                : "Decision accepted; moisture does not affect Metal/Plastic.",
                       true, any_sensor_fault);
}
