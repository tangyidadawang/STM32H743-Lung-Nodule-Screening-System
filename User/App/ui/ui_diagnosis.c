#include "ui_common.h"

#include <string.h>

#include "app_runtime.h"
#include "app_verify.h"
#include "xgb_weights.h"
#include "ui_font_diag_button_24.h"
#include "ui_font_diag_22.h"

LV_FONT_DECLARE(ui_font_24);

#define UI_HEATMAP_CELL_SIZE      32
#define UI_HEATMAP_CELL_GAP       2
#define UI_HEATMAP_GRID_W         ((APP_SENSOR_COL_COUNT * UI_HEATMAP_CELL_SIZE) + ((APP_SENSOR_COL_COUNT - 1U) * UI_HEATMAP_CELL_GAP))
#define UI_HEATMAP_GRID_H         ((APP_SENSOR_ROW_COUNT * UI_HEATMAP_CELL_SIZE) + ((APP_SENSOR_ROW_COUNT - 1U) * UI_HEATMAP_CELL_GAP))
#define UI_HEATMAP_ORIGIN_X       ((470 - UI_HEATMAP_GRID_W) / 2)
#define UI_HEATMAP_ORIGIN_Y       ((300 - UI_HEATMAP_GRID_H) / 2)

#define UI_HEATMAP_IDLE_COLOR     0x182533U
#define UI_HEATMAP_LOW_COLOR      0x123A7AU
#define UI_HEATMAP_MID_COLOR      0xF1F5F9U
#define UI_HEATMAP_HIGH_COLOR     0x8B1020U

#define UI_DIAG_MARK_THRESHOLD    77U
#define UI_DIAG_MARK_MIN_AREA     3U
#define UI_DIAG_CJK_GLYPH_COUNT   5U
#define UI_DIAG_CJK_SOURCE_W      20U
#define UI_DIAG_CJK_SOURCE_H      20U
#define UI_DIAG_CJK_SOURCE_SIZE   200U
#define UI_DIAG_CJK_GLYPH_W       24U
#define UI_DIAG_CJK_GLYPH_H       24U
#define UI_DIAG_CJK_GLYPH_SIZE    288U

#define UI_DIAG_PROB_IDLE_RAW       0.220f
#define UI_DIAG_PROB_HIGH_RAW       0.370f
#define UI_DIAG_PROB_IDLE_DISPLAY   12.0f
#define UI_DIAG_PROB_GATE_DISPLAY   62.0f
#define UI_DIAG_SENSOR_OFFLINE_GRACE_MS 1500U

static void ui_diagnosis_close_event_cb(lv_event_t *e);
static void ui_diagnosis_control_event_cb(lv_event_t *e);
static void ui_diagnosis_timer_cb(lv_timer_t *timer);
static void ui_diagnosis_scan_y_cb(void *obj, int32_t value);
static void ui_diagnosis_opa_cb(void *obj, int32_t value);
static void ui_diagnosis_start_bg_anim(ui_state_t *ui);
static void ui_diagnosis_stop_bg_anim(ui_state_t *ui);
static void ui_diagnosis_invalidate_with_margin(lv_obj_t *obj, lv_coord_t margin);
static void ui_diagnosis_create_heatmap(ui_state_t *ui, lv_obj_t *parent);
static void ui_diagnosis_reset_heatmap(ui_state_t *ui);
static void ui_diagnosis_update_heatmap(ui_state_t *ui, const uint8_t *data, uint8_t len);
static void ui_diagnosis_update_control_button(ui_state_t *ui);
static void ui_diagnosis_update_status_bar(ui_state_t *ui);
static void ui_diagnosis_update_marker(ui_state_t *ui, const uint8_t *data);
static void ui_diagnosis_reset_ml_result(ui_state_t *ui);
static void ui_diagnosis_update_ml_result(ui_state_t *ui, const app_ui_msg_t *msg);
static const char *ui_diagnosis_depth_text(uint8_t depth_class);
static uint32_t ui_diagnosis_map_probability_percent(float raw_p_det);
static lv_color_t ui_diagnosis_heat_color(uint8_t value);
static lv_color_t ui_diagnosis_mix_color(uint32_t from, uint32_t to, uint16_t t, uint16_t span);
static lv_obj_t *ui_diagnosis_create_bg_line(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                                             lv_coord_t w, lv_coord_t h, uint32_t color, lv_opa_t opa);
static bool ui_diagnosis_cjk_get_glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                                           uint32_t letter, uint32_t letter_next);
static const uint8_t *ui_diagnosis_cjk_get_bitmap(const lv_font_t *font, uint32_t letter);
static int8_t ui_diagnosis_cjk_find(uint32_t letter);
static const lv_font_t *ui_diagnosis_cjk_font(void);
static void ui_diagnosis_cjk_scale_bitmap(uint8_t glyph_index);

static const uint32_t ui_diagnosis_cjk_codepoints[UI_DIAG_CJK_GLYPH_COUNT] = {
    0x4F4DU, 0x7F6EU, 0x7B2CU, 0x884CU, 0x5217U
};

static const uint8_t ui_diagnosis_cjk_bitmap[] = {
    /* U+4F4D */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x30, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0xDE, 0x10, 0x00, 0xAF, 0x10, 0x00, 0x00, 0x00,
    0x00, 0x02, 0xFB, 0x00, 0x00, 0x2F, 0xA0, 0x00, 0x00, 0x00,
    0x00, 0x07, 0xF4, 0x00, 0x00, 0x09, 0x60, 0x00, 0x00, 0x00,
    0x00, 0x0E, 0xE0, 0x4F, 0xFF, 0xFF, 0xFF, 0xFF, 0xF9, 0x00,
    0x00, 0x5F, 0xD0, 0x15, 0x55, 0x55, 0x55, 0x55, 0x53, 0x00,
    0x00, 0xDF, 0xD0, 0x00, 0x00, 0x00, 0x00, 0x41, 0x00, 0x00,
    0x07, 0xFD, 0xD0, 0x03, 0xD3, 0x00, 0x03, 0xFB, 0x00, 0x00,
    0x2F, 0xB9, 0xD0, 0x01, 0xF9, 0x00, 0x06, 0xF6, 0x00, 0x00,
    0x0C, 0x29, 0xD0, 0x00, 0xBE, 0x00, 0x09, 0xF1, 0x00, 0x00,
    0x00, 0x09, 0xD0, 0x00, 0x6F, 0x30, 0x0C, 0xD0, 0x00, 0x00,
    0x00, 0x09, 0xD0, 0x00, 0x1F, 0x80, 0x0F, 0x80, 0x00, 0x00,
    0x00, 0x09, 0xD0, 0x00, 0x0D, 0xC0, 0x3F, 0x40, 0x00, 0x00,
    0x00, 0x09, 0xD0, 0x00, 0x09, 0xF0, 0x7F, 0x10, 0x00, 0x00,
    0x00, 0x09, 0xD0, 0x00, 0x01, 0x10, 0xBC, 0x00, 0x00, 0x00,
    0x00, 0x09, 0xD0, 0xDE, 0xEE, 0xEE, 0xFF, 0xEE, 0xEE, 0x10,
    0x00, 0x0A, 0xD0, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x00,
    0x00, 0x0A, 0xD0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+7F6E */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x3B, 0xBB, 0xBB, 0xBB, 0xBB, 0xBB, 0xBB, 0x60, 0x00,
    0x00, 0x4F, 0x64, 0x4F, 0x44, 0x4F, 0x64, 0x4F, 0x80, 0x00,
    0x00, 0x4F, 0x42, 0x2F, 0x22, 0x2F, 0x52, 0x2F, 0x70, 0x00,
    0x00, 0x3C, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0x60, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x2E, 0x70, 0x00, 0x00, 0x00, 0x00,
    0x00, 0xEE, 0xEE, 0xEE, 0xEF, 0xEE, 0xEE, 0xEE, 0xC0, 0x00,
    0x00, 0x44, 0x33, 0x33, 0x8F, 0x43, 0x33, 0x34, 0x40, 0x00,
    0x00, 0x00, 0x8B, 0xBB, 0xDF, 0xBB, 0xBB, 0x90, 0x00, 0x00,
    0x00, 0x00, 0xBA, 0x55, 0x55, 0x55, 0x59, 0xC0, 0x00, 0x00,
    0x00, 0x00, 0xBD, 0xAA, 0xAA, 0xAA, 0xAC, 0xC0, 0x00, 0x00,
    0x00, 0x00, 0xBA, 0x55, 0x55, 0x55, 0x59, 0xC0, 0x00, 0x00,
    0x00, 0x00, 0xBD, 0xBB, 0xBB, 0xBB, 0xBD, 0xC0, 0x00, 0x00,
    0x00, 0x00, 0xBB, 0x66, 0x66, 0x66, 0x6A, 0xC0, 0x00, 0x00,
    0x00, 0x00, 0xBE, 0xDD, 0xDD, 0xDD, 0xDE, 0xC0, 0x00, 0x00,
    0x00, 0x00, 0xB9, 0x33, 0x33, 0x33, 0x38, 0xC0, 0x00, 0x00,
    0x0B, 0xED, 0xFE, 0xDD, 0xDD, 0xDD, 0xDE, 0xFD, 0xDC, 0x00,
    0x02, 0x22, 0x11, 0x11, 0x11, 0x11, 0x11, 0x12, 0x22, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+7B2C */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x62, 0x00, 0x00, 0x02, 0x20, 0x00, 0x00, 0x00,
    0x00, 0x03, 0xF9, 0x00, 0x00, 0x09, 0xF2, 0x00, 0x00, 0x00,
    0x00, 0x0C, 0xFB, 0xBB, 0xBB, 0x1F, 0xFD, 0xDD, 0xDB, 0x00,
    0x00, 0x8F, 0x7A, 0xF7, 0x76, 0xAE, 0x6B, 0xF6, 0x65, 0x00,
    0x06, 0xF7, 0x01, 0xE8, 0x05, 0xF6, 0x01, 0xF9, 0x00, 0x00,
    0x0B, 0xA7, 0x66, 0x97, 0x66, 0xA6, 0x66, 0x97, 0x00, 0x00,
    0x00, 0x1D, 0xDC, 0xCC, 0xDF, 0xDC, 0xCC, 0xEF, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x1F, 0x50, 0x00, 0x7F, 0x00, 0x00,
    0x00, 0x04, 0x44, 0x44, 0x5F, 0x84, 0x44, 0x9F, 0x00, 0x00,
    0x00, 0x1F, 0xFE, 0xEE, 0xEF, 0xEE, 0xEE, 0xEE, 0x00, 0x00,
    0x00, 0x3F, 0x40, 0x00, 0x1F, 0x50, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x4F, 0x52, 0x22, 0x3F, 0x62, 0x22, 0x22, 0x20, 0x00,
    0x00, 0x5F, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xF2, 0x00,
    0x00, 0x00, 0x00, 0x1B, 0xFF, 0x50, 0x00, 0x06, 0xF0, 0x00,
    0x00, 0x00, 0x05, 0xDD, 0x3F, 0x50, 0x00, 0x08, 0xF0, 0x00,
    0x00, 0x06, 0xDF, 0x80, 0x1F, 0x50, 0x29, 0xAF, 0xB0, 0x00,
    0x08, 0xFF, 0xA2, 0x00, 0x1F, 0x50, 0x0D, 0xD9, 0x10, 0x00,
    0x02, 0x92, 0x00, 0x00, 0x2F, 0x50, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+884C */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x62, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x02, 0xFB, 0x00, 0x14, 0x44, 0x44, 0x44, 0x40, 0x00,
    0x00, 0x0C, 0xD0, 0x00, 0x3F, 0xFF, 0xFF, 0xFF, 0xF1, 0x00,
    0x00, 0x9F, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00,
    0x06, 0xF7, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x0C, 0xA0, 0x3D, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x01, 0x00, 0xCF, 0x31, 0x43, 0x33, 0x33, 0x33, 0x34, 0x10,
    0x00, 0x06, 0xF7, 0x05, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x50,
    0x00, 0x2F, 0xE0, 0x01, 0x22, 0x22, 0x2C, 0xC2, 0x22, 0x10,
    0x01, 0xDF, 0xE0, 0x00, 0x00, 0x00, 0x0B, 0xC0, 0x00, 0x00,
    0x0D, 0xFA, 0xE0, 0x00, 0x00, 0x00, 0x0B, 0xC0, 0x00, 0x00,
    0x0B, 0x48, 0xE0, 0x00, 0x00, 0x00, 0x0B, 0xC0, 0x00, 0x00,
    0x00, 0x08, 0xE0, 0x00, 0x00, 0x00, 0x0B, 0xC0, 0x00, 0x00,
    0x00, 0x08, 0xE0, 0x00, 0x00, 0x00, 0x0B, 0xC0, 0x00, 0x00,
    0x00, 0x08, 0xE0, 0x00, 0x00, 0x00, 0x0B, 0xC0, 0x00, 0x00,
    0x00, 0x08, 0xE0, 0x00, 0x00, 0x00, 0x0C, 0xC0, 0x00, 0x00,
    0x00, 0x08, 0xE0, 0x00, 0x00, 0x09, 0xAF, 0xB0, 0x00, 0x00,
    0x00, 0x09, 0xF0, 0x00, 0x00, 0x06, 0xEB, 0x30, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+5217 */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x04, 0x44, 0x44, 0x44, 0x44, 0x41, 0x00, 0x00, 0xFB, 0x00,
    0x0C, 0xDD, 0xEF, 0xED, 0xDD, 0xE5, 0x00, 0x00, 0xEA, 0x00,
    0x00, 0x00, 0x8F, 0x20, 0x00, 0x00, 0x9C, 0x00, 0xE9, 0x00,
    0x00, 0x00, 0xBF, 0x00, 0x00, 0x00, 0xBE, 0x00, 0xE9, 0x00,
    0x00, 0x00, 0xFD, 0x66, 0x66, 0x00, 0xAE, 0x00, 0xE9, 0x00,
    0x00, 0x05, 0xFD, 0xCC, 0xEF, 0x00, 0xAE, 0x00, 0xE9, 0x00,
    0x00, 0x0D, 0xE0, 0x00, 0x9E, 0x00, 0xAE, 0x00, 0xE9, 0x00,
    0x00, 0x7F, 0x60, 0x00, 0xBB, 0x00, 0xAE, 0x00, 0xE9, 0x00,
    0x03, 0xFD, 0x39, 0x00, 0xF7, 0x00, 0xAE, 0x00, 0xE9, 0x00,
    0x0B, 0xF3, 0x7F, 0xC6, 0xF2, 0x00, 0xAE, 0x00, 0xE9, 0x00,
    0x00, 0x30, 0x05, 0xFF, 0xC0, 0x00, 0xAE, 0x00, 0xE9, 0x00,
    0x00, 0x00, 0x00, 0x8F, 0x50, 0x00, 0xBE, 0x00, 0xE9, 0x00,
    0x00, 0x00, 0x03, 0xFC, 0x00, 0x00, 0x67, 0x00, 0xE9, 0x00,
    0x00, 0x00, 0x4F, 0xE1, 0x00, 0x00, 0x00, 0x00, 0xE9, 0x00,
    0x00, 0x19, 0xFE, 0x20, 0x00, 0x00, 0x00, 0x01, 0xF9, 0x00,
    0x04, 0xFF, 0xC1, 0x00, 0x00, 0x00, 0x00, 0xEF, 0xF7, 0x00,
    0x00, 0xA7, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7A, 0x60, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const lv_font_t ui_diagnosis_cjk_font_dsc = {
    .get_glyph_dsc = ui_diagnosis_cjk_get_glyph_dsc,
    .get_glyph_bitmap = ui_diagnosis_cjk_get_bitmap,
    .line_height = 28,
    .base_line = 3,
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = -1,
    .underline_thickness = 1,
    .dsc = NULL,
    .fallback = &ui_font_24
};

static uint8_t ui_diagnosis_cjk_scaled_bitmap[UI_DIAG_CJK_GLYPH_COUNT][UI_DIAG_CJK_GLYPH_SIZE];
static uint8_t ui_diagnosis_cjk_scaled_ready[UI_DIAG_CJK_GLYPH_COUNT];

void ui_diagnosis_create(ui_state_t *ui)
{
    lv_obj_t *scr;
    lv_obj_t *heatmap_area;
    lv_obj_t *info_area;
    lv_obj_t *bottom_area;
    uint8_t i;

    scr = ui->scr_diagnosis;
    ui_common_apply_screen_style(scr);

    for (i = 0U; i < 8U; i++)
    {
        ui_diagnosis_create_bg_line(scr, 24, (lv_coord_t)(76 + i * 42), 752, 1, 0x2563EB, LV_OPA_20);
    }

    for (i = 0U; i < 9U; i++)
    {
        ui_diagnosis_create_bg_line(scr, (lv_coord_t)(48 + i * 88), 64, 1, 350, 0x14B8A6, LV_OPA_10);
    }

    ui_diagnosis_create_bg_line(scr, 38, 72, 180, 4, 0x7DD3FC, LV_OPA_40);
    ui_diagnosis_create_bg_line(scr, 582, 72, 180, 4, 0xF59E0B, LV_OPA_40);
    ui_diagnosis_create_bg_line(scr, 38, 392, 210, 4, 0x22C55E, LV_OPA_30);
    ui_diagnosis_create_bg_line(scr, 552, 392, 210, 4, 0xE11D48, LV_OPA_30);

    ui->diagnosis_scan_line = ui_diagnosis_create_bg_line(scr, 20, 92, 760, 2, 0x7DD3FC, LV_OPA_40);
    ui->diagnosis_glow_bar = ui_diagnosis_create_bg_line(scr, 250, 68, 300, 4, 0x14B8A6, LV_OPA_50);

    ui_common_create_title_bar(scr, "\xE8\x82\xBA\xE7\xBB\x93\xE8\x8A\x82" "AI" "\xE8\xAF\x8A\xE6\x96\xAD", ui_diagnosis_close_event_cb);

    heatmap_area = ui_common_create_panel(scr, 28, 82, 470, 300);
    lv_obj_set_style_bg_color(heatmap_area, lv_color_hex(0x0B1220), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(heatmap_area, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_border_color(heatmap_area, lv_color_hex(0x2563EB), LV_PART_MAIN);
    ui_diagnosis_create_heatmap(ui, heatmap_area);

    info_area = ui_common_create_panel(scr, 524, 82, 248, 300);
    lv_obj_set_style_bg_color(info_area, lv_color_hex(0x141F2B), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(info_area, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_border_color(info_area, lv_color_hex(0x14B8A6), LV_PART_MAIN);

    ui->diagnosis_result_label = lv_label_create(info_area);
    lv_label_set_text(ui->diagnosis_result_label, "\xE6\x9C\xAA\xE6\xA3\x80\xE6\xB5\x8B");
    lv_obj_set_width(ui->diagnosis_result_label, 208);
    lv_label_set_long_mode(ui->diagnosis_result_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(ui->diagnosis_result_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(ui->diagnosis_result_label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->diagnosis_result_label, ui_font_title(), LV_PART_MAIN);
    lv_obj_align(ui->diagnosis_result_label, LV_ALIGN_TOP_MID, 0, 26);

    ui->diagnosis_risk_label = lv_label_create(info_area);
    lv_label_set_text(ui->diagnosis_risk_label,
                      "\xE7\x96\x91\xE4\xBC\xBC\xE8\x82\xBA\xE7\xBB\x93\xE8\x8A\x82\xE6\xA6\x82\xE7\x8E\x87: --\n"
                      "\xE5\xB0\xBA\xE5\xAF\xB8\xE4\xBC\xB0\xE8\xAE\xA1\xE5\x80\xBC: --\n"
                      "\xE6\xB7\xB1\xE5\xBA\xA6\xE5\x88\x86\xE7\xB1\xBB\xE7\xBB\x93\xE6\x9E\x9C: --");
    lv_obj_set_width(ui->diagnosis_risk_label, 238);
    lv_label_set_long_mode(ui->diagnosis_risk_label, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(ui->diagnosis_risk_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_obj_set_style_text_color(ui->diagnosis_risk_label, lv_color_hex(UI_COLOR_MUTED), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->diagnosis_risk_label, &ui_font_diag_22, LV_PART_MAIN);
    lv_obj_set_style_text_line_space(ui->diagnosis_risk_label, 4, LV_PART_MAIN);
    lv_obj_align(ui->diagnosis_risk_label, LV_ALIGN_TOP_LEFT, 5, 80);
    (void)ui_diagnosis_cjk_font();

    ui->diagnosis_control_btn = lv_btn_create(info_area);
    lv_obj_set_size(ui->diagnosis_control_btn, 208, 84);
    lv_obj_align(ui->diagnosis_control_btn, LV_ALIGN_BOTTOM_MID, 0, -26);
    lv_obj_set_style_radius(ui->diagnosis_control_btn, 8, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->diagnosis_control_btn, lv_color_hex(UI_COLOR_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(ui->diagnosis_control_btn, lv_color_hex(UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(ui->diagnosis_control_btn, LV_GRAD_DIR_HOR, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui->diagnosis_control_btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui->diagnosis_control_btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->diagnosis_control_btn, lv_color_hex(0x7DD3FC), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(ui->diagnosis_control_btn, 3, LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(ui->diagnosis_control_btn, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(ui->diagnosis_control_btn, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->diagnosis_control_btn, lv_color_hex(UI_COLOR_PRIMARY_DARK), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_bg_grad_color(ui->diagnosis_control_btn, lv_color_hex(0x0F766E), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_translate_y(ui->diagnosis_control_btn, 2, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(ui->diagnosis_control_btn, ui_diagnosis_control_event_cb, LV_EVENT_CLICKED, ui);

    ui->diagnosis_control_label = lv_label_create(ui->diagnosis_control_btn);
    lv_label_set_text(ui->diagnosis_control_label,
                      "\xE5\xBC\x80\xE5\xA7\x8B\xE6\xA3\x80\xE6\xB5\x8B");
    lv_obj_set_width(ui->diagnosis_control_label, 180);
    lv_label_set_long_mode(ui->diagnosis_control_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(ui->diagnosis_control_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(ui->diagnosis_control_label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->diagnosis_control_label, &ui_font_diag_button_24, LV_PART_MAIN);
    lv_obj_center(ui->diagnosis_control_label);

    bottom_area = ui_common_create_panel(scr, 28, 402, 744, 46);
    lv_obj_set_style_bg_color(bottom_area, lv_color_hex(0x141F2B), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bottom_area, LV_OPA_90, LV_PART_MAIN);

    ui->diagnosis_status_label = lv_label_create(bottom_area);
    lv_label_set_text(ui->diagnosis_status_label, "");
    lv_obj_set_width(ui->diagnosis_status_label, 708);
    lv_label_set_long_mode(ui->diagnosis_status_label, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(ui->diagnosis_status_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_obj_set_style_text_color(ui->diagnosis_status_label, lv_color_hex(UI_COLOR_MUTED), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->diagnosis_status_label, &ui_font_diag_22, LV_PART_MAIN);
    lv_obj_align(ui->diagnosis_status_label, LV_ALIGN_LEFT_MID, 18, 0);

    ui->diagnosis_detecting = 0U;
    ui->diagnosis_sensor_known = 0U;
    ui->diagnosis_sensor_online = 0U;
    ui->diagnosis_last_sensor_ok_tick = 0U;
    ui->diagnosis_sensor_offline_since_tick = 0U;
    ui->diagnosis_ml_valid = 0U;
    ui->diagnosis_gate_open = 0U;
    ui_diagnosis_reset_heatmap(ui);
    ui_diagnosis_update_control_button(ui);
    ui_diagnosis_update_status_bar(ui);
}

void ui_diagnosis_enter(ui_state_t *ui)
{
    const app_verify_status_t *status;

    ui->diagnosis_active = 1U;
    ui->diagnosis_detecting = app_detection_is_enabled();
    status = app_verify_get_status();
    ui->diagnosis_sensor_known = ((status->sensor_last_ok != 0U) ||
                                  (status->sensor_ack != 0U)) ? 1U : 0U;
    ui->diagnosis_sensor_online = ui->diagnosis_sensor_known;
    ui->diagnosis_last_sensor_ok_tick = ui->diagnosis_sensor_online ? lv_tick_get() : 0U;
    ui->diagnosis_sensor_offline_since_tick = 0U;
    ui_diagnosis_start_bg_anim(ui);
    ui_diagnosis_update_control_button(ui);
    ui_diagnosis_update_status_bar(ui);

    if (ui->diagnosis_timer == NULL)
    {
        ui->diagnosis_timer = lv_timer_create(ui_diagnosis_timer_cb, 200, ui);
    }
}

void ui_diagnosis_exit(ui_state_t *ui)
{
    ui->diagnosis_active = 0U;
    ui_diagnosis_stop_bg_anim(ui);

    if (ui->diagnosis_timer != NULL)
    {
        lv_timer_del(ui->diagnosis_timer);
        ui->diagnosis_timer = NULL;
    }
}

void ui_diagnosis_process_message(ui_state_t *ui, const app_ui_msg_t *msg)
{
    if ((ui == NULL) || (msg == NULL) || (ui->diagnosis_active == 0U))
    {
        return;
    }

    if (msg->type == APP_UI_MSG_SENSOR)
    {
        uint32_t now = lv_tick_get();

        ui->diagnosis_sensor_known = 1U;

        if (msg->sensor_ok != 0U)
        {
            ui->diagnosis_sensor_online = 1U;
            ui->diagnosis_last_sensor_ok_tick = now;
            ui->diagnosis_sensor_offline_since_tick = 0U;
            ui_diagnosis_update_control_button(ui);

            if ((ui->diagnosis_detecting != 0U) && (msg->sensor_len == APP_SENSOR_POINT_COUNT))
            {
                ui_diagnosis_update_heatmap(ui, msg->sensor_data, msg->sensor_len);
                ui_diagnosis_update_marker(ui, msg->sensor_data);
            }
            ui_diagnosis_update_status_bar(ui);
        }
        else
        {
            if (ui->diagnosis_sensor_offline_since_tick == 0U)
            {
                ui->diagnosis_sensor_offline_since_tick = now;
            }

            if ((ui->diagnosis_detecting != 0U) &&
                ((now - ui->diagnosis_sensor_offline_since_tick) < UI_DIAG_SENSOR_OFFLINE_GRACE_MS))
            {
                ui->diagnosis_sensor_online = 1U;
                ui_diagnosis_update_status_bar(ui);
                return;
            }

            ui->diagnosis_sensor_online = 0U;
            ui->diagnosis_ml_valid = 0U;
            ui->diagnosis_gate_open = 0U;
            ui_diagnosis_reset_heatmap(ui);
            ui_diagnosis_update_control_button(ui);
            ui_diagnosis_update_status_bar(ui);
        }
    }
    else if (msg->type == APP_UI_MSG_INFERENCE)
    {
        if ((ui->diagnosis_detecting != 0U) && (msg->ml_valid != 0U))
        {
            ui_diagnosis_update_ml_result(ui, msg);
            ui_diagnosis_update_status_bar(ui);
        }
    }
}

static void ui_diagnosis_create_heatmap(ui_state_t *ui, lv_obj_t *parent)
{
    uint8_t row;
    uint8_t col;
    uint8_t index;

    if ((ui == NULL) || (parent == NULL))
    {
        return;
    }

    memset(ui->diagnosis_heatmap_norm_cache, 0xFF, sizeof(ui->diagnosis_heatmap_norm_cache));
    ui->diagnosis_heatmap_cache_valid = 0U;

    for (row = 0U; row < APP_SENSOR_ROW_COUNT; row++)
    {
        for (col = 0U; col < APP_SENSOR_COL_COUNT; col++)
        {
            lv_obj_t *cell;

            index = (uint8_t)((row * APP_SENSOR_COL_COUNT) + col);
            cell = lv_obj_create(parent);
            lv_obj_set_size(cell, UI_HEATMAP_CELL_SIZE, UI_HEATMAP_CELL_SIZE);
            lv_obj_set_pos(cell,
                           (lv_coord_t)(UI_HEATMAP_ORIGIN_X + col * (UI_HEATMAP_CELL_SIZE + UI_HEATMAP_CELL_GAP)),
                           (lv_coord_t)(UI_HEATMAP_ORIGIN_Y + row * (UI_HEATMAP_CELL_SIZE + UI_HEATMAP_CELL_GAP)));
            lv_obj_clear_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_clear_flag(cell, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_radius(cell, 3, LV_PART_MAIN);
            lv_obj_set_style_border_width(cell, 1, LV_PART_MAIN);
            lv_obj_set_style_border_color(cell, lv_color_hex(0x0F172A), LV_PART_MAIN);
            lv_obj_set_style_bg_color(cell, lv_color_hex(UI_HEATMAP_IDLE_COLOR), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(cell, LV_OPA_COVER, LV_PART_MAIN);

            ui->diagnosis_heatmap_cells[index] = cell;
        }
    }

    ui->diagnosis_marker_bg = lv_obj_create(parent);
    lv_obj_set_size(ui->diagnosis_marker_bg, 56, 56);
    lv_obj_clear_flag(ui->diagnosis_marker_bg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(ui->diagnosis_marker_bg, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(ui->diagnosis_marker_bg, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui->diagnosis_marker_bg, 4, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->diagnosis_marker_bg, lv_color_hex(0xFFF7ED), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->diagnosis_marker_bg, lv_color_hex(0xE11D48), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui->diagnosis_marker_bg, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(ui->diagnosis_marker_bg, 12, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(ui->diagnosis_marker_bg, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(ui->diagnosis_marker_bg, LV_OPA_40, LV_PART_MAIN);
    lv_obj_add_flag(ui->diagnosis_marker_bg, LV_OBJ_FLAG_HIDDEN);
}

static void ui_diagnosis_reset_heatmap(ui_state_t *ui)
{
    uint8_t i;

    if (ui == NULL)
    {
        return;
    }

    for (i = 0U; i < APP_SENSOR_POINT_COUNT; i++)
    {
        if (ui->diagnosis_heatmap_cells[i] != NULL)
        {
            ui->diagnosis_heatmap_norm_cache[i] = 0U;
            lv_obj_set_style_bg_color(ui->diagnosis_heatmap_cells[i],
                                      lv_color_hex(UI_HEATMAP_IDLE_COLOR),
                                      LV_PART_MAIN);
        }
    }

    ui->diagnosis_heatmap_cache_valid = 1U;

    if (ui->diagnosis_marker_bg != NULL)
    {
        lv_obj_add_flag(ui->diagnosis_marker_bg, LV_OBJ_FLAG_HIDDEN);
    }

    ui->diagnosis_ml_valid = 0U;
    ui->diagnosis_gate_open = 0U;

    if (ui->diagnosis_result_label != NULL)
    {
        lv_label_set_text(ui->diagnosis_result_label,
                          ((ui->diagnosis_sensor_known != 0U) && (ui->diagnosis_sensor_online == 0U)) ?
                          "\xE4\xBC\xA0\xE6\x84\x9F\xE5\x99\xA8\xE5\xBC\x82\xE5\xB8\xB8" : "\xE6\x9C\xAA\xE6\xA3\x80\xE6\xB5\x8B");
    }

    if (ui->diagnosis_risk_label != NULL)
    {
        ui_diagnosis_reset_ml_result(ui);
    }
}

static void ui_diagnosis_update_heatmap(ui_state_t *ui, const uint8_t *data, uint8_t len)
{
    uint8_t i;
    uint8_t max_value = 0U;

    if ((ui == NULL) || (data == NULL) || (len < APP_SENSOR_POINT_COUNT))
    {
        return;
    }

    for (i = 0U; i < APP_SENSOR_POINT_COUNT; i++)
    {
        if (data[i] > max_value)
        {
            max_value = data[i];
        }
    }

    for (i = 0U; i < APP_SENSOR_POINT_COUNT; i++)
    {
        uint8_t color_value = (max_value > 0U) ? (uint8_t)(((uint16_t)data[i] * 255U) / max_value) : 0U;

        if ((ui->diagnosis_heatmap_cache_valid == 0U) ||
            (ui->diagnosis_heatmap_norm_cache[i] != color_value))
        {
            ui->diagnosis_heatmap_norm_cache[i] = color_value;
            lv_obj_set_style_bg_color(ui->diagnosis_heatmap_cells[i],
                                      ui_diagnosis_heat_color(color_value),
                                      LV_PART_MAIN);
        }
    }

    ui->diagnosis_heatmap_cache_valid = 1U;
}

static void ui_diagnosis_update_control_button(ui_state_t *ui)
{
    uint8_t sensor_ready;
    uint8_t button_enabled;

    if ((ui == NULL) || (ui->diagnosis_control_btn == NULL) || (ui->diagnosis_control_label == NULL))
    {
        return;
    }

    sensor_ready = ((ui->diagnosis_sensor_known != 0U) && (ui->diagnosis_sensor_online != 0U)) ? 1U : 0U;
    button_enabled = ((sensor_ready != 0U) || (ui->diagnosis_detecting != 0U)) ? 1U : 0U;

    if (ui->diagnosis_detecting != 0U)
    {
        lv_label_set_text(ui->diagnosis_control_label, "\xE6\xA3\x80\xE6\xB5\x8B\xE5\xAE\x8C\xE6\x88\x90");
        lv_obj_set_style_bg_color(ui->diagnosis_control_btn, lv_color_hex(UI_COLOR_DANGER), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_color(ui->diagnosis_control_btn, lv_color_hex(0xFB7185), LV_PART_MAIN);
        lv_obj_set_style_border_color(ui->diagnosis_control_btn, lv_color_hex(0xFDA4AF), LV_PART_MAIN);
        lv_obj_set_style_bg_color(ui->diagnosis_control_btn, lv_color_hex(0xBE123C), LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_set_style_bg_grad_color(ui->diagnosis_control_btn, lv_color_hex(0xF43F5E), LV_PART_MAIN | LV_STATE_PRESSED);
    }
    else
    {
        lv_label_set_text(ui->diagnosis_control_label,
                          "\xE5\xBC\x80\xE5\xA7\x8B\xE6\xA3\x80\xE6\xB5\x8B");
        lv_obj_set_style_bg_color(ui->diagnosis_control_btn, lv_color_hex(UI_COLOR_PRIMARY), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_color(ui->diagnosis_control_btn, lv_color_hex(UI_COLOR_ACCENT), LV_PART_MAIN);
        lv_obj_set_style_border_color(ui->diagnosis_control_btn, lv_color_hex(0x7DD3FC), LV_PART_MAIN);
        lv_obj_set_style_bg_color(ui->diagnosis_control_btn, lv_color_hex(UI_COLOR_PRIMARY_DARK), LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_set_style_bg_grad_color(ui->diagnosis_control_btn, lv_color_hex(0x0F766E), LV_PART_MAIN | LV_STATE_PRESSED);
    }

    if (button_enabled != 0U)
    {
        lv_obj_clear_state(ui->diagnosis_control_btn, LV_STATE_DISABLED);
        lv_obj_set_style_bg_opa(ui->diagnosis_control_btn, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_opa(ui->diagnosis_control_btn, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_text_color(ui->diagnosis_control_label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    }
    else
    {
        lv_obj_add_state(ui->diagnosis_control_btn, LV_STATE_DISABLED);
        lv_obj_set_style_bg_color(ui->diagnosis_control_btn, lv_color_hex(0x425364), LV_PART_MAIN | LV_STATE_DISABLED);
        lv_obj_set_style_bg_opa(ui->diagnosis_control_btn, LV_OPA_60, LV_PART_MAIN | LV_STATE_DISABLED);
        lv_obj_set_style_border_color(ui->diagnosis_control_btn, lv_color_hex(0x52606F), LV_PART_MAIN | LV_STATE_DISABLED);
        lv_obj_set_style_text_color(ui->diagnosis_control_label, lv_color_hex(0xD7DEE7), LV_PART_MAIN);
    }
}

static void ui_diagnosis_update_status_bar(ui_state_t *ui)
{
    if ((ui == NULL) || (ui->diagnosis_status_label == NULL))
    {
        return;
    }

    if ((ui->diagnosis_sensor_known != 0U) && (ui->diagnosis_sensor_online == 0U))
    {
        lv_obj_set_style_text_align(ui->diagnosis_status_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
        lv_label_set_text(ui->diagnosis_status_label, "\xE4\xBC\xA0\xE6\x84\x9F\xE5\x99\xA8:\xE5\xBC\x82\xE5\xB8\xB8");
        lv_obj_set_style_text_color(ui->diagnosis_status_label, lv_color_hex(UI_COLOR_DANGER), LV_PART_MAIN);
    }
    else if ((ui->diagnosis_detecting != 0U) && (ui->diagnosis_gate_open != 0U))
    {
        lv_obj_set_style_text_align(ui->diagnosis_status_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_label_set_text(ui->diagnosis_status_label,
                          "\xE6\xA3\x80\xE6\xB5\x8B\xE5\x88\xB0\xE5\x8F\xAF\xE7\x96\x91\xE8\x82\xBA\xE7\xBB\x93\xE8\x8A\x82");
        lv_obj_set_style_text_color(ui->diagnosis_status_label, lv_color_hex(UI_COLOR_DANGER), LV_PART_MAIN);
    }
    else if ((ui->diagnosis_sensor_known != 0U) && (ui->diagnosis_detecting == 0U))
    {
        lv_obj_set_style_text_align(ui->diagnosis_status_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
        lv_label_set_text(ui->diagnosis_status_label, "\xE4\xBC\xA0\xE6\x84\x9F\xE5\x99\xA8:\xE6\xAD\xA3\xE5\xB8\xB8");
        lv_obj_set_style_text_color(ui->diagnosis_status_label, lv_color_hex(UI_COLOR_OK), LV_PART_MAIN);
    }
    else
    {
        lv_obj_set_style_text_align(ui->diagnosis_status_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
        lv_label_set_text(ui->diagnosis_status_label, "");
    }
}

static void ui_diagnosis_update_marker(ui_state_t *ui, const uint8_t *data)
{
    uint32_t sum_row = 0U;
    uint32_t sum_col = 0U;
    uint32_t sum_weight = 0U;
    uint8_t row;
    uint8_t col;
    uint8_t count = 0U;
    uint8_t max_value = 0U;

    if ((ui == NULL) || (ui->diagnosis_marker_bg == NULL))
    {
        return;
    }

    if (data == NULL)
    {
        lv_obj_add_flag(ui->diagnosis_marker_bg, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    for (row = 0U; row < APP_SENSOR_ROW_COUNT; row++)
    {
        for (col = 0U; col < APP_SENSOR_COL_COUNT; col++)
        {
            uint8_t value = data[(row * APP_SENSOR_COL_COUNT) + col];
            if (value > max_value)
            {
                max_value = value;
            }
        }
    }

    if (max_value == 0U)
    {
        lv_obj_add_flag(ui->diagnosis_marker_bg, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(ui->diagnosis_result_label, "\xE6\xA3\x80\xE6\xB5\x8B\xE4\xB8\xAD");
        return;
    }

    for (row = 0U; row < APP_SENSOR_ROW_COUNT; row++)
    {
        for (col = 0U; col < APP_SENSOR_COL_COUNT; col++)
        {
            uint8_t value = data[(row * APP_SENSOR_COL_COUNT) + col];
            uint8_t norm = (uint8_t)(((uint16_t)value * 255U) / max_value);
            if (norm > UI_DIAG_MARK_THRESHOLD)
            {
                count++;
                sum_row += (uint32_t)row * norm;
                sum_col += (uint32_t)col * norm;
                sum_weight += norm;
            }
        }
    }

    if ((count < UI_DIAG_MARK_MIN_AREA) || (sum_weight == 0U))
    {
        lv_obj_add_flag(ui->diagnosis_marker_bg, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(ui->diagnosis_result_label, "\xE6\xA3\x80\xE6\xB5\x8B\xE4\xB8\xAD");
        return;
    }

    row = (uint8_t)(sum_row / sum_weight);
    col = (uint8_t)(sum_col / sum_weight);

    lv_obj_set_pos(ui->diagnosis_marker_bg,
                   (lv_coord_t)(UI_HEATMAP_ORIGIN_X + col * (UI_HEATMAP_CELL_SIZE + UI_HEATMAP_CELL_GAP) - 9),
                   (lv_coord_t)(UI_HEATMAP_ORIGIN_Y + row * (UI_HEATMAP_CELL_SIZE + UI_HEATMAP_CELL_GAP) - 9));
    lv_obj_clear_flag(ui->diagnosis_marker_bg, LV_OBJ_FLAG_HIDDEN);

    lv_label_set_text(ui->diagnosis_result_label, "\xE6\xA3\x80\xE6\xB5\x8B\xE4\xB8\xAD");
}

static void ui_diagnosis_reset_ml_result(ui_state_t *ui)
{
    if ((ui == NULL) || (ui->diagnosis_risk_label == NULL))
    {
        return;
    }

    lv_label_set_text(ui->diagnosis_risk_label,
                      "\xE7\x96\x91\xE4\xBC\xBC\xE8\x82\xBA\xE7\xBB\x93\xE8\x8A\x82\xE6\xA6\x82\xE7\x8E\x87: --\n"
                      "\xE5\xB0\xBA\xE5\xAF\xB8\xE4\xBC\xB0\xE8\xAE\xA1\xE5\x80\xBC: --\n"
                      "\xE6\xB7\xB1\xE5\xBA\xA6\xE5\x88\x86\xE7\xB1\xBB\xE7\xBB\x93\xE6\x9E\x9C: --");
    lv_obj_set_style_text_color(ui->diagnosis_risk_label, lv_color_hex(UI_COLOR_MUTED), LV_PART_MAIN);
}

static void ui_diagnosis_update_ml_result(ui_state_t *ui, const app_ui_msg_t *msg)
{
    uint32_t prob_percent;
    uint32_t size_x100;

    if ((ui == NULL) || (msg == NULL) || (ui->diagnosis_risk_label == NULL))
    {
        return;
    }

    prob_percent = ui_diagnosis_map_probability_percent(msg->ml_p_det);

    ui->diagnosis_ml_valid = 1U;
    ui->diagnosis_gate_open = msg->ml_gate_open ? 1U : 0U;
    ui->diagnosis_size_class = msg->ml_size_class;
    ui->diagnosis_depth_class = msg->ml_depth_class;
    ui->diagnosis_p_det = msg->ml_p_det;
    ui->diagnosis_size_cm = msg->ml_size_cm;

    if (ui->diagnosis_gate_open == 0U)
    {
        lv_label_set_text_fmt(ui->diagnosis_risk_label,
                              "\xE7\x96\x91\xE4\xBC\xBC\xE8\x82\xBA\xE7\xBB\x93\xE8\x8A\x82\xE6\xA6\x82\xE7\x8E\x87:%u%%\n"
                              "\xE5\xB0\xBA\xE5\xAF\xB8\xE4\xBC\xB0\xE8\xAE\xA1\xE5\x80\xBC:--\n"
                              "\xE6\xB7\xB1\xE5\xBA\xA6\xE5\x88\x86\xE7\xB1\xBB\xE7\xBB\x93\xE6\x9E\x9C:--",
                              (unsigned int)prob_percent);
        lv_obj_set_style_text_color(ui->diagnosis_risk_label, lv_color_hex(UI_COLOR_MUTED), LV_PART_MAIN);
        return;
    }

    size_x100 = (uint32_t)((msg->ml_size_cm * 100.0f) + 0.5f);
    if (size_x100 > 999U)
    {
        size_x100 = 999U;
    }

    lv_label_set_text_fmt(ui->diagnosis_risk_label,
                          "\xE7\x96\x91\xE4\xBC\xBC\xE8\x82\xBA\xE7\xBB\x93\xE8\x8A\x82\xE6\xA6\x82\xE7\x8E\x87:%u%%\n"
                          "\xE5\xB0\xBA\xE5\xAF\xB8\xE4\xBC\xB0\xE8\xAE\xA1\xE5\x80\xBC:%u.%02ucm\n"
                          "\xE6\xB7\xB1\xE5\xBA\xA6\xE5\x88\x86\xE7\xB1\xBB\xE7\xBB\x93\xE6\x9E\x9C:%s",
                          (unsigned int)prob_percent,
                          (unsigned int)(size_x100 / 100U),
                          (unsigned int)(size_x100 % 100U),
                          ui_diagnosis_depth_text(msg->ml_depth_class));
    lv_obj_set_style_text_color(ui->diagnosis_risk_label, lv_color_hex(UI_COLOR_WARN), LV_PART_MAIN);
}

static const char *ui_diagnosis_depth_text(uint8_t depth_class)
{
    switch (depth_class)
    {
        case 0U:
            return "\xE6\xB5\x85\xE5\xB1\x82";

        case 1U:
            return "\xE4\xB8\xAD\xE5\xB1\x82";

        case 2U:
            return "\xE6\xB7\xB1\xE5\xB1\x82";

        default:
            return "--";
    }
}

static uint32_t ui_diagnosis_map_probability_percent(float raw_p_det)
{
    float mapped;
    float gate_raw;
    float high_raw;

    if (raw_p_det <= 0.0f)
    {
        return 0U;
    }

    gate_raw = XGB_DET_THRESHOLD;
    high_raw = UI_DIAG_PROB_HIGH_RAW;
    if (gate_raw <= UI_DIAG_PROB_IDLE_RAW)
    {
        gate_raw = UI_DIAG_PROB_IDLE_RAW + 0.001f;
    }
    if (high_raw <= gate_raw)
    {
        high_raw = gate_raw + 0.001f;
    }

    /* Display calibration only: keep XGBoost gate/alarm on raw p_det. */
    if (raw_p_det <= UI_DIAG_PROB_IDLE_RAW)
    {
        mapped = (raw_p_det / UI_DIAG_PROB_IDLE_RAW) * UI_DIAG_PROB_IDLE_DISPLAY;
    }
    else if (raw_p_det < gate_raw)
    {
        mapped = UI_DIAG_PROB_IDLE_DISPLAY +
                 ((raw_p_det - UI_DIAG_PROB_IDLE_RAW) *
                  (UI_DIAG_PROB_GATE_DISPLAY - UI_DIAG_PROB_IDLE_DISPLAY) /
                  (gate_raw - UI_DIAG_PROB_IDLE_RAW));
    }
    else
    {
        mapped = UI_DIAG_PROB_GATE_DISPLAY +
                 ((raw_p_det - gate_raw) *
                  (100.0f - UI_DIAG_PROB_GATE_DISPLAY) /
                  (high_raw - gate_raw));
    }

    if (mapped < 0.0f)
    {
        mapped = 0.0f;
    }
    if (mapped > 100.0f)
    {
        mapped = 100.0f;
    }

    return (uint32_t)(mapped + 0.5f);
}

static lv_color_t ui_diagnosis_heat_color(uint8_t value)
{
    if (value == 0U)
    {
        return lv_color_hex(UI_HEATMAP_IDLE_COLOR);
    }

    if (value < 128U)
    {
        return ui_diagnosis_mix_color(UI_HEATMAP_LOW_COLOR, UI_HEATMAP_MID_COLOR, value, 127U);
    }

    return ui_diagnosis_mix_color(UI_HEATMAP_MID_COLOR, UI_HEATMAP_HIGH_COLOR, (uint16_t)(value - 128U), 127U);
}

static lv_color_t ui_diagnosis_mix_color(uint32_t from, uint32_t to, uint16_t t, uint16_t span)
{
    uint8_t r0 = (uint8_t)((from >> 16) & 0xFFU);
    uint8_t g0 = (uint8_t)((from >> 8) & 0xFFU);
    uint8_t b0 = (uint8_t)(from & 0xFFU);
    uint8_t r1 = (uint8_t)((to >> 16) & 0xFFU);
    uint8_t g1 = (uint8_t)((to >> 8) & 0xFFU);
    uint8_t b1 = (uint8_t)(to & 0xFFU);
    uint8_t r;
    uint8_t g;
    uint8_t b;

    if (span == 0U)
    {
        return lv_color_hex(to);
    }

    r = (uint8_t)((int32_t)r0 + (((int32_t)r1 - (int32_t)r0) * (int32_t)t) / (int32_t)span);
    g = (uint8_t)((int32_t)g0 + (((int32_t)g1 - (int32_t)g0) * (int32_t)t) / (int32_t)span);
    b = (uint8_t)((int32_t)b0 + (((int32_t)b1 - (int32_t)b0) * (int32_t)t) / (int32_t)span);

    return lv_color_make(r, g, b);
}

static void ui_diagnosis_close_event_cb(lv_event_t *e)
{
    (void)e;
    (void)app_speech_post_phrase(APP_SPEECH_PHRASE_CLOSE, 0U);
    ui_manager_switch_to(UI_SCREEN_MENU);
}

static void ui_diagnosis_control_event_cb(lv_event_t *e)
{
    ui_state_t *ui = (ui_state_t *)lv_event_get_user_data(e);

    if (ui == NULL)
    {
        return;
    }

    if ((ui->diagnosis_detecting == 0U) &&
        ((ui->diagnosis_sensor_known == 0U) || (ui->diagnosis_sensor_online == 0U)))
    {
        return;
    }

    ui->diagnosis_detecting = ui->diagnosis_detecting ? 0U : 1U;
    if (ui->diagnosis_detecting == 0U)
    {
        (void)app_speech_post_phrase(APP_SPEECH_PHRASE_DETECT_DONE, 0U);
        app_detection_set_enabled(0U);
        ui_diagnosis_reset_heatmap(ui);
    }
    else
    {
        (void)app_speech_post_phrase(APP_SPEECH_PHRASE_START_DETECT, 0U);
        ui->diagnosis_ml_valid = 0U;
        ui->diagnosis_gate_open = 0U;
        app_detection_set_enabled(1U);
        lv_label_set_text(ui->diagnosis_result_label, "\xE6\xA3\x80\xE6\xB5\x8B\xE4\xB8\xAD");
        ui_diagnosis_reset_ml_result(ui);
        ui_diagnosis_update_marker(ui, NULL);
    }

    ui_diagnosis_update_control_button(ui);
    ui_diagnosis_update_status_bar(ui);
}

static void ui_diagnosis_timer_cb(lv_timer_t *timer)
{
    (void)timer;
}

static void ui_diagnosis_scan_y_cb(void *obj, int32_t value)
{
    lv_obj_t *line = (lv_obj_t *)obj;

    ui_diagnosis_invalidate_with_margin(line, 8);
    lv_obj_set_y(line, (lv_coord_t)value);
    ui_diagnosis_invalidate_with_margin(line, 8);
}

static void ui_diagnosis_opa_cb(void *obj, int32_t value)
{
    lv_obj_set_style_bg_opa((lv_obj_t *)obj, (lv_opa_t)value, LV_PART_MAIN);
}

static void ui_diagnosis_start_bg_anim(ui_state_t *ui)
{
    lv_anim_t anim;

    if (ui->diagnosis_scan_line != NULL)
    {
        lv_anim_del(ui->diagnosis_scan_line, ui_diagnosis_scan_y_cb);
        lv_obj_set_y(ui->diagnosis_scan_line, 92);
        ui_diagnosis_invalidate_with_margin(ui->diagnosis_scan_line, 8);

        lv_anim_init(&anim);
        lv_anim_set_var(&anim, ui->diagnosis_scan_line);
        lv_anim_set_exec_cb(&anim, ui_diagnosis_scan_y_cb);
        lv_anim_set_values(&anim, 92, 392);
        lv_anim_set_time(&anim, 3200);
        lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_path_cb(&anim, lv_anim_path_ease_in_out);
        lv_anim_start(&anim);
    }

    if (ui->diagnosis_glow_bar != NULL)
    {
        lv_anim_del(ui->diagnosis_glow_bar, ui_diagnosis_opa_cb);

        lv_anim_init(&anim);
        lv_anim_set_var(&anim, ui->diagnosis_glow_bar);
        lv_anim_set_exec_cb(&anim, ui_diagnosis_opa_cb);
        lv_anim_set_values(&anim, LV_OPA_20, LV_OPA_60);
        lv_anim_set_time(&anim, 1400);
        lv_anim_set_playback_time(&anim, 1400);
        lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_path_cb(&anim, lv_anim_path_ease_in_out);
        lv_anim_start(&anim);
    }
}

static void ui_diagnosis_stop_bg_anim(ui_state_t *ui)
{
    if (ui == NULL)
    {
        return;
    }

    if (ui->diagnosis_scan_line != NULL)
    {
        ui_diagnosis_invalidate_with_margin(ui->diagnosis_scan_line, 8);
        lv_anim_del(ui->diagnosis_scan_line, ui_diagnosis_scan_y_cb);
    }

    if (ui->diagnosis_glow_bar != NULL)
    {
        lv_anim_del(ui->diagnosis_glow_bar, ui_diagnosis_opa_cb);
    }
}

static void ui_diagnosis_invalidate_with_margin(lv_obj_t *obj, lv_coord_t margin)
{
    lv_area_t area;

    if (obj == NULL)
    {
        return;
    }

    lv_obj_get_coords(obj, &area);
    area.x1 -= margin;
    area.y1 -= margin;
    area.x2 += margin;
    area.y2 += margin;
    lv_obj_invalidate_area(obj, &area);
}

static bool ui_diagnosis_cjk_get_glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                                           uint32_t letter, uint32_t letter_next)
{
    int8_t index;

    (void)font;
    (void)letter_next;

    if (dsc_out == NULL)
    {
        return false;
    }

    index = ui_diagnosis_cjk_find(letter);
    if (index < 0)
    {
        return false;
    }

    dsc_out->adv_w = UI_DIAG_CJK_GLYPH_W;
    dsc_out->box_w = UI_DIAG_CJK_GLYPH_W;
    dsc_out->box_h = UI_DIAG_CJK_GLYPH_H;
    dsc_out->ofs_x = 0;
    dsc_out->ofs_y = 0;
    dsc_out->bpp = 4;
    dsc_out->is_placeholder = 0;

    return true;
}

static const uint8_t *ui_diagnosis_cjk_get_bitmap(const lv_font_t *font, uint32_t letter)
{
    int8_t index;

    (void)font;

    index = ui_diagnosis_cjk_find(letter);
    if (index < 0)
    {
        return NULL;
    }

    if (ui_diagnosis_cjk_scaled_ready[(uint8_t)index] == 0U)
    {
        ui_diagnosis_cjk_scale_bitmap((uint8_t)index);
        ui_diagnosis_cjk_scaled_ready[(uint8_t)index] = 1U;
    }

    return ui_diagnosis_cjk_scaled_bitmap[(uint8_t)index];
}

static int8_t ui_diagnosis_cjk_find(uint32_t letter)
{
    uint8_t i;

    for (i = 0U; i < UI_DIAG_CJK_GLYPH_COUNT; i++)
    {
        if (ui_diagnosis_cjk_codepoints[i] == letter)
        {
            return (int8_t)i;
        }
    }

    return -1;
}

static const lv_font_t *ui_diagnosis_cjk_font(void)
{
    return &ui_diagnosis_cjk_font_dsc;
}

static void ui_diagnosis_cjk_scale_bitmap(uint8_t glyph_index)
{
    uint16_t x;
    uint16_t y;
    uint16_t src_x;
    uint16_t src_y;
    uint16_t src_ofs;
    uint16_t dst_ofs;
    uint8_t src_px;
    const uint8_t *src;
    uint8_t *dst;

    if (glyph_index >= UI_DIAG_CJK_GLYPH_COUNT)
    {
        return;
    }

    src = &ui_diagnosis_cjk_bitmap[(uint32_t)glyph_index * UI_DIAG_CJK_SOURCE_SIZE];
    dst = ui_diagnosis_cjk_scaled_bitmap[glyph_index];

    for (y = 0U; y < UI_DIAG_CJK_GLYPH_H; y++)
    {
        src_y = (uint16_t)((y * UI_DIAG_CJK_SOURCE_H) / UI_DIAG_CJK_GLYPH_H);

        for (x = 0U; x < UI_DIAG_CJK_GLYPH_W; x++)
        {
            src_x = (uint16_t)((x * UI_DIAG_CJK_SOURCE_W) / UI_DIAG_CJK_GLYPH_W);
            src_ofs = (uint16_t)(src_y * (UI_DIAG_CJK_SOURCE_W / 2U) + (src_x / 2U));
            dst_ofs = (uint16_t)(y * (UI_DIAG_CJK_GLYPH_W / 2U) + (x / 2U));

            if ((src_x & 0x01U) == 0U)
            {
                src_px = (uint8_t)((src[src_ofs] >> 4) & 0x0FU);
            }
            else
            {
                src_px = (uint8_t)(src[src_ofs] & 0x0FU);
            }

            if ((x & 0x01U) == 0U)
            {
                dst[dst_ofs] = (uint8_t)((dst[dst_ofs] & 0x0FU) | (src_px << 4));
            }
            else
            {
                dst[dst_ofs] = (uint8_t)((dst[dst_ofs] & 0xF0U) | src_px);
            }
        }
    }
}

static lv_obj_t *ui_diagnosis_create_bg_line(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                                             lv_coord_t w, lv_coord_t h, uint32_t color, lv_opa_t opa)
{
    lv_obj_t *line = lv_obj_create(parent);

    lv_obj_set_pos(line, x, y);
    lv_obj_set_size(line, w, h);
    lv_obj_clear_flag(line, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(line, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(line, 2, LV_PART_MAIN);
    lv_obj_set_style_border_width(line, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(line, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(line, opa, LV_PART_MAIN);

    return line;
}
