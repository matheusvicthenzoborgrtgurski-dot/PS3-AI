#include "keyboard_input.h"

#include <io/kb.h>
#include <string.h>

/* USB HID usage ID for F1; fallback for SDK headers that omit the alias. */
#ifndef KB_RAWKEY_F1
#define KB_RAWKEY_F1 0x3A
#endif

static int g_keyboard_ready;
static u16 g_pending_dead_key;

static int keyboard_append_codepoint(ps3ai_chat *chat, u32 cp);

static u32 keyboard_compose_dead_key(u16 accent, u32 cp)
{
    static const struct { u16 accent; char base; u16 lower; u16 upper; } map[] = {
        { 0x00B4, 'a', 0x00E1, 0x00C1 }, { 0x00B4, 'e', 0x00E9, 0x00C9 },
        { 0x00B4, 'i', 0x00ED, 0x00CD }, { 0x00B4, 'o', 0x00F3, 0x00D3 },
        { 0x00B4, 'u', 0x00FA, 0x00DA },
        { '^', 'a', 0x00E2, 0x00C2 }, { '^', 'e', 0x00EA, 0x00CA },
        { '^', 'o', 0x00F4, 0x00D4 },
        { '~', 'a', 0x00E3, 0x00C3 }, { '~', 'o', 0x00F5, 0x00D5 },
        { '`', 'a', 0x00E0, 0x00C0 },
    };
    u32 i;
    for (i = 0; i < sizeof(map) / sizeof(map[0]); ++i) {
        if (map[i].accent == accent &&
            (cp == (u32)map[i].base || cp == (u32)(map[i].base - 32)))
            return cp == (u32)map[i].base ? map[i].lower : map[i].upper;
    }
    return 0;
}

static int keyboard_append_typed_codepoint(ps3ai_chat *chat, u32 cp)
{
    u32 composed;
    if (!chat) return 0;
    if (g_pending_dead_key) {
        composed = keyboard_compose_dead_key(g_pending_dead_key, cp);
        if (composed) {
            g_pending_dead_key = 0;
            return keyboard_append_codepoint(chat, composed);
        }
        (void)keyboard_append_codepoint(chat, g_pending_dead_key);
        g_pending_dead_key = 0;
    }
    if (cp == 0x00B4 || cp == '^' || cp == '~' || cp == '`') {
        g_pending_dead_key = (u16)cp;
        return 1;
    }
    return keyboard_append_codepoint(chat, cp);
}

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

int keyboard_input_poll(ps3ai_chat *chat, int *send_requested, int *back_requested, int *settings_requested)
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
                if (raw == KB_RAWKEY_F1) {
                    if (settings_requested) *settings_requested = 1;
                } else {
                    keyboard_raw_key(raw, chat, send_requested, back_requested);
                }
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
                    if (keyboard_append_typed_codepoint(chat, value)) changed = 1;
                }
            }
        }
    }

    return changed;
}


/* Read navigation keys separately so chat typing never consumes settings input. */
u32 keyboard_settings_poll(void)
{
    KbInfo info;
    u32 port, actions = 0;
    if (!g_keyboard_ready) return 0;
    memset(&info, 0, sizeof(info));
    if (ioKbGetInfo(&info) != 0) return 0;
    for (port = 0; port < MAX_KB_PORT_NUM; ++port) {
        KbData data;
        u32 i;
        if (!info.status[port]) continue;
        memset(&data, 0, sizeof(data));
        if (ioKbRead(port, &data) != 0 || data.nb_keycode <= 0) continue;
        for (i = 0; i < (u32)data.nb_keycode && i < MAX_KEYCODES; ++i) {
            u16 key = data.keycode[i];
            u16 raw;
            if (!key) continue;
            if (key & KB_RAWDAT) {
                raw = (u16)(key & ~KB_RAWDAT);
                /* Accept both PSL1GHT raw-key aliases and standard USB HID usages. */
                if (raw == KB_RAWKEY_UP_ARROW || raw == 0x52)
                    actions |= PS3AI_KB_UP;
                else if (raw == KB_RAWKEY_DOWN_ARROW || raw == 0x51)
                    actions |= PS3AI_KB_DOWN;
                else if (raw == 0x50)
                    actions |= PS3AI_KB_LEFT;
                else if (raw == 0x4F)
                    actions |= PS3AI_KB_RIGHT;
                else if (raw == KB_RAWKEY_ENTER || raw == KB_RAWKEY_KPAD_ENTER ||
                         raw == 0x28 || raw == 0x58)
                    actions |= PS3AI_KB_CONFIRM;
                else if (raw == KB_RAWKEY_ESC || raw == 0x29)
                    actions |= PS3AI_KB_BACK;
            } else {
                raw = (u16)(key & ~KB_KEYPAD);
                if (raw == '\r' || raw == '\n') actions |= PS3AI_KB_CONFIRM;
                else if (raw == 0x1B) actions |= PS3AI_KB_BACK;
            }
        }
    }
    return actions;
}

void keyboard_input_shutdown(void)
{
    if (!g_keyboard_ready) return;
    ioKbEnd();
    g_keyboard_ready = 0;
}
