#include <cassert>
#include <cstdio>
#include "../config/gpio_config.h"
#include "../config/sensor_config.h"
#include "../main/ultrasonic_controller.h"

static WejFillReading evaluate(const uint16_t* samples, uint8_t count = 5) {
  return wej_ultrasonic_evaluate(samples, count);
}

static void test_empty_reference_is_23_cm_not_full() {
  const uint16_t s[5] = {23, 23, 23, 23, 23};
  const WejFillReading r = evaluate(s);
  assert(r.available && r.distance_cm == WEJ_BIN_EMPTY_DISTANCE_CM);
  assert(r.distance_cm == 23 && r.fill_percent == 0);
  assert(r.status == WEJ_FILL_OK);
}

static void test_one_partition_three_consecutive_full_readings() {
  const uint16_t s[5] = {1, 1, 1, 4, 5};
  const WejFillReading r = evaluate(s);
  assert(r.available && r.status == WEJ_FILL_PARTITION_FULL);
  assert(r.distance_cm <= WEJ_PARTITION_FULL_DISTANCE_CM);
}

static void test_two_full_readings_do_not_trigger() {
  const uint16_t s[5] = {1, 1, 2, 3, 4};
  const WejFillReading r = evaluate(s);
  assert(r.available && r.status != WEJ_FILL_PARTITION_FULL);
}

static void test_invalid_reading_breaks_consecutive_streak() {
  const uint16_t s[5] = {1, 1, 0, 1, 1};
  const WejFillReading r = evaluate(s);
  assert(r.available && r.status != WEJ_FILL_PARTITION_FULL);
}

static void test_valid_nonfull_noise_breaks_streak() {
  const uint16_t s[5] = {1, 1, 2, 1, 1};
  const WejFillReading r = evaluate(s);
  assert(r.available && r.status != WEJ_FILL_PARTITION_FULL);
}

static void test_three_valid_full_samples_are_enough_and_invalids_not_counted() {
  const uint16_t s[5] = {1, 1, 1, 0, 0};
  const WejFillReading r = evaluate(s);
  assert(r.available && r.status == WEJ_FILL_PARTITION_FULL);
}

static void test_invalid_channel_is_unavailable_not_full() {
  const uint16_t s[5] = {0, 0, 0, 0, 0};
  const WejFillReading r = evaluate(s);
  assert(!r.available && r.status == WEJ_FILL_UNAVAILABLE);
}

static void test_fewer_than_three_valid_samples_are_unavailable() {
  const uint16_t s[5] = {1, 1, 0, 0, 0};
  const WejFillReading r = evaluate(s);
  assert(!r.available && r.status == WEJ_FILL_UNAVAILABLE);
}

static void test_empty_clear_requires_three_consecutive_readings_near_23_cm() {
  const uint16_t cleared[5] = {22, 23, 24, 8, 8};
  const WejFillReading r = evaluate(cleared);
  assert(r.available && r.empty_confirmed);
  const uint16_t noisy[5] = {23, 23, 8, 23, 23};
  const WejFillReading n = evaluate(noisy);
  assert(n.available && !n.empty_confirmed);
  const uint16_t invalid_break[5] = {23, 23, 0, 23, 23};
  const WejFillReading b = evaluate(invalid_break);
  assert(b.available && !b.empty_confirmed);
}

static void test_calibrated_full_threshold_is_one_cm() {
  static_assert(WEJ_PARTITION_SENSOR_COUNT == 4U, "all four physical sensors are modeled");
  static_assert(WEJ_ULTRASONIC_COUNT == 4U, "four ultrasonic channels are configured");
  static_assert(WEJ_GPIO_PARTITION_1_TRIG == -1 && WEJ_GPIO_PARTITION_1_ECHO == -1 &&
                WEJ_GPIO_PARTITION_2_TRIG == -1 && WEJ_GPIO_PARTITION_2_ECHO == -1 &&
                WEJ_GPIO_PARTITION_3_TRIG == -1 && WEJ_GPIO_PARTITION_3_ECHO == -1 &&
                WEJ_GPIO_PARTITION_4_TRIG == -1 && WEJ_GPIO_PARTITION_4_ECHO == -1,
                "do not assign sensor GPIOs before wiring is verified");
  static_assert(WEJ_BIN_EMPTY_DISTANCE_CM == 23U, "empty reference must be 23 cm");
  static_assert(WEJ_PARTITION_FULL_DISTANCE_CM == 1U, "full threshold must be 1 cm");
  static_assert(WEJ_PARTITION_FULL_STREAK_READINGS == 3U,
                "partition full requires three consecutive readings");
}

int main() {
  test_empty_reference_is_23_cm_not_full();
  test_one_partition_three_consecutive_full_readings();
  test_two_full_readings_do_not_trigger();
  test_invalid_reading_breaks_consecutive_streak();
  test_valid_nonfull_noise_breaks_streak();
  test_three_valid_full_samples_are_enough_and_invalids_not_counted();
  test_invalid_channel_is_unavailable_not_full();
  test_fewer_than_three_valid_samples_are_unavailable();
  test_empty_clear_requires_three_consecutive_readings_near_23_cm();
  test_calibrated_full_threshold_is_one_cm();
  std::puts("ALL ULTRASONIC PARTITION FULL TESTS PASSED (10 cases)");
}
