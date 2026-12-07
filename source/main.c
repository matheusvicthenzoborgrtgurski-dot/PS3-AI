#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sysutil/sysutil.h>

#include "bridge_client.h"
#include "chat.h"
#include "controller.h"
#include "keyboard_input.h"
#include "mouse_input.h"
#include "rsx_renderer.h"

static volatile int g_quit_requested;
static volatile int g_menu_open;
static s32 g_sysutil_slot = -1;

static ps3ai_chat g_chat;
static ps3ai_mouse_state g_mouse;

static void sysutil_callback(u64 status, u64 param, void *userdata)
{
    (void)param;
    (void)userdata;

    if (status == SYSUTIL_EXIT_GAME) {
        g_quit_requested = 1;
    } else if (status == SYSUTIL_MENU_OPEN) {
        g_menu_open = 1;
    } else if (status == SYSUTIL_MENU_CLOSE) {
        g_menu_open = 0;
    }
}

static void register_sysutil_callback(void)
{
    s32 slot;

    for (slot = SYSUTIL_EVENT_SLOT0; slot <= SYSUTIL_EVENT_SLOT3; ++slot) {
        if (sysUtilRegisterCallback(slot, sysutil_callback, NULL) == 0) {
            g_sysutil_slot = slot;
            break;
        }
    }
}

static void send_chat_message(int bridge_ready, int bridge_init_rc, char *status, size_t status_size)
{
    char outgoing[PS3AI_CHAT_INPUT_SIZE];

    if (g_chat.input_length == 0)
        return;

    strncpy(outgoing, g_chat.input, sizeof(outgoing) - 1);
    outgoing[sizeof(outgoing) - 1] = '\0';

    if (!chat_send_input(&g_chat))
        return;

    if (!bridge_ready) {
        chat_add_message(&g_chat, PS3AI_CHAT_SYSTEM,
                         bridge_init_rc == -2 ?
                         "A rede do PS3 nao iniciou. Confira a conexao de rede." :
                         "A ponte nao foi inicializada. Confira a configuracao.");
        return;
    }

    if (bridge_client_request(outgoing) != 0) {
        chat_add_message(&g_chat, PS3AI_CHAT_SYSTEM,
                         "Nao foi possivel iniciar a solicitacao. Tente novamente.");
        strncpy(status, "ERRO AO ENVIAR", status_size - 1);
        status[status_size - 1] = '\0';
    } else {
        strncpy(status, "PS3 AI ESTA PENSANDO...", status_size - 1);
        status[status_size - 1] = '\0';
    }
}

int main(void)
{
    int rc;
    int bridge_ready = 0;
    int bridge_init_rc = -1;
    int keyboard_ready = 0;
    int mouse_ready = 0;
    int previous_buttons = 0;
    char status[128] = "INICIANDO PS3 AI...";
    char reply[PS3AI_CHAT_MESSAGE_SIZE];

    chat_init(&g_chat);
    chat_add_message(&g_chat, PS3AI_CHAT_SYSTEM,
                     "Ola! Sou a PS3 AI. Digite uma mensagem para comecar.");

    memset(&g_mouse, 0, sizeof(g_mouse));

    /* Start the RSX renderer before optional input or network services. */
    rc = rsx_renderer_init();
    if (rc != 0)
        return 1;

    rsx_renderer_draw_chat(&g_chat, "RSX INICIADO");

    if (controller_init() == 0) {
        strncpy(status, "CONTROLE CONECTADO", sizeof(status) - 1);
    } else {
        strncpy(status, "USE TECLADO USB OU MOUSE", sizeof(status) - 1);
    }

    /* Input devices are optional: failure must not close the graphical app. */
    if (keyboard_input_init() == 0)
        keyboard_ready = 1;

    g_mouse.x = (s32)(rsx_renderer_width() / 2);
    g_mouse.y = (s32)(rsx_renderer_height() / 2);
    if (mouse_input_init() == 0)
        mouse_ready = 1;

    bridge_init_rc = bridge_client_init();
    if (bridge_init_rc == 0) {
        bridge_ready = 1;
        strncpy(status, "BRIDGE PRONTA - DIGITE SUA MENSAGEM", sizeof(status) - 1);
    } else if (bridge_init_rc == -2) {
        strncpy(status, "ERRO AO INICIAR REDE DO PS3", sizeof(status) - 1);
    } else {
        strncpy(status, "BRIDGE CONFIGURACAO INDISPONIVEL", sizeof(status) - 1);
    }
    status[sizeof(status) - 1] = '\0';

    register_sysutil_callback();

    /* Draw the first complete frame before entering the input loop. */
    rsx_renderer_draw_chat(&g_chat, status);

    while (!g_quit_requested) {
        u32 buttons;
        u32 pressed;
        int send_requested = 0;
        int back_requested = 0;
        int mouse_changed = 0;

        sysUtilCheckCallback();

        if (g_menu_open) {
            usleep(10000);
            continue;
        }

        buttons = controller_read();
        pressed = buttons & ~((u32)previous_buttons);
        previous_buttons = (int)buttons;

        if (pressed & PS3AI_BTN_BACK)
            g_quit_requested = 1;

        if (pressed & PS3AI_BTN_UP)
            chat_scroll_up(&g_chat, 1);
        if (pressed & PS3AI_BTN_DOWN)
            chat_scroll_down(&g_chat, 1);
        if (pressed & PS3AI_BTN_L1)
            chat_scroll_up(&g_chat, PS3AI_CHAT_VISIBLE_LINES);
        if (pressed & PS3AI_BTN_R1)
            chat_scroll_down(&g_chat, PS3AI_CHAT_VISIBLE_LINES);
        if (pressed & PS3AI_BTN_CONFIRM)
            send_requested = 1;

        if (keyboard_ready)
            (void)keyboard_input_poll(&g_chat, &send_requested, &back_requested);
        if (back_requested)
            g_quit_requested = 1;

        if (mouse_ready) {
            mouse_changed = mouse_input_poll(&g_mouse,
                rsx_renderer_width(), rsx_renderer_height());
            if ((g_mouse.pressed & 0x03u) != 0) {
                s32 scale = rsx_renderer_width() >= 1200 ? 2 : 1;
                s32 margin = 28 * scale;
                s32 composer_h = 76 * scale;
                s32 button_x = (s32)rsx_renderer_width() - margin - 100 * scale;
                s32 button_y = (s32)rsx_renderer_height() - composer_h + 12 * scale;
                s32 button_w = 100 * scale;
                s32 button_h = 52 * scale;

                if (g_mouse.x >= button_x && g_mouse.x < button_x + button_w &&
                    g_mouse.y >= button_y && g_mouse.y < button_y + button_h)
                    send_requested = 1;
            }
            if (mouse_changed)
                rsx_renderer_cursor_update(g_mouse.x, g_mouse.y,
                                           g_mouse.connected);
        }

        if (send_requested)
            send_chat_message(bridge_ready, bridge_init_rc, status, sizeof(status));

        if (bridge_ready && bridge_client_poll(reply, sizeof(reply))) {
            chat_add_message(&g_chat, PS3AI_CHAT_ASSISTANT, reply);
            strncpy(status, "RESPOSTA RECEBIDA", sizeof(status) - 1);
            status[sizeof(status) - 1] = '\0';
        }

        if (!g_quit_requested)
            rsx_renderer_draw_chat(&g_chat, status);

        usleep(16000);
    }

    if (g_sysutil_slot >= 0)
        sysUtilUnregisterCallback(g_sysutil_slot);
    if (mouse_ready)
        mouse_input_shutdown();
    if (keyboard_ready)
        keyboard_input_shutdown();
    controller_shutdown();
    bridge_client_shutdown();
    rsx_renderer_shutdown();
    return 0;
}
