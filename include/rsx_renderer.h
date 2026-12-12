#ifndef PS3AI_RSX_RENDERER_H
#define PS3AI_RSX_RENDERER_H

#include <ppu-types.h>
#include "chat.h"
#include "audio_player.h"

int rsx_renderer_init(void);
void rsx_renderer_draw_chat(const ps3ai_chat *chat, const char *status);
void rsx_renderer_draw_settings(const ps3ai_music_settings *settings, u32 selected, const char *status);
void rsx_renderer_cursor_update(s32 x, s32 y, int visible);
u32 rsx_renderer_width(void);
u32 rsx_renderer_height(void);
void rsx_renderer_shutdown(void);

#endif
