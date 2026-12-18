#include <cassert>
#include <cstdio>
#include <vector>

#include "../main/rover_request_signal.h"
#include "../config/gpio_config.h"

static_assert(WEJ_GPIO_ROVER_MOVE_REQUEST == 40,
              "the owner-assigned movement request output is GPIO40");

static std::vector<bool> levels;
static bool write_level(bool high) {
  levels.push_back(high);
  return true;
}

int main() {
  WejRoverRequestSignal signal{};
  levels.clear();
  assert(wej_rover_request_signal_init(&signal, write_level));
  assert(levels.size() == 1 && !levels.back()); // startup LOW
  assert(!signal.pulse_high);

  assert(wej_rover_request_signal_start(&signal, 1000));
  assert(levels.size() == 2 && levels.back());
  assert(!wej_rover_request_signal_start(&signal, 1050)); // no overlapping pulse
  wej_rover_request_signal_tick(&signal, 1249);
  assert(signal.pulse_high && levels.back());
  wej_rover_request_signal_tick(&signal, 1250);
  assert(!signal.pulse_high && !levels.back()); // 250 ms HIGH, then LOW

  assert(wej_rover_request_signal_start(&signal, 1300)); // module re-usable
  wej_rover_request_signal_tick(&signal, 1550);
  assert(!signal.pulse_high && !levels.back());

  wej_rover_request_signal_stop(&signal);
  assert(!levels.back());
  std::puts("ALL S3 ROVER REQUEST SIGNAL TESTS PASSED");
}
