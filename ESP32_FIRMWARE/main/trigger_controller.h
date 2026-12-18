#ifndef WALL_E_JUNIOR_TRIGGER_CONTROLLER_H
#define WALL_E_JUNIOR_TRIGGER_CONTROLLER_H

#include <stdbool.h>
#include <stdint.h>
#include "../config/master_config.h"

typedef struct {
  bool armed;
  bool raw_high;
  bool stable_high;
  bool low_rearm_ready;
  uint32_t raw_changed_at_ms;
  uint32_t low_since_ms;
  uint32_t last_cycle_finished_ms;
} WejTriggerController;

void wej_trigger_init(WejTriggerController* trigger, uint32_t now_ms);
// Call only while in standby. true means one debounced rising motion event.
bool wej_trigger_poll(WejTriggerController* trigger, bool active, uint32_t now_ms);
// Locks out input until quiet interval and stable-low rearm are both satisfied.
void wej_trigger_cycle_finished(WejTriggerController* trigger, uint32_t now_ms);
bool wej_trigger_try_rearm(WejTriggerController* trigger, uint32_t now_ms);

#endif
