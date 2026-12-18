#ifndef WALL_E_JUNIOR_OLED_UI_H
#define WALL_E_JUNIOR_OLED_UI_H

#include <stdbool.h>
#include <stdint.h>

#include "master_controller.h"
#include "oled_display.h"

// ===========================================================================
// OLED user interface
// ===========================================================================
// The UI is a *view* of the Master Brain. It never invents readings:
//   - a sensor that is not implemented is rendered "N/A"
//   - a subsystem that failed is rendered with its error
//   - a bin level is only shown after a real ultrasonic reading succeeded
//   - a commanded servo angle is labelled CMD, never presented as measured
// Screen selection follows the real state machine; there is no demo cycle.
// ===========================================================================

typedef enum {
  WEJ_UI_STATUS_UNKNOWN = 0,
  WEJ_UI_STATUS_NOT_CONFIGURED,
  WEJ_UI_STATUS_NOT_CONNECTED,
  WEJ_UI_STATUS_INITIALIZING,
  WEJ_UI_STATUS_READY,
  WEJ_UI_STATUS_ERROR,
  WEJ_UI_STATUS_NOT_IMPLEMENTED
} WejUiStatus;

typedef struct {
  WejUiStatus status;
  const char* detail;  // optional short static string, may be NULL
} WejUiSubsystem;

typedef enum {
  WEJ_UI_SCREEN_BOOT = 0,
  WEJ_UI_SCREEN_DASHBOARD,
  WEJ_UI_SCREEN_CLASSIFY,
  WEJ_UI_SCREEN_OPERATION,
  WEJ_UI_SCREEN_ERROR,
  WEJ_UI_SCREEN_COUNT
} WejUiScreenId;

// How long the error screen stays up after a failure before the dashboard
// returns. The state machine itself re-arms within milliseconds.
#define WEJ_UI_ERROR_HOLD_MS 5000U

typedef struct {
  uint32_t uptime_ms;
  const char* firmware_version;

  bool boot_complete;
  const char* boot_stage;  // e.g. "AI MODEL"; NULL once boot finished

  WejMasterTelemetry master;

  WejUiSubsystem ai;
  WejUiSubsystem camera;
  WejUiSubsystem fill_sensors;
  WejUiSubsystem moisture;
  WejUiSubsystem inductive;
  WejUiSubsystem ir_obstacle;
  WejUiSubsystem drive;
  WejUiSubsystem display;

  // Last commanded angle and whether the driver ACCEPTED the command.
  // Neither is a measured position.
  uint8_t pan_cmd_deg;
  uint8_t tilt_cmd_deg;
  bool pan_cmd_sent;
  bool tilt_cmd_sent;
  bool pan_position_confirmed;   // false => no feedback hardware
  bool tilt_position_confirmed;

  const char* last_event;  // last one-line event raised by the state machine

  // Moisture override is only meaningful when the raindrop sensor is READY.
  bool moisture_override_possible;
  bool moisture_override_applied;

  const char* panel_name;    // e.g. "SSD1306 128x64 I2C 0x3C"
  bool panel_confirmed;      // false => controller/resolution assumed
} WejUiState;

void wej_ui_state_init(WejUiState* state);
WejUiScreenId wej_ui_select_screen(const WejUiState* state);
const char* wej_ui_screen_name(WejUiScreenId id);
void wej_ui_render(const WejUiState* state, WejScreen* screen);
const char* wej_ui_status_name(WejUiStatus status);
const char* wej_ui_step_label(WejMasterState state);

// --- platform glue (ESP-IDF; host builds compile the stubs) -----------------
bool wej_ui_begin(void);                          // init panel, no task yet
void wej_ui_set_state(const WejUiState* state);   // publish to the UI task
bool wej_ui_show_now(const WejUiState* state);    // synchronous render + flush
void wej_ui_start_task(void);

#endif  // WALL_E_JUNIOR_OLED_UI_H
