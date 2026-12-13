#ifndef WALL_E_JUNIOR_IMAGE_PROCESSING_H
#define WALL_E_JUNIOR_IMAGE_PROCESSING_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

// Converts a captured camera frame into the model input tensor.
// MUST match AI_TRAINING/preprocessing.py:
// - resize to 96x96
// - RGB
// - normalize (pixel / 127.5) - 1.0  (or quantize to int8 per model params)
//
// NOTE: camera pixel format is unknown until hardware is confirmed.
// Conversion (RGB565/JPEG/Grayscale -> RGB) must be implemented accordingly.

bool wej_preprocess_frame_to_int8(
    const uint8_t* src,
    int src_width,
    int src_height,
    int src_format,
    int8_t* dst,
    int dst_width,
    int dst_height,
    int dst_channels,
    float input_scale,
    int input_zero_point
);

#endif  // WALL_E_JUNIOR_IMAGE_PROCESSING_H
