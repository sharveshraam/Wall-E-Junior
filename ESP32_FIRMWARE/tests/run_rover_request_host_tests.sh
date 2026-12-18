#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${OUT:-/tmp/wej_rover_request_tests}"
mkdir -p "$OUT"
CXX="${CXX:-g++}"
FLAGS=(-std=c++17 -Wall -Wextra -Werror -pedantic)

"$CXX" "${FLAGS[@]}" \
  "$ROOT/ESP32_FIRMWARE/tests/test_rover_request_signal.cpp" \
  "$ROOT/ESP32_FIRMWARE/main/rover_request_signal.cpp" \
  -o "$OUT/test_rover_request_signal"
"$OUT/test_rover_request_signal"

"$CXX" "${FLAGS[@]}" \
  "$ROOT/ARDUINO_ROVER/tests/test_movement_request_receiver.cpp" \
  "$ROOT/ARDUINO_ROVER/movement_request_receiver.cpp" \
  -o "$OUT/test_movement_request_receiver"
"$OUT/test_movement_request_receiver"

"$CXX" "${FLAGS[@]}" \
  "$ROOT/ESP32_FIRMWARE/tests/test_master_controller.cpp" \
  "$ROOT/ESP32_FIRMWARE/main/master_controller.cpp" \
  "$ROOT/ESP32_FIRMWARE/main/trigger_controller.cpp" \
  "$ROOT/ESP32_FIRMWARE/main/ultrasonic_controller.cpp" \
  -o "$OUT/test_master_controller"
"$OUT/test_master_controller"

"$CXX" "${FLAGS[@]}" \
  "$ROOT/ESP32_FIRMWARE/tests/test_diagnostic_mode.cpp" \
  "$ROOT/ESP32_FIRMWARE/main/diagnostic_mode.cpp" \
  -o "$OUT/test_diagnostic_mode"
"$OUT/test_diagnostic_mode"

"$CXX" "${FLAGS[@]}" \
  "$ROOT/ESP32_FIRMWARE/tests/test_ultrasonic_controller.cpp" \
  "$ROOT/ESP32_FIRMWARE/main/ultrasonic_controller.cpp" \
  -o "$OUT/test_ultrasonic_controller"
"$OUT/test_ultrasonic_controller"

"$CXX" "${FLAGS[@]}" \
  "$ROOT/ESP32_FIRMWARE/tests/test_classification_logic.cpp" \
  "$ROOT/ESP32_FIRMWARE/main/classification_logic.cpp" \
  -o "$OUT/test_classification_logic"
"$OUT/test_classification_logic"

"$CXX" "${FLAGS[@]}" \
  "$ROOT/ESP32_FIRMWARE/tests/test_gpio_config.cpp" \
  -o "$OUT/test_gpio_config"
"$OUT/test_gpio_config"
