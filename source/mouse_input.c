#include "mouse_input.h"
#include <io/mouse.h>
#include <string.h>

static int g_mouse_ready;
static u8 g_previous_buttons;

int mouse_input_init(void)
{
    if (g_mouse_ready) return 0;
    if (ioMouseInit(1) != 0) return -1;
    g_mouse_ready = 1;
    g_previous_buttons = 0;
    return 0;
}

void mouse_input_shutdown(void)
{
    if (!g_mouse_ready) return;
    ioMouseEnd();
    g_mouse_ready = 0;
}

int mouse_input_poll(ps3ai_mouse_state *state, u32 width, u32 height)
{
    mouseInfo info;
    mouseData data;
    s32 next_x, next_y;
    u8 next_buttons;
    int changed = 0;

    if (!state || !g_mouse_ready || width == 0 || height == 0) return 0;
    memset(&info, 0, sizeof(info));
    if (ioMouseGetInfo(&info) != 0 || info.connected == 0) {
        if (state->connected || state->buttons) changed = 1;
        state->connected = 0;
        state->pressed = 0;
        state->buttons = 0;
        state->moved = 0;
        g_previous_buttons = 0;
        return changed;
    }

    if (!state->connected) changed = 1;
    state->connected = 1;
    memset(&data, 0, sizeof(data));
    if (ioMouseGetData(0, &data) != 0 || !data.update) return changed;

    next_x = state->x + data.x_axis;
    next_y = state->y + data.y_axis;
    if (next_x < 0) next_x = 0;
    if (next_y < 0) next_y = 0;
    if (next_x >= (s32)width) next_x = (s32)width - 1;
    if (next_y >= (s32)height) next_y = (s32)height - 1;

    next_buttons = data.buttons;
    state->moved = (next_x != state->x || next_y != state->y) ? 1 : 0;
    if (state->moved) {
        state->x = next_x;
        state->y = next_y;
        changed = 1;
    }

    state->pressed = (u8)(next_buttons & (u8)~g_previous_buttons);
    if (next_buttons != g_previous_buttons) changed = 1;
    state->buttons = next_buttons;
    g_previous_buttons = next_buttons;
    return changed;
}
