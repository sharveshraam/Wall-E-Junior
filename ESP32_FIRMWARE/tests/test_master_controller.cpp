#include <cassert>
#include <cstdio>
#include <vector>
#include "../main/master_controller.h"
#include "../config/servo_config.h"

struct Fake {
  bool motion = false;
  bool init_ok = true;
  bool fail_next_servo = false;
  bool confirm_positions = true;
  bool bins_ok = true;
  int captures = 0;
  int ultrasonic_sweeps = 0;
  int results = 0;
  bool last_success = false;
  WejDestination last_destination = WEJ_ROUTE_INVALID;
  WejClassification classification{WEJ_CLASSIFY_OK, WEJ_CLASS_WET, 0.95f};
  std::vector<int> servo;
  std::vector<int> axes;
};
static Fake* f;
static bool init_hw() { return f->init_ok; }
static bool read_motion(bool* out) { *out = f->motion; return true; }
static WejClassification classify() { ++f->captures; return f->classification; }
static bool servo(WejServoAxis axis, uint8_t angle) {
  f->axes.push_back((int)axis); f->servo.push_back(angle);
  if (f->fail_next_servo) { f->fail_next_servo = false; return false; }
  return true;
}
static bool confirm_servo(WejServoAxis, uint8_t) { return f->confirm_positions; }
static bool read_bins(WejFillReading out[4]) {
  ++f->ultrasonic_sweeps;
  for (int i=0;i<4;++i) out[i] = f->bins_ok ? WejFillReading{true, 30, 30, WEJ_FILL_OK}
                                                : WejFillReading{false, 0, 0, WEJ_FILL_UNAVAILABLE};
  return f->bins_ok;
}
static void display(const char*, const char*) {}
static void log_line(const char*) {}
static void cycle_result(bool ok, WejDestination dest, float) {
  ++f->results; f->last_success = ok; f->last_destination = dest;
}
static WejMasterOps operations() {
  return {init_hw, read_motion, classify, servo, confirm_servo, read_bins, display, log_line, cycle_result};
}
static void tick_for(WejMasterController& c, uint32_t& now, uint32_t duration, bool motion) {
  const uint32_t until = now + duration;
  while ((int32_t)(until - now) > 0) {
    f->motion = motion;
    wej_master_tick(&c, now);
    now += 25;
  }
  f->motion = motion;
  wej_master_tick(&c, now);
}
static void prepare_standby(WejMasterController& c, uint32_t& now, Fake& fake) {
  f = &fake; WejMasterOps ops = operations();
  wej_master_start(&c, &ops, now);
  assert(wej_master_state(&c) == WEJ_MASTER_STARTUP);
  tick_for(c, now, WEJ_STARTUP_SERVO_SETTLE_MS + WEJ_TRIGGER_QUIET_MS + WEJ_TRIGGER_LOW_REARM_MS + 100, false);
  assert(wej_master_state(&c) == WEJ_MASTER_STANDBY);
}
static void wait_for_cycle_result(WejMasterController& c, uint32_t& now, bool motion_after_trigger=false) {
  // Trigger debounce, settling, actuation delays and post-sort monitoring.
  for (int i=0; i<700 && f->results==0; ++i) {
    f->motion = motion_after_trigger;
    wej_master_tick(&c, now);
    now += 25;
  }
}
static void test_missing_servo_feedback_blocks_standby() {
  Fake fake; fake.confirm_positions=false; f=&fake;
  WejMasterOps ops=operations(); WejMasterController c{}; uint32_t now=0;
  wej_master_start(&c,&ops,now);
  tick_for(c,now,WEJ_STARTUP_SERVO_SETTLE_MS+100,false);
  assert(wej_master_state(&c)==WEJ_MASTER_NOT_READY);
  assert(fake.captures==0 && fake.results==0 && fake.ultrasonic_sweeps==0);
}
static void test_mapping_and_low_confidence() {
  assert(wej_destination_for_class(WEJ_CLASS_WET)==WEJ_ROUTE_WET_ORGANIC);
  assert(wej_destination_for_class(WEJ_CLASS_PLASTIC)==WEJ_ROUTE_DRY_PLASTIC);
  assert(wej_destination_for_class(WEJ_CLASS_METAL)==WEJ_ROUTE_METAL);
  // The dataset's `dry` class is not itself a Paper/Other destination label.
  assert(wej_destination_for_class(WEJ_CLASS_DRY)==WEJ_ROUTE_INVALID);
  Fake fake; fake.classification={WEJ_CLASSIFY_OK,WEJ_CLASS_PLASTIC,0.42f};
  WejMasterController c{}; uint32_t now=100; prepare_standby(c,now,fake);
  const size_t servo_count = fake.servo.size();
  tick_for(c,now,100,true); wait_for_cycle_result(c,now,false);
  assert(fake.results==1 && !fake.last_success);
  assert(fake.last_destination==WEJ_ROUTE_INVALID);
  assert(fake.servo.size()==servo_count);
  assert(fake.ultrasonic_sweeps==0);
}
static void test_dry_class_is_not_routed_to_paper_other() {
  Fake fake; fake.classification={WEJ_CLASSIFY_OK,WEJ_CLASS_DRY,0.99f};
  WejMasterController c{}; uint32_t now=0; prepare_standby(c,now,fake);
  const size_t servo_count=fake.servo.size();
  tick_for(c,now,100,true); wait_for_cycle_result(c,now,false);
  assert(fake.results==1 && !fake.last_success);
  assert(fake.last_destination==WEJ_ROUTE_INVALID);
  assert(fake.servo.size()==servo_count && fake.ultrasonic_sweeps==0);
}
static void test_normal_sequence_and_post_sort_only() {
  Fake fake; fake.classification={WEJ_CLASSIFY_OK,WEJ_CLASS_METAL,0.91f};
  WejMasterController c{}; uint32_t now=0; prepare_standby(c,now,fake);
  assert(fake.ultrasonic_sweeps==0);
  tick_for(c,now,100,true); wait_for_cycle_result(c,now,false);
  assert(fake.results==1 && fake.last_success && fake.last_destination==WEJ_ROUTE_METAL);
  assert(fake.ultrasonic_sweeps==1);
  // Startup rest commands, then route pan, route tilt, tilt rest, pan rest.
  assert(fake.servo.size()>=6);
  assert(fake.servo[0]==WEJ_PAN_REST_DEG && fake.axes[0]==WEJ_SERVO_PAN);
  assert(fake.servo[1]==WEJ_TILT_REST_DEG && fake.axes[1]==WEJ_SERVO_TILT);
  assert(fake.axes[2]==WEJ_SERVO_PAN && fake.servo[2]==WEJ_PAN_METAL_DEG);
  assert(fake.axes[3]==WEJ_SERVO_TILT && fake.servo[3]==WEJ_TILT_METAL_DEG);
  assert(fake.axes[4]==WEJ_SERVO_TILT && fake.servo[4]==WEJ_TILT_REST_DEG);
  assert(fake.axes[5]==WEJ_SERVO_PAN && fake.servo[5]==WEJ_PAN_REST_DEG);
}
static void test_ultrasonic_failure_does_not_undo_sort() {
  Fake fake; fake.bins_ok=false;
  fake.classification={WEJ_CLASSIFY_OK,WEJ_CLASS_WET,0.98f};
  WejMasterController c{}; uint32_t now=0; prepare_standby(c,now,fake);
  tick_for(c,now,100,true); wait_for_cycle_result(c,now,false);
  assert(fake.ultrasonic_sweeps==1);
  assert(fake.results==1 && fake.last_success);
  for (unsigned i=0;i<4;++i) assert(!c.fill[i].available);
}
static void test_ai_failure_never_moves_or_reads_bins() {
  Fake fake; fake.classification.status=WEJ_CLASSIFY_INFERENCE_FAILED;
  WejMasterController c{}; uint32_t now=0; prepare_standby(c,now,fake);
  const size_t servo_count=fake.servo.size();
  tick_for(c,now,100,true); wait_for_cycle_result(c,now,false);
  assert(fake.results==1 && !fake.last_success);
  assert(fake.servo.size()==servo_count);
  assert(fake.ultrasonic_sweeps==0);
}
static void test_servo_failure_stops_sequence_and_recovers_best_effort() {
  Fake fake; fake.classification={WEJ_CLASSIFY_OK,WEJ_CLASS_WET,0.99f};
  WejMasterController c{}; uint32_t now=0; prepare_standby(c,now,fake);
  // Fail the first sorting command (startup already issued 2 commands).
  tick_for(c,now,100,true);
  fake.fail_next_servo=true;
  wait_for_cycle_result(c,now,false);
  assert(fake.results==1 && !fake.last_success);
  assert(fake.ultrasonic_sweeps==0);
  assert(fake.servo.size()==3); // startup 2, then the failed pan command; sequence stopped
  wej_master_tick(&c, now);
  assert(fake.servo.size()==5); // best-effort recovery commands follow the error state
  assert(fake.servo[3]==WEJ_TILT_REST_DEG && fake.servo[4]==WEJ_PAN_REST_DEG);
}
static void test_busy_trigger_not_queued() {
  Fake fake; fake.classification={WEJ_CLASSIFY_OK,WEJ_CLASS_PLASTIC,0.99f};
  WejMasterController c{}; uint32_t now=0; prepare_standby(c,now,fake);
  tick_for(c,now,100,true);
  // Keep the RCWL line active throughout the busy cycle. It cannot queue a cycle.
  wait_for_cycle_result(c,now,true);
  assert(fake.results==1 && fake.captures==1);
}
static void test_invalid_ai_payload_is_failure() {
  Fake fake; fake.classification={WEJ_CLASSIFY_OK,WEJ_CLASS_WET,1.2f};
  WejMasterController c{}; uint32_t now=0; prepare_standby(c,now,fake);
  tick_for(c,now,100,true); wait_for_cycle_result(c,now,false);
  assert(fake.results==1 && !fake.last_success && fake.ultrasonic_sweeps==0);
}
int main() {
  test_missing_servo_feedback_blocks_standby();
  test_mapping_and_low_confidence();
  test_dry_class_is_not_routed_to_paper_other();
  test_normal_sequence_and_post_sort_only();
  test_ultrasonic_failure_does_not_undo_sort();
  test_ai_failure_never_moves_or_reads_bins();
  test_servo_failure_stops_sequence_and_recovers_best_effort();
  test_busy_trigger_not_queued();
  test_invalid_ai_payload_is_failure();
  std::puts("ALL MASTER CONTROLLER TESTS PASSED");
}
