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
    (void)ioMouseClearBuf(0);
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
    mouseDataList list;
    int changed = 0;
    u32 i, count;

    if (!state || !g_mouse_ready || width == 0 || height == 0)
        return 0;

    state->pressed = 0;
    state->moved = 0;

    memset(&info, 0, sizeof(info));
    if (ioMouseGetInfo(&info) != 0 || info.connected == 0 ||
        info.status[0] == 0) {
        if (state->connected || state->buttons)
            changed = 1;
        state->connected = 0;
        state->buttons = 0;
        g_previous_buttons = 0;
        return changed;
    }

    if (!state->connected) {
        state->connected = 1;
        state->x = (s32)(width / 2);
        state->y = (s32)(height / 2);
        changed = 1;
    }

    memset(&list, 0, sizeof(list));
    if (ioMouseGetDataList(0, &list) != 0)
        return changed;

    count = list.count;
    if (count > MOUSE_MAX_DATA_LIST)
        count = MOUSE_MAX_DATA_LIST;

    for (i = 0; i < count; ++i) {
        mouseData *data = &list.list[i];
        s32 next_x = state->x + (s32)data->x_axis * 2;
        s32 next_y = state->y + (s32)data->y_axis * 2;
        u8 pressed;

        if (next_x < 0) next_x = 0;
        if (next_y < 0) next_y = 0;
        if (next_x >= (s32)width) next_x = (s32)width - 1;
        if (next_y >= (s32)height) next_y = (s32)height - 1;

        if (next_x != state->x || next_y != state->y) {
            state->x = next_x;
            state->y = next_y;
            state->moved = 1;
            changed = 1;
        }

        pressed = (u8)(data->buttons & (u8)~g_previous_buttons);
        if (pressed) {
            state->pressed |= pressed;
            changed = 1;
        }
        if (data->buttons != g_previous_buttons)
            changed = 1;

        state->buttons = data->buttons;
        g_previous_buttons = data->buttons;
    }

    return changed;
}
