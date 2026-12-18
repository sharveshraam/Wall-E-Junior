#ifndef WALL_E_JUNIOR_MASTER_CONTROLLER_H
#define WALL_E_JUNIOR_MASTER_CONTROLLER_H

#include <stdbool.h>
#include <stdint.h>
#include "classification_logic.h"
#include "ultrasonic_controller.h"
#include "trigger_controller.h"

typedef enum {
  WEJ_ROUTE_WET_ORGANIC = 0,
  WEJ_ROUTE_DRY_PLASTIC = 1,
  WEJ_ROUTE_METAL = 2,
  WEJ_ROUTE_PAPER_OTHER = 3,
  WEJ_ROUTE_INVALID = 255
} WejDestination;

typedef enum {
  WEJ_CLASSIFY_OK = 0,
  WEJ_CLASSIFY_CAMERA_COMMUNICATION,
  WEJ_CLASSIFY_CAPTURE_FAILED,
  WEJ_CLASSIFY_INVALID_IMAGE,
  WEJ_CLASSIFY_INFERENCE_FAILED,
  WEJ_CLASSIFY_MODEL_UNAVAILABLE,
  WEJ_CLASSIFY_MALFORMED_RESULT
} WejClassificationStatus;

typedef enum {
  WEJ_SERVO_PAN = 0,
  WEJ_SERVO_TILT = 1
} WejServoAxis;

typedef enum {
  WEJ_MASTER_STARTUP = 0,
  WEJ_MASTER_STANDBY,
  WEJ_MASTER_SETTLING_OBJECT,
  WEJ_MASTER_CLASSIFYING,
  WEJ_MASTER_MOVE_PAN,
  WEJ_MASTER_WAIT_PAN_SETTLE,
  WEJ_MASTER_MOVE_TILT,
  WEJ_MASTER_RELEASE_WAIT,
  WEJ_MASTER_HOME_TILT,
  WEJ_MASTER_WAIT_TILT_HOME,
  WEJ_MASTER_HOME_PAN,
  WEJ_MASTER_WAIT_PAN_HOME,
  WEJ_MASTER_POST_SORT_SENSORS,
  WEJ_MASTER_REARM,
  WEJ_MASTER_ERROR,
  WEJ_MASTER_NOT_READY
} WejMasterState;

typedef struct {
  WejClassificationStatus status;
  WejClass model_class; // Existing model output IDs: wet,dry,metal,plastic.
  float confidence;
} WejClassification;

typedef struct {
  // Must attempt display init, and must initialize the camera UART, AI/model,
  // servo outputs, RCWL input and all four ultrasonic interfaces. Return false
  // unless all REQUIRED components are operational and configuration is valid.
  // The display is optional: a dead OLED is reported but never blocks the
  // robot (the OLED UI itself renders "NOT CONNECTED" / "NOT CONFIGURED").
  bool (*initialize_required_hardware)(void);
  bool (*read_motion_active)(bool* active);
  // Capture and classify must distinguish communication/capture/image/inference
  // and malformed-result errors; never turn failures into a low-confidence result.
  WejClassification (*capture_and_classify)(void);
  // true means the output command was accepted; without position feedback this
  // is NOT proof that a linkage physically reached its target.
  bool (*servo_write)(WejServoAxis axis, uint8_t angle_deg);
  // Must verify actual axis position after settling. PWM/API acceptance alone
  // is not movement confirmation; absent feedback must return false.
  bool (*servo_confirm_position)(WejServoAxis axis, uint8_t angle_deg);
  // Called only after both servos returned to rest. Each failed sensor must be
  // represented as WEJ_FILL_UNAVAILABLE; false means the sweep itself failed.
  bool (*read_all_fill_levels)(WejFillReading readings[4]);
  // Event sink for the most recent status text. The OLED UI owns panel writes,
  // so implementations record/log this rather than drawing directly; the
  // display is never allowed to block or fail a cycle.
  void (*display)(const char* line1, const char* line2);
  void (*log)(const char* message);
  void (*cycle_result)(bool success, WejDestination destination, float confidence);
} WejMasterOps;

typedef struct {
  WejMasterOps ops;
  WejTriggerController trigger;
  WejMasterState state;
  WejDestination destination;
  float confidence;
  uint32_t state_entered_ms;
  bool initialized;
  bool low_confidence_fallback;
  bool servo_recovery_needed;
  bool cycle_result_reported;
  WejFillReading fill[4];

  // Telemetry for the display/UI layer. Read-only for observers: it reflects
  // what actually happened, never a predicted or fabricated value.
  WejClass model_class;                      // last raw model class
  WejClassificationStatus classification_status;
  bool classification_valid;                 // a usable AI result exists
  bool fill_sweep_done;                      // post-sort sweep completed
  uint16_t cycles_started;
  uint16_t cycles_completed;
  uint16_t cycles_failed;
  const char* last_error;                    // static string or NULL
  uint32_t last_error_at_ms;
} WejMasterController;

// Snapshot consumed by the OLED UI task. Pure copy; no side effects.
typedef struct {
  WejMasterState state;
  bool initialized;
  WejClass model_class;
  float confidence;
  WejClassificationStatus classification_status;
  bool classification_valid;
  WejDestination destination;
  bool low_confidence_fallback;
  WejFillReading fill[4];
  bool fill_sweep_done;
  uint16_t cycles_started;
  uint16_t cycles_completed;
  uint16_t cycles_failed;
  const char* last_error;
  uint32_t last_error_at_ms;
} WejMasterTelemetry;

void wej_master_start(WejMasterController* controller, const WejMasterOps* ops, uint32_t now_ms);
// Run once per application loop. Never queues motion while the state is busy.
void wej_master_tick(WejMasterController* controller, uint32_t now_ms);
WejMasterState wej_master_state(const WejMasterController* controller);
void wej_master_telemetry(const WejMasterController* controller,
                          WejMasterTelemetry* out);
const char* wej_master_state_name(WejMasterState state);
WejDestination wej_destination_for_class(WejClass model_class);
const char* wej_destination_name(WejDestination destination);

#endif
