#ifndef WALL_E_JUNIOR_CLASSIFICATION_LOGIC_H
#define WALL_E_JUNIOR_CLASSIFICATION_LOGIC_H

#include <stdint.h>
#include <stdbool.h>

#include "../config/model_config.h"

// ---------------------------------------------------------------------------
// Wall-E Junior decision layer
// ---------------------------------------------------------------------------
// This module combines INDEPENDENT inputs:
//   1) Camera/AI visual prediction + confidence (all 4 classes: wet/dry/metal/plastic)
//   2) Raindrop sensor wetness state + reliability
//
// It produces a routing decision.
//
// NON-NEGOTIABLE RULES:
// - Do NOT make the raindrop sensor the sole wet/dry decider.
// - Do NOT hardcode arbitrary priority rules for camera/sensor disagreement.
// - Disagreements are handled by configurable policy and may produce UNKNOWN.
// - UNKNOWN / low-confidence / unreliable cases must NOT actuate sorting.
// ---------------------------------------------------------------------------

typedef enum {
  WEJ_CLASS_WET = 0,
  WEJ_CLASS_DRY = 1,
  WEJ_CLASS_METAL = 2,
  WEJ_CLASS_PLASTIC = 3,
  WEJ_CLASS_UNKNOWN = 255
} WejClass;

typedef enum {
  WEJ_SENSOR_DRY = 0,
  WEJ_SENSOR_WET = 1,
  WEJ_SENSOR_UNKNOWN = 2,
  WEJ_SENSOR_FAULT = 3
} WejSensorState;

typedef enum {
  WEJ_DECISION_OK = 0,
  WEJ_DECISION_UNKNOWN_LOW_CONFIDENCE = 1,
  WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT = 2,
  WEJ_DECISION_UNKNOWN_SENSOR_UNRELIABLE = 3,
  WEJ_DECISION_UNKNOWN_INVALID_INPUT = 4
} WejDecisionStatus;

typedef struct {
  // AI visual prediction (independent of sensor)
  WejClass predicted_class;
  float confidence;
  float class_probs[WEJ_MODEL_NUM_CLASSES];

  // Raindrop sensor evidence (independent of camera)
  WejSensorState sensor_state;
  bool sensor_reliable;
  int sensor_raw;          // raw ADC / reading for diagnostics
  float sensor_value_norm; // optional normalized value (0..1) for diagnostics
} WejInputs;

typedef struct {
  WejClass route_class;      // final route or WEJ_CLASS_UNKNOWN
  WejDecisionStatus status;
  const char* reason;        // static string for logging
  bool safe_to_actuate;      // false for UNKNOWN / faults / disagreements
} WejDecision;

// Configurable policy. Defaults are CONSERVATIVE (prefer UNKNOWN on conflict).
typedef struct {
  float confidence_threshold;            // below => UNKNOWN
  float high_confidence_threshold;       // used when sensor is unreliable

  // Disagreement policies (camera vs sensor) for wet/dry predictions.
  // true  => allow camera prediction through on disagreement (NOT recommended)
  // false => return UNKNOWN on disagreement (safe default)
  bool allow_camera_wet_when_sensor_dry;
  bool allow_camera_dry_when_sensor_wet;

  // When sensor is UNKNOWN/FAULT:
  // true  => allow AI-only decision if confidence >= high_confidence_threshold
  // false => UNKNOWN (safest)
  bool allow_ai_only_when_sensor_unreliable;

  // For metal/plastic predictions, sensor wetness does not define the class.
  // If sensor indicates WET while AI predicts metal/plastic, this flag
  // controls whether to route to AI class anyway or return UNKNOWN.
  // Default false = UNKNOWN (conservative, because policy is not confirmed).
  bool allow_non_wet_class_when_sensor_wet;
} WejDecisionPolicy;

WejDecisionPolicy wej_default_decision_policy(void);
WejDecision wej_decide(const WejInputs* inputs, const WejDecisionPolicy* policy);
const char* wej_class_name(WejClass cls);
const char* wej_sensor_state_name(WejSensorState state);
const char* wej_decision_status_name(WejDecisionStatus status);

#endif  // WALL_E_JUNIOR_CLASSIFICATION_LOGIC_H
