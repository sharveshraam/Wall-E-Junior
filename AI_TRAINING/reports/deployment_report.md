# Wall-E Junior — Deployment Report

- Generated: 2026-12-17T10:09:37
- Git commit: a910b4e8fb266b947bcfe7ea3debca09c5536c45
- Source model: `AI_TRAINING/models/best_model.keras`
- Model name: mobilenet_v1_0_25_96
- Classes (4): wet, dry, metal, plastic

## Preprocessing (must match ESP32)

- image_width: `96`
- image_height: `96`
- image_channels: `3`
- color_mode: `RGB`
- normalization: `mobilenet_v1`
- input_shape: `[96, 96, 3]`
- dtype: `float32`
- resize_method: `bilinear`
- pixel_range_input: `[0, 255] uint8 decoded`
- pixel_range_output: `[-1.0, 1.0] float32`

## Exported files

- **float_tflite**: /home/user/Wall-E-Junior/AI_TRAINING/models/wall_e_junior_float32.tflite (865,012 bytes)
- **int8_tflite**: /home/user/Wall-E-Junior/AI_TRAINING/models/wall_e_junior_int8.tflite (307,200 bytes)
- **c_array_source**: /home/user/Wall-E-Junior/AI_TRAINING/models/model_data.cc
- **c_array_header**: /home/user/Wall-E-Junior/AI_TRAINING/models/model_data.h
- **labels_txt**: /home/user/Wall-E-Junior/AI_TRAINING/models/labels.txt
- **labels_h**: /home/user/Wall-E-Junior/AI_TRAINING/models/labels.h
- **model_meta_json**: /home/user/Wall-E-Junior/AI_TRAINING/models/model_meta.json

## TFLite model details

### float32

- input: `{'name': 'serving_default_image_input:0', 'shape': [1, 96, 96, 3], 'dtype': 'float32', 'quantization_scale': 0.0, 'quantization_zero_point': 0}`
- output: `{'name': 'StatefulPartitionedCall_1:0', 'shape': [1, 4], 'dtype': 'float32', 'quantization_scale': 0.0, 'quantization_zero_point': 0}`
- num_tensors: `93`
- total_tensor_bytes_estimate: `2185368`

### int8

- input: `{'name': 'serving_default_image_input:0', 'shape': [1, 96, 96, 3], 'dtype': 'int8', 'quantization_scale': 0.007843137718737125, 'quantization_zero_point': -1}`
- output: `{'name': 'StatefulPartitionedCall_1:0', 'shape': [1, 4], 'dtype': 'int8', 'quantization_scale': 0.00390625, 'quantization_zero_point': -128}`
- num_tensors: `93`
- total_tensor_bytes_estimate: `554592`

## INT8 quantization comparison (sample)

| image | keras_top | float_top | int8_top | int8 agrees | keras conf | int8 conf | max abs diff |
|---|---|---|---|---:|---:|---:|---:|
| realwaste_paper__Paper_168.jpg | dry | dry | dry | True | 0.4037 | 0.3945 | 0.035587 |
| tb_garbage_dataset_cardboard_005013.jpg | dry | dry | dry | True | 0.4291 | 0.4258 | 0.007906 |
| tb_garbage_dataset_cardboard_005117.jpg | dry | dry | dry | True | 0.7223 | 0.7266 | 0.006030 |
| tb_garbage_dataset_cardboard_005513.jpg | dry | dry | dry | True | 0.7115 | 0.7188 | 0.015364 |
| tb_garbage_dataset_cardboard_005710.jpg | dry | dry | dry | True | 0.4990 | 0.5273 | 0.028313 |
| tb_garbage_dataset_cardboard_005778.jpg | metal | metal | metal | True | 0.4629 | 0.4766 | 0.016539 |
| tb_garbage_dataset_cardboard_005843.jpg | dry | dry | dry | True | 0.8631 | 0.8633 | 0.000339 |
| tb_garbage_dataset_cardboard_005885.jpg | dry | dry | dry | True | 0.6750 | 0.6758 | 0.000739 |

## Memory / deployment notes

- Camera + AI model must visually classify all 4 categories: wet, dry, metal, plastic.
- Camera input and the embedded AI model alone determine all four waste categories; no sensor-derived classification or override is used.
- RCWL-0516 is a motion trigger only. HC-SR04 readings are partition-fill-only and never change the model category.
- Existing material policy is preserved: Metal and Glass share the Metal destination; Plastic remains Plastic. Glass is not an additional model output.
- INT8 model uses full integer quantization (int8 input/output) for TFLite Micro.
- Verify tensor arena size on the actual ESP32-S3 board before claiming deployment success.

## Next step

- The existing `ESP32_FIRMWARE/model/` artifacts remain in place; no retraining or model replacement is requested.
- Confirm ESP32-S3 carrier/flash/PSRAM and camera-side UART pins before target build and physical link testing.
- Keep actuation disabled until the full assembly, servo feedback, and UNO integration are verified.
