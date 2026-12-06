#include "chat.h"
#include <string.h>

static u32 physical_index(const ps3ai_chat *chat, u32 logical)
{
    return (chat->first + logical) % PS3AI_CHAT_MAX_MESSAGES;
}

void chat_init(ps3ai_chat *chat)
{
    if (!chat) return;
    memset(chat, 0, sizeof(*chat));
}

void chat_clear(ps3ai_chat *chat)
{
    if (!chat) return;
    memset(chat, 0, sizeof(*chat));
}

int chat_add_message(ps3ai_chat *chat, ps3ai_chat_role role, const char *text)
{
    u32 index;
    u32 length;
    if (!chat || !text || !text[0]) return 0;

    length = (u32)strlen(text);
    if (length >= PS3AI_CHAT_MESSAGE_SIZE) length = PS3AI_CHAT_MESSAGE_SIZE - 1;

    if (chat->count < PS3AI_CHAT_MAX_MESSAGES) {
        index = physical_index(chat, chat->count);
        chat->count++;
    } else {
        index = chat->first;
        chat->first = (chat->first + 1) % PS3AI_CHAT_MAX_MESSAGES;
        if (chat->scroll > 0) chat->scroll--;
    }

    chat->messages[index].role = role;
    memcpy(chat->messages[index].text, text, length);
    chat->messages[index].text[length] = '\0';
    chat->scroll = 0;
    return 1;
}

int chat_input_append(ps3ai_chat *chat, const char *text)
{
    u32 length;
    u32 available;
    if (!chat || !text) return 0;
    length = (u32)strlen(text);
    available = (PS3AI_CHAT_INPUT_SIZE - 1) - chat->input_length;
    if (length > available) length = available;
    if (length == 0) return 0;
    memcpy(chat->input + chat->input_length, text, length);
    chat->input_length += length;
    chat->input[chat->input_length] = '\0';
    return 1;
}

void chat_input_backspace(ps3ai_chat *chat)
{
    u32 i;
    if (!chat || chat->input_length == 0) return;
    i = chat->input_length - 1;
    while (i > 0 && (((u8)chat->input[i] & 0xC0) == 0x80)) i--;
    chat->input[i] = '\0';
    chat->input_length = i;
}

int chat_send_input(ps3ai_chat *chat)
{
    if (!chat || chat->input_length == 0) return 0;
    if (!chat_add_message(chat, PS3AI_CHAT_USER, chat->input)) return 0;
    chat->input_length = 0;
    chat->input[0] = '\0';
    return 1;
}

u32 chat_visible_count(const ps3ai_chat *chat)
{
    u32 end;
    if (!chat) return 0;
    end = chat->count - chat->scroll;
    return end < PS3AI_CHAT_VISIBLE_LINES ? end : PS3AI_CHAT_VISIBLE_LINES;
}

void chat_scroll_up(ps3ai_chat *chat, u32 lines)
{
    u32 max_scroll;
    if (!chat) return;
    max_scroll = chat->count > PS3AI_CHAT_VISIBLE_LINES ?
        chat->count - PS3AI_CHAT_VISIBLE_LINES : 0;
    chat->scroll = (chat->scroll + lines > max_scroll) ?
        max_scroll : chat->scroll + lines;
}

void chat_scroll_down(ps3ai_chat *chat, u32 lines)
{
    if (!chat) return;
    chat->scroll = lines >= chat->scroll ? 0 : chat->scroll - lines;
}

const ps3ai_chat_message *chat_visible_message(const ps3ai_chat *chat, u32 row)
{
    u32 start;
    if (!chat || row >= chat_visible_count(chat)) return 0;
    start = chat->count - chat_visible_count(chat) - chat->scroll;
    return &chat->messages[physical_index(chat, start + row)];
}
