#include "ai_inference.h"

#include <cstdio>
#include "../config/model_config.h"

// STUB: integrate with esp-tflite-micro after model export and board confirmation.
//
// Implementation checklist (ESP-IDF + esp-tflite-micro):
// - include model_data.h
// - create static tensor arena (size from board memory budget; place in PSRAM if available)
// - tflite::GetModel(g_wall_e_junior_model)
// - MicroMutableOpResolver with required ops (Conv2D, DepthwiseConv2D, AvgPool2D,
//   Softmax, Reshape, FullyConnected, Quantize/Dequantize as needed)
// - MicroInterpreter
// - AllocateTensors()
// - copy/point input, invoke, read output, dequantize int8 -> float probs
// - report arena_used_bytes()

bool wej_ai_init(void) {
  std::printf("[ai] init: NOT IMPLEMENTED (TFLite Micro integration pending)\n");
  std::printf("[ai] expected classes: %d\n", WEJ_MODEL_NUM_CLASSES);
  return false;
}

WejInferenceResult wej_ai_run(const int8_t* input_data, size_t input_len) {
  (void)input_data;
  (void)input_len;
  WejInferenceResult r;
  r.ok = false;
  r.num_classes = WEJ_MODEL_NUM_CLASSES;
  r.inference_ms = 0;
  r.error = "AI inference not implemented (model/runtime not integrated)";
  for (int i = 0; i < 4; ++i) r.probs[i] = 0.0f;
  return r;
}

void wej_ai_deinit(void) {
  std::printf("[ai] deinit\n");
}

size_t wej_ai_arena_used_bytes(void) { return 0; }
size_t wej_ai_arena_size_bytes(void) { return 0; }
