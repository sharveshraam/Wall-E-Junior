#include "ultrasonic_controller.h"

static void sort_u16(uint16_t* a, uint8_t n) {
  for (uint8_t i = 1; i < n; ++i) {
    uint16_t v = a[i];
    uint8_t j = i;
    while (j > 0 && a[j - 1] > v) { a[j] = a[j - 1]; --j; }
    a[j] = v;
  }
}

WejFillReading wej_ultrasonic_evaluate(const uint16_t* samples, uint8_t count) {
  WejFillReading r = {false, 0U, 0U, WEJ_FILL_UNAVAILABLE, false};
  if (!samples) return r;

  uint16_t valid[WEJ_ULTRASONIC_SAMPLES];
  uint8_t n = 0;
  uint8_t consecutive_full = 0;
  uint8_t consecutive_empty = 0;
  bool partition_full = false;
  bool partition_empty = false;
  const uint8_t limit = count < WEJ_ULTRASONIC_SAMPLES ? count : WEJ_ULTRASONIC_SAMPLES;
  for (uint8_t i = 0; i < limit; ++i) {
    const uint16_t sample = samples[i];
    if (sample < WEJ_ULTRASONIC_MIN_CM || sample > WEJ_ULTRASONIC_MAX_CM) {
      // Invalid/missing measurements do not count and break consecutiveness.
      consecutive_full = 0;
      consecutive_empty = 0;
      continue;
    }

    valid[n++] = sample;
    if (sample <= WEJ_PARTITION_FULL_DISTANCE_CM) {
      if (consecutive_full < WEJ_PARTITION_FULL_STREAK_READINGS)
        ++consecutive_full;
      if (consecutive_full >= WEJ_PARTITION_FULL_STREAK_READINGS)
        partition_full = true;
    } else {
      consecutive_full = 0;
    }

    const uint16_t empty_low = (uint16_t)(WEJ_BIN_EMPTY_DISTANCE_CM -
                                          WEJ_PARTITION_EMPTY_TOLERANCE_CM);
    const uint16_t empty_high = (uint16_t)(WEJ_BIN_EMPTY_DISTANCE_CM +
                                           WEJ_PARTITION_EMPTY_TOLERANCE_CM);
    if (sample >= empty_low && sample <= empty_high) {
      if (consecutive_empty < WEJ_PARTITION_EMPTY_STREAK_READINGS)
        ++consecutive_empty;
      if (consecutive_empty >= WEJ_PARTITION_EMPTY_STREAK_READINGS)
        partition_empty = true;
    } else {
      consecutive_empty = 0;
    }
  }
  if (n < 3U) return r;

  sort_u16(valid, n);
  const uint16_t median = (n & 1U) ? valid[n / 2U]
                                    : (uint16_t)((valid[n / 2U - 1U] + valid[n / 2U]) / 2U);
  const int32_t span = (int32_t)WEJ_BIN_EMPTY_DISTANCE_CM -
                       (int32_t)WEJ_PARTITION_FULL_DISTANCE_CM;
  int32_t percent = ((int32_t)WEJ_BIN_EMPTY_DISTANCE_CM - (int32_t)median) * 100 / span;
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  r.available = true;
  r.distance_cm = median;
  r.fill_percent = (uint8_t)percent;
  r.empty_confirmed = partition_empty;
  if (partition_full) r.status = WEJ_FILL_PARTITION_FULL;
  else if (r.fill_percent >= WEJ_BIN_NEAR_FULL_PERCENT) r.status = WEJ_FILL_NEAR_FULL;
  else r.status = WEJ_FILL_OK;
  return r;
}
