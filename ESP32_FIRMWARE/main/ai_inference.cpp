#include "ai_inference.h"

#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdlib>

#include "../config/model_config.h"
#include "../config/board_config.h"

// ---------------------------------------------------------------------------
// Wall-E Junior AI inference
// ---------------------------------------------------------------------------
// Real TFLite Micro integration is compiled when ESP-IDF + esp-tflite-micro
// headers are available. On host (no TFLM), a clearly-marked stub is compiled
// so the decision-logic/firmware skeleton remains host-testable.
//
// Model: INT8 fully-quantized TFLite, input [1,96,96,3] int8, output [1,4] int8.
// Preprocessing contract must match AI_TRAINING/preprocessing.py.
// ---------------------------------------------------------------------------

#if __has_include("tensorflow/lite/micro/micro_interpreter.h") && __has_include("model_data.h")

#include "model_data.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/system_setup.h"
// esp-tflite-micro vendors the schema under micro/schema/ (differs from
// upstream TF's lite/schema path - caught by the host-side TFLM build).
#include "tensorflow/lite/micro/schema/schema_generated.h"

#if defined(ESP_PLATFORM)
#include "esp_timer.h"
#include "esp_heap_caps.h"
#endif

namespace {
// Tensor arena: sized by WEJ_TFLM_ARENA_SIZE_BYTES (default 768 KB from
// model_config.h). The exported model's tensors total ~555 KB, so the old
// 256 KB provisional value was insufficient. On ESP32-S3 the arena is
// allocated in PSRAM (8 MB on N16R8) with internal-RAM fallback; actual
// usage is printed after AllocateTensors via arena_used_bytes().
#ifndef WEJ_TFLM_ARENA_SIZE_BYTES
#define WEJ_TFLM_ARENA_SIZE_BYTES WEJ_TFLM_ARENA_SIZE_BYTES_DEFAULT
#endif
constexpr int kTensorArenaSize = WEJ_TFLM_ARENA_SIZE_BYTES;
uint8_t* g_tensor_arena = nullptr;

const tflite::Model* g_model = nullptr;
tflite::MicroInterpreter* g_interpreter = nullptr;
TfLiteTensor* g_input = nullptr;
TfLiteTensor* g_output = nullptr;
bool g_initialized = false;
size_t g_arena_used = 0;

static float dequantize_int8(int8_t v, float scale, int zero_point) {
  return (static_cast<float>(v) - static_cast<float>(zero_point)) * scale;
}

static void softmax_inplace(float* values, int n) {
  if (n <= 0) return;
  float maxv = values[0];
  for (int i = 1; i < n; ++i) if (values[i] > maxv) maxv = values[i];
  float sum = 0.0f;
  for (int i = 0; i < n; ++i) { values[i] = std::exp(values[i] - maxv); sum += values[i]; }
  if (sum <= 0.0f) return;
  for (int i = 0; i < n; ++i) values[i] /= sum;
}
} // namespace

bool wej_ai_init(void) {
  g_initialized = false;
  g_interpreter = nullptr;
  g_input = nullptr;
  g_output = nullptr;
  g_arena_used = 0;

  // Allocate tensor arena: PSRAM first (ESP32-S3 N16R8 = 8 MB), then
  // internal RAM. The old static 256 KB arena was too small for this model.
  if (g_tensor_arena == nullptr) {
#if defined(ESP_PLATFORM)
    g_tensor_arena = (uint8_t*)heap_caps_malloc(kTensorArenaSize,
                                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (g_tensor_arena != nullptr) {
      std::printf("[ai] arena: %u bytes allocated in PSRAM\n",
                  (unsigned)kTensorArenaSize);
    } else {
      g_tensor_arena = (uint8_t*)malloc(kTensorArenaSize);
      std::printf("[ai] arena: PSRAM unavailable, %u bytes in internal RAM\n",
                  (unsigned)kTensorArenaSize);
    }
#else
    g_tensor_arena = (uint8_t*)malloc(kTensorArenaSize);
    std::printf("[ai] arena: %u bytes allocated (host heap)\n",
                (unsigned)kTensorArenaSize);
#endif
    if (g_tensor_arena == nullptr) {
      std::printf("[ai] ERROR: tensor arena allocation failed (%u bytes)\n",
                  (unsigned)kTensorArenaSize);
      return false;
    }
  }

  std::printf("[ai] init: loading embedded TFLite model\n");
  std::printf("[ai] model bytes: %u\n", (unsigned)g_wall_e_junior_model_len);

  tflite::InitializeTarget();
  g_model = tflite::GetModel(g_wall_e_junior_model);
  if (g_model == nullptr) {
    std::printf("[ai] ERROR: GetModel returned null\n");
    return false;
  }
  if (g_model->version() != TFLITE_SCHEMA_VERSION) {
    std::printf("[ai] ERROR: schema version mismatch: model=%d runtime=%d\n",
                (int)g_model->version(), (int)TFLITE_SCHEMA_VERSION);
    return false;
  }

  // Op resolver: register ops needed by tiny_cnn and MobileNetV1 INT8 models.
  static tflite::MicroMutableOpResolver<16> resolver;
  resolver.AddConv2D();
  resolver.AddDepthwiseConv2D();
  resolver.AddFullyConnected();
  resolver.AddSoftmax();
  resolver.AddReshape();
  resolver.AddAveragePool2D();
  resolver.AddMaxPool2D();
  resolver.AddMean();
  resolver.AddQuantize();
  resolver.AddDequantize();
  resolver.AddPad();
  resolver.AddAdd();

  static tflite::MicroInterpreter static_interpreter(
      g_model, resolver, g_tensor_arena, kTensorArenaSize);
  g_interpreter = &static_interpreter;

  TfLiteStatus alloc_status = g_interpreter->AllocateTensors();
  if (alloc_status != kTfLiteOk) {
    std::printf("[ai] ERROR: AllocateTensors failed (arena too small?)\n");
    return false;
  }

  g_input = g_interpreter->input(0);
  g_output = g_interpreter->output(0);
  if (g_input == nullptr || g_output == nullptr) {
    std::printf("[ai] ERROR: null input/output tensor\n");
    return false;
  }

  // Validate input shape [1, H, W, C] before indexing dimensions.
  if (g_input->dims == nullptr || g_input->dims->size != 4 ||
      g_input->dims->data[0] != 1 ||
      g_input->dims->data[1] != WEJ_MODEL_INPUT_HEIGHT ||
      g_input->dims->data[2] != WEJ_MODEL_INPUT_WIDTH ||
      g_input->dims->data[3] != WEJ_MODEL_INPUT_CHANNELS) {
    std::printf("[ai] ERROR: input tensor shape is not [1,%d,%d,%d]\n",
                WEJ_MODEL_INPUT_HEIGHT, WEJ_MODEL_INPUT_WIDTH, WEJ_MODEL_INPUT_CHANNELS);
    return false;
  }
  std::printf("[ai] input: type=%d dims=%d\n", (int)g_input->type, (int)g_input->dims->size);
  if (g_input->type != kTfLiteInt8) {
    std::printf("[ai] ERROR: expected int8 input, got type %d\n", (int)g_input->type);
    return false;
  }

  // Verify quantization parameters against model_config.h (exported model):
  //   input  scale 0.0078431377 / zp -1
  //   output scale 0.00390625   / zp -128
  // A mismatch means the embedded model and config disagree - fail loudly.
  {
    const float in_scale = g_input->params.scale;
    const int in_zp = g_input->params.zero_point;
    if (std::fabs(in_scale - WEJ_INPUT_QUANT_SCALE) > 1e-9f || in_zp != WEJ_INPUT_QUANT_ZERO) {
      std::printf("[ai] ERROR: input quant mismatch: model scale=%f zp=%d, "
                  "config scale=%f zp=%d\n",
                  (double)in_scale, in_zp,
                  (double)WEJ_INPUT_QUANT_SCALE, WEJ_INPUT_QUANT_ZERO);
      return false;
    }
    const float out_scale = g_output->params.scale;
    const int out_zp = g_output->params.zero_point;
    if (std::fabs(out_scale - WEJ_OUTPUT_QUANT_SCALE) > 1e-9f || out_zp != WEJ_OUTPUT_QUANT_ZERO) {
      std::printf("[ai] ERROR: output quant mismatch: model scale=%f zp=%d, "
                  "config scale=%f zp=%d\n",
                  (double)out_scale, out_zp,
                  (double)WEJ_OUTPUT_QUANT_SCALE, WEJ_OUTPUT_QUANT_ZERO);
      return false;
    }
    std::printf("[ai] quant params verified: in scale=%f zp=%d | out scale=%f zp=%d\n",
                (double)in_scale, in_zp, (double)out_scale, out_zp);
  }

  // Validate output shape [1, NUM_CLASSES] before indexing dimensions.
  if (g_output->type != kTfLiteInt8 || g_output->dims == nullptr ||
      g_output->dims->size != 2 || g_output->dims->data[0] != 1) {
    std::printf("[ai] ERROR: expected int8 output shape [1, classes]\n");
    return false;
  }
  int out_classes = g_output->dims->data[1];
  std::printf("[ai] output: type=%d dims=%d classes=%d\n", (int)g_output->type,
              (int)g_output->dims->size, out_classes);
  if (out_classes != WEJ_MODEL_NUM_CLASSES) {
    std::printf("[ai] ERROR: output classes %d != expected %d\n", out_classes, WEJ_MODEL_NUM_CLASSES);
    return false;
  }

  g_arena_used = g_interpreter->arena_used_bytes();
  std::printf("[ai] arena used: %u / %u bytes\n", (unsigned)g_arena_used, (unsigned)kTensorArenaSize);
  std::printf("[ai] input quant: scale=%f zp=%d\n", (double)g_input->params.scale, (int)g_input->params.zero_point);
  std::printf("[ai] output quant: scale=%f zp=%d\n", (double)g_output->params.scale, (int)g_output->params.zero_point);
  std::printf("[ai] init OK\n");
  g_initialized = true;
  return true;
}

WejInferenceResult wej_ai_run(const int8_t* input_data, size_t input_len) {
  WejInferenceResult r;
  std::memset(&r, 0, sizeof(r));
  r.num_classes = WEJ_MODEL_NUM_CLASSES;
  r.error = nullptr;
  r.ok = false;

  if (!g_initialized || g_interpreter == nullptr || g_input == nullptr || g_output == nullptr) {
    r.error = "AI not initialized";
    return r;
  }

  const size_t expected = (size_t)WEJ_MODEL_INPUT_WIDTH * WEJ_MODEL_INPUT_HEIGHT * WEJ_MODEL_INPUT_CHANNELS;
  if (input_data == nullptr) {
    r.error = "Null input data";
    return r;
  }
  if (input_len != expected) {
    std::printf("[ai] ERROR: input_len %u != expected %u\n", (unsigned)input_len, (unsigned)expected);
    r.error = "Input size mismatch";
    return r;
  }

  // Copy input
  std::memcpy(g_input->data.int8, input_data, expected);

  // Invoke
#if defined(ESP_PLATFORM)
  const unsigned long t0_ms = (unsigned long)(esp_timer_get_time() / 1000ULL);
#else
  const unsigned long t0_ms = 0;
#endif
  TfLiteStatus status = g_interpreter->Invoke();
#if defined(ESP_PLATFORM)
  const unsigned long t1_ms = (unsigned long)(esp_timer_get_time() / 1000ULL);
#else
  const unsigned long t1_ms = 0;
#endif
  r.inference_ms = (t1_ms >= t0_ms) ? (t1_ms - t0_ms) : 0;

  if (status != kTfLiteOk) {
    r.error = "Invoke failed";
    std::printf("[ai] ERROR: Invoke failed\n");
    return r;
  }

  // Dequantize output
  const float out_scale = g_output->params.scale;
  const int out_zp = g_output->params.zero_point;
  for (int i = 0; i < WEJ_MODEL_NUM_CLASSES; ++i) {
    r.probs[i] = dequantize_int8(g_output->data.int8[i], out_scale, out_zp);
  }

  // Some INT8 models output quantized softmax already summing ~1.0; if not, normalize.
  float sum = 0.0f;
  for (int i = 0; i < WEJ_MODEL_NUM_CLASSES; ++i) sum += r.probs[i];
  if (sum < 0.90f || sum > 1.10f) {
    // Attempt softmax normalization as a safety net
    softmax_inplace(r.probs, WEJ_MODEL_NUM_CLASSES);
  }

  r.ok = true;
  return r;
}

void wej_ai_deinit(void) {
  g_initialized = false;
  g_interpreter = nullptr;
  g_input = nullptr;
  g_output = nullptr;
  // The interpreter is a function-static object and keeps the arena pointer
  // for its lifetime. Releasing the arena here would leave that object with a
  // dangling pointer (and can fault during teardown). The arena is retained
  // for the process lifetime; the ESP32 firmware normally runs until reset.
  std::printf("[ai] deinit (arena retained for static interpreter lifetime)\n");
}

size_t wej_ai_arena_used_bytes(void) { return g_arena_used; }
size_t wej_ai_arena_size_bytes(void) { return kTensorArenaSize; }

#else

// Host / no-TFLM build: real implementation is above (compiled when TFLM headers
// and model_data.h are available). This fallback keeps host tests/builds working.

bool wej_ai_init(void) {
  std::printf("[ai] init: TFLite Micro headers/model_data.h not available in this build\n");
  std::printf("[ai] Real inference is implemented in ai_inference.cpp for ESP-IDF + esp-tflite-micro builds.\n");
  std::printf("[ai] Expected model: INT8 TFLite, input [1,%d,%d,%d], output [1,%d]\n",
              WEJ_MODEL_INPUT_HEIGHT, WEJ_MODEL_INPUT_WIDTH, WEJ_MODEL_INPUT_CHANNELS, WEJ_MODEL_NUM_CLASSES);
  return false;
}

WejInferenceResult wej_ai_run(const int8_t* input_data, size_t input_len) {
  (void)input_data;
  (void)input_len;
  WejInferenceResult r;
  std::memset(&r, 0, sizeof(r));
  r.ok = false;
  r.num_classes = WEJ_MODEL_NUM_CLASSES;
  r.inference_ms = 0;
  r.error = "TFLite Micro not available in this build";
  return r;
}

void wej_ai_deinit(void) {
  std::printf("[ai] deinit (host stub)\n");
}

size_t wej_ai_arena_used_bytes(void) { return 0; }
size_t wej_ai_arena_size_bytes(void) { return 0; }

#endif
