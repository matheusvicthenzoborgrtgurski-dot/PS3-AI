#include "keyboard_input.h"

#include <io/kb.h>
#include <string.h>

static int g_keyboard_ready;

int keyboard_input_init(void)
{
    KbInfo info;
    u32 i;

    if (g_keyboard_ready) return 0;
    if (ioKbInit(MAX_KB_PORT_NUM) != 0) return -1;

    memset(&info, 0, sizeof(info));
    if (ioKbGetInfo(&info) != 0) {
        ioKbEnd();
        return -2;
    }

    /* Configure every USB keyboard port, as in the known-working reference app. */
    for (i = 0; i < MAX_KB_PORT_NUM; ++i) {
        (void)ioKbSetReadMode(i, KB_RMODE_INPUTCHAR);
        (void)ioKbSetCodeType(i, KB_CODETYPE_ASCII);
        (void)ioKbClearBuf(i);
    }

    g_keyboard_ready = 1;
    return 0;
}

static void keyboard_raw_key(u16 raw, ps3ai_chat *chat,
                             int *send_requested, int *back_requested)
{
    switch (raw) {
        case KB_RAWKEY_ENTER:
        case KB_RAWKEY_KPAD_ENTER:
            if (send_requested) *send_requested = 1;
            break;
        case KB_RAWKEY_ESC:
            if (back_requested) *back_requested = 1;
            break;
        case KB_RAWKEY_BS:
        case KB_RAWKEY_DELETE:
            if (chat && chat->input_length) chat_input_backspace(chat);
            break;
        case KB_RAWKEY_UP_ARROW:
            if (chat) chat_scroll_up(chat, 1);
            break;
        case KB_RAWKEY_DOWN_ARROW:
            if (chat) chat_scroll_down(chat, 1);
            break;
        case KB_RAWKEY_PAGE_UP:
            if (chat) chat_scroll_up(chat, PS3AI_CHAT_VISIBLE_LINES);
            break;
        case KB_RAWKEY_PAGE_DOWN:
            if (chat) chat_scroll_down(chat, PS3AI_CHAT_VISIBLE_LINES);
            break;
        default:
            break;
    }
}

int keyboard_input_poll(ps3ai_chat *chat, int *send_requested, int *back_requested)
{
    KbInfo info;
    u32 port;
    int changed = 0;

    if (!chat || !g_keyboard_ready) return 0;

    memset(&info, 0, sizeof(info));
    if (ioKbGetInfo(&info) != 0) return 0;

    for (port = 0; port < MAX_KB_PORT_NUM; ++port) {
        KbData data;
        u32 k;

        if (!info.status[port])
            continue;

        memset(&data, 0, sizeof(data));
        if (ioKbRead(port, &data) != 0 || data.nb_keycode <= 0)
            continue;

        for (k = 0; k < (u32)data.nb_keycode && k < MAX_KEYCODES; ++k) {
            u16 key = data.keycode[k];

            if (key == 0)
                continue;

            if (key & KB_RAWDAT) {
                keyboard_raw_key((u16)(key & ~KB_RAWDAT), chat,
                                 send_requested, back_requested);
            } else if (key == '\r' || key == '\n') {
                if (send_requested) *send_requested = 1;
            } else if (key == '\b' || key == 0x7f) {
                if (chat->input_length) {
                    chat_input_backspace(chat);
                    changed = 1;
                }
            } else if (key == 0x1b) {
                if (back_requested) *back_requested = 1;
            } else if (key >= 32 && key <= 126) {
                char character[2];
                character[0] = (char)key;
                character[1] = '\0';
                if (chat_input_append(chat, character)) changed = 1;
            }
        }
    }

    return changed;
}

void keyboard_input_shutdown(void)
{
    if (!g_keyboard_ready) return;
    ioKbEnd();
    g_keyboard_ready = 0;
}
