#include "diagnostic_mode.h"

WejAiDiagnosticStatus wej_ai_diagnostic_start(const WejAiDiagnosticOps* ops) {
  WejAiDiagnosticStatus status{};
  if (!ops) return status;

  if (ops->hold_rover_request_low)
    status.rover_request_low = ops->hold_rover_request_low(ops->context);

  // Never try model setup unless the movement request was confirmed LOW and
  // PSRAM is present. The IDF boot sequence initializes configured PSRAM;
  // this callback verifies its heap before the model allocates its arena.
  if (status.rover_request_low && ops->psram_available)
    status.psram_available = ops->psram_available(ops->context);
  if (status.psram_available && ops->initialize_model)
    status.model_initialized = ops->initialize_model(ops->context);
  if (status.model_initialized && ops->run_classifier_selftest)
    status.classifier_selftest_passed = ops->run_classifier_selftest(ops->context);

  if (ops->report_peripheral_unavailable) {
    for (int i = 0; i < WEJ_DIAG_PERIPHERAL_COUNT; ++i) {
      ops->report_peripheral_unavailable(
          ops->context, static_cast<WejDiagnosticPeripheral>(i));
    }
  }
  return status;
}
