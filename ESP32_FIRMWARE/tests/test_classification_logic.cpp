#include <cassert>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include "../main/classification_logic.h"

static WejInputs input(WejClass cls, float confidence) {
  return {cls, confidence};
}

static void test_all_four_model_classes_are_accepted_ai_only() {
  const WejClass classes[] = {
      WEJ_CLASS_WET, WEJ_CLASS_DRY, WEJ_CLASS_METAL, WEJ_CLASS_PLASTIC};
  const WejDecisionPolicy policy = wej_default_decision_policy();
  for (WejClass cls : classes) {
    const WejInputs in = input(cls, 0.95f);
    const WejDecision decision = wej_decide(&in, &policy);
    assert(decision.status == WEJ_DECISION_OK);
    assert(decision.route_class == cls);
    assert(decision.safe_to_actuate);
  }
}

static void test_ai_result_is_not_overridden_by_external_sensor_data() {
  // The decision input is intentionally only model class + confidence. There
  // is no moisture, inductive, or RCWL field that could override the result.
  const WejDecisionPolicy policy = wej_default_decision_policy();
  const WejInputs wet = input(WEJ_CLASS_WET, 0.99f);
  const WejInputs dry = input(WEJ_CLASS_DRY, 0.99f);
  const WejInputs metal = input(WEJ_CLASS_METAL, 0.99f);
  const WejInputs plastic = input(WEJ_CLASS_PLASTIC, 0.99f);
  assert(wej_decide(&wet, &policy).route_class == WEJ_CLASS_WET);
  assert(wej_decide(&dry, &policy).route_class == WEJ_CLASS_DRY);
  assert(wej_decide(&metal, &policy).route_class == WEJ_CLASS_METAL);
  assert(wej_decide(&plastic, &policy).route_class == WEJ_CLASS_PLASTIC);
}

static void test_low_confidence_is_unknown_and_not_safe_to_actuate() {
  const WejInputs in = input(WEJ_CLASS_PLASTIC, 0.59f);
  const WejDecisionPolicy policy = wej_default_decision_policy();
  const WejDecision decision = wej_decide(&in, &policy);
  assert(decision.route_class == WEJ_CLASS_UNKNOWN);
  assert(decision.status == WEJ_DECISION_UNKNOWN_LOW_CONFIDENCE);
  assert(!decision.safe_to_actuate);
}

static void test_confidence_threshold_is_inclusive() {
  const WejInputs in = input(WEJ_CLASS_METAL, WEJ_CONFIDENCE_THRESHOLD);
  const WejDecisionPolicy policy = wej_default_decision_policy();
  const WejDecision decision = wej_decide(&in, &policy);
  assert(decision.status == WEJ_DECISION_OK);
  assert(decision.route_class == WEJ_CLASS_METAL);
}

static void test_invalid_classes_and_confidence_fail_closed() {
  const WejDecisionPolicy policy = wej_default_decision_policy();
  const WejInputs bad_class = input(static_cast<WejClass>(4), 0.99f);
  const WejInputs nan_confidence = input(WEJ_CLASS_WET, NAN);
  const WejInputs negative_confidence = input(WEJ_CLASS_DRY, -0.01f);
  const WejInputs excessive_confidence = input(WEJ_CLASS_PLASTIC, 1.01f);
  for (const WejInputs* bad : {&bad_class, &nan_confidence, &negative_confidence,
                               &excessive_confidence}) {
    const WejDecision decision = wej_decide(bad, &policy);
    assert(decision.route_class == WEJ_CLASS_UNKNOWN);
    assert(decision.status == WEJ_DECISION_UNKNOWN_INVALID_INPUT);
    assert(!decision.safe_to_actuate);
  }
}

static void test_null_input_or_policy_fails_closed() {
  const WejInputs in = input(WEJ_CLASS_WET, 0.99f);
  const WejDecisionPolicy policy = wej_default_decision_policy();
  assert(wej_decide(nullptr, &policy).status == WEJ_DECISION_UNKNOWN_INVALID_INPUT);
  assert(wej_decide(&in, nullptr).status == WEJ_DECISION_UNKNOWN_INVALID_INPUT);
}

static void test_invalid_policy_fails_closed() {
  const WejInputs in = input(WEJ_CLASS_METAL, 0.99f);
  WejDecisionPolicy policy = wej_default_decision_policy();
  policy.confidence_threshold = 1.5f;
  const WejDecision decision = wej_decide(&in, &policy);
  assert(decision.route_class == WEJ_CLASS_UNKNOWN);
  assert(decision.status == WEJ_DECISION_UNKNOWN_INVALID_INPUT);
}

int main() {
  test_all_four_model_classes_are_accepted_ai_only();
  test_ai_result_is_not_overridden_by_external_sensor_data();
  test_low_confidence_is_unknown_and_not_safe_to_actuate();
  test_confidence_threshold_is_inclusive();
  test_invalid_classes_and_confidence_fail_closed();
  test_null_input_or_policy_fails_closed();
  test_invalid_policy_fails_closed();
  std::puts("ALL AI-ONLY CLASSIFICATION LOGIC TESTS PASSED (7 cases)");
}
