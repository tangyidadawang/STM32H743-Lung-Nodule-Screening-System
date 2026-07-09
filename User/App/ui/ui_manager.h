#ifndef __UI_MANAGER_H
#define __UI_MANAGER_H

#include "app_runtime.h"

typedef enum
{
    UI_SCREEN_BOOT = 0,
    UI_SCREEN_MENU,
    UI_SCREEN_DIAGNOSIS,
    UI_SCREEN_SETTINGS,
    UI_SCREEN_BT_CONNECT,
    UI_SCREEN_VITALS
} ui_screen_t;

void ui_manager_init(void);
void ui_manager_tick(void);
void ui_manager_process_message(const app_ui_msg_t *msg);
void ui_manager_switch_to(ui_screen_t screen);
ui_screen_t ui_manager_current_screen(void);

#endif
