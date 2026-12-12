#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sysutil/sysutil.h>

#include "audio_player.h"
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

static void change_music_setting(ps3ai_music_settings *settings, u32 row, int direction)
{
    if (!settings) return;
    if (row == 7) {
        settings->voice_enabled = !settings->voice_enabled;
        bridge_client_set_voice_enabled(settings->voice_enabled);
        return;
    }
    if (row == 0) {
        settings->master_enabled = !settings->master_enabled;
    } else if (row >= 1 && row <= 3) {
        settings->enabled_mask ^= (u8)(1u << (row - 1));
    } else if (row >= 4 && row <= 6) {
        u32 slot = row - 4;
        u32 next = (settings->order[slot] + (direction >= 0 ? 1 : 2)) % 3;
        u32 other;
        for (other = 0; other < 3; ++other) {
            if (other != slot && settings->order[other] == next) {
                u8 tmp = settings->order[slot];
                settings->order[slot] = settings->order[other];
                settings->order[other] = tmp;
                break;
            }
        }
    }
    audio_player_apply_settings(settings);
}

static const char *g_webman_prompts[4] = {
    "Consulte a temperatura atual do PS3 usando o webMAN MOD.",
    "Mostre as informacoes do sistema do PS3.",
    "Quero reiniciar o PS3. Apresente uma confirmacao antes de executar.",
    "Quero desligar o PS3. Apresente uma confirmacao antes de executar."
};

static void sysutil_callback(u64 status, u64 param, void *userdata)
{
    (void)param;
    (void)userdata;

    if (status == SYSUTIL_EXIT_GAME)
        g_quit_requested = 1;
    else if (status == SYSUTIL_MENU_OPEN)
        g_menu_open = 1;
    else if (status == SYSUTIL_MENU_CLOSE)
        g_menu_open = 0;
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

static void send_chat_message(int bridge_ready, int bridge_init_rc,
                              char *status, size_t status_size)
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
    int audio_rc = 0;
    int previous_buttons = 0;
    int settings_open = 0;
    u32 settings_selected = 0;
    ps3ai_music_settings music_settings;
    char status[128] = "INICIANDO PS3 AI...";
    char reply[PS3AI_CHAT_REPLY_SIZE];

    chat_init(&g_chat);
    audio_player_get_settings(&music_settings);
    bridge_client_set_voice_enabled(music_settings.voice_enabled);
    memset(&g_mouse, 0, sizeof(g_mouse));

    rc = rsx_renderer_init();
    if (rc != 0)
        return 1;

    rsx_renderer_draw_chat(&g_chat, "RSX INICIADO");
    /* Audio is optional: missing files or audio-device errors must not stop the chat. */
    audio_rc = audio_player_init();

    if (controller_init() == 0)
        strncpy(status, "CONTROLE CONECTADO", sizeof(status) - 1);
    else
        strncpy(status, "USE TECLADO USB OU MOUSE", sizeof(status) - 1);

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
    if (audio_rc <= -10 && audio_rc >= -12) {
        char audio_status[64];
        snprintf(audio_status, sizeof(audio_status),
                 "ARQUIVO DA MUSICA %d NAO ENCONTRADO", -audio_rc - 9);
        strncpy(status, audio_status, sizeof(status) - 1);
        status[sizeof(status) - 1] = '\0';
    } else if (audio_rc != 0) {
        strncpy(status, "ERRO AO INICIAR REPRODUTOR DE MUSICA", sizeof(status) - 1);
        status[sizeof(status) - 1] = '\0';
    }

    register_sysutil_callback();
    rsx_renderer_draw_chat(&g_chat, status);

    while (!g_quit_requested) {
        u32 buttons;
        u32 pressed;
        int send_requested = 0;
        int back_requested = 0;
        int mouse_changed = 0;
        int settings_requested = 0;

        sysUtilCheckCallback();
        if (g_menu_open) {
            usleep(10000);
            continue;
        }

        buttons = controller_read();
        pressed = buttons & ~((u32)previous_buttons);
        previous_buttons = (int)buttons;

        if (settings_open) {
            if (pressed & (PS3AI_BTN_BACK | PS3AI_BTN_START)) {
                settings_open = 0;
            } else if (pressed & PS3AI_BTN_UP) {
                settings_selected = (settings_selected + 8) % 9;
            } else if (pressed & PS3AI_BTN_DOWN) {
                settings_selected = (settings_selected + 1) % 9;
            } else if (settings_selected == 8 && (pressed & PS3AI_BTN_CONFIRM)) {
                {
                    int save_rc = audio_player_set_settings(&music_settings);
                    if (save_rc == 0)
                        strncpy(status, "CONFIGURACOES SALVAS", sizeof(status) - 1);
                    else if (save_rc == -2)
                        strncpy(status, "ERRO: NAO FOI POSSIVEL ABRIR O ARQUIVO", sizeof(status) - 1);
                    else
                        strncpy(status, "ERRO AO GRAVAR CONFIGURACOES", sizeof(status) - 1);
                }
            } else if (pressed & (PS3AI_BTN_LEFT | PS3AI_BTN_RIGHT | PS3AI_BTN_CONFIRM)) {
                int direction = (pressed & PS3AI_BTN_LEFT) ? -1 : 1;
                change_music_setting(&music_settings, settings_selected, direction);
                strncpy(status, settings_selected == 7 ? "VOZ ATUALIZADA" : "TRILHA SONORA ATUALIZADA", sizeof(status) - 1);
            }
        } else {
            if (pressed & PS3AI_BTN_START) {
                settings_open = 1;
                settings_selected = 0;
            }
            if (pressed & PS3AI_BTN_BACK) g_quit_requested = 1;
            if (pressed & PS3AI_BTN_UP) chat_scroll_up(&g_chat, 1);
            if (pressed & PS3AI_BTN_DOWN) chat_scroll_down(&g_chat, 1);
            if (pressed & PS3AI_BTN_L1) chat_scroll_up(&g_chat, PS3AI_CHAT_VISIBLE_LINES);
            if (pressed & PS3AI_BTN_R1) chat_scroll_down(&g_chat, PS3AI_CHAT_VISIBLE_LINES);
            if (pressed & PS3AI_BTN_CONFIRM) send_requested = 1;
        }


        if (settings_open && keyboard_ready) {
            u32 key_actions = keyboard_settings_poll();
            if (key_actions & PS3AI_KB_BACK) {
                settings_open = 0;
            } else {
                if (key_actions & PS3AI_KB_UP)
                    settings_selected = (settings_selected + 8) % 9;
                if (key_actions & PS3AI_KB_DOWN)
                    settings_selected = (settings_selected + 1) % 9;
                if (key_actions & (PS3AI_KB_LEFT | PS3AI_KB_RIGHT | PS3AI_KB_CONFIRM)) {
                    if (settings_selected == 8 && (key_actions & PS3AI_KB_CONFIRM)) {
                        int save_rc = audio_player_set_settings(&music_settings);
                        strncpy(status, save_rc == 0 ? "CONFIGURACOES SALVAS" :
                                "ERRO AO SALVAR CONFIGURACOES", sizeof(status) - 1);
                    } else {
                        int direction = (key_actions & PS3AI_KB_LEFT) ? -1 : 1;
                        change_music_setting(&music_settings, settings_selected, direction);
                        strncpy(status, settings_selected == 7 ? "VOZ ATUALIZADA" : "TRILHA SONORA ATUALIZADA", sizeof(status) - 1);
                    }
                }
            }
        }

        if (keyboard_ready && !settings_open)
            (void)keyboard_input_poll(&g_chat, &send_requested, &back_requested,
                                      &settings_requested);
        if (settings_requested && !settings_open) {
            settings_open = 1;
            settings_selected = 0;
        }
        if (back_requested && !settings_open)
            g_quit_requested = 1;

        if (mouse_ready) {
            mouse_changed = mouse_input_poll(&g_mouse,
                rsx_renderer_width(), rsx_renderer_height());

            if (settings_open && (g_mouse.pressed & 0x01u) != 0) {
                s32 scale = (rsx_renderer_width() >= 1600 && rsx_renderer_height() >= 900) ? 2 : 1;
                s32 margin = 34 * scale;
                s32 header_h = 72 * scale;
                s32 row_h = 44 * scale;
                s32 row_top = header_h + 22 * scale;
                if (g_mouse.x >= margin + 10 * scale &&
                    g_mouse.x < (s32)rsx_renderer_width() - margin - 10 * scale &&
                    g_mouse.y >= row_top &&
                    g_mouse.y < row_top + 9 * row_h) {
                    u32 row = (u32)((g_mouse.y - row_top) / row_h);
                    settings_selected = row;
                    if (row == 8) {
                        int save_rc = audio_player_set_settings(&music_settings);
                        strncpy(status, save_rc == 0 ? "CONFIGURACOES SALVAS" :
                                "ERRO AO SALVAR CONFIGURACOES", sizeof(status) - 1);
                    } else {
                        change_music_setting(&music_settings, row, 1);
                        strncpy(status, "TRILHA SONORA ATUALIZADA", sizeof(status) - 1);
                    }
                }
            }
            if (!settings_open && (g_mouse.pressed & 0x03u) != 0) {
                s32 scale = rsx_renderer_width() >= 1200 ? 2 : 1;
                s32 settings_x = (s32)rsx_renderer_width() - 28 * scale - 132 * scale;
                s32 settings_y = 12 * scale;
                if (g_mouse.x >= settings_x &&
                    g_mouse.x < settings_x + 132 * scale &&
                    g_mouse.y >= settings_y &&
                    g_mouse.y < settings_y + 40 * scale) {
                    settings_open = 1;
                    settings_selected = 0;
                }
                if (!settings_open) {
                s32 margin = 28 * scale;
                s32 card_gap = 8 * scale;
                s32 card_start_y = 76 * scale;
                s32 available_h = (s32)rsx_renderer_height() -
                                  82 * scale - margin - card_start_y -
                                  card_gap;
                s32 card_h = available_h / 2;
                s32 card_w = ((s32)rsx_renderer_width() -
                              margin * 2 - card_gap) / 2;
                s32 col, row;

                if (card_h > 76 * scale) card_h = 76 * scale;
                if (card_h < 42 * scale) card_h = 42 * scale;
                col = (g_mouse.x - margin) / (card_w + card_gap);
                row = (g_mouse.y - card_start_y) / (card_h + card_gap);

                if (g_mouse.x >= margin &&
                    g_mouse.x < margin + 2 * card_w + card_gap &&
                    g_mouse.y >= card_start_y &&
                    row >= 0 && row < 2 && col >= 0 && col < 2 &&
                    g_mouse.x < margin + col * (card_w + card_gap) + card_w &&
                    g_mouse.y < card_start_y + row * (card_h + card_gap) + card_h) {
                    int suggestion = (int)(row * 2 + col);
                    if (suggestion < 4) {
                        strncpy(g_chat.input, g_webman_prompts[suggestion],
                                sizeof(g_chat.input) - 1);
                        g_chat.input[sizeof(g_chat.input) - 1] = '\0';
                        g_chat.input_length = (u32)strlen(g_chat.input);
                        strncpy(status, "SUGESTAO ADICIONADA - EDITE OU PRESSIONE ENVIAR",
                                sizeof(status) - 1);
                    }
                } else {
                    s32 composer_h = 76 * scale;
                    s32 button_x = (s32)rsx_renderer_width() -
                                   margin - 100 * scale;
                    s32 button_y = (s32)rsx_renderer_height() -
                                   composer_h + 12 * scale;
                    if (g_mouse.x >= button_x &&
                        g_mouse.x < button_x + 100 * scale &&
                        g_mouse.y >= button_y &&
                        g_mouse.y < button_y + 52 * scale)
                        send_requested = 1;
                }
                }
            }
            if (mouse_changed)
                rsx_renderer_cursor_update(g_mouse.x, g_mouse.y,
                                           g_mouse.connected);
        }

        if (!settings_open && send_requested)
            send_chat_message(bridge_ready, bridge_init_rc, status, sizeof(status));

        if (bridge_ready && bridge_client_poll(reply, sizeof(reply))) {
            chat_add_message(&g_chat, PS3AI_CHAT_ASSISTANT, reply);
            strncpy(status, "RESPOSTA RECEBIDA", sizeof(status) - 1);
            status[sizeof(status) - 1] = '\0';
        }

        if (!g_quit_requested) {
            if (settings_open)
                rsx_renderer_draw_settings(&music_settings, settings_selected, status);
            else
                rsx_renderer_draw_chat(&g_chat, status);
        }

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
    audio_player_shutdown();
    rsx_renderer_shutdown();
    return 0;
}
