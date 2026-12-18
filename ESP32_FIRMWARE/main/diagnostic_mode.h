#ifndef WALL_E_JUNIOR_DIAGNOSTIC_MODE_H
#define WALL_E_JUNIOR_DIAGNOSTIC_MODE_H

#include <stdbool.h>

typedef enum {
  WEJ_DIAG_CAMERA_UART = 0,
  WEJ_DIAG_RCWL,
  WEJ_DIAG_RAINDROP,
  WEJ_DIAG_INDUCTIVE,
  WEJ_DIAG_SERVO_PAN,
  WEJ_DIAG_SERVO_TILT,
  WEJ_DIAG_OLED,
  WEJ_DIAG_PARTITION_1,
  WEJ_DIAG_PARTITION_2,
  WEJ_DIAG_PARTITION_3,
  WEJ_DIAG_PARTITION_4,
  WEJ_DIAG_PERIPHERAL_COUNT
} WejDiagnosticPeripheral;

typedef struct {
  void* context;
  // Diagnostic ops intentionally expose no servo, camera-capture, sensor-init,
  // or movement-start callback.
  bool (*hold_rover_request_low)(void* context);
  bool (*psram_available)(void* context);
  bool (*initialize_model)(void* context);
  bool (*run_classifier_selftest)(void* context);
  void (*report_peripheral_unavailable)(void* context,
                                        WejDiagnosticPeripheral peripheral);
} WejAiDiagnosticOps;

typedef struct {
  bool rover_request_low;
  bool psram_available;
  bool model_initialized;
  bool classifier_selftest_passed;
} WejAiDiagnosticStatus;

// Executes one safe diagnostic startup pass. The caller should remain in its
// diagnostic loop regardless of the returned status; this function never
// starts the normal controller or any peripheral operation.
WejAiDiagnosticStatus wej_ai_diagnostic_start(const WejAiDiagnosticOps* ops);

#endif // WALL_E_JUNIOR_DIAGNOSTIC_MODE_H
