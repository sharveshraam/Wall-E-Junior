#ifndef WALL_E_JUNIOR_AI_CLASSIFIER_H
#define WALL_E_JUNIOR_AI_CLASSIFIER_H

#include "master_controller.h"
#include "camera.h"

bool wej_classifier_init(void);
WejClassification wej_classifier_classify_frame(const WejFrame* frame);
bool wej_classifier_known_image_selftest(float max_probability_diff);

#endif
