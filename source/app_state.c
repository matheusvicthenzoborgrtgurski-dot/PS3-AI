#include "app_state.h"
#include "commands.h"

static const char *g_menu_items[PS3AI_MENU_COUNT] = {
    "Conversar",
    "Comandos",
    "Musica",
    "Sistema",
    "Configuracoes",
    "Sobre"
};

void app_state_init(ps3ai_app_state *state)
{
    if (!state)
        return;

    state->screen = PS3AI_SCREEN_HOME;
    state->previous_screen = PS3AI_SCREEN_HOME;
    state->selected_item = 0;
    state->selected_command = 0;
    state->confirm_choice = 0;
}

const char *app_state_menu_item(u32 index)
{
    if (index >= PS3AI_MENU_COUNT)
        return "";
    return g_menu_items[index];
}

const char *app_state_screen_name(ps3ai_screen screen)
{
    switch (screen) {
        case PS3AI_SCREEN_HOME: return "Inicio";
        case PS3AI_SCREEN_CHAT: return "Conversa";
        case PS3AI_SCREEN_COMMANDS: return "Comandos";
        case PS3AI_SCREEN_MUSIC: return "Musica";
        case PS3AI_SCREEN_SYSTEM: return "Sistema";
        case PS3AI_SCREEN_SETTINGS: return "Configuracoes";
        case PS3AI_SCREEN_ABOUT: return "Sobre";
        case PS3AI_SCREEN_CONFIRM: return "Confirmar comando";
        default: return "Desconhecido";
    }
}

ps3ai_action app_state_update(ps3ai_app_state *state, u32 buttons)
{
    if (!state)
        return PS3AI_ACTION_NONE;

    if (state->screen == PS3AI_SCREEN_CONFIRM) {
        if (buttons & PS3AI_BTN_LEFT)
            state->confirm_choice = 0;
        if (buttons & PS3AI_BTN_RIGHT)
            state->confirm_choice = 1;

        if (buttons & PS3AI_BTN_BACK) {
            state->screen = state->previous_screen;
            return PS3AI_ACTION_COMMAND_CANCELLED;
        }

        if (buttons & PS3AI_BTN_CONFIRM) {
            if (state->confirm_choice == 1) {
                state->screen = state->previous_screen;
                return PS3AI_ACTION_COMMAND_ACCEPTED;
            }
            state->screen = state->previous_screen;
            return PS3AI_ACTION_COMMAND_CANCELLED;
        }
        return PS3AI_ACTION_NONE;
    }

    if (state->screen == PS3AI_SCREEN_HOME) {
        if (buttons & PS3AI_BTN_UP) {
            state->selected_item = (state->selected_item + PS3AI_MENU_COUNT - 1) % PS3AI_MENU_COUNT;
            return PS3AI_ACTION_SCREEN_CHANGED;
        }
        if (buttons & PS3AI_BTN_DOWN) {
            state->selected_item = (state->selected_item + 1) % PS3AI_MENU_COUNT;
            return PS3AI_ACTION_SCREEN_CHANGED;
        }
        if (buttons & PS3AI_BTN_START) {
            state->screen = PS3AI_SCREEN_SETTINGS;
            return PS3AI_ACTION_SCREEN_CHANGED;
        }
        if (buttons & PS3AI_BTN_CONFIRM) {
            switch (state->selected_item) {
                case 0: state->screen = PS3AI_SCREEN_CHAT; break;
                case 1: state->screen = PS3AI_SCREEN_COMMANDS; break;
                case 2: state->screen = PS3AI_SCREEN_MUSIC; break;
                case 3: state->screen = PS3AI_SCREEN_SYSTEM; break;
                case 4: state->screen = PS3AI_SCREEN_SETTINGS; break;
                default: state->screen = PS3AI_SCREEN_ABOUT; break;
            }
            return PS3AI_ACTION_SCREEN_CHANGED;
        }
        return PS3AI_ACTION_NONE;
    }

    if (buttons & PS3AI_BTN_BACK) {
        state->screen = PS3AI_SCREEN_HOME;
        return PS3AI_ACTION_SCREEN_CHANGED;
    }

    if (state->screen == PS3AI_SCREEN_CHAT && (buttons & PS3AI_BTN_SELECT))
        return PS3AI_ACTION_CHAT_CLEARED;

    if (state->screen == PS3AI_SCREEN_COMMANDS) {
        if (buttons & PS3AI_BTN_UP) {
            state->selected_command = (state->selected_command + PS3AI_CMD_COUNT - 1) % PS3AI_CMD_COUNT;
            return PS3AI_ACTION_SCREEN_CHANGED;
        }
        if (buttons & PS3AI_BTN_DOWN) {
            state->selected_command = (state->selected_command + 1) % PS3AI_CMD_COUNT;
            return PS3AI_ACTION_SCREEN_CHANGED;
        }
        if (buttons & PS3AI_BTN_CONFIRM) {
            if (commands_requires_confirmation((ps3ai_command)state->selected_command)) {
                state->previous_screen = state->screen;
                state->screen = PS3AI_SCREEN_CONFIRM;
                state->confirm_choice = 0;
                return PS3AI_ACTION_COMMAND_CONFIRM;
            }
            return PS3AI_ACTION_COMMAND_INFO;
        }
    }

    return PS3AI_ACTION_NONE;
}
