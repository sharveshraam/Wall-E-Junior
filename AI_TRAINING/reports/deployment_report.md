# Wall-E Junior — Deployment Report

- Generated: 2026-12-17T05:12:53
- Git commit: 2100524942ab771660fd0ef86a5c04d98f35eb59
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

- input: `{'name': 'serving_default_image_input:0', 'shape': [1, 96, 96, 3], 'dtype': 'int8', 'quantization_scale': 0.007812379859387875, 'quantization_zero_point': 0}`
- output: `{'name': 'StatefulPartitionedCall_1:0', 'shape': [1, 4], 'dtype': 'int8', 'quantization_scale': 0.00390625, 'quantization_zero_point': -128}`
- num_tensors: `93`
- total_tensor_bytes_estimate: `554592`

## INT8 quantization comparison (sample)

| image | keras_top | float_top | int8_top | int8 agrees | keras conf | int8 conf | max abs diff |
|---|---|---|---|---:|---:|---:|---:|
| realwaste_food_organics__Food Organics_237.jpg | wet | wet | wet | True | 0.9702 | 0.9766 | 0.006404 |
| realwaste_food_organics__Food Organics_295.jpg | plastic | plastic | plastic | True | 0.5525 | 0.5469 | 0.005865 |
| realwaste_food_organics__Food Organics_306.jpg | metal | metal | metal | True | 0.6513 | 0.5859 | 0.065377 |
| realwaste_food_organics__Food Organics_332.jpg | wet | wet | wet | True | 0.7765 | 0.7266 | 0.049980 |
| realwaste_food_organics__Food Organics_354.jpg | wet | wet | wet | True | 0.9645 | 0.9570 | 0.007426 |
| realwaste_food_organics__Food Organics_363.jpg | wet | wet | wet | True | 0.9911 | 0.9922 | 0.001235 |
| realwaste_food_organics__Food Organics_375.jpg | wet | wet | wet | True | 0.9746 | 0.9688 | 0.005823 |
| realwaste_food_organics__Food Organics_380.jpg | wet | wet | wet | True | 0.9405 | 0.9531 | 0.012601 |

## Memory / deployment notes

- Camera + AI model must visually classify all 4 categories: wet, dry, metal, plastic.
- Raindrop sensor is supporting wetness evidence only; do not use it as sole wet/dry decider.
- Decision layer must combine AI prediction/confidence with sensor state/reliability via configurable rules.
- On camera/sensor disagreement, use configurable rule or UNKNOWN; never silently force a class.
- INT8 model uses full integer quantization (int8 input/output) for TFLite Micro.
- Verify tensor arena size on the actual ESP32-S3 board before claiming deployment success.

## Next step

- Copy `model_data.cc/.h`, `labels.h`, and `model_meta.json` into `ESP32_FIRMWARE/model/` (or point firmware build to them).
- Confirm ESP32-S3 board flash/PSRAM and camera pinout before flashing.
- Keep actuation disabled until servo hardware is verified.
