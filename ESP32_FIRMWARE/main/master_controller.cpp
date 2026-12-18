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
  if (c && c->ops.display) c->ops.display(a, b);
}
void enter(WejMasterController* c, WejMasterState s, uint32_t now) {
  c->state = s;
  c->state_entered_ms = now;
}
bool elapsed(const WejMasterController* c, uint32_t now, uint32_t duration) {
  return (uint32_t)(now - c->state_entered_ms) >= duration;
}
void report(WejMasterController* c, bool success) {
  if (!c->cycle_result_reported) {
    if (success) ++c->cycles_completed; else ++c->cycles_failed;
    if (c->ops.cycle_result) c->ops.cycle_result(success, c->destination, c->confidence);
    c->cycle_result_reported = true;
  }
}
void begin_rearm(WejMasterController* c, uint32_t now) {
  wej_trigger_cycle_finished(&c->trigger, now);
  enter(c, WEJ_MASTER_REARM, now);
}
void fail_cycle(WejMasterController* c, const char* error, uint32_t now, bool servo_fault) {
  c->last_error = error;
  c->last_error_at_ms = now;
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
  for (unsigned i = 0; i < 4; ++i) if (!c->fill[i].available) return true;
  return false;
}
bool fill_has_warning(const WejMasterController* c) {
  for (unsigned i = 0; i < 4; ++i)
    if (c->fill[i].available && c->fill[i].status == WEJ_FILL_NEAR_FULL) return true;
  return false;
}
} // namespace

WejDestination wej_destination_for_class(WejClass c) {
  // Preserve model indices, but do not infer a Paper/Other destination from
  // `dry`: RealWaste's moisture labels are weak material proxies and the
  // merged training labels are heterogeneous. Keep dry unmapped until the
  // product policy explicitly approves this destination mapping.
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
      !c->ops.servo_confirm_position || !c->ops.read_all_fill_levels) {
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
        c->low_confidence_fallback = false;
        c->model_class = WEJ_CLASS_UNKNOWN;
        c->classification_status = WEJ_CLASSIFY_OK;
        c->classification_valid = false;
        c->last_error = nullptr;
        ++c->cycles_started;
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
      c->classification_status = result.status;
      c->model_class = result.model_class;
      if (result.status != WEJ_CLASSIFY_OK) {
        static const char* const errors[] = {
          "Classification failed", "Camera link failed", "Capture failed",
          "Invalid image", "Inference failed", "Model unavailable", "Bad AI data"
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
      c->classification_valid = true;
      if (result.confidence < WEJ_CONFIDENCE_THRESHOLD) {
        c->destination = WEJ_ROUTE_PAPER_OTHER;
        c->low_confidence_fallback = true;
        char line[32];
        std::snprintf(line, sizeof(line), "Confidence %.0f%%", (double)(result.confidence * 100.0f));
        show(c, "Low Confidence", "Routing: Paper/Other");
        log_msg(c, line);
        log_msg(c, "Valid low-confidence AI result; applying Paper/Other fallback");
      } else {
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
      }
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
      for (unsigned i = 0; i < 4; ++i) {
        c->fill[i].available = false;
        c->fill[i].status = WEJ_FILL_UNAVAILABLE;
      }
      // Always make a post-sort attempt; failures affect fill status only, not
      // the already-completed sorting result.
      if (!c->ops.read_all_fill_levels(c->fill)) {
        for (unsigned i = 0; i < 4; ++i) {
          c->fill[i].available = false;
          c->fill[i].status = WEJ_FILL_UNAVAILABLE;
        }
        log_msg(c, "Ultrasonic sweep failed; all bin levels unavailable");
      }
      c->fill_sweep_done = true;
      for (unsigned i = 0; i < 4; ++i) {
        if (!c->fill[i].available) log_msg(c, "A compartment ultrasonic reading is unavailable");
      }
      if (fill_has_warning(c)) {
        show(c, "Sorting Complete", "Bin Near Full");
        log_msg(c, "At least one compartment is near configured capacity");
      } else if (fill_has_unavailable(c)) {
        show(c, "Sorting Complete", "Fill Sensor Fault");
      } else {
        show(c, "Sorting Complete", "Standby Soon");
      }
      log_msg(c, c->low_confidence_fallback ? "Cycle completed via Paper/Other fallback" : "Cycle completed");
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

void wej_master_telemetry(const WejMasterController* c, WejMasterTelemetry* out) {
  if (!out) return;
  std::memset(out, 0, sizeof(*out));
  if (!c) {
    out->state = WEJ_MASTER_NOT_READY;
    out->destination = WEJ_ROUTE_INVALID;
    out->model_class = WEJ_CLASS_UNKNOWN;
    return;
  }
  out->state = c->state;
  out->initialized = c->initialized;
  out->model_class = c->model_class;
  out->confidence = c->confidence;
  out->classification_status = c->classification_status;
  out->classification_valid = c->classification_valid;
  out->destination = c->destination;
  out->low_confidence_fallback = c->low_confidence_fallback;
  for (unsigned i = 0; i < 4; ++i) out->fill[i] = c->fill[i];
  out->fill_sweep_done = c->fill_sweep_done;
  out->cycles_started = c->cycles_started;
  out->cycles_completed = c->cycles_completed;
  out->cycles_failed = c->cycles_failed;
  out->last_error = c->last_error;
  out->last_error_at_ms = c->last_error_at_ms;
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
