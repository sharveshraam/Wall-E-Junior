#ifndef WALL_E_JUNIOR_MODEL_CONFIG_H
#define WALL_E_JUNIOR_MODEL_CONFIG_H

// ---------------------------------------------------------------------------
// MODEL / PREPROCESSING CONFIG — MUST MATCH AI_TRAINING/config.py
// ---------------------------------------------------------------------------
// These values are the embedded-side copy of the training preprocessing
// contract. If you change AI_TRAINING/config.py, regenerate/update these
// values and the exported model artifacts.
//
// Current canonical classes (4, fixed order = model output indices):
//   0: wet
//   1: dry
//   2: metal
//   3: plastic
// ---------------------------------------------------------------------------

#define WEJ_MODEL_INPUT_WIDTH   96
#define WEJ_MODEL_INPUT_HEIGHT  96
#define WEJ_MODEL_INPUT_CHANNELS 3
#define WEJ_MODEL_NUM_CLASSES   4

// Normalization: "mobilenet_v1" => (pixel / 127.5) - 1.0  (float range [-1,1])
// The INT8 TFLite model uses quantization params from the model tensor;
// see model_meta.json for scale/zero_point.
#define WEJ_NORMALIZATION_MOBILENET_V1 1

// ---------------------------------------------------------------------------
// INT8 quantization parameters of the EXPORTED model
// (AI_TRAINING/models/wall_e_junior_int8.tflite, verified 2026-12-17).
// ai_inference.cpp fails init if the loaded model's tensors disagree
// with these values - they MUST match the exported artifact.
//   input : [1,96,96,3] int8, scale 0.0078431377, zero_point -1
//   output: [1,4]       int8, scale 0.00390625,   zero_point -128
// ---------------------------------------------------------------------------
#define WEJ_INPUT_QUANT_SCALE   0.0078431377f
#define WEJ_INPUT_QUANT_ZERO    (-1)
#define WEJ_OUTPUT_QUANT_SCALE  0.00390625f
#define WEJ_OUTPUT_QUANT_ZERO   (-128)

// ---------------------------------------------------------------------------
// TFLite Micro tensor arena.
// The model's tensors total ~555 KB (weights + activations), so the old
// 256 KB provisional static arena was too small. Default is now 768 KB,
// allocated at runtime in PSRAM (ESP32-S3-N16R8 has 8 MB PSRAM) with
// fallback to internal RAM; actual usage is printed at init
// (wej_ai_arena_used_bytes). Override at build time with
// -DWEJ_TFLM_ARENA_SIZE_BYTES=<bytes> if measurement requires it.
// ---------------------------------------------------------------------------
#define WEJ_TFLM_ARENA_SIZE_BYTES_DEFAULT (768 * 1024)

// Confidence threshold for UNKNOWN. Tune on real validation data.
#define WEJ_CONFIDENCE_THRESHOLD 0.60f

// Class labels (index order must match training/export).
// Canonical names (index = model output):
//   0: "wet"
//   1: "dry"
//   2: "metal"
//   3: "plastic"
// Use wej_class_name() from classification_logic for runtime lookup.

#endif  // WALL_E_JUNIOR_MODEL_CONFIG_H
