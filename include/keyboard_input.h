#ifndef PS3AI_KEYBOARD_INPUT_H
#define PS3AI_KEYBOARD_INPUT_H

#include "chat.h"

int keyboard_input_init(void);
int keyboard_input_poll(ps3ai_chat *chat, int *send_requested, int *back_requested, int *settings_requested);
/* Bit flags returned while the soundtrack settings screen is open. */
#define PS3AI_KB_UP      0x01u
#define PS3AI_KB_DOWN    0x02u
#define PS3AI_KB_LEFT    0x04u
#define PS3AI_KB_RIGHT   0x08u
#define PS3AI_KB_CONFIRM 0x10u
#define PS3AI_KB_BACK    0x20u
u32 keyboard_settings_poll(void);
void keyboard_input_shutdown(void);

#endif
