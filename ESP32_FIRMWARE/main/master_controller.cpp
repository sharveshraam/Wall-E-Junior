#include "master_controller.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include "../config/master_config.h"
#include "../config/servo_config.h"

namespace {
void log_msg(WejMasterController* c, const char* text) {
  if (c && c->ops.log) c->ops.log(text);
}
void show(WejMasterController* c, const char* a, const char* b) {
  if (!c || !c->ops.display) return;
  // The full notification owns the screen for the complete latched event;
  // unrelated status updates cannot overwrite it until empty is confirmed.
  if (c->rover_full_partition_mask != 0) c->ops.display("Full", "");
  else c->ops.display(a, b);
}
void enter(WejMasterController* c, WejMasterState s, uint32_t now) {
  c->state = s;
  c->state_entered_ms = now;
}
bool elapsed(const WejMasterController* c, uint32_t now, uint32_t duration) {
  return (uint32_t)(now - c->state_entered_ms) >= duration;
}
void report(WejMasterController* c, bool success) {
  if (!c->cycle_result_reported && c->ops.cycle_result) {
    c->ops.cycle_result(success, c->destination, c->confidence);
    c->cycle_result_reported = true;
  }
}
void begin_rearm(WejMasterController* c, uint32_t now) {
  wej_trigger_cycle_finished(&c->trigger, now);
  enter(c, WEJ_MASTER_REARM, now);
}
void fail_cycle(WejMasterController* c, const char* error, uint32_t now, bool servo_fault) {
  log_msg(c, error);
  show(c, "Cycle Error", error);
  report(c, false);
  c->servo_recovery_needed = servo_fault;
  enter(c, WEJ_MASTER_ERROR, now);
}
bool valid_class(WejClass c) {
  return c == WEJ_CLASS_WET || c == WEJ_CLASS_DRY ||
         c == WEJ_CLASS_METAL || c == WEJ_CLASS_PLASTIC;
}
uint8_t pan_angle(WejDestination d) {
  switch (d) {
    case WEJ_ROUTE_WET_ORGANIC: return WEJ_PAN_WET_DEG;
    case WEJ_ROUTE_DRY_PLASTIC: return WEJ_PAN_DRY_DEG;
    case WEJ_ROUTE_METAL: return WEJ_PAN_METAL_DEG;
    case WEJ_ROUTE_PAPER_OTHER: return WEJ_PAN_PAPER_DEG;
    default: return WEJ_PAN_REST_DEG;
  }
}
uint8_t tilt_angle(WejDestination d) {
  switch (d) {
    case WEJ_ROUTE_WET_ORGANIC: return WEJ_TILT_WET_DEG;
    case WEJ_ROUTE_DRY_PLASTIC: return WEJ_TILT_DRY_DEG;
    case WEJ_ROUTE_METAL: return WEJ_TILT_METAL_DEG;
    case WEJ_ROUTE_PAPER_OTHER: return WEJ_TILT_PAPER_DEG;
    default: return WEJ_TILT_REST_DEG;
  }
}
bool fill_has_unavailable(const WejMasterController* c) {
  for (unsigned i = 0; i < WEJ_PARTITION_SENSOR_COUNT; ++i)
    if (!c->fill[i].available) return true;
  return false;
}
bool fill_has_warning(const WejMasterController* c) {
  for (unsigned i = 0; i < WEJ_PARTITION_SENSOR_COUNT; ++i) {
    if (c->fill[i].available &&
        (c->fill[i].status == WEJ_FILL_NEAR_FULL ||
         c->fill[i].status == WEJ_FILL_PARTITION_FULL)) return true;
  }
  return false;
}
uint8_t fill_confirmed_full_mask(const WejMasterController* c) {
  uint8_t mask = 0;
  for (unsigned i = 0; i < WEJ_PARTITION_SENSOR_COUNT; ++i) {
    if (c->fill[i].available && c->fill[i].status == WEJ_FILL_PARTITION_FULL)
      mask |= (uint8_t)(1U << i);
  }
  return mask;
}
void update_partition_full_latch(WejMasterController* c) {
  // A latched partition is re-armed only after the sensor evaluator sees three
  // consecutive valid samples within +/-1 cm of the 23 cm empty reference.
  uint8_t remaining = c->rover_full_partition_mask;
  for (unsigned i = 0; i < WEJ_PARTITION_SENSOR_COUNT; ++i) {
    const uint8_t bit = (uint8_t)(1U << i);
    if ((remaining & bit) && c->fill[i].available && c->fill[i].empty_confirmed)
      remaining &= (uint8_t)~bit;
  }
  c->rover_full_partition_mask = remaining;

  const uint8_t detected = fill_confirmed_full_mask(c);
  const bool new_full_event = remaining == 0 && detected != 0;
  c->rover_full_partition_mask |= detected;
  if (new_full_event) {
    // Queue the exact OLED message and start the GPIO pulse from the same event.
    // Both operations are nonblocking in the ESP32-S3 integration.
    show(c, "Full", "");
    // One movement request for the OR-event. Additional full partitions are
    // added to the latch but do not issue duplicate pulses before they clear.
    if (c->ops.request_rover_movement())
      log_msg(c, "PARTITION_FULL confirmed; rover movement request pulse sent");
    else
      log_msg(c, "PARTITION_FULL confirmed; request suppressed or GPIO pulse failed");
  }
}
} // namespace

WejDestination wej_destination_for_class(WejClass c) {
  // Preserve model indices and established material destinations. The dataset
  // maps Glass with Metal, so the model's METAL category uses the existing
  // Metal route for both. Do not infer Paper/Other from `dry`; keep it unmapped
  // until the product policy explicitly approves that destination mapping.
  switch (c) {
    case WEJ_CLASS_WET: return WEJ_ROUTE_WET_ORGANIC;
    case WEJ_CLASS_PLASTIC: return WEJ_ROUTE_DRY_PLASTIC;
    case WEJ_CLASS_METAL: return WEJ_ROUTE_METAL;
    case WEJ_CLASS_DRY: return WEJ_ROUTE_INVALID;
    default: return WEJ_ROUTE_INVALID;
  }
}
const char* wej_destination_name(WejDestination d) {
  switch (d) {
    case WEJ_ROUTE_WET_ORGANIC: return "Wet / Organic";
    case WEJ_ROUTE_DRY_PLASTIC: return "Dry / Plastic";
    case WEJ_ROUTE_METAL: return "Metal";
    case WEJ_ROUTE_PAPER_OTHER: return "Paper / Other";
    default: return "Invalid";
  }
}

void wej_master_start(WejMasterController* c, const WejMasterOps* ops, uint32_t now) {
  if (!c) return;
  std::memset(c, 0, sizeof(*c));
  c->state = WEJ_MASTER_STARTUP;
  c->state_entered_ms = now;
  wej_trigger_init(&c->trigger, now);
  if (!ops) { c->state = WEJ_MASTER_NOT_READY; return; }
  c->ops = *ops;
  if (!c->ops.initialize_required_hardware || !c->ops.read_motion_active ||
      !c->ops.capture_and_classify || !c->ops.servo_write ||
      !c->ops.servo_confirm_position || !c->ops.read_all_fill_levels ||
      !c->ops.request_rover_movement) {
    log_msg(c, "Required hardware interface missing");
    show(c, "Startup Failed", "Interface Missing");
    c->state = WEJ_MASTER_NOT_READY;
    return;
  }
  show(c, "WALL-E Junior", "Starting Up");
  if (!c->ops.initialize_required_hardware()) {
    log_msg(c, "Required hardware or model initialization failed");
    show(c, "Startup Failed", "Check Hardware");
    c->state = WEJ_MASTER_NOT_READY;
    return;
  }
  // Establish known mechanical rest position before enabling trigger handling.
  if (!c->ops.servo_write(WEJ_SERVO_PAN, WEJ_PAN_REST_DEG) ||
      !c->ops.servo_write(WEJ_SERVO_TILT, WEJ_TILT_REST_DEG)) {
    log_msg(c, "Startup servo rest command failed; refusing standby");
    show(c, "Startup Failed", "Servo Error");
    c->state = WEJ_MASTER_NOT_READY;
    return;
  }
  c->initialized = true;
  enter(c, WEJ_MASTER_STARTUP, now);
  show(c, "Startup", "Servos Settling");
}

void wej_master_tick(WejMasterController* c, uint32_t now) {
  if (!c || !c->initialized) return;
  bool active = false;
  switch (c->state) {
    case WEJ_MASTER_STARTUP:
      if (elapsed(c, now, WEJ_STARTUP_SERVO_SETTLE_MS)) {
        const bool pan_ok = c->ops.servo_confirm_position(WEJ_SERVO_PAN, WEJ_PAN_REST_DEG);
        const bool tilt_ok = c->ops.servo_confirm_position(WEJ_SERVO_TILT, WEJ_TILT_REST_DEG);
        if (!pan_ok || !tilt_ok) {
          log_msg(c, "Startup rest position not confirmed; standby prohibited");
          show(c, "Startup Failed", "Servo Position");
          c->initialized = false;
          c->state = WEJ_MASTER_NOT_READY;
          return;
        }
        enter(c, WEJ_MASTER_STANDBY, now);
        show(c, "WALL-E Junior", "Standby - Ready");
      }
      break;

    case WEJ_MASTER_STANDBY:
      if (!c->ops.read_motion_active(&active)) {
        log_msg(c, "RCWL read failed in standby; disabling trigger acceptance");
        show(c, "Trigger Fault", "Restart Required");
        c->initialized = false;
        c->state = WEJ_MASTER_NOT_READY;
        return;
      }
      if (wej_trigger_poll(&c->trigger, active, now)) {
        c->cycle_result_reported = false;
        c->destination = WEJ_ROUTE_INVALID;
        c->confidence = 0.0f;
        enter(c, WEJ_MASTER_SETTLING_OBJECT, now);
        show(c, "Motion Detected", "Please Wait");
        log_msg(c, "Motion event accepted; trigger locked");
        return;
      }
      (void)wej_trigger_try_rearm(&c->trigger, now);
      break;

    case WEJ_MASTER_SETTLING_OBJECT:
      if (elapsed(c, now, WEJ_OBJECT_SETTLE_MS))
        enter(c, WEJ_MASTER_CLASSIFYING, now);
      break;

    case WEJ_MASTER_CLASSIFYING: {
      const WejClassification result = c->ops.capture_and_classify();
      if (result.status != WEJ_CLASSIFY_OK) {
        static const char* const errors[] = {
          "Classification failed", "Camera link failed", "Capture failed",
          "Invalid image", "Inference failed", "Model unavailable", "Bad AI data",
          "Moisture/decision sensor unavailable", "Decision UNKNOWN; sorting inhibited"
        };
        unsigned ix = (unsigned)result.status;
        const char* message = ix < (sizeof(errors) / sizeof(errors[0])) ? errors[ix] : "Classification failed";
        fail_cycle(c, message, now, false);
        return;
      }
      if (!valid_class(result.model_class) || !std::isfinite(result.confidence) ||
          result.confidence < 0.0f || result.confidence > 1.0f) {
        fail_cycle(c, "Malformed AI result", now, false);
        return;
      }
      c->confidence = result.confidence;
      if (result.confidence < WEJ_CONFIDENCE_THRESHOLD) {
        c->destination = WEJ_ROUTE_INVALID;
        char line[48];
        std::snprintf(line, sizeof(line), "Confidence %.0f%%", (double)(result.confidence * 100.0f));
        log_msg(c, line);
        fail_cycle(c, "Low confidence / UNKNOWN; sorting inhibited", now, false);
        return;
      }
      c->destination = wej_destination_for_class(result.model_class);
      if (c->destination == WEJ_ROUTE_INVALID) {
        fail_cycle(c, "Unmapped model class", now, false);
        return;
      }
      char line[32];
      std::snprintf(line, sizeof(line), "Confidence %.0f%%", (double)(result.confidence * 100.0f));
      log_msg(c, line);
      char display_line[32];
      std::snprintf(display_line, sizeof(display_line), "Detected: %s", wej_destination_name(c->destination));
      show(c, display_line, "Sorting");
      enter(c, WEJ_MASTER_MOVE_PAN, now);
      break;
    }

    case WEJ_MASTER_MOVE_PAN:
      if (!c->ops.servo_write(WEJ_SERVO_PAN, pan_angle(c->destination))) {
        fail_cycle(c, "Pan command failed", now, true); return;
      }
      enter(c, WEJ_MASTER_WAIT_PAN_SETTLE, now);
      break;

    case WEJ_MASTER_WAIT_PAN_SETTLE:
      if (elapsed(c, now, WEJ_PAN_SETTLE_MS)) {
        if (!c->ops.servo_confirm_position(WEJ_SERVO_PAN, pan_angle(c->destination))) {
          fail_cycle(c, "Pan position not confirmed", now, true); return;
        }
        enter(c, WEJ_MASTER_MOVE_TILT, now);
      }
      break;

    case WEJ_MASTER_MOVE_TILT:
      if (!c->ops.servo_write(WEJ_SERVO_TILT, tilt_angle(c->destination))) {
        fail_cycle(c, "Tilt command failed", now, true); return;
      }
      enter(c, WEJ_MASTER_RELEASE_WAIT, now);
      break;

    case WEJ_MASTER_RELEASE_WAIT:
      if (elapsed(c, now, WEJ_RELEASE_HOLD_MS)) {
        if (!c->ops.servo_confirm_position(WEJ_SERVO_TILT, tilt_angle(c->destination))) {
          fail_cycle(c, "Tilt release position not confirmed", now, true); return;
        }
        enter(c, WEJ_MASTER_HOME_TILT, now);
      }
      break;

    case WEJ_MASTER_HOME_TILT:
      if (!c->ops.servo_write(WEJ_SERVO_TILT, WEJ_TILT_REST_DEG)) {
        fail_cycle(c, "Tilt return command failed", now, true); return;
      }
      enter(c, WEJ_MASTER_WAIT_TILT_HOME, now);
      break;

    case WEJ_MASTER_WAIT_TILT_HOME:
      if (elapsed(c, now, WEJ_TILT_HOME_SETTLE_MS)) {
        if (!c->ops.servo_confirm_position(WEJ_SERVO_TILT, WEJ_TILT_REST_DEG)) {
          fail_cycle(c, "Tilt rest position not confirmed", now, true); return;
        }
        enter(c, WEJ_MASTER_HOME_PAN, now);
      }
      break;

    case WEJ_MASTER_HOME_PAN:
      if (!c->ops.servo_write(WEJ_SERVO_PAN, WEJ_PAN_REST_DEG)) {
        fail_cycle(c, "Pan return command failed", now, true); return;
      }
      enter(c, WEJ_MASTER_WAIT_PAN_HOME, now);
      break;

    case WEJ_MASTER_WAIT_PAN_HOME:
      if (elapsed(c, now, WEJ_PAN_HOME_SETTLE_MS)) {
        if (!c->ops.servo_confirm_position(WEJ_SERVO_PAN, WEJ_PAN_REST_DEG)) {
          fail_cycle(c, "Pan rest position not confirmed", now, true); return;
        }
        enter(c, WEJ_MASTER_POST_SORT_SENSORS, now);
      }
      break;

    case WEJ_MASTER_POST_SORT_SENSORS: {
      for (unsigned i = 0; i < WEJ_PARTITION_SENSOR_COUNT; ++i) {
        c->fill[i].available = false;
        c->fill[i].status = WEJ_FILL_UNAVAILABLE;
        c->fill[i].empty_confirmed = false;
      }
      // Always make a post-sort attempt; failures affect fill status only, not
      // the already-completed sorting result.
      if (!c->ops.read_all_fill_levels(c->fill)) {
        for (unsigned i = 0; i < WEJ_PARTITION_SENSOR_COUNT; ++i) {
          c->fill[i].available = false;
          c->fill[i].status = WEJ_FILL_UNAVAILABLE;
          c->fill[i].empty_confirmed = false;
        }
        log_msg(c, "Ultrasonic sweep failed; partition levels unavailable");
      }
      for (unsigned i = 0; i < WEJ_PARTITION_SENSOR_COUNT; ++i) {
        if (!c->fill[i].available) log_msg(c, "A partition ultrasonic reading is unavailable");
      }
      update_partition_full_latch(c);
      if (fill_has_warning(c)) {
        show(c, "Sorting Complete", "Bin Near Full");
        log_msg(c, "At least one compartment is near configured capacity");
      } else if (fill_has_unavailable(c)) {
        show(c, "Sorting Complete", "Fill Sensor Fault");
      } else {
        show(c, "Sorting Complete", "Standby Soon");
      }
      log_msg(c, "Cycle completed");
      report(c, true);
      begin_rearm(c, now);
      break;
    }

    case WEJ_MASTER_REARM:
      if (!c->ops.read_motion_active(&active)) {
        log_msg(c, "RCWL read failed during re-arm");
        // Keep locked; don't turn a sensor failure into an unguarded trigger.
        break;
      }
      (void)wej_trigger_poll(&c->trigger, active, now);
      if (wej_trigger_try_rearm(&c->trigger, now)) {
        enter(c, WEJ_MASTER_STANDBY, now);
        show(c, "WALL-E Junior", "Standby - Ready");
      }
      break;

    case WEJ_MASTER_ERROR:
      if (c->servo_recovery_needed) {
        const bool tilt_ok = c->ops.servo_write(WEJ_SERVO_TILT, WEJ_TILT_REST_DEG);
        const bool pan_ok = c->ops.servo_write(WEJ_SERVO_PAN, WEJ_PAN_REST_DEG);
        log_msg(c, (tilt_ok && pan_ok) ? "Best-effort servo recovery commands sent" : "Servo recovery command failed");
      }
      c->servo_recovery_needed = false;
      begin_rearm(c, now);
      break;

    case WEJ_MASTER_NOT_READY:
    default:
      break;
  }
}

WejMasterState wej_master_state(const WejMasterController* c) {
  return c ? c->state : WEJ_MASTER_NOT_READY;
}
const char* wej_master_state_name(WejMasterState s) {
  switch (s) {
    case WEJ_MASTER_STARTUP: return "startup";
    case WEJ_MASTER_STANDBY: return "standby";
    case WEJ_MASTER_SETTLING_OBJECT: return "settling_object";
    case WEJ_MASTER_CLASSIFYING: return "classifying";
    case WEJ_MASTER_MOVE_PAN: return "move_pan";
    case WEJ_MASTER_WAIT_PAN_SETTLE: return "wait_pan_settle";
    case WEJ_MASTER_MOVE_TILT: return "move_tilt";
    case WEJ_MASTER_RELEASE_WAIT: return "release_wait";
    case WEJ_MASTER_HOME_TILT: return "home_tilt";
    case WEJ_MASTER_WAIT_TILT_HOME: return "wait_tilt_home";
    case WEJ_MASTER_HOME_PAN: return "home_pan";
    case WEJ_MASTER_WAIT_PAN_HOME: return "wait_pan_home";
    case WEJ_MASTER_POST_SORT_SENSORS: return "post_sort_sensors";
    case WEJ_MASTER_REARM: return "rearm";
    case WEJ_MASTER_ERROR: return "error";
    case WEJ_MASTER_NOT_READY: return "not_ready";
    default: return "invalid";
  }
}
