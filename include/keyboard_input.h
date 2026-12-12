#ifndef PS3AI_KEYBOARD_INPUT_H
#define PS3AI_KEYBOARD_INPUT_H

#include "chat.h"

int keyboard_input_init(void);
int keyboard_input_poll(ps3ai_chat *chat, int *send_requested, int *back_requested, int *settings_requested);
void keyboard_input_shutdown(void);

#endif
