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
#include "plugin_storage.h"
#include "rsx_renderer.h"

static volatile int g_quit_requested;
static volatile int g_menu_open;
static s32 g_sysutil_slot = -1;

static ps3ai_chat g_chat;
static ps3ai_mouse_state g_mouse;

static const char *g_webman_prompts[7] = {
    "Consulte a temperatura atual do PS3 usando o webMAN MOD.",
    "Consulte a ventoinha e explique como ajustar. Nao altere nada sem minha confirmacao.",
    "Mostre as informacoes do sistema do PS3.",
    "Liste os jogos disponiveis e explique as opcoes de gerenciamento.",
    "Verifique como integrar e acessar o FTP do webMAN MOD.",
    "Quero reiniciar o PS3. Apresente uma confirmacao antes de executar.",
    "Quero desligar o PS3. Apresente uma confirmacao antes de executar."
};
static int g_plugins_screen;
static int g_music_screen;
static int g_selected_plugin;
static int g_selected_music;
static int g_plugin_states[3] = {1, 1, 1};
static ps3ai_music_track g_music_tracks[PS3AI_MUSIC_MAX_TRACKS];
static size_t g_music_count;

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
    if (plugin_storage_init() != 0)
        strncpy(status, "AVISO: PASTA DE PLUGINS INDISPONIVEL", sizeof(status) - 1);

    memset(&g_mouse, 0, sizeof(g_mouse));

    /* Start the RSX renderer before optional input or network services. */
    rc = rsx_renderer_init();
    if (rc != 0)
        return 1;

    rsx_renderer_draw_chat(&g_chat, "RSX INICIADO");
    /* Audio is optional: missing files or audio-device errors must not stop the chat. */
    (void)audio_player_init();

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

    if (bridge_ready && bridge_client_plugins(g_plugin_states) != 0)
        strncpy(status, "PLUGINS: CELULAR INDISPONIVEL", sizeof(status) - 1);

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

        if (g_music_screen) {
            if (pressed & PS3AI_BTN_BACK) {
                g_music_screen = 0;
                strncpy(status, "YOUTUBE MUSIC - BIBLIOTECA", sizeof(status) - 1);
            }
            if (g_music_count > 0 && (pressed & PS3AI_BTN_UP))
                g_selected_music = (g_selected_music + (int)g_music_count - 1) % (int)g_music_count;
            if (g_music_count > 0 && (pressed & PS3AI_BTN_DOWN))
                g_selected_music = (g_selected_music + 1) % (int)g_music_count;
            if ((pressed & PS3AI_BTN_CONFIRM) && g_music_count > 0) {
                if (g_music_tracks[g_selected_music].kind[0] == 'P')
                    snprintf(status, sizeof(status),
                             "PLAYLIST SELECIONADA - ABERTURA AINDA NAO INTEGRADA");
                else
                    snprintf(status, sizeof(status),
                             "SELECIONADA: %s - AUDIO AINDA NAO INTEGRADO",
                             g_music_tracks[g_selected_music].title);
            }
        } else if (g_plugins_screen) {
            if (pressed & PS3AI_BTN_BACK) {
                g_plugins_screen = 0;
                strncpy(status, "CONVERSA", sizeof(status) - 1);
            }
            if (pressed & PS3AI_BTN_UP)
                g_selected_plugin = (g_selected_plugin + 3) % 4;
            if (pressed & PS3AI_BTN_DOWN)
                g_selected_plugin = (g_selected_plugin + 1) % 4;
            if (pressed & PS3AI_BTN_CONFIRM) {
                if (g_selected_plugin < 3) {
                    int next_state = !g_plugin_states[g_selected_plugin];
                    if (bridge_client_plugin_toggle(g_selected_plugin, next_state,
                                                    g_plugin_states) == 0)
                        strncpy(status, "PLUGIN ATUALIZADO", sizeof(status) - 1);
                    else
                        strncpy(status, "ERRO AO ATUALIZAR PLUGIN", sizeof(status) - 1);
                } else {
                    size_t loaded = 0;
                    if (bridge_ready &&
                        bridge_client_music_library(g_music_tracks,
                            PS3AI_MUSIC_MAX_TRACKS, &loaded) == 0) {
                        g_music_count = loaded;
                        g_selected_music = 0;
                        g_music_screen = 1;
                        g_plugins_screen = 0;
                        strncpy(status, "BIBLIOTECA YOUTUBE MUSIC CARREGADA",
                                sizeof(status) - 1);
                    } else {
                        strncpy(status, "ERRO AO CARREGAR BIBLIOTECA - CONFIRA A PONTE",
                                sizeof(status) - 1);
                    }
                }
            }
        } else {
            if (pressed & PS3AI_BTN_BACK)
                g_quit_requested = 1;
            if (pressed & PS3AI_BTN_START) {
                g_plugins_screen = 1;
                if (bridge_ready)
                    (void)bridge_client_plugins(g_plugin_states);
            }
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
        }

        if (keyboard_ready && !g_music_screen)
            (void)keyboard_input_poll(&g_chat, &send_requested, &back_requested);
        if (back_requested) {
            if (g_plugins_screen) g_plugins_screen = 0;
            else g_quit_requested = 1;
        }

        if (mouse_ready) {
            mouse_changed = mouse_input_poll(&g_mouse,
                rsx_renderer_width(), rsx_renderer_height());
            if ((g_mouse.pressed & 0x03u) != 0) {
                s32 scale = rsx_renderer_width() >= 1200 ? 2 : 1;
                s32 margin = 28 * scale;
                if (g_music_screen) {
                    s32 music_scale = rsx_renderer_width() >= 1600 ? 2 : 1;
                    s32 music_margin = 28 * music_scale;
                    s32 back_x = (s32)rsx_renderer_width() - music_margin - 104 * music_scale;
                    s32 start_y = 82 * music_scale;
                    s32 row_h = 48 * music_scale;
                    s32 visible = ((s32)rsx_renderer_height() - start_y - 34 * music_scale) / row_h;
                    s32 first, row;
                    if (visible < 1) visible = 1;
                    first = g_selected_music - visible + 1;
                    if (first < 0) first = 0;
                    if (g_mouse.x >= back_x && g_mouse.y < 62 * music_scale) {
                        g_music_screen = 0;
                    } else {
                        row = (g_mouse.y - start_y) / row_h;
                        if (g_mouse.y >= start_y && row >= 0 && row < visible &&
                            (size_t)(first + row) < g_music_count)
                            g_selected_music = first + row;
                    }
                } else if (g_plugins_screen) {
                    s32 chat_x = margin;
                    s32 chat_y = 12 * scale;
                    s32 chat_w = 84 * scale;
                    s32 start_y = 88 * scale;
                    s32 card_h = 76 * scale;
                    s32 gap = 10 * scale;
                    int i;
                    if (g_mouse.x >= chat_x && g_mouse.x < chat_x + chat_w &&
                        g_mouse.y >= chat_y && g_mouse.y < chat_y + 32 * scale) {
                        g_plugins_screen = 0;
                    } else {
                        for (i = 0; i < 4; ++i) {
                            s32 y = start_y + i * (card_h + gap);
                            s32 bx = (s32)rsx_renderer_width() - margin - 116 * scale;
                            if (g_mouse.y >= y && g_mouse.y < y + card_h) {
                                g_selected_plugin = i;
                                    if (i < 3 && g_mouse.x >= bx) {
                                    int next_state = !g_plugin_states[i];
                                    if (bridge_client_plugin_toggle(i, next_state,
                                                                    g_plugin_states) == 0)
                                        strncpy(status, "PLUGIN ATUALIZADO", sizeof(status) - 1);
                                    else
                                        strncpy(status, "ERRO AO ATUALIZAR PLUGIN", sizeof(status) - 1);
                                } else if (i == 3) {
                                    size_t loaded = 0;
                                    if (bridge_ready &&
                                        bridge_client_music_library(g_music_tracks,
                                            PS3AI_MUSIC_MAX_TRACKS, &loaded) == 0) {
                                        g_music_count = loaded;
                                        g_selected_music = 0;
                                        g_music_screen = 1;
                                        g_plugins_screen = 0;
                                        strncpy(status, "BIBLIOTECA YOUTUBE MUSIC CARREGADA",
                                                sizeof(status) - 1);
                                    } else {
                                        strncpy(status, "ERRO AO CARREGAR BIBLIOTECA",
                                                sizeof(status) - 1);
                                    }
                                }
                                break;
                            }
                        }
                    }
                } else {
                    s32 tab_x = (s32)rsx_renderer_width() - margin - 150 * scale;
                    if (g_mouse.x >= tab_x && g_mouse.y < 62 * scale) {
                        g_plugins_screen = 1;
                        if (bridge_ready)
                            (void)bridge_client_plugins(g_plugin_states);
                    } else if (g_chat.count == 0) {
                        s32 card_gap = 8 * scale;
                        s32 card_start_y = 76 * scale;
                        s32 card_w = ((s32)rsx_renderer_width() -
                                      margin * 2 - card_gap * 2) / 3;
                        s32 available_h = (s32)rsx_renderer_height() -
                                          82 * scale - margin -
                                          card_start_y - card_gap * 2;
                        s32 card_h = available_h / 3;
                        s32 max_card_h = 76 * scale;
                        s32 col, row;
                        if (card_h > max_card_h) card_h = max_card_h;
                        col = (g_mouse.x - margin) / (card_w + card_gap);
                        row = (g_mouse.y - card_start_y) / (card_h + card_gap);
                        if (g_mouse.x >= margin &&
                            g_mouse.x < margin + 3 * card_w + 2 * card_gap &&
                            g_mouse.y >= card_start_y &&
                            row >= 0 && row < 3 && col >= 0 && col < 3 &&
                            g_mouse.x < margin + col * (card_w + card_gap) + card_w &&
                            g_mouse.y < card_start_y + row * (card_h + card_gap) + card_h) {
                            int suggestion = (int)(row * 3 + col);
                            if (suggestion < 7) {
                                strncpy(g_chat.input, g_webman_prompts[suggestion],
                                        sizeof(g_chat.input) - 1);
                                g_chat.input[sizeof(g_chat.input) - 1] = '\0';
                                g_chat.input_length = (u32)strlen(g_chat.input);
                                strncpy(status, "SUGESTAO ADICIONADA AO CHAT - PRESSIONE ENVIAR",
                                        sizeof(status) - 1);
                            }
                        } else {
                            s32 composer_h = 76 * scale;
                            s32 button_x = (s32)rsx_renderer_width() - margin - 100 * scale;
                            s32 button_y = (s32)rsx_renderer_height() - composer_h + 12 * scale;
                            if (g_mouse.x >= button_x && g_mouse.x < button_x + 100 * scale &&
                                g_mouse.y >= button_y && g_mouse.y < button_y + 52 * scale)
                                send_requested = 1;
                        }
                    } else {
                        s32 composer_h = 76 * scale;
                        s32 button_x = (s32)rsx_renderer_width() - margin - 100 * scale;
                        s32 button_y = (s32)rsx_renderer_height() - composer_h + 12 * scale;
                        if (g_mouse.x >= button_x && g_mouse.x < button_x + 100 * scale &&
                            g_mouse.y >= button_y && g_mouse.y < button_y + 52 * scale)
                            send_requested = 1;
                    }
                }
            }
            if (mouse_changed)
                rsx_renderer_cursor_update(g_mouse.x, g_mouse.y,
                                           g_mouse.connected);
        }

        if (!g_plugins_screen && send_requested)
            send_chat_message(bridge_ready, bridge_init_rc, status, sizeof(status));

        if (bridge_ready && bridge_client_poll(reply, sizeof(reply))) {
            chat_add_message(&g_chat, PS3AI_CHAT_ASSISTANT, reply);
            strncpy(status, "RESPOSTA RECEBIDA", sizeof(status) - 1);
            status[sizeof(status) - 1] = '\0';
        }

        if (!g_quit_requested) {
            if (g_music_screen)
                rsx_renderer_draw_music_library(g_selected_music, g_music_tracks,
                                                g_music_count, status);
            else if (g_plugins_screen)
                rsx_renderer_draw_plugins(g_selected_plugin, g_plugin_states, status);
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
