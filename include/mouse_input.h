#ifndef PS3AI_MOUSE_INPUT_H
#define PS3AI_MOUSE_INPUT_H

#include <ppu-types.h>

typedef struct {
    s32 x;
    s32 y;
    u8 buttons;
    u8 pressed;
    u8 moved;
    u8 connected;
} ps3ai_mouse_state;

int mouse_input_init(void);
void mouse_input_shutdown(void);
/* Returns 1 only when position or button state changed. */
int mouse_input_poll(ps3ai_mouse_state *state, u32 screen_width, u32 screen_height);

#endif
