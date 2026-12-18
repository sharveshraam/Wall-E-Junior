#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${OUT:-/tmp/wej_camera_host_tests}"
mkdir -p "$OUT"
CXX="${CXX:-g++}"
FLAGS=(-std=c++17 -Wall -Wextra -Werror -pedantic)

"$CXX" "${FLAGS[@]}" \
  "$ROOT/ESP32_FIRMWARE/tests/test_camera_protocol.cpp" \
  "$ROOT/CAMERA_LINK_PROTOCOL/camera_protocol.cpp" \
  -o "$OUT/test_camera_protocol"
"$OUT/test_camera_protocol"

"$CXX" "${FLAGS[@]}" \
  "$ROOT/ESP32_FIRMWARE/tests/test_camera_link_simulation.cpp" \
  "$ROOT/CAMERA_LINK_PROTOCOL/camera_protocol.cpp" \
  -o "$OUT/test_camera_link_simulation"
"$OUT/test_camera_link_simulation"
