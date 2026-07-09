#ifndef XGB_FEATURES_H
#define XGB_FEATURES_H

#include <stdint.h>
#include "xgb_weights.h"

#define XGB_FEATURE_WINDOW_LEN     10U
#define XGB_MODEL_ROW_COUNT        12U
#define XGB_MODEL_COL_COUNT        8U
#define XGB_MODEL_POINT_COUNT      (XGB_MODEL_ROW_COUNT * XGB_MODEL_COL_COUNT)

void xgb_features_extract_window_model_f32(const float window[XGB_FEATURE_WINDOW_LEN][XGB_MODEL_POINT_COUNT],
                                           float out_features[XGB_FEATURE_COUNT]);
void xgb_features_extract_window_gui_u8(uint8_t window[XGB_FEATURE_WINDOW_LEN][XGB_MODEL_POINT_COUNT],
                                        float out_features[XGB_FEATURE_COUNT]);

#endif /* XGB_FEATURES_H */
