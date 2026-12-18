#ifndef WALL_E_JUNIOR_ROVER_REQUEST_SIGNAL_H
#define WALL_E_JUNIOR_ROVER_REQUEST_SIGNAL_H

#include <stdbool.h>
#include <stdint.h>

// Non-blocking active-HIGH pulse driver. The caller supplies the physical GPIO
// write callback and calls tick() from the regular controller loop.
#define WEJ_ROVER_REQUEST_PULSE_MS 250U

typedef bool (*WejRoverRequestWriteLevel)(bool high);

typedef struct {
  WejRoverRequestWriteLevel write_level;
  uint32_t high_started_ms;
  bool initialized;
  bool pulse_high;
} WejRoverRequestSignal;

// Initialization always attempts to drive LOW before accepting requests.
bool wej_rover_request_signal_init(WejRoverRequestSignal* signal,
                                   WejRoverRequestWriteLevel write_level);
// Starts one HIGH pulse unless uninitialized or a pulse is already active.
bool wej_rover_request_signal_start(WejRoverRequestSignal* signal,
                                    uint32_t now_ms);
// Call periodically; returns the output LOW after the configured pulse width.
void wej_rover_request_signal_tick(WejRoverRequestSignal* signal,
                                   uint32_t now_ms);
// Best-effort LOW on shutdown/error paths.
void wej_rover_request_signal_stop(WejRoverRequestSignal* signal);

#endif
