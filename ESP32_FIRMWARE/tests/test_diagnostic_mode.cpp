#include <cassert>
#include <cstdio>
#include "../config/board_config.h"
#include "../config/sensor_config.h"
#include "../../CAMERA_LINK_PROTOCOL/wifi_config.h"
#include "../main/diagnostic_mode.h"

static_assert(WEJ_AI_DIAGNOSTIC_MODE == 0 && WEJ_SAFE_PERIPHERAL_INIT_MODE == 1,
              "safe peripheral initialization replaces AI-only startup by default");
static_assert(WEJ_DEBUG_NO_ACTUATION == 1 && WEJ_ENABLE_ACTUATION == 0,
              "peripheral initialization must retain disabled actuation gates");
static_assert(WEJ_WIFI_TCP_PORT == 3333 && WEJ_WIFI_CHANNEL > 0,
              "both boards must share the same direct SoftAP/TCP settings");
static_assert(WEJ_ULTRASONIC_MEASUREMENTS_ENABLED == 0,
              "HC-SR04 trigger pulses/readings stay locked pending electrical verification");

struct Fake {
  bool request_low_ok = true;
  bool psram_ok = true;
  bool model_ok = true;
  bool selftest_ok = true;
  int request_low_calls = 0;
  int psram_calls = 0;
  int model_calls = 0;
  int selftest_calls = 0;
  unsigned reports[WEJ_DIAG_PERIPHERAL_COUNT] = {};
  int report_count = 0;
  int sequence[32] = {};
  int sequence_count = 0;
  int high_writes = 0;
  int servo_calls = 0;
  int motor_starts = 0;
};
static Fake* g_fake;

static void mark(int event) {
  g_fake->sequence[g_fake->sequence_count++] = event;
}
static bool hold_low(void*) {
  mark(1);
  ++g_fake->request_low_calls;
  return g_fake->request_low_ok;
}
static bool psram_available(void*) {
  mark(2);
  ++g_fake->psram_calls;
  return g_fake->psram_ok;
}
static bool initialize_model(void*) {
  mark(3);
  ++g_fake->model_calls;
  return g_fake->model_ok;
}
static bool selftest(void*) {
  mark(4);
  ++g_fake->selftest_calls;
  return g_fake->selftest_ok;
}
static void report_unavailable(void*, WejDiagnosticPeripheral peripheral) {
  const unsigned index = static_cast<unsigned>(peripheral);
  assert(index < WEJ_DIAG_PERIPHERAL_COUNT);
  mark(5);
  ++g_fake->reports[index];
  ++g_fake->report_count;
}
static WejAiDiagnosticOps operations() {
  return {nullptr, hold_low, psram_available, initialize_model, selftest,
          report_unavailable};
}

static void test_ai_diagnostic_initializes_model_only_after_low_and_psram() {
  Fake fake; g_fake = &fake;
  const WejAiDiagnosticOps ops = operations();
  const WejAiDiagnosticStatus status = wej_ai_diagnostic_start(&ops);
  assert(status.rover_request_low && status.psram_available &&
         status.model_initialized && status.classifier_selftest_passed);
  assert(fake.request_low_calls == 1 && fake.psram_calls == 1 &&
         fake.model_calls == 1 && fake.selftest_calls == 1);
  assert(fake.report_count == WEJ_DIAG_PERIPHERAL_COUNT);
  assert(fake.sequence_count == 4 + WEJ_DIAG_PERIPHERAL_COUNT);
  assert(fake.sequence[0] == 1 && fake.sequence[1] == 2 &&
         fake.sequence[2] == 3 && fake.sequence[3] == 4);
  for (unsigned i = 0; i < WEJ_DIAG_PERIPHERAL_COUNT; ++i) {
    assert(fake.reports[i] == 1);
    assert(fake.sequence[4 + i] == 5);
  }
  // There are deliberately no high-output, servo, or motor operations in the
  // diagnostic callback contract.
  assert(fake.high_writes == 0 && fake.servo_calls == 0 && fake.motor_starts == 0);
}

static void test_failed_low_prevents_psram_or_model_start() {
  Fake fake; fake.request_low_ok = false; g_fake = &fake;
  const WejAiDiagnosticOps ops = operations();
  const WejAiDiagnosticStatus status = wej_ai_diagnostic_start(&ops);
  assert(!status.rover_request_low && !status.psram_available &&
         !status.model_initialized && !status.classifier_selftest_passed);
  assert(fake.request_low_calls == 1 && fake.psram_calls == 0 &&
         fake.model_calls == 0 && fake.selftest_calls == 0);
  assert(fake.report_count == WEJ_DIAG_PERIPHERAL_COUNT);
}

static void test_missing_psram_skips_model_and_selftest() {
  Fake fake; fake.psram_ok = false; g_fake = &fake;
  const WejAiDiagnosticOps ops = operations();
  const WejAiDiagnosticStatus status = wej_ai_diagnostic_start(&ops);
  assert(status.rover_request_low && !status.psram_available &&
         !status.model_initialized && !status.classifier_selftest_passed);
  assert(fake.request_low_calls == 1 && fake.psram_calls == 1 &&
         fake.model_calls == 0 && fake.selftest_calls == 0);
}

static void test_model_failure_skips_classifier_selftest() {
  Fake fake; fake.model_ok = false; g_fake = &fake;
  const WejAiDiagnosticOps ops = operations();
  const WejAiDiagnosticStatus status = wej_ai_diagnostic_start(&ops);
  assert(status.rover_request_low && status.psram_available &&
         !status.model_initialized && !status.classifier_selftest_passed);
  assert(fake.model_calls == 1 && fake.selftest_calls == 0);
}

int main() {
  test_ai_diagnostic_initializes_model_only_after_low_and_psram();
  test_failed_low_prevents_psram_or_model_start();
  test_missing_psram_skips_model_and_selftest();
  test_model_failure_skips_classifier_selftest();
  std::puts("ALL AI DIAGNOSTIC MODE TESTS PASSED (4 cases)");
}
