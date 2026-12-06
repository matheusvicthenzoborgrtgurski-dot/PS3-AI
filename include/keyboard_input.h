#ifndef PS3AI_KEYBOARD_INPUT_H
#define PS3AI_KEYBOARD_INPUT_H

#include "chat.h"

int keyboard_input_init(void);
void keyboard_input_poll(ps3ai_chat *chat, int *send_requested);
void keyboard_input_shutdown(void);

#endif
