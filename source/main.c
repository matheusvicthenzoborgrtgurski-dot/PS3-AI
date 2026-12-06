#include <stdio.h>
#include <sysutil/sysutil.h>

#include "controller.h"
#include "app_state.h"
#include "assistant.h"
#include "commands.h"

static volatile int g_exit_requested = 0;

static void system_event_handler(u64 status, u64 param, void *userdata)
{
    (void)param;
    (void)userdata;

    if (status == SYSUTIL_EXIT_GAME)
        g_exit_requested = 1;
}

static void print_home(const ps3ai_app_state *state)
{
    u32 i;
    printf("\n=== PS3 AI | MENU PRINCIPAL ===\n");
    for (i = 0; i < PS3AI_MENU_COUNT; ++i) {
        printf("%c %s\n", i == state->selected_item ? '>' : ' ', app_state_menu_item(i));
    }
    printf("D-PAD: navegar | X: selecionar | O: voltar\n");
}

static void print_screen(const ps3ai_app_state *state)
{
    printf("\n[PS3 AI] %s\n", app_state_screen_name(state->screen));

    switch (state->screen) {
        case PS3AI_SCREEN_HOME:
            print_home(state);
            break;
        case PS3AI_SCREEN_CHAT:
            printf("%s\n", assistant_welcome());
            printf("SELECT: limpar conversa | O: voltar\n");
            break;
        case PS3AI_SCREEN_COMMANDS:
            printf("Comandos disponiveis:\n");
            printf("%c %s - %s\n",
                state->selected_command == PS3AI_CMD_SHUTDOWN ? '>' : ' ',
                commands_name(PS3AI_CMD_SHUTDOWN),
                commands_description(PS3AI_CMD_SHUTDOWN));
            printf("%c %s - %s\n",
                state->selected_command == PS3AI_CMD_RESTART ? '>' : ' ',
                commands_name(PS3AI_CMD_RESTART),
                commands_description(PS3AI_CMD_RESTART));
            printf("%c %s - %s\n",
                state->selected_command == PS3AI_CMD_SYSTEM_INFO ? '>' : ' ',
                commands_name(PS3AI_CMD_SYSTEM_INFO),
                commands_description(PS3AI_CMD_SYSTEM_INFO));
            break;
        case PS3AI_SCREEN_CONFIRM:
            printf("Confirmar: %s?\n", commands_name((ps3ai_command)state->selected_command));
            printf("%s   %s\n",
                state->confirm_choice == 0 ? "[NAO]" : " NAO ",
                state->confirm_choice == 1 ? "[SIM]" : " SIM ");
            printf("Esquerda/Direita: escolher | X: confirmar | O: cancelar\n");
            break;
        case PS3AI_SCREEN_MUSIC:
            printf("Player de musica: modulo planejado.\n");
            break;
        case PS3AI_SCREEN_SYSTEM:
            printf("Informacoes do console: modulo em preparacao.\n");
            break;
        case PS3AI_SCREEN_SETTINGS:
            printf("Configuracoes: modulo em preparacao.\n");
            break;
        case PS3AI_SCREEN_ABOUT:
            printf("PS3-AI Alpha 0.1 | Assistente retro para PlayStation 3\n");
            break;
        default:
            break;
    }
}

int main(int argc, const char *argv[])
{
    u32 previous_buttons = 0;
    ps3ai_app_state app;
    (void)argc;
    (void)argv;

    printf("PS3-AI Alpha 0.1 starting...\n");

    if (sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT0, system_event_handler, NULL) != 0) {
        printf("PS3-AI: callback registration failed.\n");
        return 1;
    }

    if (controller_init() != 0) {
        printf("PS3-AI: controller initialization failed.\n");
        sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);
        return 1;
    }

    app_state_init(&app);
    printf("PS3-AI: DualShock 3 input ready.\n");
    print_screen(&app);

    while (!g_exit_requested) {
        u32 buttons = controller_read();
        u32 pressed = buttons & ~previous_buttons;
        ps3ai_action action = app_state_update(&app, pressed);

        if (action == PS3AI_ACTION_SCREEN_CHANGED)
            print_screen(&app);
        else if (action == PS3AI_ACTION_COMMAND_CONFIRM)
            print_screen(&app);
        else if (action == PS3AI_ACTION_COMMAND_CANCELLED) {
            printf("Comando cancelado. Nenhuma acao foi executada.\n");
            print_screen(&app);
        } else if (action == PS3AI_ACTION_COMMAND_ACCEPTED) {
            printf("Confirmacao recebida. Execucao do comando ainda nao habilitada nesta alpha.\n");
            print_screen(&app);
        } else if (action == PS3AI_ACTION_COMMAND_INFO) {
            printf("%s\n", commands_description((ps3ai_command)app.selected_command));
        } else if (action == PS3AI_ACTION_CHAT_CLEARED) {
            printf("Conversa local limpa.\n");
            print_screen(&app);
        }

        previous_buttons = buttons;
        sysUtilCheckCallback();
    }

    controller_shutdown();
    sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);
    printf("PS3-AI: returning to XMB.\n");
    return 0;
}
