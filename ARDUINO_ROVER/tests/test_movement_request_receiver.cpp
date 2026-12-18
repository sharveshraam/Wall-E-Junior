#include <cassert>
#include <cstdio>

#include "../movement_request_receiver.h"

int main() {
  static_assert(WEJ_ARDUINO_MOVEMENT_REQUEST_PIN == 7U,
                "Arduino movement request input is pin 7");
  WejMovementRequestReceiver receiver{};

  // Startup LOW is only the idle state, not a request.
  wej_movement_request_receiver_init(&receiver, false);
  assert(!wej_movement_request_receiver_poll(&receiver, false, false));

  // A single rising edge is accepted once; sustained HIGH cannot retrigger.
  assert(wej_movement_request_receiver_poll(&receiver, true, false));
  assert(!wej_movement_request_receiver_poll(&receiver, true, true));
  assert(!wej_movement_request_receiver_poll(&receiver, true, false));

  // LOW during a cycle is not sufficient to re-arm. LOW after idle is.
  assert(!wej_movement_request_receiver_poll(&receiver, false, true));
  assert(!wej_movement_request_receiver_poll(&receiver, false, false));
  assert(wej_movement_request_receiver_poll(&receiver, true, false));

  // A rising edge while already moving is ignored. It cannot be replayed by
  // the remaining HIGH level after the current cycle ends.
  wej_movement_request_receiver_init(&receiver, false);
  assert(!wej_movement_request_receiver_poll(&receiver, true, true));
  assert(!wej_movement_request_receiver_poll(&receiver, true, false));
  assert(!wej_movement_request_receiver_poll(&receiver, false, false));
  assert(wej_movement_request_receiver_poll(&receiver, true, false));

  // A HIGH present at boot is not interpreted as a fresh rising edge.
  wej_movement_request_receiver_init(&receiver, true);
  assert(!wej_movement_request_receiver_poll(&receiver, true, false));
  assert(!wej_movement_request_receiver_poll(&receiver, false, false));
  assert(wej_movement_request_receiver_poll(&receiver, true, false));

  std::puts("ALL ARDUINO MOVEMENT REQUEST RECEIVER TESTS PASSED");
}
