#ifndef XGB_INFER_H
#define XGB_INFER_H

#include <stdint.h>
#include "xgb_weights.h"

#ifndef XGB_ENABLE_GOLDEN_TEST
#define XGB_ENABLE_GOLDEN_TEST 1
#endif

typedef struct
{
    float p_det;
    uint8_t gate_open;
    uint8_t size_class;
    float size_reg_cm;
    uint8_t depth_class;
    float size_probs[XGB_SIZE_CLASS_COUNT];
    float depth_probs[XGB_DEPTH_CLASS_COUNT];
} xgb_result_t;

void xgb_infer_run(const float features[XGB_FEATURE_COUNT], xgb_result_t *out);
float xgb_infer_predict_binary(const xgb_model_t *model, const float features[XGB_FEATURE_COUNT]);
void xgb_infer_predict_multiclass(const xgb_model_t *model,
                                  const float features[XGB_FEATURE_COUNT],
                                  float probs[],
                                  uint8_t prob_count,
                                  uint8_t *best_class);
uint8_t xgb_infer_self_test(float *max_feature_abs_err,
                            float *max_p_det_abs_err,
                            float *max_size_abs_err);

#endif /* XGB_INFER_H */
