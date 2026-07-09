#ifndef XGB_WEIGHTS_H
#define XGB_WEIGHTS_H

#include <stdint.h>

#define XGB_FEATURE_COUNT 8U
#define XGB_SIZE_CLASS_COUNT 7U
#define XGB_DEPTH_CLASS_COUNT 3U

typedef struct {
    int16_t left;
    int16_t right;
    uint8_t feature;
    float threshold;
    float leaf;
    uint8_t default_left;
} xgb_node_t;

typedef struct {
    const xgb_node_t *nodes;
    uint16_t node_count;
    uint8_t target_class;
} xgb_tree_t;

typedef struct {
    const xgb_tree_t *trees;
    uint16_t tree_count;
    uint8_t num_class;
    uint16_t used_rounds;
    const float *base_margin;
    uint8_t base_margin_count;
} xgb_model_t;

extern const char * const XGB_FEATURE_NAMES[XGB_FEATURE_COUNT];
extern const float XGB_DET_THRESHOLD;
extern const float XGB_SIZE_VALUES_CM[XGB_SIZE_CLASS_COUNT];
extern const char * const XGB_DEPTH_LABELS[XGB_DEPTH_CLASS_COUNT];
extern const xgb_model_t XGB_DET_MODEL;
extern const xgb_model_t XGB_SIZE_MODEL;
extern const xgb_model_t XGB_DEPTH_MODEL;

#endif /* XGB_WEIGHTS_H */
