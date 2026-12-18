#include "ultrasonic_controller.h"

static void sort_u16(uint16_t* a, uint8_t n) {
  for (uint8_t i = 1; i < n; ++i) {
    uint16_t v = a[i];
    uint8_t j = i;
    while (j > 0 && a[j - 1] > v) { a[j] = a[j - 1]; --j; }
    a[j] = v;
  }
}

WejFillReading wej_ultrasonic_evaluate(const uint16_t* samples, uint8_t count,
                                        uint16_t empty_cm, uint16_t full_cm,
                                        uint8_t near_full_percent) {
  WejFillReading r = {false, 0U, 0U, WEJ_FILL_UNAVAILABLE};
  if (!samples || empty_cm <= full_cm || near_full_percent > 100U) return r;
  uint16_t valid[WEJ_ULTRASONIC_SAMPLES];
  uint8_t n = 0;
  const uint8_t limit = count < WEJ_ULTRASONIC_SAMPLES ? count : WEJ_ULTRASONIC_SAMPLES;
  for (uint8_t i = 0; i < limit; ++i) {
    if (samples[i] >= WEJ_ULTRASONIC_MIN_CM && samples[i] <= WEJ_ULTRASONIC_MAX_CM)
      valid[n++] = samples[i];
  }
  if (n < 3U) return r;
  sort_u16(valid, n);
  const uint16_t median = (n & 1U) ? valid[n / 2U]
                                    : (uint16_t)((valid[n / 2U - 1U] + valid[n / 2U]) / 2U);
  int32_t percent = ((int32_t)empty_cm - median) * 100 / ((int32_t)empty_cm - full_cm);
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  r.available = true;
  r.distance_cm = median;
  r.fill_percent = (uint8_t)percent;
  r.status = r.fill_percent >= near_full_percent ? WEJ_FILL_NEAR_FULL : WEJ_FILL_OK;
  return r;
}
