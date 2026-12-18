#ifndef WALL_E_JUNIOR_MOVEMENT_REQUEST_RECEIVER_H
#define WALL_E_JUNIOR_MOVEMENT_REQUEST_RECEIVER_H

#include <stdbool.h>
#include <stdint.h>

// Arduino-side wiring contract. The rover sketch should configure this pin as
// INPUT and pass digitalRead(7) plus its existing movement-state-machine busy
// state to poll() once per loop iteration.
#define WEJ_ARDUINO_MOVEMENT_REQUEST_PIN 7U

typedef struct {
  bool initialized;
  bool previous_high;
  bool armed;
} WejMovementRequestReceiver;

// Seed with the level already present at boot; a startup HIGH is never treated
// as a rising-edge request. The line must go LOW before the receiver can arm.
void wej_movement_request_receiver_init(WejMovementRequestReceiver* receiver,
                                        bool signal_high_at_startup);
// Returns true exactly once for an accepted rising edge. The caller should
// invoke its existing non-blocking movement state-machine start function only
// when this returns true. A busy cycle ignores the request.
bool wej_movement_request_receiver_poll(WejMovementRequestReceiver* receiver,
                                        bool signal_high,
                                        bool movement_cycle_running);

#ifdef ARDUINO
// Convenience adapter for an Arduino sketch: configures pin 7 as INPUT, seeds
// the startup level without generating a false edge, and polls digitalRead(7).
void wej_movement_request_receiver_begin(WejMovementRequestReceiver* receiver);
bool wej_movement_request_receiver_poll_pin(WejMovementRequestReceiver* receiver,
                                            bool movement_cycle_running);
#endif

#endif
