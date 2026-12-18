#include "trigger_controller.h"

void wej_trigger_init(WejTriggerController* t, uint32_t now_ms) {
  if (!t) return;
  t->armed = false; // Startup must not treat a boot-time high as a fresh edge.
  t->raw_high = false;
  t->stable_high = false;
  t->low_rearm_ready = false;
  t->raw_changed_at_ms = now_ms;
  t->low_since_ms = now_ms;
  t->last_cycle_finished_ms = now_ms;
}

bool wej_trigger_poll(WejTriggerController* t, bool active, uint32_t now_ms) {
  if (!t) return false;
  if (active != t->raw_high) {
    t->raw_high = active;
    t->raw_changed_at_ms = now_ms;
  }
  if (active && !t->stable_high &&
      (uint32_t)(now_ms - t->raw_changed_at_ms) >= WEJ_MOTION_DEBOUNCE_MS) {
    t->stable_high = true;
    if (t->armed) {
      t->armed = false;
      return true;
    }
  } else if (!active && t->stable_high &&
             (uint32_t)(now_ms - t->raw_changed_at_ms) >= WEJ_MOTION_DEBOUNCE_MS) {
    t->stable_high = false;
    t->low_since_ms = now_ms;
  } else if (!active && !t->stable_high) {
    // Track continuously low signal. This is a re-arm condition only; it is
    // deliberately not treated as evidence that an object was removed.
    if ((uint32_t)(now_ms - t->low_since_ms) >= WEJ_TRIGGER_LOW_REARM_MS)
      t->low_rearm_ready = true;
  }
  return false;
}

void wej_trigger_cycle_finished(WejTriggerController* t, uint32_t now_ms) {
  if (!t) return;
  t->last_cycle_finished_ms = now_ms;
  t->armed = false;
  t->low_rearm_ready = false;
}

bool wej_trigger_try_rearm(WejTriggerController* t, uint32_t now_ms) {
  if (!t || t->armed || !t->low_rearm_ready) return false;
  if ((uint32_t)(now_ms - t->last_cycle_finished_ms) < WEJ_TRIGGER_QUIET_MS)
    return false;
  t->armed = true;
  return true;
}
