#include "ui_common.h"

#include <string.h>
#include "app_verify.h"
#include "ui_font_16.h"
#include "ui_font_24.h"
#include "ui_font_48.h"

ui_state_t g_ui;

static lv_style_t g_screen_style;
static lv_style_t g_panel_style;
static lv_style_t g_button_style;
static lv_style_t g_button_pressed_style;
static lv_style_t g_close_button_style;
static lv_style_t g_badge_style;
static uint8_t g_styles_ready;

static void ui_styles_init(void);
static lv_obj_t *ui_screen_from_id(ui_screen_t screen);
static void ui_screen_enter(ui_screen_t screen);
static void ui_screen_exit(ui_screen_t screen);

const lv_font_t *ui_font_text(void)
{
    return &ui_font_16;
}

const lv_font_t *ui_font_title(void)
{
    return &ui_font_24;
}

const lv_font_t *ui_font_hero(void)
{
    return &ui_font_48;
}

void ui_manager_init(void)
{
    memset(&g_ui, 0, sizeof(g_ui));
    ui_styles_init();

    g_ui.scr_boot = lv_obj_create(NULL);
    g_ui.scr_menu = lv_obj_create(NULL);
    g_ui.scr_diagnosis = lv_obj_create(NULL);
    g_ui.scr_settings = lv_obj_create(NULL);
    g_ui.scr_bt_connect = lv_obj_create(NULL);
    g_ui.scr_vitals = lv_obj_create(NULL);
    g_ui.current = UI_SCREEN_BOOT;
    g_ui.model_loaded = 1U;

    ui_boot_create(&g_ui);
    ui_menu_create(&g_ui);
    ui_diagnosis_create(&g_ui);
    ui_settings_create(&g_ui);
    ui_vitals_create(&g_ui);

    g_ui.fps_last_tick = lv_tick_get();
    g_ui.status_last_tick = lv_tick_get();

    lv_scr_load(g_ui.scr_boot);
    ui_boot_enter(&g_ui);
}

void ui_manager_tick(void)
{
    uint32_t now = lv_tick_get();
    uint32_t elapsed;

    g_ui.fps_frame_count++;
    elapsed = now - g_ui.fps_last_tick;
    if (elapsed >= 1000U)
    {
        g_ui.fps = (g_ui.fps_frame_count * 1000U) / elapsed;
        g_ui.fps_frame_count = 0U;
        g_ui.fps_last_tick = now;
    }

    if ((g_ui.current == UI_SCREEN_MENU) && ((now - g_ui.status_last_tick) >= 250U))
    {
        ui_menu_update_status(&g_ui);
        g_ui.status_last_tick = now;
    }
}

void ui_manager_process_message(const app_ui_msg_t *msg)
{
    if (msg == NULL)
    {
        return;
    }

    if (g_ui.current == UI_SCREEN_MENU)
    {
        if ((msg->type == APP_UI_MSG_SYSTEM) ||
            (msg->type == APP_UI_MSG_SPEECH) ||
            (msg->type == APP_UI_MSG_BLE_RX))
        {
            ui_menu_update_status(&g_ui);
        }
    }
    else if (g_ui.current == UI_SCREEN_DIAGNOSIS)
    {
        ui_diagnosis_process_message(&g_ui, msg);
    }
    else if ((g_ui.current == UI_SCREEN_BT_CONNECT) || (g_ui.current == UI_SCREEN_SETTINGS))
    {
        ui_settings_process_message(&g_ui, msg);
    }
    else if (g_ui.current == UI_SCREEN_VITALS)
    {
        ui_vitals_process_message(&g_ui, msg);
    }
}

void ui_manager_switch_to(ui_screen_t screen)
{
    lv_obj_t *target;

    if (screen == g_ui.current)
    {
        return;
    }

    target = ui_screen_from_id(screen);
    if (target == NULL)
    {
        return;
    }

    ui_screen_exit(g_ui.current);
    g_ui.current = screen;

    lv_scr_load(target);
    ui_screen_enter(screen);
    lv_obj_invalidate(target);
    lv_refr_now(lv_disp_get_default());
}

ui_screen_t ui_manager_current_screen(void)
{
    return g_ui.current;
}

void ui_common_apply_screen_style(lv_obj_t *scr)
{
    lv_obj_add_style(scr, &g_screen_style, LV_PART_MAIN);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
}

lv_obj_t *ui_common_create_panel(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *panel = lv_obj_create(parent);

    lv_obj_add_style(panel, &g_panel_style, LV_PART_MAIN);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(panel, x, y);
    lv_obj_set_size(panel, w, h);

    return panel;
}

lv_obj_t *ui_common_create_title_bar(lv_obj_t *scr, const char *title, lv_event_cb_t close_cb)
{
    lv_obj_t *bar;
    lv_obj_t *label;
    lv_obj_t *btn;
    lv_obj_t *x_label;
    lv_coord_t width = lv_disp_get_hor_res(lv_disp_get_default());

    bar = lv_obj_create(scr);
    lv_obj_set_size(bar, width, 58);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(bar, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(UI_COLOR_SURFACE), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(bar, lv_color_hex(0x1F2937), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(bar, LV_GRAD_DIR_HOR, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(bar, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(bar, lv_color_hex(0x334155), LV_PART_MAIN);
    lv_obj_set_style_pad_all(bar, 0, LV_PART_MAIN);

    label = lv_label_create(bar);
    lv_label_set_text(label, title);
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(label, ui_font_title(), LV_PART_MAIN);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);

    if (close_cb != NULL)
    {
        btn = lv_btn_create(bar);
        lv_obj_add_style(btn, &g_close_button_style, LV_PART_MAIN);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0xB91C1C), LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_set_style_translate_y(btn, 1, LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_set_size(btn, 78, 50);
        lv_obj_align(btn, LV_ALIGN_RIGHT_MID, -18, 0);
        lv_obj_add_event_cb(btn, close_cb, LV_EVENT_CLICKED, NULL);

        x_label = lv_label_create(btn);
        lv_label_set_text(x_label, "X");
        lv_obj_set_style_text_color(x_label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_text_font(x_label, ui_font_title(), LV_PART_MAIN);
        lv_obj_center(x_label);
    }

    return bar;
}

lv_obj_t *ui_common_create_title_bar_ex(lv_obj_t *scr, const char *title, lv_event_cb_t close_cb, const lv_font_t *font)
{
    lv_obj_t *bar;
    lv_obj_t *label;
    lv_obj_t *btn;
    lv_obj_t *x_label;
    lv_coord_t width = lv_disp_get_hor_res(lv_disp_get_default());

    bar = lv_obj_create(scr);
    lv_obj_set_size(bar, width, 58);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(bar, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(UI_COLOR_SURFACE), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(bar, lv_color_hex(0x1F2937), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(bar, LV_GRAD_DIR_HOR, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(bar, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(bar, lv_color_hex(0x334155), LV_PART_MAIN);
    lv_obj_set_style_pad_all(bar, 0, LV_PART_MAIN);

    label = lv_label_create(bar);
    lv_label_set_text(label, title);
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(label, (font != NULL) ? font : ui_font_title(), LV_PART_MAIN);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);

    if (close_cb != NULL)
    {
        btn = lv_btn_create(bar);
        lv_obj_add_style(btn, &g_close_button_style, LV_PART_MAIN);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0xB91C1C), LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_set_style_translate_y(btn, 1, LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_set_size(btn, 78, 50);
        lv_obj_align(btn, LV_ALIGN_RIGHT_MID, -18, 0);
        lv_obj_add_event_cb(btn, close_cb, LV_EVENT_CLICKED, NULL);

        x_label = lv_label_create(btn);
        lv_label_set_text(x_label, "X");
        lv_obj_set_style_text_color(x_label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_text_font(x_label, ui_font_title(), LV_PART_MAIN);
        lv_obj_center(x_label);
    }

    return bar;
}

lv_obj_t *ui_common_create_menu_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y, lv_event_cb_t cb)
{
    lv_obj_t *btn;
    lv_obj_t *label;

    btn = lv_btn_create(parent);
    lv_obj_add_style(btn, &g_button_style, LV_PART_MAIN);
    lv_obj_add_style(btn, &g_button_pressed_style, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_size(btn, 300, 82);
    lv_obj_set_pos(btn, x, y);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);

    label = lv_label_create(btn);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_text_font(label, ui_font_title(), LV_PART_MAIN);
    lv_obj_center(label);

    return btn;
}

lv_obj_t *ui_common_create_status_badge(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, const char *text)
{
    lv_obj_t *badge;
    lv_obj_t *label;

    badge = lv_obj_create(parent);
    lv_obj_add_style(badge, &g_badge_style, LV_PART_MAIN);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(badge, x, y);
    lv_obj_set_size(badge, w, 42);

    label = lv_label_create(badge);
    lv_label_set_text(label, text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(label, (lv_coord_t)(w - 8));
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(label, ui_font_text(), LV_PART_MAIN);
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_MUTED), LV_PART_MAIN);
    lv_obj_center(label);

    return label;
}

void ui_common_set_label_text(lv_obj_t *label, const char *text, lv_color_t color)
{
    if (label == NULL)
    {
        return;
    }

    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, color, LV_PART_MAIN);
    lv_obj_set_style_text_font(label, ui_font_text(), LV_PART_MAIN);
}

static void ui_styles_init(void)
{
    if (g_styles_ready)
    {
        return;
    }

    lv_style_init(&g_screen_style);
    lv_style_set_bg_color(&g_screen_style, lv_color_hex(UI_COLOR_BG));
    lv_style_set_bg_grad_color(&g_screen_style, lv_color_hex(0x111827));
    lv_style_set_bg_grad_dir(&g_screen_style, LV_GRAD_DIR_VER);
    lv_style_set_bg_opa(&g_screen_style, LV_OPA_COVER);

    lv_style_init(&g_panel_style);
    lv_style_set_bg_color(&g_panel_style, lv_color_hex(UI_COLOR_PANEL));
    lv_style_set_bg_opa(&g_panel_style, LV_OPA_COVER);
    lv_style_set_radius(&g_panel_style, 8);
    lv_style_set_border_width(&g_panel_style, 1);
    lv_style_set_border_color(&g_panel_style, lv_color_hex(0x334155));
    lv_style_set_pad_all(&g_panel_style, 0);

    lv_style_init(&g_button_style);
    lv_style_set_bg_color(&g_button_style, lv_color_hex(UI_COLOR_PRIMARY));
    lv_style_set_bg_grad_color(&g_button_style, lv_color_hex(UI_COLOR_ACCENT));
    lv_style_set_bg_grad_dir(&g_button_style, LV_GRAD_DIR_HOR);
    lv_style_set_bg_opa(&g_button_style, LV_OPA_COVER);
    lv_style_set_radius(&g_button_style, 8);
    lv_style_set_border_width(&g_button_style, 1);
    lv_style_set_border_color(&g_button_style, lv_color_hex(0x7DD3FC));
    lv_style_set_shadow_width(&g_button_style, 3);
    lv_style_set_shadow_opa(&g_button_style, LV_OPA_20);
    lv_style_set_shadow_color(&g_button_style, lv_color_hex(0x000000));

    lv_style_init(&g_button_pressed_style);
    lv_style_set_bg_color(&g_button_pressed_style, lv_color_hex(UI_COLOR_PRIMARY_DARK));
    lv_style_set_bg_grad_color(&g_button_pressed_style, lv_color_hex(0x0F766E));
    lv_style_set_translate_y(&g_button_pressed_style, 2);

    lv_style_init(&g_close_button_style);
    lv_style_set_bg_color(&g_close_button_style, lv_color_hex(UI_COLOR_DANGER));
    lv_style_set_bg_opa(&g_close_button_style, LV_OPA_COVER);
    lv_style_set_radius(&g_close_button_style, 4);
    lv_style_set_shadow_width(&g_close_button_style, 0);

    lv_style_init(&g_badge_style);
    lv_style_set_bg_color(&g_badge_style, lv_color_hex(0x0B1220));
    lv_style_set_bg_opa(&g_badge_style, LV_OPA_COVER);
    lv_style_set_radius(&g_badge_style, 8);
    lv_style_set_border_width(&g_badge_style, 1);
    lv_style_set_border_color(&g_badge_style, lv_color_hex(0x334155));
    lv_style_set_pad_all(&g_badge_style, 0);

    g_styles_ready = 1U;
}

static lv_obj_t *ui_screen_from_id(ui_screen_t screen)
{
    switch (screen)
    {
        case UI_SCREEN_BOOT: return g_ui.scr_boot;
        case UI_SCREEN_MENU: return g_ui.scr_menu;
        case UI_SCREEN_DIAGNOSIS: return g_ui.scr_diagnosis;
        case UI_SCREEN_SETTINGS: return g_ui.scr_settings;
        case UI_SCREEN_BT_CONNECT: return g_ui.scr_bt_connect;
        case UI_SCREEN_VITALS: return g_ui.scr_vitals;
        default: return NULL;
    }
}

static void ui_screen_enter(ui_screen_t screen)
{
    switch (screen)
    {
        case UI_SCREEN_BOOT:
            ui_boot_enter(&g_ui);
            break;

        case UI_SCREEN_MENU:
            ui_menu_enter(&g_ui);
            break;

        case UI_SCREEN_DIAGNOSIS:
            ui_diagnosis_enter(&g_ui);
            break;

        case UI_SCREEN_SETTINGS:
            ui_settings_enter(&g_ui);
            break;

        case UI_SCREEN_BT_CONNECT:
            ui_settings_bt_connect_enter(&g_ui);
            break;

        case UI_SCREEN_VITALS:
            ui_vitals_enter(&g_ui);
            break;

        default:
            break;
    }
}

static void ui_screen_exit(ui_screen_t screen)
{
    switch (screen)
    {
        case UI_SCREEN_BOOT:
            ui_boot_exit(&g_ui);
            break;

        case UI_SCREEN_MENU:
            ui_menu_exit(&g_ui);
            break;

        case UI_SCREEN_DIAGNOSIS:
            ui_diagnosis_exit(&g_ui);
            break;

        case UI_SCREEN_SETTINGS:
            ui_settings_exit(&g_ui);
            break;

        case UI_SCREEN_BT_CONNECT:
            ui_settings_bt_connect_exit(&g_ui);
            break;

        case UI_SCREEN_VITALS:
            ui_vitals_exit(&g_ui);
            break;

        default:
            break;
    }
}
