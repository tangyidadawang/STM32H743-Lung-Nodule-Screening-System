#include "ui_common.h"

#include "app_runtime.h"
#include "tactile_sensor.h"
#include "ui_font_settings_28.h"

LV_FONT_DECLARE(lv_font_montserrat_22);
LV_FONT_DECLARE(ui_font_16);

#define UI_SETTINGS_SENSOR_FPS_MIN  1U
#define UI_SETTINGS_SENSOR_FPS_MAX  TACTILE_SENSOR_UART_FRAME_RATE_HZ
#define UI_SETTINGS_CJK_GLYPH_COUNT 12U
#define UI_SETTINGS_CJK_SOURCE_W    20U
#define UI_SETTINGS_CJK_SOURCE_H    20U
#define UI_SETTINGS_CJK_SOURCE_SIZE 200U
#define UI_SETTINGS_CJK_GLYPH_W     28U
#define UI_SETTINGS_CJK_GLYPH_H     28U
#define UI_SETTINGS_CJK_GLYPH_SIZE  392U
#define UI_SETTINGS_CJK_STATUS_W    24U
#define UI_SETTINGS_CJK_STATUS_H    24U
#define UI_SETTINGS_CJK_STATUS_SIZE 288U

static void ui_settings_close_event_cb(lv_event_t *e);
static void ui_settings_timer_cb(lv_timer_t *timer);
static void ui_settings_scan_y_cb(void *obj, int32_t value);
static void ui_settings_opa_cb(void *obj, int32_t value);
static void ui_settings_start_bg_anim(ui_state_t *ui);
static void ui_settings_stop_bg_anim(ui_state_t *ui);
static void ui_settings_volume_slider_event_cb(lv_event_t *e);
static void ui_settings_volume_minus_event_cb(lv_event_t *e);
static void ui_settings_volume_plus_event_cb(lv_event_t *e);
static void ui_settings_sensor_slider_event_cb(lv_event_t *e);
static void ui_settings_sensor_minus_event_cb(lv_event_t *e);
static void ui_settings_sensor_plus_event_cb(lv_event_t *e);
static void ui_settings_brightness_slider_event_cb(lv_event_t *e);
static void ui_settings_brightness_minus_event_cb(lv_event_t *e);
static void ui_settings_brightness_plus_event_cb(lv_event_t *e);
static void ui_settings_bluetooth_switch_event_cb(lv_event_t *e);
static void ui_settings_bt_connect_btn_event_cb(lv_event_t *e);
static void ui_settings_bt_page_close_event_cb(lv_event_t *e);
static void ui_settings_create_connect_pages(ui_state_t *ui);
static void ui_settings_update_volume(ui_state_t *ui, uint8_t volume, uint8_t sync_slider);
static void ui_settings_update_sensor_fps(ui_state_t *ui, uint8_t fps, uint8_t sync_slider);
static void ui_settings_update_brightness(ui_state_t *ui, uint8_t percent, uint8_t sync_slider);
static void ui_settings_update_connection_status(ui_state_t *ui);
static void ui_settings_update_bt_log(ui_state_t *ui);
static void ui_settings_update_page_background(lv_obj_t *scr, lv_obj_t **scan_line, lv_obj_t **glow_bar);
static void ui_settings_start_line_anim(lv_obj_t *scan_line, lv_obj_t *glow_bar, lv_coord_t from_y, lv_coord_t to_y);
static void ui_settings_stop_line_anim(lv_obj_t *scan_line, lv_obj_t *glow_bar);
static void ui_settings_invalidate_with_margin(lv_obj_t *obj, lv_coord_t margin);
static lv_obj_t *ui_settings_create_bg_line(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                                            lv_coord_t w, lv_coord_t h, uint32_t color, lv_opa_t opa);
static bool ui_settings_cjk_get_glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                                          uint32_t letter, uint32_t letter_next);
static const uint8_t *ui_settings_cjk_get_bitmap(const lv_font_t *font, uint32_t letter);
static bool ui_settings_cjk_status_get_glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                                                 uint32_t letter, uint32_t letter_next);
static const uint8_t *ui_settings_cjk_status_get_bitmap(const lv_font_t *font, uint32_t letter);
static int8_t ui_settings_cjk_find(uint32_t letter);
static const lv_font_t *ui_settings_cjk_font(void);
static const lv_font_t *ui_settings_cjk_status_font(void);
static void ui_settings_cjk_scale_bitmap(uint8_t glyph_index);
static void ui_settings_cjk_status_scale_bitmap(uint8_t glyph_index);

static const uint32_t ui_settings_cjk_codepoints[UI_SETTINGS_CJK_GLYPH_COUNT] = {
    0x84DDU, 0x7259U, 0x8FDEU, 0x63A5U,
    0x7F51U, 0x7EDCU, 0x8BBEU, 0x7F6EU,
    0x5DF2U, 0x672AU, 0xFF08U, 0xFF09U
};

static const uint8_t ui_settings_cjk_bitmap[] = {
    /* U+84DD */
    0x00, 0x00, 0x00, 0x36, 0x00, 0x02, 0x73, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x8E, 0x00, 0x03, 0xF4, 0x00, 0x00, 0x00,
    0x0A, 0xA9, 0x99, 0xCF, 0x99, 0x9B, 0xFB, 0x99, 0x9A, 0xA1,
    0x0B, 0xAA, 0xAA, 0xDF, 0xAA, 0xAB, 0xFB, 0xAA, 0xAB, 0xC1,
    0x00, 0x00, 0x00, 0x8F, 0x00, 0x03, 0xF4, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x13, 0x00, 0x03, 0x50, 0x00, 0x00, 0x00,
    0x00, 0x0B, 0x50, 0x5F, 0x40, 0x09, 0xF5, 0x00, 0x00, 0x00,
    0x00, 0x0F, 0x70, 0x4F, 0x30, 0x1F, 0xF8, 0x88, 0x89, 0x40,
    0x00, 0x0F, 0x70, 0x4F, 0x30, 0x8F, 0xBB, 0xBB, 0xBC, 0x60,
    0x00, 0x0F, 0x70, 0x4F, 0x32, 0xFA, 0x07, 0xB0, 0x00, 0x00,
    0x00, 0x0F, 0x70, 0x4F, 0x3D, 0xF1, 0x05, 0xF8, 0x00, 0x00,
    0x00, 0x0D, 0x60, 0x5F, 0x43, 0x40, 0x00, 0x9D, 0x00, 0x00,
    0x00, 0x03, 0x33, 0x33, 0x33, 0x33, 0x33, 0x43, 0x30, 0x00,
    0x00, 0x0D, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xE0, 0x00,
    0x00, 0x0D, 0xB0, 0x0A, 0xC0, 0x0C, 0xA0, 0x09, 0xE0, 0x00,
    0x00, 0x0C, 0xB0, 0x0A, 0xC0, 0x0C, 0xA0, 0x09, 0xE0, 0x00,
    0x00, 0x0C, 0xB0, 0x0A, 0xC0, 0x0C, 0xA0, 0x09, 0xE0, 0x00,
    0x2B, 0xBE, 0xEB, 0xBE, 0xEB, 0xBE, 0xEB, 0xBE, 0xFB, 0xB3,
    0x2A, 0x99, 0x99, 0x99, 0x99, 0x99, 0x99, 0x99, 0x99, 0x93,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+7259 */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x14, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x40, 0x00,
    0x00, 0x5F, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xF3, 0x00,
    0x00, 0x01, 0x11, 0x11, 0x11, 0x12, 0xF8, 0x11, 0x20, 0x00,
    0x00, 0x00, 0x0B, 0x80, 0x00, 0x00, 0xF8, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x3F, 0xA0, 0x00, 0x00, 0xF8, 0x00, 0x00, 0x00,
    0x00, 0x00, 0xBE, 0x10, 0x00, 0x00, 0xF8, 0x00, 0x00, 0x00,
    0x00, 0x06, 0xF6, 0x00, 0x00, 0x00, 0xF8, 0x00, 0x00, 0x00,
    0x00, 0x0F, 0xFE, 0xEE, 0xEE, 0xEE, 0xFF, 0xEE, 0xEE, 0xC0,
    0x00, 0x07, 0x86, 0x55, 0x56, 0xFD, 0xFA, 0x55, 0x55, 0x50,
    0x00, 0x00, 0x00, 0x00, 0x08, 0xF4, 0xF8, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x3F, 0xA0, 0xF8, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x02, 0xED, 0x10, 0xF8, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x3E, 0xE2, 0x00, 0xF8, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x06, 0xFE, 0x20, 0x00, 0xF8, 0x00, 0x00, 0x00,
    0x00, 0x03, 0xCF, 0xB1, 0x00, 0x00, 0xF8, 0x00, 0x00, 0x00,
    0x04, 0xBF, 0xF6, 0x00, 0x00, 0x02, 0xF8, 0x00, 0x00, 0x00,
    0x02, 0xE9, 0x10, 0x00, 0x03, 0xDF, 0xF5, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0xCA, 0x60, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+8FDE */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x21, 0x00, 0x00, 0x00, 0x5F, 0x40, 0x00, 0x00, 0x00,
    0x01, 0xFB, 0x00, 0x00, 0x00, 0xBE, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x7F, 0x60, 0x89, 0x99, 0xFD, 0x99, 0x99, 0x9A, 0x20,
    0x00, 0x0C, 0xF1, 0x9A, 0xAE, 0xEA, 0xAA, 0xAA, 0xAB, 0x30,
    0x00, 0x03, 0xC3, 0x00, 0x2F, 0x60, 0x95, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0xBC, 0x00, 0xE8, 0x00, 0x00, 0x00,
    0x02, 0x22, 0x20, 0x09, 0xF5, 0x22, 0xE9, 0x22, 0x21, 0x00,
    0x0C, 0xFF, 0xF0, 0x0E, 0xFF, 0xFF, 0xFF, 0xFF, 0xFA, 0x00,
    0x02, 0x29, 0xF0, 0x03, 0x21, 0x11, 0xE9, 0x12, 0x22, 0x00,
    0x00, 0x09, 0xF0, 0x00, 0x00, 0x00, 0xE8, 0x00, 0x00, 0x00,
    0x00, 0x09, 0xF0, 0x45, 0x55, 0x55, 0xEA, 0x55, 0x55, 0x30,
    0x00, 0x09, 0xF0, 0xDF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x90,
    0x00, 0x09, 0xF0, 0x00, 0x00, 0x00, 0xE8, 0x00, 0x00, 0x00,
    0x00, 0x09, 0xF0, 0x00, 0x00, 0x00, 0xE8, 0x00, 0x00, 0x00,
    0x00, 0x0B, 0xF6, 0x00, 0x00, 0x00, 0xE8, 0x00, 0x00, 0x00,
    0x01, 0xCF, 0xCF, 0xC6, 0x20, 0x00, 0xB7, 0x00, 0x00, 0x00,
    0x0D, 0xF4, 0x02, 0xAF, 0xFE, 0xDC, 0xCC, 0xCC, 0xDE, 0xE1,
    0x02, 0x40, 0x00, 0x00, 0x46, 0x89, 0xAB, 0xBB, 0xBB, 0x80,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+63A5 */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x43, 0x00, 0x00, 0x00,
    0x00, 0x06, 0xF2, 0x00, 0x00, 0x00, 0xFB, 0x00, 0x00, 0x00,
    0x00, 0x05, 0xF1, 0x01, 0x54, 0x44, 0xDF, 0x44, 0x45, 0x30,
    0x00, 0x05, 0xF1, 0x03, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x90,
    0x07, 0x68, 0xF6, 0x60, 0x00, 0x20, 0x00, 0x28, 0x10, 0x00,
    0x1F, 0xFF, 0xFF, 0xF0, 0x06, 0xF3, 0x00, 0x6F, 0x60, 0x00,
    0x00, 0x05, 0xF1, 0x00, 0x01, 0xFC, 0x00, 0xAE, 0x00, 0x00,
    0x00, 0x05, 0xF1, 0x01, 0x43, 0x96, 0x33, 0xFA, 0x34, 0x30,
    0x00, 0x05, 0xF1, 0x05, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x90,
    0x00, 0x05, 0xF9, 0xD0, 0x10, 0x08, 0x60, 0x00, 0x00, 0x00,
    0x01, 0x5C, 0xFE, 0x70, 0x00, 0x0F, 0xC0, 0x00, 0x00, 0x00,
    0x1F, 0xFE, 0xF1, 0x0D, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xF3,
    0x08, 0x45, 0xF1, 0x04, 0x55, 0xFC, 0x55, 0x8F, 0x65, 0x51,
    0x00, 0x05, 0xF1, 0x00, 0x06, 0xF2, 0x00, 0xBC, 0x00, 0x00,
    0x00, 0x05, 0xF1, 0x00, 0x0A, 0xFE, 0x75, 0xF4, 0x00, 0x00,
    0x00, 0x05, 0xF1, 0x00, 0x00, 0x29, 0xFF, 0xE2, 0x00, 0x00,
    0x00, 0x06, 0xF1, 0x00, 0x00, 0x3A, 0xFB, 0xEF, 0xA2, 0x00,
    0x05, 0xDF, 0xE0, 0x07, 0xAD, 0xFD, 0x50, 0x08, 0xFF, 0x80,
    0x01, 0xEB, 0x30, 0x08, 0xD9, 0x40, 0x00, 0x00, 0x2B, 0x20,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+7F51 */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x01, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x10,
    0x03, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x40,
    0x02, 0xF7, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x5F, 0x30,
    0x02, 0xF7, 0x00, 0x00, 0x55, 0x00, 0x00, 0x61, 0x5F, 0x30,
    0x02, 0xF7, 0x78, 0x00, 0xBF, 0x10, 0x00, 0xFB, 0x5F, 0x30,
    0x02, 0xF7, 0x8F, 0x20, 0xF9, 0x8B, 0x04, 0xF5, 0x5F, 0x30,
    0x02, 0xF7, 0x0D, 0xB3, 0xF3, 0x7F, 0x49, 0xE0, 0x5F, 0x30,
    0x02, 0xF7, 0x04, 0xFD, 0xD0, 0x0C, 0xDD, 0x90, 0x5F, 0x30,
    0x02, 0xF7, 0x00, 0xAF, 0x80, 0x04, 0xFF, 0x30, 0x5F, 0x30,
    0x02, 0xF7, 0x00, 0x7F, 0x80, 0x00, 0xDF, 0x00, 0x5F, 0x30,
    0x02, 0xF7, 0x00, 0xEF, 0xF2, 0x04, 0xFF, 0x70, 0x5F, 0x30,
    0x02, 0xF7, 0x07, 0xF3, 0xFB, 0x0D, 0xDB, 0xF1, 0x5F, 0x30,
    0x02, 0xF7, 0x2F, 0x90, 0x75, 0x9F, 0x43, 0xF9, 0x5F, 0x30,
    0x02, 0xF7, 0xCE, 0x10, 0x07, 0xF9, 0x00, 0xA7, 0x5F, 0x30,
    0x02, 0xF8, 0xA5, 0x00, 0x06, 0xC0, 0x00, 0x00, 0x5F, 0x30,
    0x02, 0xF7, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7F, 0x30,
    0x02, 0xF7, 0x00, 0x00, 0x00, 0x00, 0x00, 0x8D, 0xFF, 0x10,
    0x03, 0xE6, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3C, 0x95, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+7EDC */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x01, 0x50, 0x00, 0x00, 0x6F, 0x50, 0x00, 0x00, 0x00,
    0x00, 0x05, 0xF7, 0x00, 0x00, 0xBE, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x0B, 0xE0, 0x00, 0x02, 0xFF, 0xEE, 0xEE, 0xEA, 0x00,
    0x00, 0x2F, 0x60, 0x20, 0x09, 0xFB, 0x55, 0x5B, 0xF3, 0x00,
    0x00, 0x9D, 0x01, 0xF7, 0x2F, 0xEE, 0x00, 0x1F, 0xB0, 0x00,
    0x03, 0xF5, 0x08, 0xF3, 0xCD, 0x2F, 0x80, 0xAF, 0x20, 0x00,
    0x2E, 0xF8, 0x8F, 0x93, 0xD3, 0x09, 0xF9, 0xF5, 0x00, 0x00,
    0x0E, 0xCA, 0xDF, 0x10, 0x00, 0x01, 0xFF, 0xA0, 0x00, 0x00,
    0x00, 0x01, 0xF7, 0x00, 0x00, 0x5D, 0xFD, 0xFA, 0x30, 0x00,
    0x00, 0x0A, 0xD0, 0x03, 0x8E, 0xFB, 0x20, 0x6E, 0xFE, 0xA2,
    0x00, 0x5F, 0x40, 0x36, 0xFE, 0x85, 0x55, 0x55, 0xBE, 0xE0,
    0x05, 0xFF, 0xEF, 0xF2, 0x28, 0xFF, 0xFF, 0xFF, 0xF2, 0x10,
    0x04, 0xFC, 0x96, 0x40, 0x07, 0xF0, 0x00, 0x06, 0xF0, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x07, 0xF0, 0x00, 0x06, 0xF0, 0x00,
    0x00, 0x01, 0x59, 0xE7, 0x07, 0xF0, 0x00, 0x06, 0xF0, 0x00,
    0x06, 0xDF, 0xFC, 0x72, 0x07, 0xFB, 0xBB, 0xBD, 0xF0, 0x00,
    0x03, 0xE8, 0x20, 0x00, 0x07, 0xF8, 0x88, 0x8B, 0xF0, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x08, 0xF0, 0x00, 0x06, 0xF1, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x01, 0x20, 0x00, 0x00, 0x00, 0x00,
    /* U+8BBE */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x6D, 0x10, 0x00, 0x16, 0x66, 0x66, 0x61, 0x00, 0x00,
    0x00, 0x3F, 0xD1, 0x00, 0x4F, 0xED, 0xDE, 0xF4, 0x00, 0x00,
    0x00, 0x04, 0xFC, 0x00, 0x4F, 0x30, 0x05, 0xF3, 0x00, 0x00,
    0x00, 0x00, 0x7A, 0x00, 0x6F, 0x10, 0x05, 0xF3, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0xAE, 0x00, 0x05, 0xF3, 0x00, 0x00,
    0x02, 0x11, 0x10, 0x03, 0xF9, 0x00, 0x05, 0xF7, 0x12, 0x20,
    0x2F, 0xFF, 0xF2, 0x3E, 0xE1, 0x00, 0x03, 0xFF, 0xFF, 0x90,
    0x04, 0x48, 0xF1, 0x19, 0x20, 0x00, 0x00, 0x35, 0x55, 0x30,
    0x00, 0x06, 0xF1, 0x0C, 0xDD, 0xDD, 0xDD, 0xDD, 0xA0, 0x00,
    0x00, 0x06, 0xF1, 0x06, 0xBF, 0x77, 0x77, 0xAF, 0x70, 0x00,
    0x00, 0x06, 0xF1, 0x00, 0x3F, 0x40, 0x00, 0xBF, 0x10, 0x00,
    0x00, 0x06, 0xF1, 0x00, 0x0C, 0xB0, 0x03, 0xF8, 0x00, 0x00,
    0x00, 0x06, 0xF1, 0xA1, 0x04, 0xF6, 0x0D, 0xE0, 0x00, 0x00,
    0x00, 0x06, 0xFA, 0xF6, 0x00, 0xAF, 0xCF, 0x40, 0x00, 0x00,
    0x00, 0x07, 0xFF, 0x90, 0x00, 0x2F, 0xFB, 0x00, 0x00, 0x00,
    0x00, 0x0C, 0xF9, 0x00, 0x06, 0xEE, 0xBF, 0xC6, 0x10, 0x00,
    0x00, 0x07, 0xB0, 0x48, 0xEF, 0x81, 0x03, 0xBF, 0xFD, 0xB0,
    0x00, 0x00, 0x00, 0xBD, 0x81, 0x00, 0x00, 0x02, 0x7C, 0x70,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+7F6E */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x17, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x73, 0x00,
    0x00, 0x2F, 0xB8, 0x8D, 0xB8, 0x8B, 0xE8, 0x89, 0xF6, 0x00,
    0x00, 0x1F, 0x60, 0x0A, 0x70, 0x07, 0xD0, 0x02, 0xF5, 0x00,
    0x00, 0x2F, 0xED, 0xDE, 0xED, 0xDE, 0xFD, 0xDD, 0xF6, 0x00,
    0x00, 0x03, 0x33, 0x33, 0x38, 0xA4, 0x33, 0x33, 0x31, 0x00,
    0x00, 0x76, 0x66, 0x66, 0x6C, 0xF6, 0x66, 0x66, 0x65, 0x00,
    0x00, 0xDD, 0xCC, 0xCC, 0xCF, 0xEC, 0xCC, 0xCC, 0xD9, 0x00,
    0x00, 0x00, 0x12, 0x22, 0x2F, 0x92, 0x22, 0x21, 0x00, 0x00,
    0x00, 0x00, 0x8F, 0xFF, 0xFF, 0xFF, 0xFF, 0xF9, 0x00, 0x00,
    0x00, 0x00, 0x7C, 0x00, 0x00, 0x00, 0x00, 0xB9, 0x00, 0x00,
    0x00, 0x00, 0x7F, 0xFF, 0xFF, 0xFF, 0xFF, 0xF8, 0x00, 0x00,
    0x00, 0x00, 0x7C, 0x11, 0x11, 0x11, 0x11, 0xB8, 0x00, 0x00,
    0x00, 0x00, 0x7F, 0xEE, 0xEE, 0xEE, 0xEE, 0xF8, 0x00, 0x00,
    0x00, 0x00, 0x7D, 0x44, 0x44, 0x44, 0x44, 0xC8, 0x00, 0x00,
    0x00, 0x00, 0x7F, 0xFF, 0xFF, 0xFF, 0xFF, 0xF8, 0x00, 0x00,
    0x00, 0x00, 0x7C, 0x22, 0x22, 0x22, 0x22, 0xB8, 0x00, 0x00,
    0x0A, 0xED, 0xEF, 0xDD, 0xDD, 0xDD, 0xDD, 0xFE, 0xDD, 0xB0,
    0x02, 0x33, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x33, 0x30,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+5DF2 */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x11, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFA, 0x00, 0x00,
    0x00, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0xF9, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF9, 0x00, 0x00,
    0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF9, 0x00, 0x00,
    0x00, 0x6F, 0x50, 0x00, 0x00, 0x00, 0x00, 0xF9, 0x00, 0x00,
    0x00, 0x5F, 0x50, 0x00, 0x00, 0x00, 0x00, 0xF9, 0x00, 0x00,
    0x00, 0x5F, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xF9, 0x00, 0x00,
    0x00, 0x5F, 0x64, 0x44, 0x44, 0x44, 0x44, 0xFA, 0x00, 0x00,
    0x00, 0x5F, 0x30, 0x00, 0x00, 0x00, 0x00, 0x53, 0x00, 0x00,
    0x00, 0x5F, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x5F, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x5F, 0x30, 0x00, 0x00, 0x00, 0x00, 0x02, 0xB3, 0x00,
    0x00, 0x5F, 0x40, 0x00, 0x00, 0x00, 0x00, 0x05, 0xF9, 0x00,
    0x00, 0x4F, 0xA2, 0x11, 0x11, 0x11, 0x11, 0x2C, 0xF4, 0x00,
    0x00, 0x0D, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xB0, 0x00,
    0x00, 0x00, 0x45, 0x55, 0x55, 0x55, 0x55, 0x54, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+672A */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x48, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x7F, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x7F, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x25, 0x55, 0x55, 0xAF, 0x55, 0x55, 0x55, 0x00, 0x00,
    0x00, 0x6E, 0xDD, 0xDD, 0xEF, 0xDD, 0xDD, 0xEE, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x7F, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x7F, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x03, 0x22, 0x22, 0x22, 0x8F, 0x22, 0x22, 0x23, 0x31, 0x00,
    0x0E, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xF7, 0x00,
    0x01, 0x00, 0x00, 0x1E, 0xFF, 0xF4, 0x00, 0x00, 0x10, 0x00,
    0x00, 0x00, 0x00, 0xBE, 0x8F, 0xAE, 0x10, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x08, 0xF4, 0x7F, 0x1E, 0xD1, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x9F, 0x80, 0x7F, 0x04, 0xFC, 0x10, 0x00, 0x00,
    0x00, 0x0A, 0xF9, 0x00, 0x7F, 0x00, 0x5F, 0xE6, 0x00, 0x00,
    0x04, 0xDF, 0x80, 0x00, 0x7F, 0x00, 0x04, 0xEF, 0xE8, 0x00,
    0x1C, 0xF5, 0x00, 0x00, 0x7F, 0x00, 0x00, 0x19, 0xF7, 0x00,
    0x01, 0x20, 0x00, 0x00, 0x8F, 0x00, 0x00, 0x00, 0x10, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x6B, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+FF08 */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09, 0x90, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xAE, 0x30, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0xE2, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x2F, 0x30, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xAA, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF3, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0xF0, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0xD0, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0xE0, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0xF0, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF5, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x9C, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x2F, 0x70, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0xF5, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x8F, 0x60, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x40, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* U+FF09 */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x8A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x2D, 0xB0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x01, 0xD8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x2F, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x08, 0xB0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x02, 0xF1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xE5, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xC6, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xD6, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xF4, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x04, 0xF1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x0B, 0xA0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x6F, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x04, 0xF7, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x5F, 0x90, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x37, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const lv_font_t ui_settings_cjk_font_dsc = {
    .get_glyph_dsc = ui_settings_cjk_get_glyph_dsc,
    .get_glyph_bitmap = ui_settings_cjk_get_bitmap,
    .line_height = 32,
    .base_line = 4,
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = -1,
    .underline_thickness = 1,
    .dsc = NULL,
    .fallback = &ui_font_16
};

static const lv_font_t ui_settings_cjk_status_font_dsc = {
    .get_glyph_dsc = ui_settings_cjk_status_get_glyph_dsc,
    .get_glyph_bitmap = ui_settings_cjk_status_get_bitmap,
    .line_height = 28,
    .base_line = 3,
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = -1,
    .underline_thickness = 1,
    .dsc = NULL,
    .fallback = &ui_font_16
};

static uint8_t ui_settings_cjk_scaled_bitmap[UI_SETTINGS_CJK_GLYPH_COUNT][UI_SETTINGS_CJK_GLYPH_SIZE];
static uint8_t ui_settings_cjk_scaled_ready[UI_SETTINGS_CJK_GLYPH_COUNT];
static uint8_t ui_settings_cjk_status_scaled_bitmap[UI_SETTINGS_CJK_GLYPH_COUNT][UI_SETTINGS_CJK_STATUS_SIZE];
static uint8_t ui_settings_cjk_status_scaled_ready[UI_SETTINGS_CJK_GLYPH_COUNT];

void ui_settings_create(ui_state_t *ui)
{
    lv_obj_t *scr;
    lv_obj_t *content_area;
    uint8_t i;

    scr = ui->scr_settings;
    ui_common_apply_screen_style(scr);

    for (i = 0U; i < 8U; i++)
    {
        ui_settings_create_bg_line(scr, 24, (lv_coord_t)(76 + i * 42), 752, 1, 0x2563EB, LV_OPA_20);
    }

    for (i = 0U; i < 9U; i++)
    {
        ui_settings_create_bg_line(scr, (lv_coord_t)(48 + i * 88), 64, 1, 350, 0x14B8A6, LV_OPA_10);
    }

    ui_settings_create_bg_line(scr, 38, 72, 180, 4, 0x7DD3FC, LV_OPA_40);
    ui_settings_create_bg_line(scr, 582, 72, 180, 4, 0xF59E0B, LV_OPA_40);
    ui_settings_create_bg_line(scr, 38, 392, 210, 4, 0x22C55E, LV_OPA_30);
    ui_settings_create_bg_line(scr, 552, 392, 210, 4, 0xE11D48, LV_OPA_30);

    ui->settings_scan_line = ui_settings_create_bg_line(scr, 20, 92, 760, 2, 0x7DD3FC, LV_OPA_40);
    ui->settings_glow_bar = ui_settings_create_bg_line(scr, 250, 68, 300, 4, 0x14B8A6, LV_OPA_50);

    ui_common_create_title_bar(scr, "\xE7\xB3\xBB\xE7\xBB\x9F\xE8\xAE\xBE\xE7\xBD\xAE", ui_settings_close_event_cb);

    content_area = ui_common_create_panel(scr, 40, 90, 720, 330);
    ui->settings_content_area = content_area;
    lv_obj_add_flag(content_area, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(content_area, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_clear_flag(content_area, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    lv_obj_set_style_bg_color(content_area, lv_color_hex(0x141F2B), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(content_area, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_border_color(content_area, lv_color_hex(0x14B8A6), LV_PART_MAIN);
    lv_obj_set_style_pad_left(content_area, 22, LV_PART_MAIN);
    lv_obj_set_style_pad_right(content_area, 22, LV_PART_MAIN);
    lv_obj_set_style_pad_top(content_area, 18, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(content_area, 18, LV_PART_MAIN);
    lv_obj_set_scroll_dir(content_area, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(content_area, LV_SCROLLBAR_MODE_ON);
    lv_obj_set_style_width(content_area, 8, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(content_area, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(content_area, lv_color_hex(0x64748B), LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(content_area, 6, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(content_area, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_top(content_area, 6, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_bottom(content_area, 6, LV_PART_SCROLLBAR);
    lv_obj_set_style_anim_time(content_area, 90, LV_PART_MAIN);

    ui->settings_volume_caption = lv_label_create(content_area);
    lv_label_set_text(ui->settings_volume_caption, "\xE9\x9F\xB3\xE9\x87\x8F\xE8\xAE\xBE\xE7\xBD\xAE");
    lv_obj_set_style_text_color(ui->settings_volume_caption, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->settings_volume_caption, &ui_font_settings_28, LV_PART_MAIN);
    lv_obj_set_style_text_align(ui->settings_volume_caption, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_letter_space(ui->settings_volume_caption, 2, LV_PART_MAIN);
    lv_label_set_long_mode(ui->settings_volume_caption, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(ui->settings_volume_caption, 420);
    lv_obj_set_pos(ui->settings_volume_caption, 122, 8);

    ui->settings_volume_value_label = lv_label_create(content_area);
    lv_label_set_text(ui->settings_volume_value_label, "44%");
    lv_obj_set_style_text_color(ui->settings_volume_value_label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->settings_volume_value_label, &lv_font_montserrat_22, LV_PART_MAIN);
    lv_obj_set_style_text_align(ui->settings_volume_value_label, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_width(ui->settings_volume_value_label, 92);
    lv_obj_set_pos(ui->settings_volume_value_label, 560, 8);

    ui->settings_volume_minus_btn = lv_btn_create(content_area);
    lv_obj_set_size(ui->settings_volume_minus_btn, 54, 42);
    lv_obj_set_pos(ui->settings_volume_minus_btn, 6, 65);
    lv_obj_set_style_radius(ui->settings_volume_minus_btn, 8, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->settings_volume_minus_btn, lv_color_hex(0x223246), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(ui->settings_volume_minus_btn, lv_color_hex(0x31465D), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(ui->settings_volume_minus_btn, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui->settings_volume_minus_btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->settings_volume_minus_btn, lv_color_hex(0x7DD3FC), LV_PART_MAIN);
    lv_obj_add_event_cb(ui->settings_volume_minus_btn, ui_settings_volume_minus_event_cb, LV_EVENT_CLICKED, ui);
    {
        lv_obj_t *label = lv_label_create(ui->settings_volume_minus_btn);
        lv_label_set_text(label, "-");
        lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_text_font(label, ui_font_title(), LV_PART_MAIN);
        lv_obj_center(label);
    }

    ui->settings_volume_plus_btn = lv_btn_create(content_area);
    lv_obj_set_size(ui->settings_volume_plus_btn, 54, 42);
    lv_obj_set_pos(ui->settings_volume_plus_btn, 600, 65);
    lv_obj_set_style_radius(ui->settings_volume_plus_btn, 8, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->settings_volume_plus_btn, lv_color_hex(0x223246), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(ui->settings_volume_plus_btn, lv_color_hex(0x31465D), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(ui->settings_volume_plus_btn, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui->settings_volume_plus_btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->settings_volume_plus_btn, lv_color_hex(0x7DD3FC), LV_PART_MAIN);
    lv_obj_add_event_cb(ui->settings_volume_plus_btn, ui_settings_volume_plus_event_cb, LV_EVENT_CLICKED, ui);
    {
        lv_obj_t *label = lv_label_create(ui->settings_volume_plus_btn);
        lv_label_set_text(label, "+");
        lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_text_font(label, ui_font_title(), LV_PART_MAIN);
        lv_obj_center(label);
    }

    ui->settings_volume_slider = lv_slider_create(content_area);
    lv_obj_set_size(ui->settings_volume_slider, 500, 18);
    lv_obj_set_pos(ui->settings_volume_slider, 76, 78);
    lv_slider_set_range(ui->settings_volume_slider, 0, 100);
    lv_obj_add_event_cb(ui->settings_volume_slider, ui_settings_volume_slider_event_cb, LV_EVENT_VALUE_CHANGED, ui);
    lv_obj_set_style_bg_color(ui->settings_volume_slider, lv_color_hex(0x0B1220), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui->settings_volume_slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->settings_volume_slider, lv_color_hex(UI_COLOR_PRIMARY), LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_color(ui->settings_volume_slider, lv_color_hex(UI_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_dir(ui->settings_volume_slider, LV_GRAD_DIR_HOR, LV_PART_INDICATOR);
    lv_obj_set_style_radius(ui->settings_volume_slider, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_radius(ui->settings_volume_slider, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_border_width(ui->settings_volume_slider, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->settings_volume_slider, lv_color_hex(0x31465D), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->settings_volume_slider, lv_color_hex(0xF8FAFC), LV_PART_KNOB);
    lv_obj_set_style_border_width(ui->settings_volume_slider, 2, LV_PART_KNOB);
    lv_obj_set_style_border_color(ui->settings_volume_slider, lv_color_hex(0x14B8A6), LV_PART_KNOB);
    lv_obj_set_style_pad_all(ui->settings_volume_slider, 4, LV_PART_KNOB);

    ui->settings_sensor_caption = lv_label_create(content_area);
    lv_label_set_text(ui->settings_sensor_caption, "\xE4\xBC\xA0\xE6\x84\x9F\xE5\x99\xA8" "FPS");
    lv_obj_set_style_text_color(ui->settings_sensor_caption, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->settings_sensor_caption, &ui_font_settings_28, LV_PART_MAIN);
    lv_obj_set_style_text_align(ui->settings_sensor_caption, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_letter_space(ui->settings_sensor_caption, 2, LV_PART_MAIN);
    lv_label_set_long_mode(ui->settings_sensor_caption, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(ui->settings_sensor_caption, 420);
    lv_obj_set_pos(ui->settings_sensor_caption, 122, 146);

    ui->settings_sensor_value_label = lv_label_create(content_area);
    lv_label_set_text(ui->settings_sensor_value_label, "10 FPS");
    lv_obj_set_style_text_color(ui->settings_sensor_value_label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->settings_sensor_value_label, &lv_font_montserrat_22, LV_PART_MAIN);
    lv_obj_set_style_text_align(ui->settings_sensor_value_label, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_width(ui->settings_sensor_value_label, 116);
    lv_obj_set_pos(ui->settings_sensor_value_label, 536, 146);

    ui->settings_sensor_minus_btn = lv_btn_create(content_area);
    lv_obj_set_size(ui->settings_sensor_minus_btn, 54, 42);
    lv_obj_set_pos(ui->settings_sensor_minus_btn, 6, 203);
    lv_obj_set_style_radius(ui->settings_sensor_minus_btn, 8, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->settings_sensor_minus_btn, lv_color_hex(0x223246), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(ui->settings_sensor_minus_btn, lv_color_hex(0x31465D), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(ui->settings_sensor_minus_btn, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui->settings_sensor_minus_btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->settings_sensor_minus_btn, lv_color_hex(0x7DD3FC), LV_PART_MAIN);
    lv_obj_add_event_cb(ui->settings_sensor_minus_btn, ui_settings_sensor_minus_event_cb, LV_EVENT_CLICKED, ui);
    {
        lv_obj_t *label = lv_label_create(ui->settings_sensor_minus_btn);
        lv_label_set_text(label, "-");
        lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_text_font(label, ui_font_title(), LV_PART_MAIN);
        lv_obj_center(label);
    }

    ui->settings_sensor_plus_btn = lv_btn_create(content_area);
    lv_obj_set_size(ui->settings_sensor_plus_btn, 54, 42);
    lv_obj_set_pos(ui->settings_sensor_plus_btn, 600, 203);
    lv_obj_set_style_radius(ui->settings_sensor_plus_btn, 8, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->settings_sensor_plus_btn, lv_color_hex(0x223246), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(ui->settings_sensor_plus_btn, lv_color_hex(0x31465D), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(ui->settings_sensor_plus_btn, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui->settings_sensor_plus_btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->settings_sensor_plus_btn, lv_color_hex(0x7DD3FC), LV_PART_MAIN);
    lv_obj_add_event_cb(ui->settings_sensor_plus_btn, ui_settings_sensor_plus_event_cb, LV_EVENT_CLICKED, ui);
    {
        lv_obj_t *label = lv_label_create(ui->settings_sensor_plus_btn);
        lv_label_set_text(label, "+");
        lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_text_font(label, ui_font_title(), LV_PART_MAIN);
        lv_obj_center(label);
    }

    ui->settings_sensor_slider = lv_slider_create(content_area);
    lv_obj_set_size(ui->settings_sensor_slider, 500, 18);
    lv_obj_set_pos(ui->settings_sensor_slider, 76, 216);
    lv_slider_set_range(ui->settings_sensor_slider, UI_SETTINGS_SENSOR_FPS_MIN, UI_SETTINGS_SENSOR_FPS_MAX);
    lv_obj_add_event_cb(ui->settings_sensor_slider, ui_settings_sensor_slider_event_cb, LV_EVENT_VALUE_CHANGED, ui);
    lv_obj_set_style_bg_color(ui->settings_sensor_slider, lv_color_hex(0x0B1220), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui->settings_sensor_slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->settings_sensor_slider, lv_color_hex(UI_COLOR_PRIMARY), LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_color(ui->settings_sensor_slider, lv_color_hex(UI_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_dir(ui->settings_sensor_slider, LV_GRAD_DIR_HOR, LV_PART_INDICATOR);
    lv_obj_set_style_radius(ui->settings_sensor_slider, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_radius(ui->settings_sensor_slider, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_border_width(ui->settings_sensor_slider, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->settings_sensor_slider, lv_color_hex(0x31465D), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->settings_sensor_slider, lv_color_hex(0xF8FAFC), LV_PART_KNOB);
    lv_obj_set_style_border_width(ui->settings_sensor_slider, 2, LV_PART_KNOB);
    lv_obj_set_style_border_color(ui->settings_sensor_slider, lv_color_hex(0x14B8A6), LV_PART_KNOB);
    lv_obj_set_style_pad_all(ui->settings_sensor_slider, 4, LV_PART_KNOB);

    ui->settings_brightness_caption = lv_label_create(content_area);
    lv_label_set_text(ui->settings_brightness_caption, "\xE4\xBA\xAE\xE5\xBA\xA6\xE8\xAE\xBE\xE7\xBD\xAE");
    lv_obj_set_style_text_color(ui->settings_brightness_caption, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->settings_brightness_caption, &ui_font_settings_28, LV_PART_MAIN);
    lv_obj_set_style_text_align(ui->settings_brightness_caption, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_letter_space(ui->settings_brightness_caption, 2, LV_PART_MAIN);
    lv_label_set_long_mode(ui->settings_brightness_caption, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(ui->settings_brightness_caption, 420);
    lv_obj_set_pos(ui->settings_brightness_caption, 122, 284);

    ui->settings_brightness_value_label = lv_label_create(content_area);
    lv_label_set_text(ui->settings_brightness_value_label, "100%");
    lv_obj_set_style_text_color(ui->settings_brightness_value_label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->settings_brightness_value_label, &lv_font_montserrat_22, LV_PART_MAIN);
    lv_obj_set_style_text_align(ui->settings_brightness_value_label, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_width(ui->settings_brightness_value_label, 92);
    lv_obj_set_pos(ui->settings_brightness_value_label, 560, 284);

    ui->settings_brightness_minus_btn = lv_btn_create(content_area);
    lv_obj_set_size(ui->settings_brightness_minus_btn, 54, 42);
    lv_obj_set_pos(ui->settings_brightness_minus_btn, 6, 341);
    lv_obj_set_style_radius(ui->settings_brightness_minus_btn, 8, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->settings_brightness_minus_btn, lv_color_hex(0x223246), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(ui->settings_brightness_minus_btn, lv_color_hex(0x31465D), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(ui->settings_brightness_minus_btn, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui->settings_brightness_minus_btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->settings_brightness_minus_btn, lv_color_hex(0x7DD3FC), LV_PART_MAIN);
    lv_obj_add_event_cb(ui->settings_brightness_minus_btn, ui_settings_brightness_minus_event_cb, LV_EVENT_CLICKED, ui);
    {
        lv_obj_t *label = lv_label_create(ui->settings_brightness_minus_btn);
        lv_label_set_text(label, "-");
        lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_text_font(label, ui_font_title(), LV_PART_MAIN);
        lv_obj_center(label);
    }

    ui->settings_brightness_plus_btn = lv_btn_create(content_area);
    lv_obj_set_size(ui->settings_brightness_plus_btn, 54, 42);
    lv_obj_set_pos(ui->settings_brightness_plus_btn, 600, 341);
    lv_obj_set_style_radius(ui->settings_brightness_plus_btn, 8, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->settings_brightness_plus_btn, lv_color_hex(0x223246), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(ui->settings_brightness_plus_btn, lv_color_hex(0x31465D), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(ui->settings_brightness_plus_btn, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui->settings_brightness_plus_btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->settings_brightness_plus_btn, lv_color_hex(0x7DD3FC), LV_PART_MAIN);
    lv_obj_add_event_cb(ui->settings_brightness_plus_btn, ui_settings_brightness_plus_event_cb, LV_EVENT_CLICKED, ui);
    {
        lv_obj_t *label = lv_label_create(ui->settings_brightness_plus_btn);
        lv_label_set_text(label, "+");
        lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_text_font(label, ui_font_title(), LV_PART_MAIN);
        lv_obj_center(label);
    }

    ui->settings_brightness_slider = lv_slider_create(content_area);
    lv_obj_set_size(ui->settings_brightness_slider, 500, 18);
    lv_obj_set_pos(ui->settings_brightness_slider, 76, 354);
    lv_slider_set_range(ui->settings_brightness_slider, 0, 100);
    lv_obj_add_event_cb(ui->settings_brightness_slider, ui_settings_brightness_slider_event_cb, LV_EVENT_VALUE_CHANGED, ui);
    lv_obj_set_style_bg_color(ui->settings_brightness_slider, lv_color_hex(0x0B1220), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui->settings_brightness_slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->settings_brightness_slider, lv_color_hex(UI_COLOR_PRIMARY), LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_color(ui->settings_brightness_slider, lv_color_hex(UI_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_dir(ui->settings_brightness_slider, LV_GRAD_DIR_HOR, LV_PART_INDICATOR);
    lv_obj_set_style_radius(ui->settings_brightness_slider, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_radius(ui->settings_brightness_slider, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_border_width(ui->settings_brightness_slider, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->settings_brightness_slider, lv_color_hex(0x31465D), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->settings_brightness_slider, lv_color_hex(0xF8FAFC), LV_PART_KNOB);
    lv_obj_set_style_border_width(ui->settings_brightness_slider, 2, LV_PART_KNOB);
    lv_obj_set_style_border_color(ui->settings_brightness_slider, lv_color_hex(0x14B8A6), LV_PART_KNOB);
    lv_obj_set_style_pad_all(ui->settings_brightness_slider, 4, LV_PART_KNOB);

    ui->settings_bluetooth_label = lv_label_create(content_area);
    lv_label_set_text(ui->settings_bluetooth_label, "\xE8\x93\x9D\xE7\x89\x99\xE8\xBF\x9E\xE6\x8E\xA5");
    lv_obj_set_style_text_color(ui->settings_bluetooth_label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->settings_bluetooth_label, &ui_font_settings_28, LV_PART_MAIN);
    lv_obj_set_style_text_align(ui->settings_bluetooth_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_obj_set_style_text_letter_space(ui->settings_bluetooth_label, 2, LV_PART_MAIN);
    lv_obj_set_width(ui->settings_bluetooth_label, 128);
    lv_obj_set_pos(ui->settings_bluetooth_label, 24, 428);

    ui->settings_bluetooth_status_label = lv_label_create(content_area);
    lv_label_set_text(ui->settings_bluetooth_status_label, "\xEF\xBC\x88\xE6\x9C\xAA\xE8\xBF\x9E\xE6\x8E\xA5\xEF\xBC\x89");
    lv_obj_set_style_text_font(ui->settings_bluetooth_status_label, ui_settings_cjk_status_font(), LV_PART_MAIN);
    lv_obj_set_style_text_color(ui->settings_bluetooth_status_label, lv_color_hex(UI_COLOR_DANGER), LV_PART_MAIN);
    lv_obj_set_style_text_align(ui->settings_bluetooth_status_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_label_set_long_mode(ui->settings_bluetooth_status_label, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(ui->settings_bluetooth_status_label, 184);
    lv_obj_set_pos(ui->settings_bluetooth_status_label, 152, 432);

    ui->settings_bluetooth_switch = lv_switch_create(content_area);
    lv_obj_set_size(ui->settings_bluetooth_switch, 96, 52);
    lv_obj_align(ui->settings_bluetooth_switch, LV_ALIGN_TOP_MID, 0, 418);
    lv_obj_add_event_cb(ui->settings_bluetooth_switch, ui_settings_bluetooth_switch_event_cb, LV_EVENT_VALUE_CHANGED, ui);

    ui->settings_bluetooth_connect_btn = lv_btn_create(content_area);
    lv_obj_set_size(ui->settings_bluetooth_connect_btn, 184, 52);
    lv_obj_set_pos(ui->settings_bluetooth_connect_btn, 434, 418);
    lv_obj_set_style_radius(ui->settings_bluetooth_connect_btn, 8, LV_PART_MAIN);
    lv_obj_add_event_cb(ui->settings_bluetooth_connect_btn, ui_settings_bt_connect_btn_event_cb, LV_EVENT_CLICKED, ui);
    {
        lv_obj_t *label = lv_label_create(ui->settings_bluetooth_connect_btn);
        lv_label_set_text(label, "\xE8\x93\x9D\xE7\x89\x99\xE8\xAE\xBE\xE7\xBD\xAE");
        lv_obj_set_style_text_font(label, ui_settings_cjk_font(), LV_PART_MAIN);
        lv_obj_set_style_text_letter_space(label, 1, LV_PART_MAIN);
        lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
        lv_obj_center(label);
    }

    lv_obj_update_layout(content_area);
    lv_obj_set_scrollbar_mode(content_area, LV_SCROLLBAR_MODE_ON);
    ui_settings_create_connect_pages(ui);

    ui_settings_update_volume(ui, 44U, 1U);
    ui_settings_update_sensor_fps(ui, app_sensor_get_fps(), 1U);
    ui_settings_update_brightness(ui, app_lcd_get_brightness(), 1U);
    ui_settings_update_connection_status(ui);
}

void ui_settings_enter(ui_state_t *ui)
{
    ui->settings_active = 1U;
    ui_settings_start_bg_anim(ui);
    ui_settings_update_volume(ui, app_speech_get_volume() * 100U / 16U, 1U);
    ui_settings_update_sensor_fps(ui, app_sensor_get_fps(), 1U);
    ui_settings_update_brightness(ui, app_lcd_get_brightness(), 1U);
    ui_settings_update_connection_status(ui);

    if (ui->settings_timer == NULL)
    {
        ui->settings_timer = lv_timer_create(ui_settings_timer_cb, 500, ui);
    }
}

void ui_settings_exit(ui_state_t *ui)
{
    ui->settings_active = 0U;
    ui_settings_stop_bg_anim(ui);

    if (ui->settings_timer != NULL)
    {
        lv_timer_del(ui->settings_timer);
        ui->settings_timer = NULL;
    }
}

void ui_settings_process_message(ui_state_t *ui, const app_ui_msg_t *msg)
{
    if ((ui == NULL) || (msg == NULL))
    {
        return;
    }

    if ((msg->type == APP_UI_MSG_BLE_RX) || (msg->type == APP_UI_MSG_SYSTEM))
    {
        ui_settings_update_bt_log(ui);
        ui_settings_update_connection_status(ui);
    }
}

void ui_settings_bt_connect_enter(ui_state_t *ui)
{
    if (ui == NULL)
    {
        return;
    }

    ui_settings_start_line_anim(ui->settings_bt_scan_line, ui->settings_bt_glow_bar, 92, 392);
    ui_settings_update_connection_status(ui);
    ui_settings_update_bt_log(ui);

    if (ui->settings_timer == NULL)
    {
        ui->settings_timer = lv_timer_create(ui_settings_timer_cb, 500, ui);
    }
}

void ui_settings_bt_connect_exit(ui_state_t *ui)
{
    if (ui == NULL)
    {
        return;
    }

    ui_settings_stop_line_anim(ui->settings_bt_scan_line, ui->settings_bt_glow_bar);
    if (ui->settings_timer != NULL)
    {
        lv_timer_del(ui->settings_timer);
        ui->settings_timer = NULL;
    }
}

static void ui_settings_close_event_cb(lv_event_t *e)
{
    (void)e;
    (void)app_speech_post_phrase(APP_SPEECH_PHRASE_CLOSE, 0U);
    ui_manager_switch_to(UI_SCREEN_MENU);
}

static void ui_settings_timer_cb(lv_timer_t *timer)
{
    ui_state_t *ui;

    if (timer == NULL)
    {
        return;
    }

    ui = (ui_state_t *)timer->user_data;
    ui_settings_update_connection_status(ui);
    ui_settings_update_bt_log(ui);
}

static void ui_settings_scan_y_cb(void *obj, int32_t value)
{
    lv_obj_t *line = (lv_obj_t *)obj;

    ui_settings_invalidate_with_margin(line, 8);
    lv_obj_set_y(line, (lv_coord_t)value);
    ui_settings_invalidate_with_margin(line, 8);
}

static void ui_settings_opa_cb(void *obj, int32_t value)
{
    lv_obj_set_style_bg_opa((lv_obj_t *)obj, (lv_opa_t)value, LV_PART_MAIN);
}

static void ui_settings_volume_slider_event_cb(lv_event_t *e)
{
    ui_state_t *ui = (ui_state_t *)lv_event_get_user_data(e);
    lv_obj_t *slider = lv_event_get_target(e);
    int32_t value;

    if ((ui == NULL) || (slider == NULL))
    {
        return;
    }

    value = lv_slider_get_value(slider);
    ui_settings_update_volume(ui, (uint8_t)value, 0U);
}

static void ui_settings_volume_minus_event_cb(lv_event_t *e)
{
    ui_state_t *ui = (ui_state_t *)lv_event_get_user_data(e);
    int32_t value;

    if ((ui == NULL) || (ui->settings_volume_slider == NULL))
    {
        return;
    }

    value = lv_slider_get_value(ui->settings_volume_slider);
    if (value <= 0)
    {
        (void)app_speech_post_phrase(APP_SPEECH_PHRASE_MIN_VALUE, 0U);
        return;
    }

    value -= 5;
    if (value < 0)
    {
        value = 0;
    }
    ui_settings_update_volume(ui, (uint8_t)value, 1U);
    (void)app_speech_post_phrase(APP_SPEECH_PHRASE_VOLUME_DOWN, 0U);
}

static void ui_settings_volume_plus_event_cb(lv_event_t *e)
{
    ui_state_t *ui = (ui_state_t *)lv_event_get_user_data(e);
    int32_t value;

    if ((ui == NULL) || (ui->settings_volume_slider == NULL))
    {
        return;
    }

    value = lv_slider_get_value(ui->settings_volume_slider);
    if (value >= 100)
    {
        (void)app_speech_post_phrase(APP_SPEECH_PHRASE_MAX_VALUE, 0U);
        return;
    }

    value += 5;
    if (value > 100)
    {
        value = 100;
    }
    ui_settings_update_volume(ui, (uint8_t)value, 1U);
    (void)app_speech_post_phrase(APP_SPEECH_PHRASE_VOLUME_UP, 0U);
}

static void ui_settings_sensor_slider_event_cb(lv_event_t *e)
{
    ui_state_t *ui = (ui_state_t *)lv_event_get_user_data(e);
    lv_obj_t *slider = lv_event_get_target(e);
    int32_t value;

    if ((ui == NULL) || (slider == NULL))
    {
        return;
    }

    value = lv_slider_get_value(slider);
    ui_settings_update_sensor_fps(ui, (uint8_t)value, 0U);
}

static void ui_settings_sensor_minus_event_cb(lv_event_t *e)
{
    ui_state_t *ui = (ui_state_t *)lv_event_get_user_data(e);
    int32_t value;

    if ((ui == NULL) || (ui->settings_sensor_slider == NULL))
    {
        return;
    }

    value = lv_slider_get_value(ui->settings_sensor_slider);
    if (value <= UI_SETTINGS_SENSOR_FPS_MIN)
    {
        (void)app_speech_post_phrase(APP_SPEECH_PHRASE_MIN_VALUE, 0U);
        return;
    }

    value -= 1;
    if (value < UI_SETTINGS_SENSOR_FPS_MIN)
    {
        value = UI_SETTINGS_SENSOR_FPS_MIN;
    }
    ui_settings_update_sensor_fps(ui, (uint8_t)value, 1U);
    (void)app_speech_post_phrase(APP_SPEECH_PHRASE_SENSOR_FPS_DOWN, 0U);
}

static void ui_settings_sensor_plus_event_cb(lv_event_t *e)
{
    ui_state_t *ui = (ui_state_t *)lv_event_get_user_data(e);
    int32_t value;

    if ((ui == NULL) || (ui->settings_sensor_slider == NULL))
    {
        return;
    }

    value = lv_slider_get_value(ui->settings_sensor_slider);
    if (value >= UI_SETTINGS_SENSOR_FPS_MAX)
    {
        (void)app_speech_post_phrase(APP_SPEECH_PHRASE_MAX_VALUE, 0U);
        return;
    }

    value += 1;
    if (value > UI_SETTINGS_SENSOR_FPS_MAX)
    {
        value = UI_SETTINGS_SENSOR_FPS_MAX;
    }
    ui_settings_update_sensor_fps(ui, (uint8_t)value, 1U);
    (void)app_speech_post_phrase(APP_SPEECH_PHRASE_SENSOR_FPS_UP, 0U);
}

static void ui_settings_brightness_slider_event_cb(lv_event_t *e)
{
    ui_state_t *ui = (ui_state_t *)lv_event_get_user_data(e);
    lv_obj_t *slider = lv_event_get_target(e);
    int32_t value;

    if ((ui == NULL) || (slider == NULL))
    {
        return;
    }

    value = lv_slider_get_value(slider);
    ui_settings_update_brightness(ui, (uint8_t)value, 0U);
}

static void ui_settings_brightness_minus_event_cb(lv_event_t *e)
{
    ui_state_t *ui = (ui_state_t *)lv_event_get_user_data(e);
    int32_t value;

    if ((ui == NULL) || (ui->settings_brightness_slider == NULL))
    {
        return;
    }

    value = lv_slider_get_value(ui->settings_brightness_slider);
    if (value <= 0)
    {
        (void)app_speech_post_phrase(APP_SPEECH_PHRASE_MIN_VALUE, 0U);
        return;
    }

    value -= 5;
    if (value < 0)
    {
        value = 0;
    }
    ui_settings_update_brightness(ui, (uint8_t)value, 1U);
    (void)app_speech_post_phrase(APP_SPEECH_PHRASE_BRIGHTNESS_DOWN, 0U);
}

static void ui_settings_brightness_plus_event_cb(lv_event_t *e)
{
    ui_state_t *ui = (ui_state_t *)lv_event_get_user_data(e);
    int32_t value;

    if ((ui == NULL) || (ui->settings_brightness_slider == NULL))
    {
        return;
    }

    value = lv_slider_get_value(ui->settings_brightness_slider);
    if (value >= 100)
    {
        (void)app_speech_post_phrase(APP_SPEECH_PHRASE_MAX_VALUE, 0U);
        return;
    }

    value += 5;
    if (value > 100)
    {
        value = 100;
    }
    ui_settings_update_brightness(ui, (uint8_t)value, 1U);
    (void)app_speech_post_phrase(APP_SPEECH_PHRASE_BRIGHTNESS_UP, 0U);
}

static void ui_settings_bluetooth_switch_event_cb(lv_event_t *e)
{
    ui_state_t *ui = (ui_state_t *)lv_event_get_user_data(e);
    lv_obj_t *sw = lv_event_get_target(e);
    uint8_t checked;

    if (sw == NULL)
    {
        return;
    }

    checked = lv_obj_has_state(sw, LV_STATE_CHECKED) ? 1U : 0U;
    app_bluetooth_set_enabled(checked);

    if (checked != 0U)
    {
        (void)app_speech_post_phrase(APP_SPEECH_PHRASE_BLUETOOTH_ON, 0U);
    }
    else
    {
        (void)app_speech_post_phrase(APP_SPEECH_PHRASE_BLUETOOTH_OFF, 0U);
    }

    ui_settings_update_connection_status(ui);
}

static void ui_settings_bt_connect_btn_event_cb(lv_event_t *e)
{
    (void)e;
    (void)app_speech_post_phrase(APP_SPEECH_PHRASE_BLUETOOTH_SETTINGS, 0U);
    ui_manager_switch_to(UI_SCREEN_BT_CONNECT);
}

static void ui_settings_bt_page_close_event_cb(lv_event_t *e)
{
    (void)e;
    (void)app_speech_post_phrase(APP_SPEECH_PHRASE_CLOSE, 0U);
    ui_manager_switch_to(UI_SCREEN_SETTINGS);
}

static void ui_settings_create_connect_pages(ui_state_t *ui)
{
    lv_obj_t *panel;
    lv_obj_t *scan_line;
    lv_obj_t *glow_bar;

    if (ui == NULL)
    {
        return;
    }

    scan_line = NULL;
    glow_bar = NULL;
    ui_common_apply_screen_style(ui->scr_bt_connect);
    ui_settings_update_page_background(ui->scr_bt_connect, &scan_line, &glow_bar);
    ui->settings_bt_scan_line = scan_line;
    ui->settings_bt_glow_bar = glow_bar;
    ui_common_create_title_bar_ex(ui->scr_bt_connect, "\xE8\x93\x9D\xE7\x89\x99\xE8\xAE\xBE\xE7\xBD\xAE", ui_settings_bt_page_close_event_cb, ui_settings_cjk_font());
    panel = ui_common_create_panel(ui->scr_bt_connect, 40, 90, 720, 330);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x141F2B), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(panel, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_border_color(panel, lv_color_hex(0x14B8A6), LV_PART_MAIN);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(panel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_ON);
    lv_obj_set_style_width(panel, 8, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x64748B), LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(panel, 6, LV_PART_SCROLLBAR);
    {
        lv_obj_t *hint;

        ui->settings_bt_status_label = lv_label_create(panel);
        lv_label_set_text(ui->settings_bt_status_label, "BLE STATUS: --");
        lv_obj_set_width(ui->settings_bt_status_label, 650);
        lv_obj_set_style_text_color(ui->settings_bt_status_label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
        lv_obj_set_style_text_font(ui->settings_bt_status_label, &lv_font_montserrat_22, LV_PART_MAIN);
        lv_obj_set_pos(ui->settings_bt_status_label, 32, 24);

        hint = lv_label_create(panel);
        lv_label_set_text(hint, "BLE LOG:");
        lv_obj_set_style_text_color(hint, lv_color_hex(UI_COLOR_MUTED), LV_PART_MAIN);
        lv_obj_set_style_text_font(hint, &lv_font_montserrat_22, LV_PART_MAIN);
        lv_obj_set_pos(hint, 32, 64);

        ui->settings_bt_rx_label = lv_label_create(panel);
        lv_label_set_text(ui->settings_bt_rx_label, "No BLE log yet.");
        lv_obj_set_width(ui->settings_bt_rx_label, 650);
        lv_label_set_long_mode(ui->settings_bt_rx_label, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_color(ui->settings_bt_rx_label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
        lv_obj_set_style_text_font(ui->settings_bt_rx_label, &lv_font_montserrat_22, LV_PART_MAIN);
        lv_obj_set_style_text_line_space(ui->settings_bt_rx_label, 6, LV_PART_MAIN);
        lv_obj_set_pos(ui->settings_bt_rx_label, 32, 104);
    }
}

static void ui_settings_update_volume(ui_state_t *ui, uint8_t volume, uint8_t sync_slider)
{
    uint8_t speech_volume;

    if (ui == NULL)
    {
        return;
    }

    if (volume > 100U)
    {
        volume = 100U;
    }

    speech_volume = (uint8_t)((volume * 16U + 50U) / 100U);
    if (speech_volume > 16U)
    {
        speech_volume = 16U;
    }
    app_speech_set_volume(speech_volume);

    if ((sync_slider != 0U) && (ui->settings_volume_slider != NULL))
    {
        lv_slider_set_value(ui->settings_volume_slider, volume, LV_ANIM_ON);
    }

    if (ui->settings_volume_value_label != NULL)
    {
        lv_label_set_text_fmt(ui->settings_volume_value_label, "%u%%", (unsigned int)volume);
    }
}

static void ui_settings_update_sensor_fps(ui_state_t *ui, uint8_t fps, uint8_t sync_slider)
{
    if (ui == NULL)
    {
        return;
    }

    if (fps < UI_SETTINGS_SENSOR_FPS_MIN)
    {
        fps = UI_SETTINGS_SENSOR_FPS_MIN;
    }
    if (fps > UI_SETTINGS_SENSOR_FPS_MAX)
    {
        fps = UI_SETTINGS_SENSOR_FPS_MAX;
    }

    app_sensor_set_fps(fps);

    if ((sync_slider != 0U) && (ui->settings_sensor_slider != NULL))
    {
        lv_slider_set_value(ui->settings_sensor_slider, fps, LV_ANIM_ON);
    }

    if (ui->settings_sensor_value_label != NULL)
    {
        lv_label_set_text_fmt(ui->settings_sensor_value_label, "%u FPS", (unsigned int)fps);
    }
}

static void ui_settings_update_brightness(ui_state_t *ui, uint8_t percent, uint8_t sync_slider)
{
    if (ui == NULL)
    {
        return;
    }

    if (percent > 100U)
    {
        percent = 100U;
    }

    app_lcd_set_brightness(percent);

    if ((sync_slider != 0U) && (ui->settings_brightness_slider != NULL))
    {
        lv_slider_set_value(ui->settings_brightness_slider, percent, LV_ANIM_ON);
    }

    if (ui->settings_brightness_value_label != NULL)
    {
        lv_label_set_text_fmt(ui->settings_brightness_value_label, "%u%%", (unsigned int)percent);
    }
}

static void ui_settings_update_connection_status(ui_state_t *ui)
{
    uint8_t bluetooth_enabled;
    uint8_t bluetooth_connected;

    if (ui == NULL)
    {
        return;
    }

    bluetooth_enabled = app_bluetooth_is_enabled();
    bluetooth_connected = app_bluetooth_is_connected();

    if (ui->settings_bluetooth_status_label != NULL)
    {
        lv_label_set_text(ui->settings_bluetooth_status_label,
                          (bluetooth_connected != 0U) ?
                          "\xEF\xBC\x88\xE5\xB7\xB2\xE8\xBF\x9E\xE6\x8E\xA5\xEF\xBC\x89" :
                          "\xEF\xBC\x88\xE6\x9C\xAA\xE8\xBF\x9E\xE6\x8E\xA5\xEF\xBC\x89");
        lv_obj_set_style_text_color(ui->settings_bluetooth_status_label,
                                    lv_color_hex((bluetooth_connected != 0U) ? UI_COLOR_OK : UI_COLOR_DANGER),
                                    LV_PART_MAIN);
    }

    if (ui->settings_bluetooth_switch != NULL)
    {
        if ((bluetooth_enabled != 0U) &&
            (!lv_obj_has_state(ui->settings_bluetooth_switch, LV_STATE_CHECKED)))
        {
            lv_obj_add_state(ui->settings_bluetooth_switch, LV_STATE_CHECKED);
        }
        else if ((bluetooth_enabled == 0U) &&
                 (lv_obj_has_state(ui->settings_bluetooth_switch, LV_STATE_CHECKED)))
        {
            lv_obj_clear_state(ui->settings_bluetooth_switch, LV_STATE_CHECKED);
        }
    }

    if (ui->settings_bt_status_label != NULL)
    {
        lv_label_set_text_fmt(ui->settings_bt_status_label,
                              "BLE STATUS: %s / PC: %s",
                              (bluetooth_enabled != 0U) ? "ON" : "OFF",
                              (bluetooth_connected != 0U) ? "CONNECTED" : "DISCONNECTED");
        lv_obj_set_style_text_color(ui->settings_bt_status_label,
                                    lv_color_hex((bluetooth_connected != 0U) ? UI_COLOR_OK : UI_COLOR_DANGER),
                                    LV_PART_MAIN);
    }
}

static void ui_settings_update_bt_log(ui_state_t *ui)
{
    char log_text[APP_BLE_LOG_TEXT_LEN];

    if ((ui == NULL) || (ui->settings_bt_rx_label == NULL))
    {
        return;
    }

    (void)app_ble_log_get_text(log_text, (uint16_t)sizeof(log_text));
    lv_label_set_text(ui->settings_bt_rx_label, log_text);
    lv_obj_set_style_text_color(ui->settings_bt_rx_label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
}

static void ui_settings_start_bg_anim(ui_state_t *ui)
{
    if (ui == NULL)
    {
        return;
    }

    ui_settings_start_line_anim(ui->settings_scan_line, ui->settings_glow_bar, 92, 392);
}

static void ui_settings_stop_bg_anim(ui_state_t *ui)
{
    if (ui == NULL)
    {
        return;
    }

    ui_settings_stop_line_anim(ui->settings_scan_line, ui->settings_glow_bar);
}

static lv_obj_t *ui_settings_create_bg_line(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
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

static void ui_settings_update_page_background(lv_obj_t *scr, lv_obj_t **scan_line, lv_obj_t **glow_bar)
{
    uint8_t i;

    if (scr == NULL)
    {
        return;
    }

    for (i = 0U; i < 8U; i++)
    {
        ui_settings_create_bg_line(scr, 24, (lv_coord_t)(76 + i * 42), 752, 1, 0x2563EB, LV_OPA_20);
    }

    for (i = 0U; i < 9U; i++)
    {
        ui_settings_create_bg_line(scr, (lv_coord_t)(48 + i * 88), 64, 1, 350, 0x14B8A6, LV_OPA_10);
    }

    ui_settings_create_bg_line(scr, 38, 72, 180, 4, 0x7DD3FC, LV_OPA_40);
    ui_settings_create_bg_line(scr, 582, 72, 180, 4, 0xF59E0B, LV_OPA_40);
    ui_settings_create_bg_line(scr, 38, 392, 210, 4, 0x22C55E, LV_OPA_30);
    ui_settings_create_bg_line(scr, 552, 392, 210, 4, 0xE11D48, LV_OPA_30);

    if ((scan_line != NULL) && (*scan_line == NULL))
    {
        *scan_line = ui_settings_create_bg_line(scr, 20, 92, 760, 2, 0x7DD3FC, LV_OPA_40);
    }
    if ((glow_bar != NULL) && (*glow_bar == NULL))
    {
        *glow_bar = ui_settings_create_bg_line(scr, 250, 68, 300, 4, 0x14B8A6, LV_OPA_50);
    }

}

static void ui_settings_start_line_anim(lv_obj_t *scan_line, lv_obj_t *glow_bar, lv_coord_t from_y, lv_coord_t to_y)
{
    lv_anim_t anim;

    if (scan_line != NULL)
    {
        lv_anim_del(scan_line, ui_settings_scan_y_cb);
        lv_obj_set_y(scan_line, from_y);
        ui_settings_invalidate_with_margin(scan_line, 8);

        lv_anim_init(&anim);
        lv_anim_set_var(&anim, scan_line);
        lv_anim_set_exec_cb(&anim, ui_settings_scan_y_cb);
        lv_anim_set_values(&anim, from_y, to_y);
        lv_anim_set_time(&anim, 3200);
        lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_path_cb(&anim, lv_anim_path_ease_in_out);
        lv_anim_start(&anim);
    }

    if (glow_bar != NULL)
    {
        lv_anim_del(glow_bar, ui_settings_opa_cb);

        lv_anim_init(&anim);
        lv_anim_set_var(&anim, glow_bar);
        lv_anim_set_exec_cb(&anim, ui_settings_opa_cb);
        lv_anim_set_values(&anim, LV_OPA_20, LV_OPA_60);
        lv_anim_set_time(&anim, 1400);
        lv_anim_set_playback_time(&anim, 1400);
        lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_path_cb(&anim, lv_anim_path_ease_in_out);
        lv_anim_start(&anim);
    }
}

static void ui_settings_stop_line_anim(lv_obj_t *scan_line, lv_obj_t *glow_bar)
{
    if (scan_line != NULL)
    {
        ui_settings_invalidate_with_margin(scan_line, 8);
        lv_anim_del(scan_line, ui_settings_scan_y_cb);
    }

    if (glow_bar != NULL)
    {
        lv_anim_del(glow_bar, ui_settings_opa_cb);
    }
}

static void ui_settings_invalidate_with_margin(lv_obj_t *obj, lv_coord_t margin)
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

static bool ui_settings_cjk_get_glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                                          uint32_t letter, uint32_t letter_next)
{
    int8_t index;

    (void)font;
    (void)letter_next;

    if (dsc_out == NULL)
    {
        return false;
    }

    index = ui_settings_cjk_find(letter);
    if (index < 0)
    {
        return false;
    }

    dsc_out->adv_w = UI_SETTINGS_CJK_GLYPH_W;
    dsc_out->box_w = UI_SETTINGS_CJK_GLYPH_W;
    dsc_out->box_h = UI_SETTINGS_CJK_GLYPH_H;
    dsc_out->ofs_x = 0;
    dsc_out->ofs_y = 0;
    dsc_out->bpp = 4;
    dsc_out->is_placeholder = 0;

    return true;
}

static const uint8_t *ui_settings_cjk_get_bitmap(const lv_font_t *font, uint32_t letter)
{
    int8_t index;

    (void)font;

    index = ui_settings_cjk_find(letter);
    if (index < 0)
    {
        return NULL;
    }

    if (ui_settings_cjk_scaled_ready[(uint8_t)index] == 0U)
    {
        ui_settings_cjk_scale_bitmap((uint8_t)index);
        ui_settings_cjk_scaled_ready[(uint8_t)index] = 1U;
    }

    return ui_settings_cjk_scaled_bitmap[(uint8_t)index];
}

static bool ui_settings_cjk_status_get_glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                                                 uint32_t letter, uint32_t letter_next)
{
    int8_t index;

    (void)font;
    (void)letter_next;

    if (dsc_out == NULL)
    {
        return false;
    }

    index = ui_settings_cjk_find(letter);
    if (index < 0)
    {
        return false;
    }

    dsc_out->adv_w = UI_SETTINGS_CJK_STATUS_W;
    dsc_out->box_w = UI_SETTINGS_CJK_STATUS_W;
    dsc_out->box_h = UI_SETTINGS_CJK_STATUS_H;
    dsc_out->ofs_x = 0;
    dsc_out->ofs_y = 0;
    dsc_out->bpp = 4;
    dsc_out->is_placeholder = 0;

    return true;
}

static const uint8_t *ui_settings_cjk_status_get_bitmap(const lv_font_t *font, uint32_t letter)
{
    int8_t index;

    (void)font;

    index = ui_settings_cjk_find(letter);
    if (index < 0)
    {
        return NULL;
    }

    if (ui_settings_cjk_status_scaled_ready[(uint8_t)index] == 0U)
    {
        ui_settings_cjk_status_scale_bitmap((uint8_t)index);
        ui_settings_cjk_status_scaled_ready[(uint8_t)index] = 1U;
    }

    return ui_settings_cjk_status_scaled_bitmap[(uint8_t)index];
}

static int8_t ui_settings_cjk_find(uint32_t letter)
{
    uint8_t i;

    for (i = 0U; i < UI_SETTINGS_CJK_GLYPH_COUNT; i++)
    {
        if (ui_settings_cjk_codepoints[i] == letter)
        {
            return (int8_t)i;
        }
    }

    return -1;
}

static const lv_font_t *ui_settings_cjk_font(void)
{
    return &ui_settings_cjk_font_dsc;
}

static const lv_font_t *ui_settings_cjk_status_font(void)
{
    return &ui_settings_cjk_status_font_dsc;
}

static void ui_settings_cjk_scale_bitmap(uint8_t glyph_index)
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

    if (glyph_index >= UI_SETTINGS_CJK_GLYPH_COUNT)
    {
        return;
    }

    src = &ui_settings_cjk_bitmap[(uint32_t)glyph_index * UI_SETTINGS_CJK_SOURCE_SIZE];
    dst = ui_settings_cjk_scaled_bitmap[glyph_index];

    for (y = 0U; y < UI_SETTINGS_CJK_GLYPH_H; y++)
    {
        src_y = (uint16_t)((y * UI_SETTINGS_CJK_SOURCE_H) / UI_SETTINGS_CJK_GLYPH_H);

        for (x = 0U; x < UI_SETTINGS_CJK_GLYPH_W; x++)
        {
            src_x = (uint16_t)((x * UI_SETTINGS_CJK_SOURCE_W) / UI_SETTINGS_CJK_GLYPH_W);
            src_ofs = (uint16_t)(src_y * (UI_SETTINGS_CJK_SOURCE_W / 2U) + (src_x / 2U));
            dst_ofs = (uint16_t)(y * (UI_SETTINGS_CJK_GLYPH_W / 2U) + (x / 2U));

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

static void ui_settings_cjk_status_scale_bitmap(uint8_t glyph_index)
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

    if (glyph_index >= UI_SETTINGS_CJK_GLYPH_COUNT)
    {
        return;
    }

    src = &ui_settings_cjk_bitmap[(uint32_t)glyph_index * UI_SETTINGS_CJK_SOURCE_SIZE];
    dst = ui_settings_cjk_status_scaled_bitmap[glyph_index];

    for (y = 0U; y < UI_SETTINGS_CJK_STATUS_H; y++)
    {
        src_y = (uint16_t)((y * UI_SETTINGS_CJK_SOURCE_H) / UI_SETTINGS_CJK_STATUS_H);

        for (x = 0U; x < UI_SETTINGS_CJK_STATUS_W; x++)
        {
            src_x = (uint16_t)((x * UI_SETTINGS_CJK_SOURCE_W) / UI_SETTINGS_CJK_STATUS_W);
            src_ofs = (uint16_t)(src_y * (UI_SETTINGS_CJK_SOURCE_W / 2U) + (src_x / 2U));
            dst_ofs = (uint16_t)(y * (UI_SETTINGS_CJK_STATUS_W / 2U) + (x / 2U));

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
