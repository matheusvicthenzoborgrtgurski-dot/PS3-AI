#ifndef PS3AI_CHAT_H
#define PS3AI_CHAT_H

#include <ppu-types.h>

#define PS3AI_CHAT_MAX_MESSAGES 64
#define PS3AI_CHAT_MESSAGE_SIZE 384
#define PS3AI_CHAT_REPLY_SIZE 16384
#define PS3AI_CHAT_INPUT_SIZE 256
#define PS3AI_CHAT_VISIBLE_LINES 7

typedef enum {
    PS3AI_CHAT_USER = 0,
    PS3AI_CHAT_ASSISTANT = 1,
    PS3AI_CHAT_SYSTEM = 2
} ps3ai_chat_role;

typedef struct {
    ps3ai_chat_role role;
    char text[PS3AI_CHAT_MESSAGE_SIZE];
} ps3ai_chat_message;

typedef struct {
    ps3ai_chat_message messages[PS3AI_CHAT_MAX_MESSAGES];
    u32 count;
    u32 first;
    u32 scroll;
    char input[PS3AI_CHAT_INPUT_SIZE];
    u32 input_length;
} ps3ai_chat;

void chat_init(ps3ai_chat *chat);
void chat_clear(ps3ai_chat *chat);
int chat_add_message(ps3ai_chat *chat, ps3ai_chat_role role, const char *text);
int chat_input_append(ps3ai_chat *chat, const char *utf8_text);
void chat_input_backspace(ps3ai_chat *chat);
int chat_send_input(ps3ai_chat *chat);
void chat_scroll_up(ps3ai_chat *chat, u32 lines);
void chat_scroll_down(ps3ai_chat *chat, u32 lines);
u32 chat_visible_count(const ps3ai_chat *chat);
const ps3ai_chat_message *chat_visible_message(const ps3ai_chat *chat, u32 row);

#endif
