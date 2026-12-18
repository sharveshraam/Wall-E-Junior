// Host test of the OLED user interface and its link to the real Master Brain.
//
// Two layers are covered:
//   1. Pure rendering: every screen is rendered from a WejUiState and the text
//      is inspected. Fields that are not backed by a real reading must render
//      as N/A / --- / UNKNOWN.
//   2. Closed loop: the actual state machine (master_controller.cpp) is driven
//      through startup -> classification -> sorting -> confirmation and the UI
//      is re-rendered on every tick. The asserted strings come from the real
//      telemetry, not from a canned demo sequence.

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../config/master_config.h"
#include "../config/servo_config.h"
#include "../main/master_controller.h"
#include "../main/oled_ui.h"

namespace {

std::string screen_text(const WejScreen& s) {
  std::string out;
  for (int r = 0; r < WEJ_OLED_TEXT_ROWS; ++r) {
    out += s.line[r];
    out += '\n';
  }
  return out;
}

bool contains(const std::string& haystack, const char* needle) {
  return haystack.find(needle) != std::string::npos;
}

void assert_line_widths(const WejScreen& s) {
  for (int r = 0; r < WEJ_OLED_TEXT_ROWS; ++r) {
    assert((int)std::strlen(s.line[r]) == WEJ_OLED_TEXT_COLS);
  }
}

WejScreen render(const WejUiState& state) {
  WejScreen s;
  wej_ui_render(&state, &s);
  assert_line_widths(s);
  return s;
}

// --- screen content -------------------------------------------------------
void test_boot_screen() {
  WejUiState st;
  wej_ui_state_init(&st);
  st.ai.status = WEJ_UI_STATUS_INITIALIZING;
  st.camera.status = WEJ_UI_STATUS_INITIALIZING;
  st.fill_sensors.status = WEJ_UI_STATUS_INITIALIZING;
  st.display.status = WEJ_UI_STATUS_READY;
  st.boot_stage = "AI MODEL";
  st.panel_confirmed = false;

  const std::string text = screen_text(render(st));
  assert(contains(text, "WALL-E JUNIOR"));
  assert(contains(text, "AI  : INIT"));
  assert(contains(text, "CAM : INIT"));
  assert(contains(text, "SENS: INIT"));
  assert(contains(text, "DISP: READY"));
  assert(contains(text, "> AI MODEL"));
  assert(contains(text, "PANEL: ASSUMED"));  // unverified profile is disclosed

  st.display.status = WEJ_UI_STATUS_NOT_CONFIGURED;
  const std::string text2 = screen_text(render(st));
  assert(contains(text2, "PANEL: UNAVAILABLE"));
  assert(contains(text2, "DISP: NOT CFG"));
  std::printf("  boot screen statuses: OK\n");
}

void test_dashboard_screen() {
  WejUiState st;
  wej_ui_state_init(&st);
  st.boot_complete = true;
  st.uptime_ms = 65000;
  st.master.state = WEJ_MASTER_STANDBY;
  st.master.initialized = true;
  st.master.cycles_completed = 3;
  st.master.cycles_failed = 1;
  st.ai.status = WEJ_UI_STATUS_READY;
  st.camera.status = WEJ_UI_STATUS_READY;
  st.fill_sensors.status = WEJ_UI_STATUS_READY;
  st.display.status = WEJ_UI_STATUS_READY;
  st.master.fill[2].available = true;
  st.master.fill[2].distance_cm = 30;
  st.master.fill[2].fill_percent = 33;
  st.master.fill[2].status = WEJ_FILL_OK;

  std::string text = screen_text(render(st));
  assert(contains(text, "WALL-E JR  READY"));
  assert(contains(text, "AI:READY"));
  assert(contains(text, "CAM:READY"));
  assert(contains(text, "FILL:1/4"));
  assert(contains(text, "MOIST:N/A"));   // raindrop driver is unimplemented
  assert(contains(text, "IND:N/A"));
  assert(contains(text, "IR:N/A"));
  assert(contains(text, "STATE:STANDBY"));
  assert(contains(text, "LAST:---"));
  assert(contains(text, "SORT:PENDING"));
  assert(contains(text, "UP 01:05"));
  assert(contains(text, "OK3 E1"));

  // With a real classification recorded, the last result is real data.
  st.master.classification_valid = true;
  st.master.model_class = WEJ_CLASS_PLASTIC;
  st.master.confidence = 0.924f;
  st.master.destination = WEJ_ROUTE_DRY_PLASTIC;
  text = screen_text(render(st));
  assert(contains(text, "LAST:PLASTIC"));
  assert(contains(text, "92%"));
  assert(contains(text, "SORT:DRY/PLASTIC"));
  std::printf("  dashboard: OK\n");
}

void test_classification_screen() {
  WejUiState st;
  wej_ui_state_init(&st);
  st.boot_complete = true;
  st.master.state = WEJ_MASTER_CLASSIFYING;
  st.master.classification_valid = true;
  st.master.model_class = WEJ_CLASS_METAL;
  st.master.confidence = 0.881f;
  st.master.classification_status = WEJ_CLASSIFY_OK;
  st.master.destination = WEJ_ROUTE_METAL;
  st.moisture.status = WEJ_UI_STATUS_NOT_IMPLEMENTED;
  st.moisture_override_possible = false;

  std::string text = screen_text(render(st));
  assert(contains(text, "AI CLASSIFICATION"));
  assert(contains(text, "CLASS :METAL"));
  assert(contains(text, "CONF  :88.1%"));
  assert(contains(text, "RESULT:OK"));
  assert(contains(text, "MOIST :N/A"));
  assert(contains(text, "OVERRIDE:N/A"));
  assert(contains(text, "FINAL :METAL"));

  // A real raindrop sensor, once implemented, would make the override status
  // meaningful. The UI must then report the actual flag, not a guess.
  st.moisture.status = WEJ_UI_STATUS_READY;
  st.moisture.detail = "WET";
  st.moisture_override_possible = true;
  st.moisture_override_applied = true;
  text = screen_text(render(st));
  assert(contains(text, "MOIST :WET"));
  assert(contains(text, "OVERRIDE:YES"));

  // A failed capture must not pretend a class exists.
  st.master.classification_valid = false;
  st.master.classification_status = WEJ_CLASSIFY_CAMERA_COMMUNICATION;
  text = screen_text(render(st));
  assert(contains(text, "CLASS :---"));
  assert(contains(text, "CONF  :N/A"));
  assert(contains(text, "RESULT:CAM LINK"));
  std::printf("  classification screen: OK\n");
}

void test_operation_screen() {
  WejUiState st;
  wej_ui_state_init(&st);
  st.boot_complete = true;
  st.master.state = WEJ_MASTER_WAIT_PAN_SETTLE;
  st.master.destination = WEJ_ROUTE_METAL;
  st.pan_cmd_deg = 45;
  st.tilt_cmd_deg = 30;
  st.pan_cmd_sent = true;
  st.tilt_cmd_sent = true;
  st.drive.status = WEJ_UI_STATUS_NOT_IMPLEMENTED;

  std::string text = screen_text(render(st));
  assert(contains(text, "SORTING:METAL"));
  assert(contains(text, "STEP  :PAN SETTLE"));
  assert(contains(text, "CMD P045 T030"));
  assert(contains(text, "CONFIRM:NO FB"));  // no position feedback exists
  assert(contains(text, "BIN   :N/A"));     // no reading => nothing invented
  assert(contains(text, "DRIVE :N/A"));
  assert(contains(text, "SORT  :IN PROGRESS"));

  // A genuine post-sort ultrasonic reading is shown for the target bin.
  st.master.fill[2].available = true;
  st.master.fill[2].fill_percent = 42;
  st.master.fill[2].status = WEJ_FILL_OK;
  st.master.fill_sweep_done = true;
  text = screen_text(render(st));
  assert(contains(text, "BIN METAL:42%"));
  assert(contains(text, "SORT  :CONFIRMED"));
  std::printf("  operation screen: OK\n");
}

void test_error_screen_and_hold() {
  WejUiState st;
  wej_ui_state_init(&st);
  st.boot_complete = true;
  st.master.state = WEJ_MASTER_REARM;
  st.master.last_error = "Pan position not confirmed";
  st.master.last_error_at_ms = 10000;
  st.uptime_ms = 12000;  // inside the hold window
  st.ai.status = WEJ_UI_STATUS_READY;
  st.camera.status = WEJ_UI_STATUS_READY;
  st.display.status = WEJ_UI_STATUS_READY;
  st.fill_sensors.status = WEJ_UI_STATUS_READY;

  std::string text = screen_text(render(st));
  assert(contains(text, "SYSTEM ERROR"));
  assert(contains(text, "Pan position not conf"));  // clipped to 21 columns
  assert(contains(text, "RECOVERY:RE-ARM"));
  assert(contains(text, "SEE SERIAL LOG"));

  // The hold expires: the dashboard returns by itself.
  st.uptime_ms = 10000 + WEJ_UI_ERROR_HOLD_MS + 1;
  assert(wej_ui_select_screen(&st) != WEJ_UI_SCREEN_ERROR);

  // A display fault must be visible as its own row, never hidden.
  st.camera.status = WEJ_UI_STATUS_ERROR;
  st.camera.detail = "TIMEOUT";
  st.uptime_ms = 12000;
  text = screen_text(render(st));
  assert(contains(text, "CAM:ERROR"));

  // NOT_READY is a hard stop, and the error screen stays up indefinitely.
  st.master.state = WEJ_MASTER_NOT_READY;
  st.master.last_error = nullptr;
  st.uptime_ms = 999999;
  assert(wej_ui_select_screen(&st) == WEJ_UI_SCREEN_ERROR);
  text = screen_text(render(st));
  assert(contains(text, "STARTUP BLOCKED"));
  assert(contains(text, "RECOVERY:STOPPED"));
  std::printf("  error screen + hold window: OK\n");
}

void test_screen_selection() {
  WejUiState st;
  wej_ui_state_init(&st);
  assert(wej_ui_select_screen(&st) == WEJ_UI_SCREEN_BOOT);
  st.boot_complete = true;

  const WejMasterState classify_states[] = {WEJ_MASTER_SETTLING_OBJECT,
                                            WEJ_MASTER_CLASSIFYING,
                                            WEJ_MASTER_MOVE_PAN};
  for (WejMasterState s : classify_states) {
    st.master.state = s;
    assert(wej_ui_select_screen(&st) == WEJ_UI_SCREEN_CLASSIFY);
  }
  const WejMasterState operation_states[] = {
      WEJ_MASTER_WAIT_PAN_SETTLE, WEJ_MASTER_MOVE_TILT, WEJ_MASTER_RELEASE_WAIT,
      WEJ_MASTER_HOME_TILT, WEJ_MASTER_WAIT_TILT_HOME, WEJ_MASTER_HOME_PAN,
      WEJ_MASTER_WAIT_PAN_HOME, WEJ_MASTER_POST_SORT_SENSORS};
  for (WejMasterState s : operation_states) {
    st.master.state = s;
    assert(wej_ui_select_screen(&st) == WEJ_UI_SCREEN_OPERATION);
  }
  st.master.state = WEJ_MASTER_STANDBY;
  assert(wej_ui_select_screen(&st) == WEJ_UI_SCREEN_DASHBOARD);
  st.master.state = WEJ_MASTER_REARM;
  assert(wej_ui_select_screen(&st) == WEJ_UI_SCREEN_DASHBOARD);
  std::printf("  screen selection follows the state machine: OK\n");
}

// --- closed loop with the real Master Brain --------------------------------
struct Fake {
  bool motion = false;
  bool confirm_positions = true;   // set false to model hardware without feedback
  bool servo_write_ok = true;
  int captures = 0;
  int results = 0;
  bool last_success = false;
  WejClassification classification{WEJ_CLASSIFY_OK, WEJ_CLASS_WET, 0.95f};
};
Fake* g_fake = nullptr;

bool init_hw() { return true; }
bool read_motion(bool* out) { *out = g_fake->motion; return true; }
WejClassification classify() { ++g_fake->captures; return g_fake->classification; }
// Mirrors main.cpp: commanded angles are recorded for the UI, and they are
// never presented as measured positions.
uint8_t g_pan_cmd = WEJ_PAN_REST_DEG, g_tilt_cmd = WEJ_TILT_REST_DEG;
bool g_pan_sent = false, g_tilt_sent = false;
bool g_pan_conf = false, g_tilt_conf = false;

bool servo(WejServoAxis axis, uint8_t deg) {
  if (axis == WEJ_SERVO_PAN) { g_pan_cmd = deg; g_pan_sent = g_fake->servo_write_ok; }
  else { g_tilt_cmd = deg; g_tilt_sent = g_fake->servo_write_ok; }
  return g_fake->servo_write_ok;
}
bool confirm_servo(WejServoAxis axis, uint8_t) {
  if (axis == WEJ_SERVO_PAN) g_pan_conf = g_fake->confirm_positions;
  else g_tilt_conf = g_fake->confirm_positions;
  return g_fake->confirm_positions;
}
bool read_bins(WejFillReading out[4]) {
  for (int i = 0; i < 4; ++i) out[i] = WejFillReading{false, 0, 0, WEJ_FILL_UNAVAILABLE};
  return false;
}
void display(const char*, const char*) {}
void log_line(const char*) {}
void cycle_result(bool ok, WejDestination, float) {
  ++g_fake->results;
  g_fake->last_success = ok;
}

WejMasterOps operations() {
  return {init_hw,       read_motion, classify,       servo,
          confirm_servo, read_bins,   display,      log_line,
          cycle_result};
}

void publish(WejUiState& st, WejMasterController& c, uint32_t now) {
  st.uptime_ms = now;
  st.display.status = WEJ_UI_STATUS_READY;
  st.ai.status = WEJ_UI_STATUS_READY;
  st.camera.status = WEJ_UI_STATUS_READY;
  st.fill_sensors.status = WEJ_UI_STATUS_READY;
  st.pan_cmd_deg = g_pan_cmd;
  st.tilt_cmd_deg = g_tilt_cmd;
  st.pan_cmd_sent = g_pan_sent;
  st.tilt_cmd_sent = g_tilt_sent;
  st.pan_position_confirmed = g_pan_conf;
  st.tilt_position_confirmed = g_tilt_conf;
  wej_master_telemetry(&c, &st.master);
}

void tick_for(WejMasterController& c, uint32_t& now, uint32_t duration, bool motion) {
  const uint32_t stop = now + duration;
  while ((int32_t)(stop - now) > 0) {
    g_fake->motion = motion;
    wej_master_tick(&c, now);
    now += 25;
  }
}

bool run_until_screen(WejMasterController& c, WejUiState& st, uint32_t& now,
                      WejUiScreenId wanted, const char* must_contain,
                      uint32_t max_ms = 30000) {
  const uint32_t stop = now + max_ms;
  while ((int32_t)(stop - now) > 0) {
    wej_master_tick(&c, now);
    now += 25;
    publish(st, c, now);
    const WejScreen s = render(st);
    if (wej_ui_select_screen(&st) == wanted &&
        (!must_contain || contains(screen_text(s), must_contain))) {
      return true;
    }
  }
  return false;
}

// The hardware in this repository has NO servo position feedback, so the
// Master Brain refuses standby. The display must say so instead of pretending
// the robot is ready.
void test_no_feedback_hardware_blocks_ready() {
  Fake fake;
  fake.confirm_positions = false;
  g_fake = &fake;
  WejMasterController c{};
  WejUiState st;
  wej_ui_state_init(&st);
  st.boot_complete = true;
  uint32_t now = 0;
  const WejMasterOps ops = operations();
  wej_master_start(&c, &ops, now);
  for (int i = 0; i < 200 && wej_master_state(&c) == WEJ_MASTER_STARTUP; ++i) {
    wej_master_tick(&c, now);
    now += 25;
  }
  publish(st, c, now);
  assert(wej_master_state(&c) == WEJ_MASTER_NOT_READY);
  assert(wej_ui_select_screen(&st) == WEJ_UI_SCREEN_ERROR);
  std::string text = screen_text(render(st));
  assert(contains(text, "SYSTEM ERROR"));
  assert(contains(text, "RECOVERY:STOPPED"));
  // No "READY" headline: the dashboard must never claim the robot is ready.
  assert(!contains(text, "WALL-E JR  READY"));
  std::printf("  workflow: absent servo feedback is reported, not faked\n");
}

void test_workflow_mirrors_state_machine() {
  Fake fake;  // confirmation feedback simulated so the sorting path can run
  g_fake = &fake;
  WejMasterController c{};
  WejUiState st;
  wej_ui_state_init(&st);
  uint32_t now = 0;

  const WejMasterOps ops = operations();
  wej_master_start(&c, &ops, now);  // runs init_hw() immediately
  assert(wej_master_state(&c) == WEJ_MASTER_STARTUP);
  st.boot_complete = false;
  publish(st, c, now);
  assert(contains(screen_text(render(st)), "WALL-E JUNIOR"));

  st.boot_complete = true;
  assert(run_until_screen(c, st, now, WEJ_UI_SCREEN_DASHBOARD, "STATE:STANDBY"));
  std::printf("  workflow: standby dashboard reached\n");

  // Motion triggers a real cycle. The classification screen must carry the
  // actual model class and confidence produced by capture_and_classify().
  // The RCWL path needs a stable high longer than WEJ_MOTION_DEBOUNCE_MS.
  tick_for(c, now, WEJ_TRIGGER_QUIET_MS + WEJ_TRIGGER_LOW_REARM_MS, false);
  tick_for(c, now, 300, true);
  fake.motion = false;
  assert(fake.captures == 0);
  assert(wej_master_state(&c) != WEJ_MASTER_STANDBY);
  assert(run_until_screen(c, st, now, WEJ_UI_SCREEN_CLASSIFY, "CLASS :WET"));
  {
    const std::string text = screen_text(render(st));
    assert(contains(text, "CLASS :WET"));
    assert(contains(text, "CONF  :95.0%"));
    assert(contains(text, "RESULT:OK"));
    assert(contains(text, "FINAL :WET/ORG"));
    assert(contains(text, "OVERRIDE:N/A"));
  }
  std::printf("  workflow: classification screen shows the real model output\n");

  // The operation screen follows the same cycle's servo steps.
  assert(run_until_screen(c, st, now, WEJ_UI_SCREEN_OPERATION, "SORTING:WET/ORG"));
  {
    const std::string text = screen_text(render(st));
    assert(contains(text, "STEP  :PAN SETTLE") || contains(text, "STEP  :TILT MOVE") ||
           contains(text, "STEP  :PAN MOVE"));
    assert(contains(text, "CMD P"));
    assert(contains(text, "CONFIRM:PASS"));
  }
  assert(run_until_screen(c, st, now, WEJ_UI_SCREEN_OPERATION, "STEP  :RELEASE"));
  assert(run_until_screen(c, st, now, WEJ_UI_SCREEN_OPERATION, "STEP  :BIN CHECK"));
  std::printf("  workflow: operation screen follows the servo sequence\n");

  // Cycle completes; the dashboard reports the real counters and last result.
  assert(run_until_screen(c, st, now, WEJ_UI_SCREEN_DASHBOARD, "OK1", 60000));
  {
    const std::string text = screen_text(render(st));
    assert(contains(text, "LAST:WET"));
    assert(contains(text, "SORT:WET/ORG"));
    assert(contains(text, "E0"));
  }
  assert(fake.results == 1);
  assert(fake.last_success == true);
  std::printf("  workflow: completion returns to the dashboard\n");

  // A servo command failure surfaces the real Master Brain message.
  fake.servo_write_ok = false;
  tick_for(c, now, WEJ_TRIGGER_QUIET_MS + WEJ_TRIGGER_LOW_REARM_MS, false);
  tick_for(c, now, 300, true);
  fake.motion = false;
  assert(run_until_screen(c, st, now, WEJ_UI_SCREEN_ERROR, "command failed"));
  assert(fake.results == 2);
  assert(fake.last_success == false);
  std::printf("  workflow: servo failure surfaces on the error screen\n");
}

}  // namespace

int main() {
  std::printf("test_oled_ui\n");
  test_boot_screen();
  test_dashboard_screen();
  test_classification_screen();
  test_operation_screen();
  test_error_screen_and_hold();
  test_screen_selection();
  test_no_feedback_hardware_blocks_ready();
  test_workflow_mirrors_state_machine();
  std::printf("ALL OLED UI TESTS PASSED\n");
  return 0;
}
