#include <cstdio>

#include "../config/board_config.h"
#include "../config/model_config.h"
#include "../config/sensor_config.h"
#include "../config/servo_config.h"

#include "camera.h"
#include "image_processing.h"
#include "ai_inference.h"
#include "prediction_handler.h"
#include "raindrop_sensor.h"
#include "inductive_sensor.h"
#include "classification_logic.h"
#include "servo_controller.h"

// ---------------------------------------------------------------------------
// Wall-E Junior firmware skeleton (ESP32-S3)
// ---------------------------------------------------------------------------
// STATUS: ARCHITECTURE SKELETON ONLY.
// - Board/camera/pins are NOT confirmed.
// - TFLite Micro integration is NOT wired yet.
// - Servo actuation is DISABLED by default.
// - Do NOT claim hardware testing until performed on real hardware.
//
// Intended runtime flow (one classification cycle):
//   1. Capture frame from camera
//   2. Preprocess frame to model input tensor (same spec as AI_TRAINING)
//   3. Run local TFLite Micro inference -> probabilities for 4 classes
//   4. Interpret visual prediction (confidence + UNKNOWN)
//   5. Read raindrop sensor (supporting wetness evidence)
//   6. Run configurable decision logic (AI + sensor)
//   7. Print decision; actuate ONLY if safe and explicitly enabled
// ---------------------------------------------------------------------------

static void print_banner() {
  std::printf("\n");
  std::printf("============================================================\n");
  std::printf("WALL-E JUNIOR - ESP32-S3 FIRMWARE (SKELETON)\n");
  std::printf("============================================================\n");
  std::printf("Firmware version : %s\n", WEJ_FIRMWARE_VERSION);
  std::printf("Model version    : %s\n", WEJ_MODEL_VERSION);
  std::printf("Classes (%d)      : ", WEJ_MODEL_NUM_CLASSES);
  for (int i = 0; i < WEJ_MODEL_NUM_CLASSES; ++i) {
    std::printf("%s%s", wej_class_name((WejClass)i), (i + 1 < WEJ_MODEL_NUM_CLASSES) ? ", " : "\n");
  }
  std::printf("Input shape      : %dx%dx%d\n", WEJ_MODEL_INPUT_WIDTH, WEJ_MODEL_INPUT_HEIGHT, WEJ_MODEL_INPUT_CHANNELS);
  std::printf("Confidence thr   : %.2f\n", (double)WEJ_CONFIDENCE_THRESHOLD);
  std::printf("Debug no-actuate : %d\n", WEJ_DEBUG_NO_ACTUATION);
  std::printf("Actuation enable : %d\n", WEJ_ENABLE_ACTUATION);
  std::printf("NOTE: Camera/AI/sensor are stubs until hardware is confirmed.\n");
  std::printf("============================================================\n\n");
}

static void run_one_cycle_demo() {
  // This demo uses placeholder inputs to show the decision flow.
  // Replace with real camera frame + inference + sensor read.
  std::printf("[cycle] demo decision flow (no real camera/inference/sensor)\n");

  // Simulated visual model output (example only): DRY with high confidence.
  float probs[WEJ_MODEL_NUM_CLASSES] = {0.02f, 0.93f, 0.03f, 0.02f}; // wet,dry,metal,plastic
  WejVisualPrediction vp = wej_interpret_prediction(probs, WEJ_MODEL_NUM_CLASSES, WEJ_CONFIDENCE_THRESHOLD);

  std::printf("[ai] top=%s conf=%.2f uncertain=%d\n",
              wej_class_name(vp.top_class), (double)vp.top_confidence, (int)vp.is_uncertain);
  for (int i = 0; i < WEJ_MODEL_NUM_CLASSES; ++i) {
    std::printf("[ai]   %s: %.2f%%\n", wej_class_name((WejClass)i), (double)(vp.probs[i] * 100.0f));
  }

  // Simulated sensor reading (example only): sensor says WET.
  WejSensorReading sr;
  sr.ok = true;
  sr.state = WEJ_SENSOR_WET;
  sr.reliable = true;
  sr.raw_adc = 1500;
  sr.min_adc = 1490;
  sr.max_adc = 1510;
  sr.samples = 16;
  sr.note = "simulated";

  std::printf("[sensor/raindrop] state=%s reliable=%d raw=%d note=%s\n",
              wej_sensor_state_name(sr.state), (int)sr.reliable, sr.raw_adc, sr.note);

  // Inductive sensor (supplementary metal evidence) - not installed in this demo.
  WejInductiveState ind_state = WEJ_INDUCTIVE_UNKNOWN;
  bool ind_reliable = false;
  std::printf("[sensor/inductive] state=%s reliable=%d (disabled in default policy)\n",
              wej_inductive_state_name(ind_state), (int)ind_reliable);

  WejInputs in;
  in.predicted_class = vp.top_class;
  in.confidence = vp.top_confidence;
  for (int i = 0; i < WEJ_MODEL_NUM_CLASSES; ++i) in.class_probs[i] = vp.probs[i];
  in.sensor_state = sr.state;
  in.sensor_reliable = sr.reliable;
  in.sensor_raw = sr.raw_adc;
  in.sensor_value_norm = 0.0f;
  in.inductive_state = ind_state;
  in.inductive_reliable = ind_reliable;
  in.inductive_raw = 0;

  WejDecisionPolicy policy = wej_default_decision_policy();
  WejDecision d = wej_decide(&in, &policy);

  std::printf("[decision] route=%s status=%s safe_to_actuate=%d sensor_fault=%d\n",
              wej_class_name(d.route_class), wej_decision_status_name(d.status), (int)d.safe_to_actuate, (int)d.sensor_fault);
  std::printf("[decision] reason: %s\n", d.reason);

  // Safety gate: never actuate on UNKNOWN/unsafe.
  bool allow_move = d.safe_to_actuate && !vp.is_uncertain;
  wej_servo_route(d.route_class, allow_move);
}

// ESP-IDF entry point (when built with ESP-IDF).
extern "C" void app_main(void) {
  print_banner();

  // Init subsystems (stubs return false until implemented).
  wej_camera_init();
  wej_ai_init();
  wej_raindrop_init();
  wej_inductive_init();
  wej_servo_init();

  // Demo cycle only. Real firmware should loop on camera trigger/capture.
  run_one_cycle_demo();

  std::printf("[main] skeleton complete. No hardware actions performed.\n");
}

// Standalone build for host-side smoke compile (optional).
#ifndef ESP_PLATFORM
int main() {
  app_main();
  return 0;
}
#endif
