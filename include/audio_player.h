#ifndef PS3AI_AUDIO_PLAYER_H
#define PS3AI_AUDIO_PLAYER_H

#include <ppu-types.h>

typedef struct {
    int master_enabled;
    u8 enabled_mask;
    u8 order[3];
    int voice_enabled;
} ps3ai_music_settings;

void audio_player_get_settings(ps3ai_music_settings *settings);
void audio_player_apply_settings(const ps3ai_music_settings *settings);
int audio_player_set_settings(const ps3ai_music_settings *settings);
int audio_player_init(void);
void audio_player_shutdown(void);
/* Queue one synthesized MP3 for playback through the existing audio worker. */
int audio_player_queue_speech(const char *path);

#endif
