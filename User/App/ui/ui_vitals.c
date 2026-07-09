#include "ui_common.h"

#include <stdio.h>
#include "ad8232.h"
#include "ui_font_diag_button_24.h"
#include "ui_font_vitals_28.h"

#define UI_VITALS_TITLE_TEXT       "\xE5\xBF\x83\xE7\x8E\x87\xE8\xA1\x80\xE6\xB0\xA7\xE7\x9B\x91\xE6\xB5\x8B"
#define UI_VITALS_HR_TEXT          "\xE5\xBF\x83\xE7\x8E\x87"
#define UI_VITALS_SPO2_TEXT        "\xE8\xA1\x80\xE6\xB0\xA7"
#define UI_VITALS_RESP_TEXT        "\xE5\x91\xBC\xE5\x90\xB8\xE9\xA2\x91\xE7\x8E\x87"
#define UI_VITALS_PI_TEXT          "\xE5\xA4\x96\xE5\x91\xA8\xE7\x81\x8C\xE6\xB3\xA8\xE6\x8C\x87\xE6\x95\xB0"
#define UI_VITALS_STATUS_TEXT      "\xE7\x8A\xB6\xE6\x80\x81"
#define UI_VITALS_NORMAL_TEXT      "\xE6\xAD\xA3\xE5\xB8\xB8"
#define UI_VITALS_ABNORMAL_TEXT    "\xE5\xBC\x82\xE5\xB8\xB8"
#define UI_VITALS_NO_FINGER_TEXT   "\xE6\x89\x8B\xE6\x8C\x87\xE6\x9C\xAA\xE6\xA3\x80\xE6\xB5\x8B"
#define UI_VITALS_NOT_READY_TEXT   "\xE8\xAE\xBE\xE5\xA4\x87\xE6\x9C\xAA\xE5\xB0\xB1\xE7\xBB\xAA"
#define UI_VITALS_ALARM_TEXT       "\xE6\x8A\xA5\xE8\xAD\xA6"
#define UI_VITALS_HR_ABN_TEXT      "\xE5\xBF\x83\xE7\x8E\x87\xE5\xBC\x82\xE5\xB8\xB8"
#define UI_VITALS_SPO2_LOW_TEXT    "\xE8\xA1\x80\xE6\xB0\xA7\xE8\xBF\x87\xE4\xBD\x8E"
#define UI_VITALS_START_TEXT       "\xE5\xBC\x80\xE5\xA7\x8B\xE6\xA3\x80\xE6\xB5\x8B"
#define UI_VITALS_DONE_TEXT        "\xE6\xA3\x80\xE6\xB5\x8B\xE5\xAE\x8C\xE6\x88\x90"
#define UI_VITALS_ECG_CHART_TEXT   "ECG \xE5\xBF\x83\xE7\x94\xB5\xE5\x9B\xBE"
#define UI_VITALS_PPG_CHART_TEXT   "PPG \xE6\xB3\xA2\xE5\xBD\xA2\xE5\x9B\xBE"

#define UI_VITALS_CHART_POINTS     360U
#define UI_VITALS_HR_LOW_BPM       50U
#define UI_VITALS_HR_HIGH_BPM      120U
#define UI_VITALS_SPO2_LOW         90U
#define UI_VITALS_WAVE_CHART_X     20
#define UI_VITALS_WAVE_CHART_W     480
#define UI_VITALS_WAVE_CHART_H     128
#define UI_VITALS_WAVE_LINE_WIDTH  1
#define UI_VITALS_WAVE_POINT_SIZE  0
#define UI_VITALS_ECG_LABEL_Y      10
#define UI_VITALS_ECG_CHART_Y      44
#define UI_VITALS_PPG_LABEL_Y      184
#define UI_VITALS_PPG_CHART_Y      218
#define UI_VITALS_ECG_DISPLAY_MIN      1550
#define UI_VITALS_ECG_DISPLAY_MAX      2550
#define UI_VITALS_ECG_DISPLAY_MID      ((UI_VITALS_ECG_DISPLAY_MIN + UI_VITALS_ECG_DISPLAY_MAX) / 2)
#define UI_VITALS_ECG_DISPLAY_TARGET   310
#define UI_VITALS_ECG_RAW_LIMIT        900
#define UI_VITALS_ECG_ENVELOPE_INIT    52
#define UI_VITALS_ECG_ENVELOPE_MIN     34
#define UI_VITALS_ECG_BASELINE_DIV     48
#define UI_VITALS_ECG_RAIL_LOW         100U
#define UI_VITALS_ECG_RAIL_HIGH        (AD8232_ADC_MAX_VALUE - 100U)
#define UI_VITALS_PPG_DISPLAY_MIN      0
#define UI_VITALS_PPG_DISPLAY_MAX      1000
#define UI_VITALS_PPG_DISPLAY_MID      ((UI_VITALS_PPG_DISPLAY_MIN + UI_VITALS_PPG_DISPLAY_MAX) / 2)
#define UI_VITALS_PPG_DISPLAY_TARGET   320
#define UI_VITALS_PPG_RAW_LIMIT        80000
#define UI_VITALS_PPG_ENVELOPE_INIT    200
#define UI_VITALS_PPG_ENVELOPE_MIN     60

static void ui_vitals_close_event_cb(lv_event_t *e);
static void ui_vitals_control_event_cb(lv_event_t *e);
static void ui_vitals_apply_wave_style(lv_obj_t *chart);
static void ui_vitals_add_grid_marks(lv_obj_t *parent);
static void ui_vitals_reset_display(ui_state_t *ui);
static void ui_vitals_update_control_button(ui_state_t *ui);
static void ui_vitals_update_labels(ui_state_t *ui, const app_ui_msg_t *msg);
static lv_coord_t ui_vitals_map_ecg_for_display(ui_state_t *ui, const app_ui_msg_t *msg);
static lv_coord_t ui_vitals_map_ppg_for_display(ui_state_t *ui, const app_ui_msg_t *msg);

void ui_vitals_create(ui_state_t *ui)
{
    lv_obj_t *scr;
    lv_obj_t *chart_panel;
    lv_obj_t *metric_panel;
    lv_obj_t *label;

    if ((ui == NULL) || (ui->scr_vitals == NULL))
    {
        return;
    }

    scr = ui->scr_vitals;
    ui_common_apply_screen_style(scr);
    ui_common_create_title_bar_ex(scr, UI_VITALS_TITLE_TEXT, ui_vitals_close_event_cb, &ui_font_vitals_28);

    ui_vitals_add_grid_marks(scr);

    chart_panel = ui_common_create_panel(scr, 24, 78, 520, 374);
    metric_panel = ui_common_create_panel(scr, 562, 78, 214, 374);

    label = lv_label_create(chart_panel);
    lv_label_set_text(label, UI_VITALS_ECG_CHART_TEXT);
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_obj_set_style_text_font(label, ui_font_title(), LV_PART_MAIN);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, UI_VITALS_ECG_LABEL_Y);

    ui->vitals_chart = lv_chart_create(chart_panel);
    lv_obj_set_pos(ui->vitals_chart, UI_VITALS_WAVE_CHART_X, UI_VITALS_ECG_CHART_Y);
    lv_obj_set_size(ui->vitals_chart, UI_VITALS_WAVE_CHART_W, UI_VITALS_WAVE_CHART_H);
    lv_obj_clear_flag(ui->vitals_chart, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui->vitals_chart, lv_color_hex(0x07131A), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui->vitals_chart, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->vitals_chart, lv_color_hex(0x1F7A55), LV_PART_MAIN);
    lv_obj_set_style_border_width(ui->vitals_chart, 1, LV_PART_MAIN);
    lv_obj_set_style_line_color(ui->vitals_chart, lv_color_hex(0x164E35), LV_PART_MAIN);
    lv_obj_set_style_line_opa(ui->vitals_chart, LV_OPA_60, LV_PART_MAIN);
    lv_chart_set_type(ui->vitals_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_update_mode(ui->vitals_chart, LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_point_count(ui->vitals_chart, UI_VITALS_CHART_POINTS);
    lv_chart_set_range(ui->vitals_chart, LV_CHART_AXIS_PRIMARY_Y,
                       UI_VITALS_ECG_DISPLAY_MIN, UI_VITALS_ECG_DISPLAY_MAX);
    lv_chart_set_div_line_count(ui->vitals_chart, 5, 13);
    ui_vitals_apply_wave_style(ui->vitals_chart);
    ui->vitals_ecg_series = lv_chart_add_series(ui->vitals_chart, lv_color_hex(0x22C55E), LV_CHART_AXIS_PRIMARY_Y);
    if (ui->vitals_ecg_series != NULL)
    {
        lv_chart_set_all_value(ui->vitals_chart, ui->vitals_ecg_series, UI_VITALS_ECG_DISPLAY_MID);
    }

    label = lv_label_create(chart_panel);
    lv_label_set_text(label, UI_VITALS_PPG_CHART_TEXT);
    lv_obj_set_style_text_color(label, lv_color_hex(0x38BDF8), LV_PART_MAIN);
    lv_obj_set_style_text_font(label, ui_font_title(), LV_PART_MAIN);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, UI_VITALS_PPG_LABEL_Y);

    ui->vitals_ppg_chart = lv_chart_create(chart_panel);
    lv_obj_set_pos(ui->vitals_ppg_chart, UI_VITALS_WAVE_CHART_X, UI_VITALS_PPG_CHART_Y);
    lv_obj_set_size(ui->vitals_ppg_chart, UI_VITALS_WAVE_CHART_W, UI_VITALS_WAVE_CHART_H);
    lv_obj_clear_flag(ui->vitals_ppg_chart, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui->vitals_ppg_chart, lv_color_hex(0x07131A), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui->vitals_ppg_chart, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->vitals_ppg_chart, lv_color_hex(0x0E7490), LV_PART_MAIN);
    lv_obj_set_style_border_width(ui->vitals_ppg_chart, 1, LV_PART_MAIN);
    lv_obj_set_style_line_color(ui->vitals_ppg_chart, lv_color_hex(0x155E75), LV_PART_MAIN);
    lv_obj_set_style_line_opa(ui->vitals_ppg_chart, LV_OPA_60, LV_PART_MAIN);
    lv_chart_set_type(ui->vitals_ppg_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_update_mode(ui->vitals_ppg_chart, LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_point_count(ui->vitals_ppg_chart, UI_VITALS_CHART_POINTS);
    lv_chart_set_range(ui->vitals_ppg_chart, LV_CHART_AXIS_PRIMARY_Y,
                       UI_VITALS_PPG_DISPLAY_MIN, UI_VITALS_PPG_DISPLAY_MAX);
    lv_chart_set_div_line_count(ui->vitals_ppg_chart, 5, 13);
    ui_vitals_apply_wave_style(ui->vitals_ppg_chart);
    ui->vitals_ppg_series = lv_chart_add_series(ui->vitals_ppg_chart, lv_color_hex(0x38BDF8), LV_CHART_AXIS_PRIMARY_Y);
    if (ui->vitals_ppg_series != NULL)
    {
        lv_chart_set_all_value(ui->vitals_ppg_chart, ui->vitals_ppg_series, UI_VITALS_PPG_DISPLAY_MID);
    }

    ui->vitals_hr_label = lv_label_create(metric_panel);
    lv_label_set_text(ui->vitals_hr_label, UI_VITALS_HR_TEXT ": --");
    lv_obj_set_style_text_color(ui->vitals_hr_label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->vitals_hr_label, &ui_font_vitals_28, LV_PART_MAIN);
    lv_obj_set_width(ui->vitals_hr_label, 190);
    lv_obj_align(ui->vitals_hr_label, LV_ALIGN_TOP_MID, 0, 20);

    ui->vitals_spo2_label = lv_label_create(metric_panel);
    lv_label_set_text(ui->vitals_spo2_label, UI_VITALS_SPO2_TEXT ": --%");
    lv_obj_set_style_text_color(ui->vitals_spo2_label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->vitals_spo2_label, &ui_font_vitals_28, LV_PART_MAIN);
    lv_obj_set_width(ui->vitals_spo2_label, 190);
    lv_obj_align(ui->vitals_spo2_label, LV_ALIGN_TOP_MID, 0, 66);

    ui->vitals_resp_label = lv_label_create(metric_panel);
    lv_label_set_text(ui->vitals_resp_label, UI_VITALS_RESP_TEXT "\n--");
    lv_obj_set_style_text_color(ui->vitals_resp_label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->vitals_resp_label, &ui_font_vitals_28, LV_PART_MAIN);
    lv_obj_set_style_text_align(ui->vitals_resp_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_line_space(ui->vitals_resp_label, 1, LV_PART_MAIN);
    lv_obj_set_width(ui->vitals_resp_label, 190);
    lv_label_set_long_mode(ui->vitals_resp_label, LV_LABEL_LONG_WRAP);
    lv_obj_align(ui->vitals_resp_label, LV_ALIGN_TOP_MID, 0, 104);

    ui->vitals_pi_label = lv_label_create(metric_panel);
    lv_label_set_text(ui->vitals_pi_label, UI_VITALS_PI_TEXT "\n--%");
    lv_obj_set_style_text_color(ui->vitals_pi_label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->vitals_pi_label, &ui_font_vitals_28, LV_PART_MAIN);
    lv_obj_set_style_text_align(ui->vitals_pi_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_line_space(ui->vitals_pi_label, 1, LV_PART_MAIN);
    lv_obj_set_width(ui->vitals_pi_label, 190);
    lv_label_set_long_mode(ui->vitals_pi_label, LV_LABEL_LONG_WRAP);
    lv_obj_align(ui->vitals_pi_label, LV_ALIGN_TOP_MID, 0, 172);

    ui->vitals_status_label = lv_label_create(metric_panel);
    lv_label_set_text(ui->vitals_status_label, UI_VITALS_STATUS_TEXT ": --");
    lv_obj_set_style_text_color(ui->vitals_status_label, lv_color_hex(UI_COLOR_MUTED), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->vitals_status_label, &ui_font_vitals_28, LV_PART_MAIN);
    lv_obj_set_width(ui->vitals_status_label, 190);
    lv_label_set_long_mode(ui->vitals_status_label, LV_LABEL_LONG_WRAP);
    lv_obj_align(ui->vitals_status_label, LV_ALIGN_TOP_MID, 0, 230);

    ui->vitals_alarm_label = lv_label_create(metric_panel);
    lv_label_set_text(ui->vitals_alarm_label, "");
    lv_obj_set_style_text_color(ui->vitals_alarm_label, lv_color_hex(UI_COLOR_DANGER), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->vitals_alarm_label, &ui_font_vitals_28, LV_PART_MAIN);
    lv_obj_set_width(ui->vitals_alarm_label, 190);
    lv_label_set_long_mode(ui->vitals_alarm_label, LV_LABEL_LONG_WRAP);
    lv_obj_align(ui->vitals_alarm_label, LV_ALIGN_TOP_MID, 0, 262);

    ui->vitals_control_btn = lv_btn_create(metric_panel);
    lv_obj_set_size(ui->vitals_control_btn, 180, 56);
    lv_obj_align(ui->vitals_control_btn, LV_ALIGN_BOTTOM_MID, 0, -14);
    lv_obj_set_style_radius(ui->vitals_control_btn, 8, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->vitals_control_btn, lv_color_hex(UI_COLOR_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(ui->vitals_control_btn, lv_color_hex(UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(ui->vitals_control_btn, LV_GRAD_DIR_HOR, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui->vitals_control_btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui->vitals_control_btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->vitals_control_btn, lv_color_hex(0x7DD3FC), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(ui->vitals_control_btn, 3, LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(ui->vitals_control_btn, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(ui->vitals_control_btn, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->vitals_control_btn, lv_color_hex(UI_COLOR_PRIMARY_DARK), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_bg_grad_color(ui->vitals_control_btn, lv_color_hex(0x0F766E), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_translate_y(ui->vitals_control_btn, 2, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(ui->vitals_control_btn, ui_vitals_control_event_cb, LV_EVENT_CLICKED, ui);

    ui->vitals_control_label = lv_label_create(ui->vitals_control_btn);
    lv_label_set_text(ui->vitals_control_label, UI_VITALS_START_TEXT);
    lv_obj_set_width(ui->vitals_control_label, 160);
    lv_label_set_long_mode(ui->vitals_control_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(ui->vitals_control_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(ui->vitals_control_label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->vitals_control_label, &ui_font_diag_button_24, LV_PART_MAIN);
    lv_obj_center(ui->vitals_control_label);

    ui->vitals_detecting = 0U;
    ui_vitals_reset_display(ui);
    ui_vitals_update_control_button(ui);
}

void ui_vitals_enter(ui_state_t *ui)
{
    if (ui == NULL)
    {
        return;
    }

    ui->vitals_active = 1U;
    ui->vitals_detecting = app_vitals_detection_is_enabled();
    if (ui->vitals_detecting == 0U)
    {
        ui_vitals_reset_display(ui);
    }
    ui_vitals_update_control_button(ui);
}

void ui_vitals_exit(ui_state_t *ui)
{
    if (ui == NULL)
    {
        return;
    }

    ui->vitals_active = 0U;
}

void ui_vitals_process_message(ui_state_t *ui, const app_ui_msg_t *msg)
{
    if ((ui == NULL) || (msg == NULL) || (msg->type != APP_UI_MSG_VITALS))
    {
        return;
    }

    if (ui->vitals_detecting == 0U)
    {
        return;
    }

    if ((ui->vitals_chart != NULL) && (ui->vitals_ecg_series != NULL))
    {
        lv_chart_set_next_value(ui->vitals_chart, ui->vitals_ecg_series, ui_vitals_map_ecg_for_display(ui, msg));
    }
    if ((ui->vitals_ppg_chart != NULL) && (ui->vitals_ppg_series != NULL))
    {
        lv_chart_set_next_value(ui->vitals_ppg_chart, ui->vitals_ppg_series, ui_vitals_map_ppg_for_display(ui, msg));
    }

    ui_vitals_update_labels(ui, msg);
}

static void ui_vitals_apply_wave_style(lv_obj_t *chart)
{
    if (chart == NULL)
    {
        return;
    }

    lv_obj_set_style_line_width(chart, UI_VITALS_WAVE_LINE_WIDTH, LV_PART_ITEMS);
    lv_obj_set_style_width(chart, UI_VITALS_WAVE_POINT_SIZE, LV_PART_INDICATOR);
    lv_obj_set_style_height(chart, UI_VITALS_WAVE_POINT_SIZE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(chart, LV_OPA_TRANSP, LV_PART_INDICATOR);
    lv_obj_set_style_border_width(chart, 0, LV_PART_INDICATOR);
}

static void ui_vitals_close_event_cb(lv_event_t *e)
{
    (void)e;
    (void)app_speech_post_phrase(APP_SPEECH_PHRASE_CLOSE, 0U);
    ui_manager_switch_to(UI_SCREEN_MENU);
}

static void ui_vitals_control_event_cb(lv_event_t *e)
{
    ui_state_t *ui = (ui_state_t *)lv_event_get_user_data(e);

    if (ui == NULL)
    {
        return;
    }

    ui->vitals_detecting = ui->vitals_detecting ? 0U : 1U;
    if (ui->vitals_detecting == 0U)
    {
        (void)app_speech_post_phrase(APP_SPEECH_PHRASE_DETECT_DONE, 0U);
        app_vitals_detection_set_enabled(0U);
        ui_vitals_reset_display(ui);
    }
    else
    {
        (void)app_speech_post_phrase(APP_SPEECH_PHRASE_START_DETECT, 0U);
        ui_vitals_reset_display(ui);
        app_vitals_detection_set_enabled(1U);
    }

    ui_vitals_update_control_button(ui);
}

static void ui_vitals_add_grid_marks(lv_obj_t *parent)
{
    lv_obj_t *line;
    uint8_t i;

    for (i = 0U; i < 6U; i++)
    {
        line = lv_obj_create(parent);
        lv_obj_set_size(line, 720, 1);
        lv_obj_set_pos(line, 40, (lv_coord_t)(108 + i * 54));
        lv_obj_clear_flag(line, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_radius(line, 0, LV_PART_MAIN);
        lv_obj_set_style_border_width(line, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_color(line, lv_color_hex(0x2563EB), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(line, LV_OPA_10, LV_PART_MAIN);
    }

    for (i = 0U; i < 8U; i++)
    {
        line = lv_obj_create(parent);
        lv_obj_set_size(line, 1, 330);
        lv_obj_set_pos(line, (lv_coord_t)(58 + i * 96), 92);
        lv_obj_clear_flag(line, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_radius(line, 0, LV_PART_MAIN);
        lv_obj_set_style_border_width(line, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_color(line, lv_color_hex(0x14B8A6), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(line, LV_OPA_10, LV_PART_MAIN);
    }
}

static void ui_vitals_reset_display(ui_state_t *ui)
{
    if (ui == NULL)
    {
        return;
    }

    ui->vitals_ecg_ready = 0U;
    ui->vitals_ecg_baseline = UI_VITALS_ECG_DISPLAY_MID;
    ui->vitals_ecg_filtered = UI_VITALS_ECG_DISPLAY_MID;
    ui->vitals_ecg_envelope = UI_VITALS_ECG_ENVELOPE_INIT;
    ui->vitals_ppg_ready = 0U;
    ui->vitals_ppg_baseline = 0;
    ui->vitals_ppg_filtered = UI_VITALS_PPG_DISPLAY_MID;
    ui->vitals_ppg_envelope = UI_VITALS_PPG_ENVELOPE_INIT;

    if ((ui->vitals_chart != NULL) && (ui->vitals_ecg_series != NULL))
    {
        lv_chart_set_all_value(ui->vitals_chart, ui->vitals_ecg_series, UI_VITALS_ECG_DISPLAY_MID);
        lv_chart_refresh(ui->vitals_chart);
    }
    if ((ui->vitals_ppg_chart != NULL) && (ui->vitals_ppg_series != NULL))
    {
        lv_chart_set_all_value(ui->vitals_ppg_chart, ui->vitals_ppg_series, UI_VITALS_PPG_DISPLAY_MID);
        lv_chart_refresh(ui->vitals_ppg_chart);
    }
    if (ui->vitals_hr_label != NULL)
    {
        lv_label_set_text(ui->vitals_hr_label, UI_VITALS_HR_TEXT ": --");
        lv_obj_set_style_text_color(ui->vitals_hr_label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    }
    if (ui->vitals_spo2_label != NULL)
    {
        lv_label_set_text(ui->vitals_spo2_label, UI_VITALS_SPO2_TEXT ": --%");
        lv_obj_set_style_text_color(ui->vitals_spo2_label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    }
    if (ui->vitals_resp_label != NULL)
    {
        lv_label_set_text(ui->vitals_resp_label, UI_VITALS_RESP_TEXT "\n--");
        lv_obj_set_style_text_color(ui->vitals_resp_label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    }
    if (ui->vitals_pi_label != NULL)
    {
        lv_label_set_text(ui->vitals_pi_label, UI_VITALS_PI_TEXT "\n--%");
        lv_obj_set_style_text_color(ui->vitals_pi_label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    }
    if (ui->vitals_status_label != NULL)
    {
        lv_label_set_text(ui->vitals_status_label, UI_VITALS_STATUS_TEXT ": --");
        lv_obj_set_style_text_color(ui->vitals_status_label, lv_color_hex(UI_COLOR_MUTED), LV_PART_MAIN);
    }
    if (ui->vitals_alarm_label != NULL)
    {
        lv_label_set_text(ui->vitals_alarm_label, "");
    }
}

static void ui_vitals_update_control_button(ui_state_t *ui)
{
    if ((ui == NULL) || (ui->vitals_control_btn == NULL) || (ui->vitals_control_label == NULL))
    {
        return;
    }

    if (ui->vitals_detecting != 0U)
    {
        lv_label_set_text(ui->vitals_control_label, UI_VITALS_DONE_TEXT);
        lv_obj_set_style_bg_color(ui->vitals_control_btn, lv_color_hex(UI_COLOR_DANGER), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_color(ui->vitals_control_btn, lv_color_hex(0xFB7185), LV_PART_MAIN);
        lv_obj_set_style_border_color(ui->vitals_control_btn, lv_color_hex(0xFDA4AF), LV_PART_MAIN);
        lv_obj_set_style_bg_color(ui->vitals_control_btn, lv_color_hex(0xBE123C), LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_set_style_bg_grad_color(ui->vitals_control_btn, lv_color_hex(0xF43F5E), LV_PART_MAIN | LV_STATE_PRESSED);
        if (ui->vitals_status_label != NULL)
        {
            lv_label_set_text(ui->vitals_status_label, UI_VITALS_STATUS_TEXT ": " UI_VITALS_NOT_READY_TEXT);
            lv_obj_set_style_text_color(ui->vitals_status_label, lv_color_hex(UI_COLOR_WARN), LV_PART_MAIN);
        }
    }
    else
    {
        lv_label_set_text(ui->vitals_control_label, UI_VITALS_START_TEXT);
        lv_obj_set_style_bg_color(ui->vitals_control_btn, lv_color_hex(UI_COLOR_PRIMARY), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_color(ui->vitals_control_btn, lv_color_hex(UI_COLOR_ACCENT), LV_PART_MAIN);
        lv_obj_set_style_border_color(ui->vitals_control_btn, lv_color_hex(0x7DD3FC), LV_PART_MAIN);
        lv_obj_set_style_bg_color(ui->vitals_control_btn, lv_color_hex(UI_COLOR_PRIMARY_DARK), LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_set_style_bg_grad_color(ui->vitals_control_btn, lv_color_hex(0x0F766E), LV_PART_MAIN | LV_STATE_PRESSED);
    }
}

static lv_coord_t ui_vitals_map_ecg_for_display(ui_state_t *ui, const app_ui_msg_t *msg)
{
    int32_t raw_i;
    int32_t delta;
    int32_t abs_delta;
    int32_t env;
    int32_t display_delta;
    int32_t display;

    if ((ui == NULL) || (msg == NULL))
    {
        return (lv_coord_t)UI_VITALS_ECG_DISPLAY_MID;
    }

    if ((msg->ad8232_ok == 0U) ||
        (msg->ecg_lead_off != 0U) ||
        (msg->ecg_value <= UI_VITALS_ECG_RAIL_LOW) ||
        (msg->ecg_value >= UI_VITALS_ECG_RAIL_HIGH))
    {
        ui->vitals_ecg_ready = 0U;
        ui->vitals_ecg_baseline = UI_VITALS_ECG_DISPLAY_MID;
        ui->vitals_ecg_filtered = UI_VITALS_ECG_DISPLAY_MID;
        ui->vitals_ecg_envelope = UI_VITALS_ECG_ENVELOPE_INIT;
        return (lv_coord_t)ui->vitals_ecg_filtered;
    }

    raw_i = (int32_t)msg->ecg_filtered;
    if (ui->vitals_ecg_ready == 0U)
    {
        ui->vitals_ecg_baseline = raw_i;
        ui->vitals_ecg_filtered = UI_VITALS_ECG_DISPLAY_MID;
        ui->vitals_ecg_envelope = UI_VITALS_ECG_ENVELOPE_INIT;
        ui->vitals_ecg_ready = 1U;
    }

    /*
     * Keep the QRS complex visible without magnifying slow baseline wander.
     * The AD8232 driver has already removed the long drift; this display
     * baseline removes the remaining low-frequency swing from motion/contact.
     */
    ui->vitals_ecg_baseline = ((ui->vitals_ecg_baseline * (UI_VITALS_ECG_BASELINE_DIV - 1)) +
                               raw_i) / UI_VITALS_ECG_BASELINE_DIV;
    delta = raw_i - ui->vitals_ecg_baseline;
    if (delta > UI_VITALS_ECG_RAW_LIMIT)
    {
        delta = UI_VITALS_ECG_RAW_LIMIT;
    }
    else if (delta < -UI_VITALS_ECG_RAW_LIMIT)
    {
        delta = -UI_VITALS_ECG_RAW_LIMIT;
    }

    abs_delta = (delta >= 0) ? delta : -delta;
    if (abs_delta > ui->vitals_ecg_envelope)
    {
        ui->vitals_ecg_envelope = ((ui->vitals_ecg_envelope * 5) + (abs_delta * 3)) / 8;
    }
    else
    {
        ui->vitals_ecg_envelope = ((ui->vitals_ecg_envelope * 47) + abs_delta) / 48;
    }
    env = ui->vitals_ecg_envelope;
    if (env < UI_VITALS_ECG_ENVELOPE_MIN)
    {
        env = UI_VITALS_ECG_ENVELOPE_MIN;
    }

    display_delta = (delta * UI_VITALS_ECG_DISPLAY_TARGET) / env;
    if (display_delta > UI_VITALS_ECG_DISPLAY_TARGET)
    {
        display_delta = UI_VITALS_ECG_DISPLAY_TARGET;
    }
    else if (display_delta < -UI_VITALS_ECG_DISPLAY_TARGET)
    {
        display_delta = -UI_VITALS_ECG_DISPLAY_TARGET;
    }

    display = UI_VITALS_ECG_DISPLAY_MID + display_delta;
    if (display < UI_VITALS_ECG_DISPLAY_MIN)
    {
        display = UI_VITALS_ECG_DISPLAY_MIN;
    }
    else if (display > UI_VITALS_ECG_DISPLAY_MAX)
    {
        display = UI_VITALS_ECG_DISPLAY_MAX;
    }

    ui->vitals_ecg_filtered = (ui->vitals_ecg_filtered + (display * 3)) / 4;
    return (lv_coord_t)ui->vitals_ecg_filtered;
}

static lv_coord_t ui_vitals_map_ppg_for_display(ui_state_t *ui, const app_ui_msg_t *msg)
{
    int32_t raw_i;
    int32_t abs_raw;
    int32_t delta;
    int32_t abs_delta;
    int32_t env;
    int32_t display_delta;
    int32_t display;

    if ((ui == NULL) || (msg == NULL))
    {
        return (lv_coord_t)UI_VITALS_PPG_DISPLAY_MID;
    }

    raw_i = msg->ppg_value;
    abs_raw = (raw_i >= 0) ? raw_i : -raw_i;
    if ((msg->max30102_ok == 0U) ||
        ((msg->value0 == 0U) && (abs_raw < UI_VITALS_PPG_ENVELOPE_INIT)))
    {
        ui->vitals_ppg_ready = 0U;
        ui->vitals_ppg_baseline = 0;
        ui->vitals_ppg_filtered = UI_VITALS_PPG_DISPLAY_MID;
        ui->vitals_ppg_envelope = UI_VITALS_PPG_ENVELOPE_INIT;
        return (lv_coord_t)ui->vitals_ppg_filtered;
    }

    if (ui->vitals_ppg_ready == 0U)
    {
        ui->vitals_ppg_baseline = raw_i;
        ui->vitals_ppg_filtered = UI_VITALS_PPG_DISPLAY_MID;
        ui->vitals_ppg_envelope = UI_VITALS_PPG_ENVELOPE_INIT;
        ui->vitals_ppg_ready = 1U;
    }

    ui->vitals_ppg_baseline = ((ui->vitals_ppg_baseline * 31) + raw_i) / 32;
    delta = raw_i - ui->vitals_ppg_baseline;
    if (delta > UI_VITALS_PPG_RAW_LIMIT)
    {
        delta = UI_VITALS_PPG_RAW_LIMIT;
    }
    else if (delta < -UI_VITALS_PPG_RAW_LIMIT)
    {
        delta = -UI_VITALS_PPG_RAW_LIMIT;
    }

    abs_delta = (delta >= 0) ? delta : -delta;
    ui->vitals_ppg_envelope = ((ui->vitals_ppg_envelope * 15) + abs_delta) / 16;
    env = ui->vitals_ppg_envelope;
    if (env < UI_VITALS_PPG_ENVELOPE_MIN)
    {
        env = UI_VITALS_PPG_ENVELOPE_MIN;
    }

    display_delta = (delta * UI_VITALS_PPG_DISPLAY_TARGET) / env;
    if (display_delta > UI_VITALS_PPG_DISPLAY_TARGET)
    {
        display_delta = UI_VITALS_PPG_DISPLAY_TARGET;
    }
    else if (display_delta < -UI_VITALS_PPG_DISPLAY_TARGET)
    {
        display_delta = -UI_VITALS_PPG_DISPLAY_TARGET;
    }

    display = UI_VITALS_PPG_DISPLAY_MID + display_delta;
    if (display < UI_VITALS_PPG_DISPLAY_MIN)
    {
        display = UI_VITALS_PPG_DISPLAY_MIN;
    }
    else if (display > UI_VITALS_PPG_DISPLAY_MAX)
    {
        display = UI_VITALS_PPG_DISPLAY_MAX;
    }

    ui->vitals_ppg_filtered = (ui->vitals_ppg_filtered + display) / 2;
    return (lv_coord_t)ui->vitals_ppg_filtered;
}

static void ui_vitals_update_labels(ui_state_t *ui, const app_ui_msg_t *msg)
{
    uint8_t abnormal;
    char text[64];

    abnormal = 0U;
    if ((msg->heart_rate_valid != 0U) &&
        ((msg->heart_rate_bpm < UI_VITALS_HR_LOW_BPM) ||
         (msg->heart_rate_bpm > UI_VITALS_HR_HIGH_BPM)))
    {
        abnormal = 1U;
    }
    if ((msg->value0 != 0U) &&
        (msg->spo2_valid != 0U) &&
        (msg->spo2_percent < UI_VITALS_SPO2_LOW))
    {
        abnormal = 1U;
    }

    if (ui->vitals_hr_label != NULL)
    {
        if (msg->heart_rate_valid != 0U)
        {
            snprintf(text, sizeof(text), UI_VITALS_HR_TEXT ": %u", msg->heart_rate_bpm);
        }
        else
        {
            snprintf(text, sizeof(text), UI_VITALS_HR_TEXT ": --");
        }
        lv_label_set_text(ui->vitals_hr_label, text);
        lv_obj_set_style_text_color(ui->vitals_hr_label,
                                    (abnormal != 0U) ? lv_color_hex(UI_COLOR_WARN) : lv_color_hex(UI_COLOR_TEXT),
                                    LV_PART_MAIN);
    }

    if (ui->vitals_spo2_label != NULL)
    {
        if ((msg->value0 != 0U) && (msg->spo2_valid != 0U))
        {
            snprintf(text, sizeof(text), UI_VITALS_SPO2_TEXT ": %u%%", msg->spo2_percent);
        }
        else
        {
            snprintf(text, sizeof(text), UI_VITALS_SPO2_TEXT ": --%%");
        }
        lv_label_set_text(ui->vitals_spo2_label, text);
        lv_obj_set_style_text_color(ui->vitals_spo2_label,
                                    ((msg->value0 != 0U) &&
                                     (msg->spo2_valid != 0U) &&
                                     (msg->spo2_percent < UI_VITALS_SPO2_LOW)) ?
                                    lv_color_hex(UI_COLOR_WARN) : lv_color_hex(UI_COLOR_TEXT),
                                    LV_PART_MAIN);
    }

    if (ui->vitals_resp_label != NULL)
    {
        if (msg->resp_rate_valid != 0U)
        {
            snprintf(text, sizeof(text), UI_VITALS_RESP_TEXT "\n%u", msg->resp_rate_bpm);
        }
        else
        {
            snprintf(text, sizeof(text), UI_VITALS_RESP_TEXT "\n--");
        }
        lv_label_set_text(ui->vitals_resp_label, text);
        lv_obj_set_style_text_color(ui->vitals_resp_label,
                                    ((msg->resp_rate_valid != 0U) &&
                                     ((msg->resp_rate_bpm < 10U) || (msg->resp_rate_bpm > 24U))) ?
                                    lv_color_hex(UI_COLOR_WARN) : lv_color_hex(UI_COLOR_TEXT),
                                    LV_PART_MAIN);
    }

    if (ui->vitals_pi_label != NULL)
    {
        if (msg->perf_index_valid != 0U)
        {
            snprintf(text, sizeof(text), UI_VITALS_PI_TEXT "\n%u.%02u%%",
                     (unsigned int)(msg->perf_index_x100 / 100U),
                     (unsigned int)(msg->perf_index_x100 % 100U));
        }
        else
        {
            snprintf(text, sizeof(text), UI_VITALS_PI_TEXT "\n--%%");
        }
        lv_label_set_text(ui->vitals_pi_label, text);
        lv_obj_set_style_text_color(ui->vitals_pi_label,
                                    (msg->perf_index_valid != 0U) ? lv_color_hex(0xF59E0B) : lv_color_hex(UI_COLOR_TEXT),
                                    LV_PART_MAIN);
    }

    if (ui->vitals_status_label != NULL)
    {
        if ((msg->ad8232_ok == 0U) || (msg->max30102_ok == 0U))
        {
            lv_label_set_text(ui->vitals_status_label, UI_VITALS_STATUS_TEXT ": " UI_VITALS_NOT_READY_TEXT);
            lv_obj_set_style_text_color(ui->vitals_status_label, lv_color_hex(UI_COLOR_WARN), LV_PART_MAIN);
        }
        else if (msg->value0 == 0U)
        {
            lv_label_set_text(ui->vitals_status_label, UI_VITALS_STATUS_TEXT ": " UI_VITALS_NO_FINGER_TEXT);
            lv_obj_set_style_text_color(ui->vitals_status_label, lv_color_hex(UI_COLOR_MUTED), LV_PART_MAIN);
        }
        else if (abnormal != 0U)
        {
            lv_label_set_text(ui->vitals_status_label, UI_VITALS_STATUS_TEXT ": " UI_VITALS_ABNORMAL_TEXT);
            lv_obj_set_style_text_color(ui->vitals_status_label, lv_color_hex(UI_COLOR_WARN), LV_PART_MAIN);
        }
        else
        {
            lv_label_set_text(ui->vitals_status_label, UI_VITALS_STATUS_TEXT ": " UI_VITALS_NORMAL_TEXT);
            lv_obj_set_style_text_color(ui->vitals_status_label, lv_color_hex(UI_COLOR_OK), LV_PART_MAIN);
        }
    }

    if (ui->vitals_alarm_label != NULL)
    {
        if (msg->vitals_alarm != 0U)
        {
            if ((msg->value0 != 0U) &&
                (msg->spo2_valid != 0U) &&
                (msg->spo2_percent < UI_VITALS_SPO2_LOW))
            {
                lv_label_set_text(ui->vitals_alarm_label, UI_VITALS_ALARM_TEXT ": " UI_VITALS_SPO2_LOW_TEXT);
            }
            else
            {
                lv_label_set_text(ui->vitals_alarm_label, UI_VITALS_ALARM_TEXT ": " UI_VITALS_HR_ABN_TEXT);
            }
        }
        else
        {
            lv_label_set_text(ui->vitals_alarm_label, "");
        }
    }
}
