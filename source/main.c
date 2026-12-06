#include <stdio.h>
#include <stdlib.h>
#include <sysutil/sysutil.h>

#include "controller.h"

static volatile int g_exit_requested = 0;

static void system_event_handler(u64 status, u64 param, void *userdata)
{
    (void)param;
    (void)userdata;

    if (status == SYSUTIL_EXIT_GAME)
        g_exit_requested = 1;
}

int main(int argc, const char *argv[])
{
    u32 previous_buttons = 0;
    (void)argc;
    (void)argv;

    printf("PS3-AI Alpha 0.1 starting...\n");

    if (sysUtilRegisterCallback(SYSUTIL_SYSUTIL_EVENT_SLOT0, system_event_handler, NULL) != 0) {
        printf("PS3-AI: callback registration failed.\n");
        return 1;
    }

    if (controller_init() != 0) {
        printf("PS3-AI: controller initialization failed.\n");
        sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);
        return 1;
    }

    printf("PS3-AI: DualShock 3 input ready.\n");
    printf("PS3-AI: renderer is the next development stage.\n");

    while (!g_exit_requested) {
        u32 buttons = controller_read();
        u32 pressed = buttons & ~previous_buttons;

        if (pressed & PS3AI_BTN_START)
            printf("PS3-AI: START pressed.\n");

        previous_buttons = buttons;
        sysUtilCheckCallback();
    }

    controller_shutdown();
    sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);
    printf("PS3-AI: returning to XMB.\n");
    return 0;
}
