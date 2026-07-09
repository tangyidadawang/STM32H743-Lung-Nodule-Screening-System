#include "ui_common.h"

#include "app_runtime.h"
#include "ui_font_diag_22.h"

static const char *g_boot_texts[] = {
    "\xE7\xB3\xBB\xE7\xBB\x9F\xE6\x97\xB6\xE9\x92\x9F \xE5\x88\x9D\xE5\xA7\x8B\xE5\x8C\x96\xE5\xAE\x8C\xE6\x88\x90",
    "SDRAM \xE5\x8A\xA0\xE8\xBD\xBD\xE5\xAE\x8C\xE6\x88\x90",
    "LTDC \xE5\x8A\xA0\xE8\xBD\xBD\xE5\xAE\x8C\xE6\x88\x90",
    "LVGL \xE5\x8A\xA0\xE8\xBD\xBD\xE5\xAE\x8C\xE6\x88\x90",
    "UART \xE4\xBC\xA0\xE6\x84\x9F\xE5\x99\xA8\xE6\xA3\x80\xE6\xB5\x8B\xE5\xAE\x8C\xE6\x88\x90",
    "AI \xE6\xA8\xA1\xE5\x9E\x8B\xE5\x8A\xA0\xE8\xBD\xBD\xE5\xAE\x8C\xE6\x88\x90",
    "\xE7\xB3\xBB\xE7\xBB\x9F\xE5\x87\x86\xE5\xA4\x87\xE5\xAE\x8C\xE6\x88\x90"
};

static void ui_boot_timer_cb(lv_timer_t *timer);
static void ui_boot_create_logo_node(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t size, uint32_t color);

void ui_boot_create(ui_state_t *ui)
{
    lv_obj_t *scr;
    lv_obj_t *logo;
    lv_obj_t *logo_label;
    lv_obj_t *title;
    lv_obj_t *bar_bg;
    lv_obj_t *core_line;

    scr = ui->scr_boot;
    ui_common_apply_screen_style(scr);

    ui->boot_logo_ring = lv_obj_create(scr);
    lv_obj_set_size(ui->boot_logo_ring, 152, 152);
    lv_obj_align(ui->boot_logo_ring, LV_ALIGN_TOP_MID, 0, 22);
    lv_obj_clear_flag(ui->boot_logo_ring, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(ui->boot_logo_ring, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui->boot_logo_ring, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui->boot_logo_ring, 7, LV_PART_MAIN);
    lv_obj_set_style_border_color(ui->boot_logo_ring, lv_color_hex(0x7DD3FC), LV_PART_MAIN);

    logo = lv_obj_create(scr);
    lv_obj_set_size(logo, 122, 122);
    lv_obj_align(logo, LV_ALIGN_TOP_MID, 0, 37);
    lv_obj_clear_flag(logo, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(logo, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(logo, lv_color_hex(UI_COLOR_PRIMARY_DARK), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(logo, lv_color_hex(UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(logo, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(logo, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(logo, 5, LV_PART_MAIN);
    lv_obj_set_style_border_color(logo, lv_color_hex(0xBAE6FD), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(logo, 6, LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(logo, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(logo, lv_color_hex(0x000000), LV_PART_MAIN);

    core_line = lv_obj_create(logo);
    lv_obj_set_size(core_line, 88, 4);
    lv_obj_align(core_line, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(core_line, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(core_line, 2, LV_PART_MAIN);
    lv_obj_set_style_border_width(core_line, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(core_line, lv_color_hex(0xBAE6FD), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(core_line, LV_OPA_50, LV_PART_MAIN);

    core_line = lv_obj_create(logo);
    lv_obj_set_size(core_line, 4, 88);
    lv_obj_align(core_line, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(core_line, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(core_line, 2, LV_PART_MAIN);
    lv_obj_set_style_border_width(core_line, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(core_line, lv_color_hex(0xBAE6FD), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(core_line, LV_OPA_50, LV_PART_MAIN);

    ui_boot_create_logo_node(logo, 18, 20, 10, 0xFDE68A);
    ui_boot_create_logo_node(logo, 92, 24, 8, 0x86EFAC);
    ui_boot_create_logo_node(logo, 20, 88, 8, 0xFCA5A5);
    ui_boot_create_logo_node(logo, 92, 86, 10, 0xC4B5FD);

    logo_label = lv_label_create(logo);
    lv_label_set_text(logo_label, "AI");
    lv_obj_set_style_text_color(logo_label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_text_font(logo_label, ui_font_hero(), LV_PART_MAIN);
    lv_obj_center(logo_label);

    title = lv_label_create(scr);
    lv_label_set_text(title, "AI\xE8\xA7\xA6\xE8\xA7\x89\xE6\x99\xBA\xE8\x83\xBD\xE8\x82\xBA\xE7\xBB\x93\xE8\x8A\x82\xE7\xAD\x9B\xE6\x9F\xA5\xE5\xAE\x9A\xE4\xBD\x8D\xE7\xB3\xBB\xE7\xBB\x9F");
    lv_obj_set_width(title, 800);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(title, lv_color_hex(UI_COLOR_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, ui_font_hero(), LV_PART_MAIN);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 180);

    ui->boot_spinner = lv_label_create(scr);
    lv_label_set_text(ui->boot_spinner, "Loading...");
    lv_obj_set_style_text_color(ui->boot_spinner, lv_color_hex(0xBAE6FD), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->boot_spinner, ui_font_title(), LV_PART_MAIN);
    lv_obj_align(ui->boot_spinner, LV_ALIGN_TOP_MID, 0, 268);

    bar_bg = ui_common_create_panel(scr, 190, 328, 420, 22);
    lv_obj_set_style_radius(bar_bg, 11, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar_bg, lv_color_hex(0x0B1220), LV_PART_MAIN);

    ui->boot_bar = lv_bar_create(scr);
    lv_obj_set_size(ui->boot_bar, 420, 22);
    lv_obj_set_pos(ui->boot_bar, 190, 328);
    lv_bar_set_range(ui->boot_bar, 0, 100);
    lv_bar_set_value(ui->boot_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_anim_time(ui->boot_bar, 140, LV_PART_MAIN);
    lv_obj_set_style_radius(ui->boot_bar, 11, LV_PART_MAIN);
    lv_obj_set_style_radius(ui->boot_bar, 11, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(ui->boot_bar, lv_color_hex(0x0B1220), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui->boot_bar, lv_color_hex(UI_COLOR_OK), LV_PART_INDICATOR);

    ui->boot_status_label = lv_label_create(scr);
    lv_label_set_text(ui->boot_status_label, g_boot_texts[0]);
    lv_obj_set_width(ui->boot_status_label, 760);
    lv_label_set_long_mode(ui->boot_status_label, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(ui->boot_status_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(ui->boot_status_label, lv_color_hex(0xE0F2FE), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui->boot_status_label, &ui_font_diag_22, LV_PART_MAIN);
    lv_obj_set_style_text_letter_space(ui->boot_status_label, 1, LV_PART_MAIN);
    lv_obj_align(ui->boot_status_label, LV_ALIGN_TOP_MID, 0, 370);
}

void ui_boot_enter(ui_state_t *ui)
{
    ui->boot_step = 0U;
    ui->boot_done = 0U;
    ui->boot_done_tick = 0U;
    lv_bar_set_value(ui->boot_bar, 0, LV_ANIM_OFF);
    lv_label_set_text(ui->boot_status_label, g_boot_texts[0]);

    if (ui->boot_timer == NULL)
    {
        ui->boot_timer = lv_timer_create(ui_boot_timer_cb, 300, ui);
    }
}

void ui_boot_exit(ui_state_t *ui)
{
    if (ui->boot_timer != NULL)
    {
        lv_timer_del(ui->boot_timer);
        ui->boot_timer = NULL;
    }

    if (ui->boot_spinner != NULL)
    {
        lv_obj_del(ui->boot_spinner);
        ui->boot_spinner = NULL;
    }

    if (ui->boot_logo_ring != NULL)
    {
        lv_obj_del(ui->boot_logo_ring);
        ui->boot_logo_ring = NULL;
    }
}

static void ui_boot_timer_cb(lv_timer_t *timer)
{
    ui_state_t *ui = (ui_state_t *)timer->user_data;
    uint32_t now;
    uint8_t progress;

    if (ui == NULL)
    {
        return;
    }

    if (ui->boot_step < 7U)
    {
        progress = (uint8_t)(((uint16_t)(ui->boot_step + 1U) * 100U) / 7U);
        lv_label_set_text(ui->boot_status_label, g_boot_texts[ui->boot_step]);
        lv_bar_set_value(ui->boot_bar, progress, LV_ANIM_ON);

        if (ui->boot_step == 6U)
        {
            ui->boot_done = 1U;
            ui->boot_done_tick = lv_tick_get();
        }

        ui->boot_step++;
        return;
    }

    if (ui->boot_done)
    {
        now = lv_tick_get();
        if ((now - ui->boot_done_tick) >= 2000U)
        {
            ui_manager_switch_to(UI_SCREEN_MENU);
        }
    }
}

static void ui_boot_create_logo_node(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t size, uint32_t color)
{
    lv_obj_t *node = lv_obj_create(parent);

    lv_obj_set_pos(node, x, y);
    lv_obj_set_size(node, size, size);
    lv_obj_clear_flag(node, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(node, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(node, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(node, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(node, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(node, LV_OPA_COVER, LV_PART_MAIN);
}
