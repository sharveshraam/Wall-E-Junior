#!/usr/bin/env bash
# Compile-only check of the ESP32-S3 application sources, including the
# ESP-IDF code paths (#if defined(ESP_PLATFORM)), on a host machine.
#
# This is NOT an ESP-IDF build and it cannot replace one: the shims in
# tests/mock_idf are empty declarations used only for type checking. It does
# prove that every application source - including main.cpp and the OLED
# integration - compiles as ESP-IDF C++ and that no symbol/signature is
# obviously wrong.
#
#   ./build_app_sources_host_check.sh
set -uo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$(cd "$HERE/.." && pwd)"
OUT="${OUT:-/tmp/wej_app_check}"
CXX="${CXX:-g++}"
CXXFLAGS="-std=c++17 -O0 -Wall -Wextra -Wno-unused-parameter -c -DESP_PLATFORM"
INC="-I$HERE/mock_idf -I$FW/main -I$FW/config -I$FW/model"
mkdir -p "$OUT"

# ai_inference.cpp is excluded: it needs the real esp-tflite-micro headers.
# tests/build_tflm_host.sh builds and runs that file against the real TFLM tree.
SOURCES="
main.cpp
oled_display.cpp
oled_ui.cpp
master_controller.cpp
trigger_controller.cpp
camera.cpp
camera_protocol.cpp
servo_controller.cpp
ultrasonic_driver.cpp
ultrasonic_controller.cpp
image_processing.cpp
classification_logic.cpp
prediction_handler.cpp
ai_classifier.cpp
"

fail=0
for src in $SOURCES; do
  printf '%-28s ' "$src"
  if "$CXX" $CXXFLAGS $INC "$FW/main/$src" -o "$OUT/${src%.cpp}.o" \
       2>"$OUT/${src%.cpp}.log"; then
    if [ -s "$OUT/${src%.cpp}.log" ]; then
      echo "OK (warnings)"
      sed -n '1,6p' "$OUT/${src%.cpp}.log"
    else
      echo "OK"
    fi
  else
    echo "FAILED"
    sed -n '1,25p' "$OUT/${src%.cpp}.log"
    fail=$((fail+1))
  fi
done

echo
if [ "$fail" -ne 0 ]; then
  echo "APP SOURCE CHECK: $fail source(s) failed"
  exit 1
fi
echo "APP SOURCE CHECK: all application sources compile (ESP_PLATFORM paths)"
