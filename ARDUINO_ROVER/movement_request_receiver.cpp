#include "movement_request_receiver.h"

#ifdef ARDUINO
#include <Arduino.h>
#endif

void wej_movement_request_receiver_init(WejMovementRequestReceiver* receiver,
                                        bool signal_high_at_startup) {
  if (!receiver) return;
  receiver->initialized = true;
  receiver->previous_high = signal_high_at_startup;
  receiver->armed = !signal_high_at_startup;
}

bool wej_movement_request_receiver_poll(WejMovementRequestReceiver* receiver,
                                        bool signal_high,
                                        bool movement_cycle_running) {
  if (!receiver || !receiver->initialized) return false;

  const bool rising_edge = signal_high && !receiver->previous_high;
  receiver->previous_high = signal_high;

  // Re-arm only after LOW is observed and the prior movement sequence is idle.
  if (!signal_high) {
    if (!movement_cycle_running) receiver->armed = true;
    return false;
  }

  if (!rising_edge || movement_cycle_running || !receiver->armed) return false;
  receiver->armed = false;
  return true;
}

#ifdef ARDUINO
void wej_movement_request_receiver_begin(WejMovementRequestReceiver* receiver) {
  pinMode(WEJ_ARDUINO_MOVEMENT_REQUEST_PIN, INPUT);
  wej_movement_request_receiver_init(
      receiver, digitalRead(WEJ_ARDUINO_MOVEMENT_REQUEST_PIN) == HIGH);
}

bool wej_movement_request_receiver_poll_pin(WejMovementRequestReceiver* receiver,
                                            bool movement_cycle_running) {
  return wej_movement_request_receiver_poll(
      receiver, digitalRead(WEJ_ARDUINO_MOVEMENT_REQUEST_PIN) == HIGH,
      movement_cycle_running);
}
#endif
