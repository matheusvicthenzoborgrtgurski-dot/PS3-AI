#ifndef PS3AI_CONTROLLER_H
#define PS3AI_CONTROLLER_H

#include <ppu-types.h>

#define PS3AI_BTN_UP       (1u << 0)
#define PS3AI_BTN_DOWN     (1u << 1)
#define PS3AI_BTN_LEFT     (1u << 2)
#define PS3AI_BTN_RIGHT    (1u << 3)
#define PS3AI_BTN_CONFIRM  (1u << 4)
#define PS3AI_BTN_BACK     (1u << 5)
#define PS3AI_BTN_START    (1u << 6)
#define PS3AI_BTN_SELECT   (1u << 7)
#define PS3AI_BTN_L1       (1u << 8)
#define PS3AI_BTN_R1       (1u << 9)

int controller_init(void);
u32 controller_read(void);
void controller_shutdown(void);

#endif
