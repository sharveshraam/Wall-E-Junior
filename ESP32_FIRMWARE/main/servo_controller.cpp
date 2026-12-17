#include "servo_controller.h"

#include <cstdio>
#include "../config/board_config.h"
#include "../config/servo_config.h"

bool wej_servo_init(void) {
  std::printf("[servo] init: pins not configured. actuation disabled.\n");
  std::printf("[servo] WEJ_ENABLE_ACTUATION=%d WEJ_DEBUG_NO_ACTUATION=%d\n",
              WEJ_ENABLE_ACTUATION, WEJ_DEBUG_NO_ACTUATION);
  return true; // safe no-op init
}

void wej_servo_home(void) {
  std::printf("[servo] HOME (no physical move in stub)\n");
}

bool wej_servo_route(WejClass route_class, bool allow_physical_move) {
  const char* name = wej_class_name(route_class);
  std::printf("[servo] ROUTE COMMAND: %s\n", name);

  if (!allow_physical_move || WEJ_DEBUG_NO_ACTUATION || !WEJ_ENABLE_ACTUATION) {
    std::printf("[servo] physical actuation BLOCKED (debug/disabled/unsafe)\n");
    return true;
  }

  // TODO: implement LEDC PWM once servo model, pins, angles, and power are confirmed.
  std::printf("[servo] TODO: physical move not implemented\n");
  return false;
}
