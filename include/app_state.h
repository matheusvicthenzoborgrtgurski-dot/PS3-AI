#ifndef PS3AI_APP_STATE_H
#define PS3AI_APP_STATE_H

#include <ppu-types.h>
#include "controller.h"

#define PS3AI_MENU_COUNT 6

typedef enum {
    PS3AI_SCREEN_HOME = 0,
    PS3AI_SCREEN_CHAT,
    PS3AI_SCREEN_COMMANDS,
    PS3AI_SCREEN_MUSIC,
    PS3AI_SCREEN_SYSTEM,
    PS3AI_SCREEN_SETTINGS,
    PS3AI_SCREEN_ABOUT,
    PS3AI_SCREEN_CONFIRM
} ps3ai_screen;

typedef enum {
    PS3AI_ACTION_NONE = 0,
    PS3AI_ACTION_SCREEN_CHANGED,
    PS3AI_ACTION_COMMAND_CONFIRM,
    PS3AI_ACTION_COMMAND_CANCELLED,
    PS3AI_ACTION_COMMAND_ACCEPTED,
    PS3AI_ACTION_COMMAND_INFO,
    PS3AI_ACTION_CHAT_CLEARED
} ps3ai_action;

typedef struct {
    ps3ai_screen screen;
    ps3ai_screen previous_screen;
    u32 selected_item;
    u32 selected_command;
    u32 confirm_choice;
} ps3ai_app_state;

void app_state_init(ps3ai_app_state *state);
ps3ai_action app_state_update(ps3ai_app_state *state, u32 pressed_buttons);
const char *app_state_screen_name(ps3ai_screen screen);
const char *app_state_menu_item(u32 index);

#endif
