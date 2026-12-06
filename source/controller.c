#include <io/pad.h>

#include "controller.h"

static int g_controller_ready = 0;

int controller_init(void)
{
    int result = ioPadInit(7);
    if (result == 0)
        g_controller_ready = 1;
    return result;
}

u32 controller_read(void)
{
    padInfo info;
    padData data;
    u32 buttons = 0;
    int i;

    if (!g_controller_ready)
        return 0;

    if (ioPadGetInfo(&info) != 0)
        return 0;

    for (i = 0; i < MAX_PADS; ++i) {
        if (info.status[i]) {
            if (ioPadGetData(i, &data) != 0)
                continue;

            if (data.BTN_UP)       buttons |= PS3AI_BTN_UP;
            if (data.BTN_DOWN)     buttons |= PS3AI_BTN_DOWN;
            if (data.BTN_LEFT)     buttons |= PS3AI_BTN_LEFT;
            if (data.BTN_RIGHT)    buttons |= PS3AI_BTN_RIGHT;
            if (data.BTN_CROSS)    buttons |= PS3AI_BTN_CONFIRM;
            if (data.BTN_CIRCLE)   buttons |= PS3AI_BTN_BACK;
            if (data.BTN_START)    buttons |= PS3AI_BTN_START;
            if (data.BTN_SELECT)   buttons |= PS3AI_BTN_SELECT;
            if (data.BTN_L1)       buttons |= PS3AI_BTN_L1;
            if (data.BTN_R1)       buttons |= PS3AI_BTN_R1;
            break;
        }
    }

    return buttons;
}

void controller_shutdown(void)
{
    if (g_controller_ready) {
        ioPadEnd();
        g_controller_ready = 0;
    }
}
