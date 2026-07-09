#include "xgb_features.h"

#include <math.h>
#include <string.h>

#define XGB_CENTER_ROW_BEGIN      3U
#define XGB_CENTER_ROW_END        8U
#define XGB_CENTER_COL_BEGIN      2U
#define XGB_CENTER_COL_END        5U
#define XGB_CENTER_POINT_COUNT    24U
#define XGB_BORDER_POINT_COUNT    (XGB_MODEL_POINT_COUNT - XGB_CENTER_POINT_COUNT)
#define XGB_EPSILON              1.0e-8f

typedef struct
{
    float raw_max;
    float raw_sum;
    float center_mean;
    float border_mean;
    float center_border_contrast;
    float hotspot_radius;
    float second_moment_spread;
} xgb_frame_features_t;

static float xgb_features_get_model_value_from_model_f32(const void *window, uint8_t frame_idx,
                                                         uint8_t row, uint8_t col);
static float xgb_features_get_model_value_from_gui_u8(const void *window, uint8_t frame_idx,
                                                      uint8_t row, uint8_t col);
static void xgb_features_extract_impl(const void *window,
                                      float (*get_value)(const void *window, uint8_t frame_idx,
                                                         uint8_t row, uint8_t col),
                                      float out_features[XGB_FEATURE_COUNT]);
static void xgb_features_extract_frame(const void *window, uint8_t frame_idx,
                                       float (*get_value)(const void *window, uint8_t frame_idx,
                                                          uint8_t row, uint8_t col),
                                       xgb_frame_features_t *out);
static uint8_t xgb_features_is_center(uint8_t row, uint8_t col);

void xgb_features_extract_window_model_f32(const float window[XGB_FEATURE_WINDOW_LEN][XGB_MODEL_POINT_COUNT],
                                           float out_features[XGB_FEATURE_COUNT])
{
    xgb_features_extract_impl(window, xgb_features_get_model_value_from_model_f32, out_features);
}

void xgb_features_extract_window_gui_u8(uint8_t window[XGB_FEATURE_WINDOW_LEN][XGB_MODEL_POINT_COUNT],
                                        float out_features[XGB_FEATURE_COUNT])
{
    xgb_features_extract_impl(window, xgb_features_get_model_value_from_gui_u8, out_features);
}

static float xgb_features_get_model_value_from_model_f32(const void *window, uint8_t frame_idx,
                                                         uint8_t row, uint8_t col)
{
    const float (*frames)[XGB_MODEL_POINT_COUNT];

    frames = (const float (*)[XGB_MODEL_POINT_COUNT])window;
    return frames[frame_idx][(row * XGB_MODEL_COL_COUNT) + col];
}

static float xgb_features_get_model_value_from_gui_u8(const void *window, uint8_t frame_idx,
                                                      uint8_t row, uint8_t col)
{
    const uint8_t (*frames)[XGB_MODEL_POINT_COUNT];
    uint8_t gui_row;
    uint8_t gui_col;

    frames = (const uint8_t (*)[XGB_MODEL_POINT_COUNT])window;
    gui_row = col;
    gui_col = row;
    return (float)frames[frame_idx][(gui_row * XGB_MODEL_ROW_COUNT) + gui_col];
}

static void xgb_features_extract_impl(const void *window,
                                      float (*get_value)(const void *window, uint8_t frame_idx,
                                                         uint8_t row, uint8_t col),
                                      float out_features[XGB_FEATURE_COUNT])
{
    xgb_frame_features_t frame_features[XGB_FEATURE_WINDOW_LEN];
    float raw_max_sum;
    float hotspot_radius_max;
    float spread_max;
    float peak_raw_sum;
    uint8_t peak_idx;
    uint8_t center_idx;
    uint8_t i;

    if (out_features == NULL)
    {
        return;
    }

    memset(out_features, 0, sizeof(float) * XGB_FEATURE_COUNT);
    if ((window == NULL) || (get_value == NULL))
    {
        return;
    }

    raw_max_sum = 0.0f;
    hotspot_radius_max = 0.0f;
    spread_max = 0.0f;
    peak_raw_sum = -1.0f;
    peak_idx = 0U;
    center_idx = (uint8_t)(XGB_FEATURE_WINDOW_LEN / 2U);

    for (i = 0U; i < XGB_FEATURE_WINDOW_LEN; i++)
    {
        xgb_features_extract_frame(window, i, get_value, &frame_features[i]);
        raw_max_sum += frame_features[i].raw_max;

        if (frame_features[i].hotspot_radius > hotspot_radius_max)
        {
            hotspot_radius_max = frame_features[i].hotspot_radius;
        }
        if (frame_features[i].second_moment_spread > spread_max)
        {
            spread_max = frame_features[i].second_moment_spread;
        }
        if (frame_features[i].raw_sum > peak_raw_sum)
        {
            peak_raw_sum = frame_features[i].raw_sum;
            peak_idx = i;
        }
    }

    out_features[0] = raw_max_sum / (float)XGB_FEATURE_WINDOW_LEN;
    out_features[1] = frame_features[center_idx].center_mean;
    out_features[2] = frame_features[center_idx].border_mean;
    out_features[3] = frame_features[center_idx].center_border_contrast;
    out_features[4] = frame_features[XGB_FEATURE_WINDOW_LEN - 1U].center_border_contrast;
    out_features[5] = hotspot_radius_max;
    out_features[6] = spread_max;
    out_features[7] = (float)peak_idx / (float)(XGB_FEATURE_WINDOW_LEN - 1U);
}

static void xgb_features_extract_frame(const void *window, uint8_t frame_idx,
                                       float (*get_value)(const void *window, uint8_t frame_idx,
                                                          uint8_t row, uint8_t col),
                                       xgb_frame_features_t *out)
{
    float values[XGB_MODEL_ROW_COUNT][XGB_MODEL_COL_COUNT];
    float min_value;
    float max_value;
    float center_sum;
    float border_sum;
    float norm_sum;
    float row_weight_sum;
    float col_weight_sum;
    float row_center;
    float col_center;
    float second_moment;
    uint8_t row;
    uint8_t col;

    memset(out, 0, sizeof(*out));
    min_value = get_value(window, frame_idx, 0U, 0U);
    max_value = min_value;
    center_sum = 0.0f;
    border_sum = 0.0f;

    for (row = 0U; row < XGB_MODEL_ROW_COUNT; row++)
    {
        for (col = 0U; col < XGB_MODEL_COL_COUNT; col++)
        {
            float value;

            value = get_value(window, frame_idx, row, col);
            values[row][col] = value;
            out->raw_sum += value;

            if (value < min_value)
            {
                min_value = value;
            }
            if (value > max_value)
            {
                max_value = value;
            }

            if (xgb_features_is_center(row, col) != 0U)
            {
                center_sum += value;
            }
            else
            {
                border_sum += value;
            }
        }
    }

    out->raw_max = max_value;
    out->center_mean = center_sum / (float)XGB_CENTER_POINT_COUNT;
    out->border_mean = border_sum / (float)XGB_BORDER_POINT_COUNT;
    out->center_border_contrast = out->center_mean - out->border_mean;

    norm_sum = 0.0f;
    row_weight_sum = 0.0f;
    col_weight_sum = 0.0f;

    if ((max_value - min_value) <= XGB_EPSILON)
    {
        return;
    }

    for (row = 0U; row < XGB_MODEL_ROW_COUNT; row++)
    {
        for (col = 0U; col < XGB_MODEL_COL_COUNT; col++)
        {
            float weight;

            weight = (values[row][col] - min_value) / (max_value - min_value);
            if (weight < 0.0f)
            {
                weight = 0.0f;
            }
            norm_sum += weight;
            row_weight_sum += ((float)row * weight);
            col_weight_sum += ((float)col * weight);
        }
    }

    if (norm_sum <= 1.0e-12f)
    {
        return;
    }

    row_center = row_weight_sum / norm_sum;
    col_center = col_weight_sum / norm_sum;
    second_moment = 0.0f;

    for (row = 0U; row < XGB_MODEL_ROW_COUNT; row++)
    {
        for (col = 0U; col < XGB_MODEL_COL_COUNT; col++)
        {
            float weight;
            float dr;
            float dc;

            weight = (values[row][col] - min_value) / (max_value - min_value);
            if (weight < 0.0f)
            {
                weight = 0.0f;
            }
            dr = (float)row - row_center;
            dc = (float)col - col_center;
            second_moment += weight * ((dr * dr) + (dc * dc));
        }
    }

    second_moment /= norm_sum;
    out->second_moment_spread = second_moment;
    out->hotspot_radius = sqrtf(second_moment);
}

static uint8_t xgb_features_is_center(uint8_t row, uint8_t col)
{
    return ((row >= XGB_CENTER_ROW_BEGIN) && (row <= XGB_CENTER_ROW_END) &&
            (col >= XGB_CENTER_COL_BEGIN) && (col <= XGB_CENTER_COL_END)) ? 1U : 0U;
}
