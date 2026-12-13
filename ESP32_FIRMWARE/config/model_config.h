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
