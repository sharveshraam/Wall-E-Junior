#!/usr/bin/env bash
# Host-side TFLite Micro build of the REAL firmware inference path.
#
# Compiles the esp-tflite-micro component sources (v1.4.4 tree at $TFLM)
# together with the firmware (main.cpp, ai_inference.cpp, ...) and the
# committed model_data.cc, links one host binary and runs it. The boot
# self-test then performs a REAL known-image inference and compares against
# the desktop INT8 expected probabilities (requirement: desktop vs device
# inference comparison - this is the x86/TFLM leg; the ESP32-S3 leg runs
# the same test on hardware).
#
# Usage:
#   TFLM=/tmp/tflm ./build_tflm_host.sh
# Env: TFLM (default /tmp/tflm), OUT (default /tmp/wej_tflm_host).
set -euo pipefail

REPO="$(cd "$(dirname "$0")/../.." && pwd)"
FW="$REPO/ESP32_FIRMWARE"
TFLM="${TFLM:-/tmp/tflm}"
OUT="${OUT:-/tmp/wej_tflm_host}"
OBJ="/tmp/tflm_build"
JOBS="$(nproc 2>/dev/null || echo 2)"

if [ ! -d "$TFLM/tensorflow/lite/micro" ]; then
  echo "FAIL: TFLM tree not found at $TFLM"
  echo "  fetch: https://codeload.github.com/espressif/esp-tflite-micro/tar.gz/refs/tags/v1.4.4"
  exit 1
fi
if [ ! -f "$FW/model/model_data.cc" ]; then
  echo "FAIL: $FW/model/model_data.cc missing (run export_model.py first)"
  exit 1
fi

mkdir -p "$OBJ"
CXX="${CXX:-g++}"
CXXFLAGS="-std=c++17 -O1 -Wno-unused-parameter"
INC="-I$TFLM -I$TFLM/third_party/flatbuffers/include -I$FW/model -I$FW/main -I$FW/config"

# --- source lists -----------------------------------------------------------
mapfile -t TFLM_SRC < <(
  find "$TFLM/tensorflow/lite/micro" -maxdepth 1 -name '*.cc' ! -name '*_test*' ! -path '*/esp/*'
  find "$TFLM/tensorflow/lite/micro/kernels" -maxdepth 1 -name '*.cc' ! -name '*_test*'
  find "$TFLM/tensorflow/lite/micro/kernels/internal" -maxdepth 1 -name '*.cc' ! -name '*_test*'
  find "$TFLM/tensorflow/lite/micro/arena_allocator" -maxdepth 1 -name '*.cc' ! -name '*_test*'
  find "$TFLM/tensorflow/lite/micro/memory_planner" -maxdepth 1 -name '*.cc' ! -name '*_test*'
)
FW_SRC=(
  "$FW/model/model_data.cc"
  "$FW/tests/flatbuffers_locale_shim.cpp"
  "$FW/main/main.cpp"
  "$FW/main/ai_inference.cpp"
  "$FW/main/image_processing.cpp"
  "$FW/main/prediction_handler.cpp"
  "$FW/main/classification_logic.cpp"
  "$FW/main/camera.cpp"
  "$FW/main/camera_protocol.cpp"
  "$FW/main/raindrop_sensor.cpp"
  "$FW/main/inductive_sensor.cpp"
  "$FW/main/servo_controller.cpp"
)
ALL_SRC=("${TFLM_SRC[@]}" "${FW_SRC[@]}")
echo "sources: ${#ALL_SRC[@]} files (TFLM ${#TFLM_SRC[@]} + firmware ${#FW_SRC[@]})"

# --- parallel compile -------------------------------------------------------
compile_one() {
  src="$1"; obj="$2"
  if [ -f "$obj" ] && [ "$obj" -nt "$src" ]; then return 0; fi
  $CXX $CXXFLAGS $INC -c "$src" -o "$obj" 2>"$obj.err" || {
    echo "COMPILE FAILED: $src"; cat "$obj.err"; return 1; }
}
export -f compile_one
export CXX CXXFLAGS INC

printf '%s\n' "${ALL_SRC[@]}" | while IFS= read -r src; do
  key=$(echo "$src" | sed "s|$TFLM|T|; s|$FW|F|; s|/|_|g")
  echo "$src $OBJ/$key.o"
done | xargs -P "$JOBS" -n 2 bash -c 'compile_one "$0" "$1"' || exit 1

OBJS=$(printf '%s\n' "${ALL_SRC[@]}" | while IFS= read -r src; do
  key=$(echo "$src" | sed "s|$TFLM|T|; s|$FW|F|; s|/|_|g")
  echo "$OBJ/$key.o"
done)

# --- link -------------------------------------------------------------------
echo "linking $OUT ..."
$CXX $OBJS -o "$OUT" -lm
echo "BUILD OK: $OUT ($(stat -c%s "$OUT") bytes)"

# --- run (self-test compares vs desktop INT8 expected probabilities) --------
echo "running $OUT ..."
"$OUT"
echo "RUN EXIT: $?"
