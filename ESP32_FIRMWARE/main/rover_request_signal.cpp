#include "rover_request_signal.h"

bool wej_rover_request_signal_init(WejRoverRequestSignal* signal,
                                   WejRoverRequestWriteLevel write_level) {
  if (!signal) return false;
  signal->write_level = write_level;
  signal->high_started_ms = 0;
  signal->initialized = false;
  signal->pulse_high = false;
  if (!write_level || !write_level(false)) return false;
  signal->initialized = true;
  return true;
}

bool wej_rover_request_signal_start(WejRoverRequestSignal* signal,
                                    uint32_t now_ms) {
  if (!signal || !signal->initialized || signal->pulse_high ||
      !signal->write_level || !signal->write_level(true)) return false;
  signal->pulse_high = true;
  signal->high_started_ms = now_ms;
  return true;
}

void wej_rover_request_signal_tick(WejRoverRequestSignal* signal,
                                   uint32_t now_ms) {
  if (!signal || !signal->initialized || !signal->pulse_high) return;
  if ((uint32_t)(now_ms - signal->high_started_ms) < WEJ_ROVER_REQUEST_PULSE_MS) return;
  if (signal->write_level && signal->write_level(false)) signal->pulse_high = false;
}

void wej_rover_request_signal_stop(WejRoverRequestSignal* signal) {
  if (!signal) return;
  if (signal->write_level) (void)signal->write_level(false);
  signal->pulse_high = false;
  signal->initialized = false;
}
