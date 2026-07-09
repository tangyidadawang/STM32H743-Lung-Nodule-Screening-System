#ifndef __UI_COMMON_H
#define __UI_COMMON_H

#include <stdint.h>
#include "lvgl.h"
#include "ui_manager.h"

#define UI_COLOR_BG             0x0C1118U
#define UI_COLOR_SURFACE        0x16202BU
#define UI_COLOR_PANEL          0x1E2A36U
#define UI_COLOR_PANEL_ALT      0x263545U
#define UI_COLOR_PRIMARY        0x2D9CDBU
#define UI_COLOR_PRIMARY_DARK   0x176B9AU
#define UI_COLOR_ACCENT         0x14B8A6U
#define UI_COLOR_TEXT           0xF8FAFCU
#define UI_COLOR_MUTED          0xA7B2C2U
#define UI_COLOR_OK             0x22C55EU
#define UI_COLOR_WARN           0xF59E0BU
#define UI_COLOR_DANGER         0xE11D48U

typedef struct
{
    lv_obj_t *scr_boot;
    lv_obj_t *scr_menu;
    lv_obj_t *scr_diagnosis;
    lv_obj_t *scr_settings;
    lv_obj_t *scr_bt_connect;
    lv_obj_t *scr_vitals;
    lv_obj_t *settings_content_area;

    lv_obj_t *boot_bar;
    lv_obj_t *boot_status_label;
    lv_obj_t *boot_spinner;
    lv_obj_t *boot_logo_ring;

    lv_obj_t *menu_diag_btn;
    lv_obj_t *menu_settings_btn;
    lv_obj_t *menu_vitals_btn;
    lv_obj_t *menu_scan_line;
    lv_obj_t *menu_glow_bar;
    lv_obj_t *menu_sensor_label;
    lv_obj_t *menu_voice_label;
    lv_obj_t *menu_model_label;
    lv_obj_t *menu_fps_label;
    lv_obj_t *diagnosis_scan_line;
    lv_obj_t *diagnosis_glow_bar;
    lv_obj_t *diagnosis_heatmap_cells[APP_SENSOR_POINT_COUNT];
    uint8_t diagnosis_heatmap_norm_cache[APP_SENSOR_POINT_COUNT];
    uint8_t diagnosis_heatmap_cache_valid;
    lv_obj_t *diagnosis_marker_bg;
    lv_obj_t *diagnosis_control_btn;
    lv_obj_t *diagnosis_control_label;
    lv_obj_t *diagnosis_result_label;
    lv_obj_t *diagnosis_risk_label;
    lv_obj_t *diagnosis_status_label;
    lv_obj_t *settings_scan_line;
    lv_obj_t *settings_glow_bar;
    lv_obj_t *settings_bt_scan_line;
    lv_obj_t *settings_bt_glow_bar;
    lv_obj_t *settings_volume_caption;
    lv_obj_t *settings_volume_value_label;
    lv_obj_t *settings_volume_slider;
    lv_obj_t *settings_volume_minus_btn;
    lv_obj_t *settings_volume_plus_btn;
    lv_obj_t *settings_sensor_caption;
    lv_obj_t *settings_sensor_value_label;
    lv_obj_t *settings_sensor_slider;
    lv_obj_t *settings_sensor_minus_btn;
    lv_obj_t *settings_sensor_plus_btn;
    lv_obj_t *settings_brightness_caption;
    lv_obj_t *settings_brightness_value_label;
    lv_obj_t *settings_brightness_slider;
    lv_obj_t *settings_brightness_minus_btn;
    lv_obj_t *settings_brightness_plus_btn;
    lv_obj_t *settings_bluetooth_label;
    lv_obj_t *settings_bluetooth_status_label;
    lv_obj_t *settings_bluetooth_switch;
    lv_obj_t *settings_bluetooth_connect_btn;
    lv_obj_t *settings_bt_status_label;
    lv_obj_t *settings_bt_rx_label;
    lv_obj_t *vitals_chart;
    lv_obj_t *vitals_ppg_chart;
    lv_chart_series_t *vitals_ecg_series;
    lv_chart_series_t *vitals_ppg_series;
    lv_obj_t *vitals_hr_label;
    lv_obj_t *vitals_spo2_label;
    lv_obj_t *vitals_resp_label;
    lv_obj_t *vitals_pi_label;
    lv_obj_t *vitals_status_label;
    lv_obj_t *vitals_alarm_label;
    lv_obj_t *vitals_control_btn;
    lv_obj_t *vitals_control_label;
    int32_t vitals_ecg_baseline;
    int32_t vitals_ecg_filtered;
    int32_t vitals_ecg_envelope;
    uint8_t vitals_ecg_ready;
    int32_t vitals_ppg_baseline;
    int32_t vitals_ppg_filtered;
    int32_t vitals_ppg_envelope;
    uint8_t vitals_ppg_ready;
    uint8_t vitals_detecting;

    lv_timer_t *boot_timer;
    lv_timer_t *diagnosis_timer;
    lv_timer_t *settings_timer;

    ui_screen_t current;
    uint8_t boot_step;
    uint8_t boot_done;
    uint32_t boot_done_tick;
    uint32_t fps_last_tick;
    uint32_t fps_frame_count;
    uint32_t fps;
    uint32_t status_last_tick;
    uint8_t model_loaded;
    uint8_t diagnosis_active;
    uint8_t diagnosis_detecting;
    uint8_t diagnosis_sensor_known;
    uint8_t diagnosis_sensor_online;
    uint32_t diagnosis_last_sensor_ok_tick;
    uint32_t diagnosis_sensor_offline_since_tick;
    uint8_t diagnosis_ml_valid;
    uint8_t diagnosis_gate_open;
    uint8_t diagnosis_size_class;
    uint8_t diagnosis_depth_class;
    float diagnosis_p_det;
    float diagnosis_size_cm;
    uint8_t settings_active;
    uint8_t vitals_active;
} ui_state_t;

extern ui_state_t g_ui;

const lv_font_t *ui_font_text(void);
const lv_font_t *ui_font_title(void);
const lv_font_t *ui_font_hero(void);
void ui_common_apply_screen_style(lv_obj_t *scr);
lv_obj_t *ui_common_create_panel(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h);
lv_obj_t *ui_common_create_title_bar(lv_obj_t *scr, const char *title, lv_event_cb_t close_cb);
lv_obj_t *ui_common_create_title_bar_ex(lv_obj_t *scr, const char *title, lv_event_cb_t close_cb, const lv_font_t *font);
lv_obj_t *ui_common_create_menu_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y, lv_event_cb_t cb);
lv_obj_t *ui_common_create_status_badge(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, const char *text);
void ui_common_set_label_text(lv_obj_t *label, const char *text, lv_color_t color);

void ui_boot_create(ui_state_t *ui);
void ui_boot_enter(ui_state_t *ui);
void ui_boot_exit(ui_state_t *ui);

void ui_menu_create(ui_state_t *ui);
void ui_menu_enter(ui_state_t *ui);
void ui_menu_exit(ui_state_t *ui);
void ui_menu_update_status(ui_state_t *ui);

void ui_diagnosis_create(ui_state_t *ui);
void ui_diagnosis_enter(ui_state_t *ui);
void ui_diagnosis_exit(ui_state_t *ui);
void ui_diagnosis_process_message(ui_state_t *ui, const app_ui_msg_t *msg);

void ui_settings_create(ui_state_t *ui);
void ui_settings_enter(ui_state_t *ui);
void ui_settings_exit(ui_state_t *ui);
void ui_settings_process_message(ui_state_t *ui, const app_ui_msg_t *msg);
void ui_settings_bt_connect_enter(ui_state_t *ui);
void ui_settings_bt_connect_exit(ui_state_t *ui);

void ui_vitals_create(ui_state_t *ui);
void ui_vitals_enter(ui_state_t *ui);
void ui_vitals_exit(ui_state_t *ui);
void ui_vitals_process_message(ui_state_t *ui, const app_ui_msg_t *msg);

#endif
