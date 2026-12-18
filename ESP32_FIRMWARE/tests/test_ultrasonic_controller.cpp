#include <cassert>
#include <cstdio>
#include "../main/ultrasonic_controller.h"

static void test_median_and_percentage() {
  const uint16_t s[5] = {30, 31, 300, 29, 30};
  const WejFillReading r = wej_ultrasonic_evaluate(s, 5, 45, 10, 80);
  assert(r.available && r.distance_cm == 30);
  assert(r.fill_percent == 42 && r.status == WEJ_FILL_OK);
}
static void test_invalid_samples_mark_unavailable() {
  const uint16_t s[5] = {0, 1, 500, 0, 1};
  const WejFillReading r = wej_ultrasonic_evaluate(s, 5, 45, 10, 80);
  assert(!r.available && r.status == WEJ_FILL_UNAVAILABLE);
}
static void test_near_full_clamps_at_100() {
  const uint16_t s[5] = {2, 3, 2, 4, 2};
  const WejFillReading r = wej_ultrasonic_evaluate(s, 5, 45, 10, 80);
  assert(r.available && r.fill_percent == 100 && r.status == WEJ_FILL_NEAR_FULL);
}
int main() {
  test_median_and_percentage();
  test_invalid_samples_mark_unavailable();
  test_near_full_clamps_at_100();
  std::puts("ALL ULTRASONIC FILTER TESTS PASSED");
}
