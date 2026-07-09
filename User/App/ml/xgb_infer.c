#include "xgb_infer.h"

#include <math.h>
#include <string.h>
#include "xgb_features.h"

#if XGB_ENABLE_GOLDEN_TEST
#include "xgb_golden_vectors.h"
#endif

#define XGB_INF_EPSILON       1.0e-6f

static float xgb_infer_tree_leaf(const xgb_tree_t *tree, const float features[XGB_FEATURE_COUNT]);
static float xgb_infer_sigmoid(float margin);
static uint8_t xgb_infer_argmax(const float values[], uint8_t count);
#if XGB_ENABLE_GOLDEN_TEST
static float xgb_infer_abs(float value);
#endif

void xgb_infer_run(const float features[XGB_FEATURE_COUNT], xgb_result_t *out)
{
    uint8_t best_class;
    uint8_t i;

    if (out == NULL)
    {
        return;
    }

    memset(out, 0, sizeof(*out));
    if (features == NULL)
    {
        return;
    }

    out->p_det = xgb_infer_predict_binary(&XGB_DET_MODEL, features);
    out->gate_open = (out->p_det >= XGB_DET_THRESHOLD) ? 1U : 0U;

    best_class = 0U;
    xgb_infer_predict_multiclass(&XGB_SIZE_MODEL, features,
                                 out->size_probs, XGB_SIZE_CLASS_COUNT, &best_class);
    out->size_class = best_class;
    out->size_reg_cm = 0.0f;
    for (i = 0U; i < XGB_SIZE_CLASS_COUNT; i++)
    {
        out->size_reg_cm += out->size_probs[i] * XGB_SIZE_VALUES_CM[i];
    }

    best_class = 0U;
    xgb_infer_predict_multiclass(&XGB_DEPTH_MODEL, features,
                                 out->depth_probs, XGB_DEPTH_CLASS_COUNT, &best_class);
    out->depth_class = best_class;
}

float xgb_infer_predict_binary(const xgb_model_t *model, const float features[XGB_FEATURE_COUNT])
{
    float margin;
    uint16_t i;

    if ((model == NULL) || (features == NULL))
    {
        return 0.0f;
    }

    margin = 0.0f;
    if ((model->base_margin != NULL) && (model->base_margin_count > 0U))
    {
        margin = model->base_margin[0];
    }

    for (i = 0U; i < model->tree_count; i++)
    {
        margin += xgb_infer_tree_leaf(&model->trees[i], features);
    }

    return xgb_infer_sigmoid(margin);
}

void xgb_infer_predict_multiclass(const xgb_model_t *model,
                                  const float features[XGB_FEATURE_COUNT],
                                  float probs[],
                                  uint8_t prob_count,
                                  uint8_t *best_class)
{
    float margins[XGB_SIZE_CLASS_COUNT];
    float max_margin;
    float sum_exp;
    uint16_t i;
    uint8_t cls;
    uint8_t class_count;

    if (best_class != NULL)
    {
        *best_class = 0U;
    }
    if ((model == NULL) || (features == NULL) || (probs == NULL) ||
        (prob_count == 0U) || (prob_count > XGB_SIZE_CLASS_COUNT))
    {
        return;
    }

    class_count = model->num_class;
    if ((class_count == 0U) || (class_count > prob_count) || (class_count > XGB_SIZE_CLASS_COUNT))
    {
        class_count = prob_count;
    }

    for (cls = 0U; cls < class_count; cls++)
    {
        margins[cls] = ((model->base_margin != NULL) && (cls < model->base_margin_count)) ?
                       model->base_margin[cls] : 0.0f;
    }

    for (i = 0U; i < model->tree_count; i++)
    {
        cls = model->trees[i].target_class;
        if (cls < class_count)
        {
            margins[cls] += xgb_infer_tree_leaf(&model->trees[i], features);
        }
    }

    max_margin = margins[0];
    for (cls = 1U; cls < class_count; cls++)
    {
        if (margins[cls] > max_margin)
        {
            max_margin = margins[cls];
        }
    }

    sum_exp = 0.0f;
    for (cls = 0U; cls < class_count; cls++)
    {
        probs[cls] = expf(margins[cls] - max_margin);
        sum_exp += probs[cls];
    }
    if (sum_exp <= XGB_INF_EPSILON)
    {
        sum_exp = 1.0f;
    }
    for (cls = 0U; cls < class_count; cls++)
    {
        probs[cls] /= sum_exp;
    }
    for (cls = class_count; cls < prob_count; cls++)
    {
        probs[cls] = 0.0f;
    }

    if (best_class != NULL)
    {
        *best_class = xgb_infer_argmax(probs, class_count);
    }
}

uint8_t xgb_infer_self_test(float *max_feature_abs_err,
                            float *max_p_det_abs_err,
                            float *max_size_abs_err)
{
#if XGB_ENABLE_GOLDEN_TEST
    float features[XGB_FEATURE_COUNT];
    xgb_result_t result;
    float max_feature_err;
    float max_p_err;
    float max_size_err;
    uint8_t sample;
    uint8_t feature;
    uint8_t ok;

    max_feature_err = 0.0f;
    max_p_err = 0.0f;
    max_size_err = 0.0f;
    ok = 1U;

    for (sample = 0U; sample < XGB_GOLDEN_SAMPLE_COUNT; sample++)
    {
        xgb_features_extract_window_model_f32(XGB_GOLDEN_RAW_WINDOWS[sample], features);
        for (feature = 0U; feature < XGB_FEATURE_COUNT; feature++)
        {
            float err;

            err = xgb_infer_abs(features[feature] - XGB_GOLDEN_FEATURES[sample][feature]);
            if (err > max_feature_err)
            {
                max_feature_err = err;
            }
        }

        xgb_infer_run(features, &result);
        if (xgb_infer_abs(result.p_det - XGB_GOLDEN_P_DET[sample]) > max_p_err)
        {
            max_p_err = xgb_infer_abs(result.p_det - XGB_GOLDEN_P_DET[sample]);
        }
        if (xgb_infer_abs(result.size_reg_cm - XGB_GOLDEN_SIZE_REG_CM[sample]) > max_size_err)
        {
            max_size_err = xgb_infer_abs(result.size_reg_cm - XGB_GOLDEN_SIZE_REG_CM[sample]);
        }

        if ((result.gate_open != XGB_GOLDEN_GATE_OPEN[sample]) ||
            (result.size_class != XGB_GOLDEN_SIZE_CLASS[sample]) ||
            (result.depth_class != XGB_GOLDEN_DEPTH_CLASS[sample]))
        {
            ok = 0U;
        }
    }

    if (max_feature_abs_err != NULL)
    {
        *max_feature_abs_err = max_feature_err;
    }
    if (max_p_det_abs_err != NULL)
    {
        *max_p_det_abs_err = max_p_err;
    }
    if (max_size_abs_err != NULL)
    {
        *max_size_abs_err = max_size_err;
    }

    if ((max_feature_err > 0.02f) || (max_p_err > 0.005f) || (max_size_err > 0.02f))
    {
        ok = 0U;
    }
    return ok;
#else
    if (max_feature_abs_err != NULL)
    {
        *max_feature_abs_err = 0.0f;
    }
    if (max_p_det_abs_err != NULL)
    {
        *max_p_det_abs_err = 0.0f;
    }
    if (max_size_abs_err != NULL)
    {
        *max_size_abs_err = 0.0f;
    }
    return 1U;
#endif
}

static float xgb_infer_tree_leaf(const xgb_tree_t *tree, const float features[XGB_FEATURE_COUNT])
{
    int16_t node_idx;
    uint16_t guard;

    if ((tree == NULL) || (tree->nodes == NULL) || (tree->node_count == 0U))
    {
        return 0.0f;
    }

    node_idx = 0;
    guard = 0U;

    while ((node_idx >= 0) && ((uint16_t)node_idx < tree->node_count) && (guard < tree->node_count))
    {
        const xgb_node_t *node;
        float value;
        uint8_t go_left;

        node = &tree->nodes[node_idx];
        if ((node->left < 0) && (node->right < 0))
        {
            return node->leaf;
        }

        value = (node->feature < XGB_FEATURE_COUNT) ? features[node->feature] : 0.0f;
        if (value != value)
        {
            go_left = node->default_left;
        }
        else
        {
            go_left = (value < node->threshold) ? 1U : 0U;
        }

        node_idx = go_left ? node->left : node->right;
        guard++;
    }

    return 0.0f;
}

static float xgb_infer_sigmoid(float margin)
{
    if (margin >= 0.0f)
    {
        float z;

        z = expf(-margin);
        return 1.0f / (1.0f + z);
    }
    else
    {
        float z;

        z = expf(margin);
        return z / (1.0f + z);
    }
}

static uint8_t xgb_infer_argmax(const float values[], uint8_t count)
{
    float best_value;
    uint8_t best_idx;
    uint8_t i;

    if ((values == NULL) || (count == 0U))
    {
        return 0U;
    }

    best_idx = 0U;
    best_value = values[0];
    for (i = 1U; i < count; i++)
    {
        if (values[i] > best_value)
        {
            best_value = values[i];
            best_idx = i;
        }
    }

    return best_idx;
}

#if XGB_ENABLE_GOLDEN_TEST
static float xgb_infer_abs(float value)
{
    return (value < 0.0f) ? -value : value;
}
#endif
