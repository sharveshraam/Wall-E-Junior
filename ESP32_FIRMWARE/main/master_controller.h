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
  WEJ_CLASSIFY_MALFORMED_RESULT,
  WEJ_CLASSIFY_SENSOR_UNAVAILABLE,
  WEJ_CLASSIFY_DECISION_UNKNOWN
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
  // Initialize required camera UART, AI/model, servo outputs, RCWL input, and
  // ultrasonic interfaces. The OLED is optional and must not block core startup.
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
  bool (*read_all_fill_levels)(WejFillReading readings[WEJ_PARTITION_SENSOR_COUNT]);
  void (*display)(const char* line1, const char* line2);
  void (*log)(const char* message);
  void (*cycle_result)(bool success, WejDestination destination, float confidence);
  // Emit the external rover request pulse. Returns false if suppressed/failed.
  bool (*request_rover_movement)(void);
} WejMasterOps;

typedef struct {
  WejMasterOps ops;
  WejTriggerController trigger;
  WejMasterState state;
  WejDestination destination;
  float confidence;
  uint32_t state_entered_ms;
  bool initialized;
  uint8_t rover_full_partition_mask;
  bool servo_recovery_needed;
  bool cycle_result_reported;
  WejFillReading fill[WEJ_PARTITION_SENSOR_COUNT];
} WejMasterController;

void wej_master_start(WejMasterController* controller, const WejMasterOps* ops, uint32_t now_ms);
// Run once per application loop. Never queues motion while the state is busy.
void wej_master_tick(WejMasterController* controller, uint32_t now_ms);
WejMasterState wej_master_state(const WejMasterController* controller);
const char* wej_master_state_name(WejMasterState state);
WejDestination wej_destination_for_class(WejClass model_class);
const char* wej_destination_name(WejDestination destination);

#endif
