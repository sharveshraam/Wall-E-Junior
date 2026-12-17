#ifndef WALL_E_JUNIOR_AI_INFERENCE_H
#define WALL_E_JUNIOR_AI_INFERENCE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// TFLite Micro inference wrapper.
// Model runs LOCALLY on ESP32-S3. No internet required.

typedef struct {
  bool ok;
  float probs[4];       // dequantized probabilities (class order matches model_config)
  int num_classes;
  unsigned long inference_ms;
  const char* error;
} WejInferenceResult;

bool wej_ai_init(void);
WejInferenceResult wej_ai_run(const int8_t* input_data, size_t input_len);
void wej_ai_deinit(void);

// Diagnostics
size_t wej_ai_arena_used_bytes(void);
size_t wej_ai_arena_size_bytes(void);

#endif  // WALL_E_JUNIOR_AI_INFERENCE_H
