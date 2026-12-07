#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sysutil/sysutil.h>

#include "controller.h"
#include "chat.h"
#include "mouse_input.h"
#include "keyboard_input.h"
#include "rsx_renderer.h"
#include "bridge_client.h"

static void boot_log(const char *stage, int code)
{
    FILE *log;

    mkdir("/dev_hdd0/tmp", 0777);
    log = fopen("/dev_hdd0/tmp/PS3AI_BOOT.log", "a");
    if (!log)
        log = fopen("/dev_hdd0/game/PS3AI0001/USRDIR/PS3AI_BOOT.log", "a");
    if (log) {
        fprintf(log, "%s: %d\n", stage, code);
        fflush(log);
        fclose(log);
    }
}

static volatile int g_exit_requested;

/*
 * Keep large application state in BSS, not on the PPU main thread stack.
 * The chat history is over 12 KB; allocating it in main() can overflow the
 * small homebrew startup stack before the first boot log is written.
 */
static ps3ai_chat g_chat;
static ps3ai_mouse_state g_mouse;

static void system_event_handler(u64 status, u64 param, void *userdata)
{
    (void)param;
    (void)userdata;
    if (status == SYSUTIL_EXIT_GAME)
        g_exit_requested = 1;
}

static void submit_message(ps3ai_chat *chat, int bridge_ready, int *dirty)
{
    char outgoing[PS3AI_CHAT_INPUT_SIZE];

    if (!chat || !chat->input_length)
        return;
    strncpy(outgoing, chat->input, sizeof(outgoing) - 1);
    outgoing[sizeof(outgoing) - 1] = '\0';

    if (!chat_send_input(chat))
        return;

    if (!bridge_ready) {
        chat_add_message(chat, PS3AI_CHAT_SYSTEM,
            "Configure ps3ai.cfg no USRDIR para conectar a ponte.");
    } else if (bridge_client_request(outgoing) != 0) {
        chat_add_message(chat, PS3AI_CHAT_SYSTEM,
            "Aguarde a resposta anterior antes de enviar outra mensagem.");
    } else {
        chat_add_message(chat, PS3AI_CHAT_SYSTEM,
            "Conectando a PS3-AI Bridge...");
    }
    *dirty = 1;
}

int main(int argc, const char *argv[])
{
    ps3ai_chat *chat = &g_chat;
    ps3ai_mouse_state *mouse = &g_mouse;
    u32 previous_buttons = 0;
    int mouse_ready;
    int keyboard_ready;
    int keyboard_send = 0;
    int dirty = 1;
    int bridge_ready;
    int controller_ready;
    int renderer_result;
    char network_reply[PS3AI_CHAT_MESSAGE_SIZE];
    const char *status = "USB: DIGITAR/ENTER   X: ENVIAR   O: SAIR";

    (void)argc;
    (void)argv;
    remove("/dev_hdd0/tmp/PS3AI_BOOT.log");
    remove("/dev_hdd0/game/PS3AI0001/USRDIR/PS3AI_BOOT.log");
    boot_log("START", 0);
    memset(mouse, 0, sizeof(*mouse));
    chat_init(chat);
    chat_add_message(chat, PS3AI_CHAT_ASSISTANT,
                     "Ola! Sou a PS3 AI. Envie uma mensagem para conversar.");

    bridge_ready = (bridge_client_init() == 0);
    boot_log("BRIDGE_INIT", bridge_ready);
    if (!bridge_ready)
        chat_add_message(chat, PS3AI_CHAT_SYSTEM,
            "Ponte offline ou token ausente. Consulte o guia de configuracao.");

    if (sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT0,
                                system_event_handler, NULL) != 0) {
        boot_log("SYSUTIL_CALLBACK_FAIL", 1);
        bridge_client_shutdown();
        return 1;
    }

    controller_ready = (controller_init() == 0);
    boot_log("CONTROLLER_INIT", controller_ready);
    if (!controller_ready) {
        boot_log("EXIT_CONTROLLER", 1);
        sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);
        bridge_client_shutdown();
        return 2;
    }

    renderer_result = rsx_renderer_init();
    boot_log("RSX_INIT", renderer_result);
    if (renderer_result != 0) {
        boot_log("EXIT_RSX", renderer_result);
        controller_shutdown();
        sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);
        bridge_client_shutdown();
        return 3;
    }
    boot_log("RSX_READY", 0);

    mouse_ready = (mouse_input_init() == 0);
    keyboard_ready = (keyboard_input_init() == 0);
    boot_log("INPUT_READY", (keyboard_ready ? 1 : 0) | (mouse_ready ? 2 : 0));
    rsx_renderer_draw_chat(chat, status);
    boot_log("FIRST_FRAME", 0);
    dirty = 0;

    while (!g_exit_requested) {
        u32 buttons = controller_read();
        u32 pressed = buttons & ~previous_buttons;

        if (keyboard_ready) {
            if (keyboard_input_poll(chat, &keyboard_send)) dirty = 1;
            if (keyboard_send) {
                submit_message(chat, bridge_ready, &dirty);
                keyboard_send = 0;
            }
        }

        if (pressed & PS3AI_BTN_BACK) {
            g_exit_requested = 1;
        } else if (pressed & PS3AI_BTN_UP) {
            chat_scroll_up(chat, 1);
            dirty = 1;
        } else if (pressed & PS3AI_BTN_DOWN) {
            chat_scroll_down(chat, 1);
            dirty = 1;
        } else if (pressed & PS3AI_BTN_SELECT) {
            chat_clear(chat);
            chat_add_message(chat, PS3AI_CHAT_SYSTEM,
                             "Historico limpo.");
            dirty = 1;
        } else if (pressed & PS3AI_BTN_CONFIRM) {
            submit_message(chat, bridge_ready, &dirty);
        }

        if (mouse_ready &&
            mouse_input_poll(mouse, rsx_renderer_width(),
                             rsx_renderer_height())) {
            rsx_renderer_cursor_update(mouse->x, mouse->y, mouse->connected);
            if ((mouse->pressed & 1u) &&
                mouse->y >= (s32)rsx_renderer_height() - 100)
                submit_message(chat, bridge_ready, &dirty);
        }

        if (bridge_client_poll(network_reply, sizeof(network_reply))) {
            chat_add_message(chat, PS3AI_CHAT_ASSISTANT, network_reply);
            dirty = 1;
        }

        if (dirty) {
            rsx_renderer_draw_chat(chat, status);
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
    bridge_client_shutdown();
    rsx_renderer_shutdown();
    controller_shutdown();
    boot_log("NORMAL_EXIT", 0);
    sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);
    return 0;
}
