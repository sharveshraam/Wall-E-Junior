#include <cassert>
#include <cstdio>

#include "../main/classification_logic.h"

static WejInputs make_inputs() {
  WejInputs in;
  in.predicted_class = WEJ_CLASS_DRY;
  in.confidence = 0.95f;
  for (int i = 0; i < WEJ_MODEL_NUM_CLASSES; ++i) in.class_probs[i] = 0.0f;
  in.class_probs[WEJ_CLASS_DRY] = 0.95f;

  in.sensor_state = WEJ_SENSOR_DRY;
  in.sensor_reliable = true;
  in.sensor_raw = 3000;
  in.sensor_value_norm = 0.9f;

  // Inductive sensor: disabled by default policy, but keep values sane.
  in.inductive_state = WEJ_INDUCTIVE_UNKNOWN;
  in.inductive_reliable = false;
  in.inductive_raw = 0;
  return in;
}

static void test_agreement_wet() {
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_WET;
  in.confidence = 0.92f;
  in.class_probs[WEJ_CLASS_WET] = 0.92f;
  in.sensor_state = WEJ_SENSOR_WET;
  WejDecisionPolicy p = wej_default_decision_policy();
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_WET);
  assert(d.status == WEJ_DECISION_OK);
  assert(d.safe_to_actuate == true);
}

static void test_agreement_dry() {
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_DRY;
  in.sensor_state = WEJ_SENSOR_DRY;
  WejDecisionPolicy p = wej_default_decision_policy();
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_DRY);
  assert(d.status == WEJ_DECISION_OK);
}

static void test_disagreement_camera_dry_sensor_wet_defaults_to_unknown() {
  // Explicit case from requirements.
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_DRY;
  in.confidence = 0.90f;
  in.sensor_state = WEJ_SENSOR_WET;
  in.sensor_reliable = true;
  WejDecisionPolicy p = wej_default_decision_policy();
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_UNKNOWN);
  assert(d.status == WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT);
  assert(d.safe_to_actuate == false);
}

static void test_disagreement_camera_wet_sensor_dry_defaults_to_unknown() {
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_WET;
  in.confidence = 0.90f;
  in.sensor_state = WEJ_SENSOR_DRY;
  in.sensor_reliable = true;
  WejDecisionPolicy p = wej_default_decision_policy();
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_UNKNOWN);
  assert(d.status == WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT);
}

static void test_disagreement_can_be_allowed_by_policy() {
  // Policy is configurable (not hardcoded) — but default is safe.
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_DRY;
  in.confidence = 0.90f;
  in.sensor_state = WEJ_SENSOR_WET;
  WejDecisionPolicy p = wej_default_decision_policy();
  p.allow_camera_dry_when_sensor_wet = true;
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_DRY);
  assert(d.status == WEJ_DECISION_OK);
  assert(d.safe_to_actuate == true);
}

static void test_low_confidence_is_unknown() {
  WejInputs in = make_inputs();
  in.confidence = 0.40f;
  WejDecisionPolicy p = wej_default_decision_policy();
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_UNKNOWN);
  assert(d.status == WEJ_DECISION_UNKNOWN_LOW_CONFIDENCE);
  assert(d.safe_to_actuate == false);
}

static void test_sensor_fault_defaults_to_unknown() {
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_METAL;
  in.confidence = 0.99f;
  in.sensor_state = WEJ_SENSOR_FAULT;
  in.sensor_reliable = false;
  WejDecisionPolicy p = wej_default_decision_policy();
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_UNKNOWN);
  assert(d.status == WEJ_DECISION_UNKNOWN_SENSOR_UNRELIABLE);
  assert(d.sensor_fault == true);
}

static void test_sensor_unreliable_can_allow_ai_only_by_policy() {
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_PLASTIC;
  in.confidence = 0.96f;
  in.sensor_state = WEJ_SENSOR_UNKNOWN;
  in.sensor_reliable = false;
  WejDecisionPolicy p = wej_default_decision_policy();
  p.allow_ai_only_when_raindrop_unreliable = true;
  p.high_confidence_threshold = 0.90f;
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_PLASTIC);
  assert(d.status == WEJ_DECISION_OK);
}

static void test_metal_with_dry_sensor_routes_to_metal() {
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_METAL;
  in.confidence = 0.92f;
  in.sensor_state = WEJ_SENSOR_DRY;
  WejDecisionPolicy p = wej_default_decision_policy();
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_METAL);
  assert(d.status == WEJ_DECISION_OK);
}

static void test_plastic_with_wet_sensor_defaults_to_unknown() {
  // Conservative default because policy not confirmed.
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_PLASTIC;
  in.confidence = 0.92f;
  in.sensor_state = WEJ_SENSOR_WET;
  WejDecisionPolicy p = wej_default_decision_policy();
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_UNKNOWN);
  assert(d.status == WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT);
}

static void test_plastic_with_wet_sensor_allowed_by_policy() {
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_PLASTIC;
  in.confidence = 0.92f;
  in.sensor_state = WEJ_SENSOR_WET;
  WejDecisionPolicy p = wej_default_decision_policy();
  p.allow_non_wet_class_when_sensor_wet = true;
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_PLASTIC);
  assert(d.status == WEJ_DECISION_OK);
}

// ---- Inductive sensor tests ----

static void test_inductive_agrees_with_metal() {
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_METAL;
  in.confidence = 0.95f;
  in.sensor_state = WEJ_SENSOR_DRY;
  in.inductive_state = WEJ_INDUCTIVE_METAL_DETECTED;
  in.inductive_reliable = true;
  WejDecisionPolicy p = wej_default_decision_policy();
  p.inductive_sensor_enabled = true;
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_METAL);
  assert(d.status == WEJ_DECISION_OK);
}

static void test_camera_metal_but_inductive_no_metal_defaults_unknown() {
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_METAL;
  in.confidence = 0.95f;
  in.sensor_state = WEJ_SENSOR_DRY;
  in.inductive_state = WEJ_INDUCTIVE_NO_METAL;
  in.inductive_reliable = true;
  WejDecisionPolicy p = wej_default_decision_policy();
  p.inductive_sensor_enabled = true;
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_UNKNOWN);
  assert(d.status == WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT);
}

static void test_camera_plastic_but_inductive_detects_metal_defaults_unknown() {
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_PLASTIC;
  in.confidence = 0.95f;
  in.sensor_state = WEJ_SENSOR_DRY;
  in.inductive_state = WEJ_INDUCTIVE_METAL_DETECTED;
  in.inductive_reliable = true;
  WejDecisionPolicy p = wej_default_decision_policy();
  p.inductive_sensor_enabled = true;
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_UNKNOWN);
  assert(d.status == WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT);
}

static void test_inductive_disagreement_allowed_by_policy() {
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_METAL;
  in.confidence = 0.95f;
  in.sensor_state = WEJ_SENSOR_DRY;
  in.inductive_state = WEJ_INDUCTIVE_NO_METAL;
  in.inductive_reliable = true;
  WejDecisionPolicy p = wej_default_decision_policy();
  p.inductive_sensor_enabled = true;
  p.allow_camera_metal_when_inductive_no_metal = true;
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_METAL);
  assert(d.status == WEJ_DECISION_OK);
}

static void test_inductive_fault_defaults_to_unknown_when_enabled() {
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_DRY;
  in.confidence = 0.95f;
  in.sensor_state = WEJ_SENSOR_DRY;
  in.inductive_state = WEJ_INDUCTIVE_FAULT;
  in.inductive_reliable = false;
  WejDecisionPolicy p = wej_default_decision_policy();
  p.inductive_sensor_enabled = true;
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_UNKNOWN);
  assert(d.status == WEJ_DECISION_UNKNOWN_SENSOR_UNRELIABLE);
  assert(d.sensor_fault == true);
}

static void test_inductive_fault_ignored_when_disabled() {
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_DRY;
  in.confidence = 0.95f;
  in.sensor_state = WEJ_SENSOR_DRY;
  in.inductive_state = WEJ_INDUCTIVE_FAULT;
  in.inductive_reliable = false;
  WejDecisionPolicy p = wej_default_decision_policy();
  p.inductive_sensor_enabled = false; // not installed yet
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_DRY);
  assert(d.status == WEJ_DECISION_OK);
}

static void test_metal_with_wet_sensor_and_inductive_metal_still_unknown_by_default() {
  // wet-metal policy not finalized -> conservative UNKNOWN even if inductive confirms metal
  WejInputs in = make_inputs();
  in.predicted_class = WEJ_CLASS_METAL;
  in.confidence = 0.95f;
  in.sensor_state = WEJ_SENSOR_WET;
  in.sensor_reliable = true;
  in.inductive_state = WEJ_INDUCTIVE_METAL_DETECTED;
  in.inductive_reliable = true;
  WejDecisionPolicy p = wej_default_decision_policy();
  p.inductive_sensor_enabled = true;
  WejDecision d = wej_decide(&in, &p);
  assert(d.route_class == WEJ_CLASS_UNKNOWN);
  assert(d.status == WEJ_DECISION_UNKNOWN_SENSOR_DISAGREEMENT);
}

int main() {
  test_agreement_wet();
  test_agreement_dry();
  test_disagreement_camera_dry_sensor_wet_defaults_to_unknown();
  test_disagreement_camera_wet_sensor_dry_defaults_to_unknown();
  test_disagreement_can_be_allowed_by_policy();
  test_low_confidence_is_unknown();
  test_sensor_fault_defaults_to_unknown();
  test_sensor_unreliable_can_allow_ai_only_by_policy();
  test_metal_with_dry_sensor_routes_to_metal();
  test_plastic_with_wet_sensor_defaults_to_unknown();
  test_plastic_with_wet_sensor_allowed_by_policy();

  test_inductive_agrees_with_metal();
  test_camera_metal_but_inductive_no_metal_defaults_unknown();
  test_camera_plastic_but_inductive_detects_metal_defaults_unknown();
  test_inductive_disagreement_allowed_by_policy();
  test_inductive_fault_defaults_to_unknown_when_enabled();
  test_inductive_fault_ignored_when_disabled();
  test_metal_with_wet_sensor_and_inductive_metal_still_unknown_by_default();

  std::printf("ALL CLASSIFICATION LOGIC TESTS PASSED (%d cases)\n", 18);
  return 0;
}
