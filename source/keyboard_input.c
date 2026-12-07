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

static int keyboard_append_codepoint(ps3ai_chat *chat, u32 cp)
{
    char encoded[3];
    if (!chat || cp < 0x20 || cp > 0xFF || cp == 0x7F) return 0;
    if (cp < 0x80) {
        encoded[0] = (char)cp;
        encoded[1] = '\0';
    } else {
        encoded[0] = (char)(0xC0 | (cp >> 6));
        encoded[1] = (char)(0x80 | (cp & 0x3F));
        encoded[2] = '\0';
    }
    return chat_input_append(chat, encoded);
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
        case KB_RAWKEY_SPACE:
            if (chat) (void)chat_input_append(chat, " ");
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
            u16 value;

            if (key == 0)
                continue;

            if (key & KB_RAWDAT) {
                u16 raw = (u16)(key & ~KB_RAWDAT);
                keyboard_raw_key(raw, chat, send_requested, back_requested);
                if (raw == KB_RAWKEY_SPACE) changed = 1;
            } else {
                value = (u16)(key & ~KB_KEYPAD);
                if (value == '\r' || value == '\n') {
                    if (send_requested) *send_requested = 1;
                } else if (value == '\b' || value == 0x7f) {
                    if (chat->input_length) {
                        chat_input_backspace(chat);
                        changed = 1;
                    }
                } else if (value == 0x1b) {
                    if (back_requested) *back_requested = 1;
                } else if (value >= 0x20 && value != 0x7f) {
                    if (keyboard_append_codepoint(chat, value)) changed = 1;
                }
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
