#ifndef PS3AI_RSX_RENDERER_H
#define PS3AI_RSX_RENDERER_H

#include <ppu-types.h>
#include "chat.h"
#include "bridge_client.h"

int rsx_renderer_init(void);
void rsx_renderer_draw_chat(const ps3ai_chat *chat, const char *status);
void rsx_renderer_draw_plugins(int selected, const int enabled[3], const char *status);
void rsx_renderer_draw_music_library(int selected,
                                     const ps3ai_music_track *tracks,
                                     size_t track_count, const char *status);
void rsx_renderer_cursor_update(s32 x, s32 y, int visible);
u32 rsx_renderer_width(void);
u32 rsx_renderer_height(void);
void rsx_renderer_shutdown(void);

#endif
