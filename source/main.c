#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sysutil/sysutil.h>

#include "controller.h"
#include "chat.h"
#include "mouse_input.h"
#include "keyboard_input.h"
#include "rsx_renderer.h"

static volatile int g_exit_requested;

static void system_event_handler(u64 status, u64 param, void *userdata)
{
    (void)param;
    (void)userdata;
    if (status == SYSUTIL_EXIT_GAME)
        g_exit_requested = 1;
}

int main(int argc, const char *argv[])
{
    ps3ai_chat chat;
    ps3ai_mouse_state mouse;
    u32 previous_buttons = 0;
    int mouse_ready;
    int keyboard_ready;
    int keyboard_send = 0;
    int dirty = 1;
    const char *status = "X: ENVIAR   O: SAIR   CIMA/BAIXO: HISTORICO";

    (void)argc;
    (void)argv;
    memset(&mouse, 0, sizeof(mouse));
    chat_init(&chat);
    chat_add_message(&chat, PS3AI_CHAT_ASSISTANT,
                     "Ola! Sou a PS3 AI. O chat local esta pronto.");

    if (sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT0,
                                system_event_handler, NULL) != 0)
        return 1;

    if (controller_init() != 0) {
        sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);
        return 2;
    }

    if (rsx_renderer_init() != 0) {
        controller_shutdown();
        sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);
        return 3;
    }

    mouse_ready = (mouse_input_init() == 0);
    keyboard_ready = (keyboard_input_init() == 0);
    rsx_renderer_draw_chat(&chat, status);
    dirty = 0;

    while (!g_exit_requested) {
        u32 buttons = controller_read();
        u32 pressed = buttons & ~previous_buttons;

        if (keyboard_ready) {
            if (keyboard_input_poll(&chat, &keyboard_send)) dirty = 1;
            if (keyboard_send && chat_send_input(&chat)) {
                chat_add_message(&chat, PS3AI_CHAT_SYSTEM,
                                 "Mensagem recebida localmente. A IA sera conectada depois.");
                dirty = 1;
            }
        }

        if (pressed & PS3AI_BTN_BACK) {
            g_exit_requested = 1;
        } else if (pressed & PS3AI_BTN_UP) {
            chat_scroll_up(&chat, 1);
            dirty = 1;
        } else if (pressed & PS3AI_BTN_DOWN) {
            chat_scroll_down(&chat, 1);
            dirty = 1;
        } else if (pressed & PS3AI_BTN_SELECT) {
            chat_clear(&chat);
            chat_add_message(&chat, PS3AI_CHAT_SYSTEM,
                             "Historico limpo. Aguardando mensagem.");
            dirty = 1;
        } else if (pressed & PS3AI_BTN_CONFIRM) {
            if (chat_send_input(&chat)) {
                chat_add_message(&chat, PS3AI_CHAT_SYSTEM,
                                 "Entrada local recebida. A resposta por IA sera conectada depois.");
                dirty = 1;
            }
        }

        if (mouse_ready &&
            mouse_input_poll(&mouse, rsx_renderer_width(),
                             rsx_renderer_height())) {
            rsx_renderer_cursor_update(mouse.x, mouse.y, mouse.connected);
            /* Left click inside the fixed composer submits typed text. */
            if ((mouse.pressed & 1u) &&
                mouse.y >= (s32)rsx_renderer_height() - 100) {
                if (chat_send_input(&chat)) {
                    chat_add_message(&chat, PS3AI_CHAT_SYSTEM,
                                     "Mensagem recebida localmente. A IA sera conectada depois.");
                    dirty = 1;
                }
            }
        }

        if (dirty) {
            rsx_renderer_draw_chat(&chat, status);
            dirty = 0;
        }

        previous_buttons = buttons;
        sysUtilCheckCallback();
        usleep(16000);
    }

    if (keyboard_ready)
        keyboard_input_shutdown();
    if (mouse_ready)
        mouse_input_shutdown();
    rsx_renderer_shutdown();
    controller_shutdown();
    sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);
    return 0;
}
