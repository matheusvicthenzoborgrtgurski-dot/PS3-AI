#ifndef PS3AI_BRIDGE_CLIENT_H
#define PS3AI_BRIDGE_CLIENT_H

#include <stddef.h>

#define PS3AI_MUSIC_MAX_TRACKS 64

typedef struct {
    char video_id[32];
    char title[96];
    char artist[96];
    char kind[2]; /* M = music track, P = playlist */
    int duration_seconds;
} ps3ai_music_track;

int bridge_client_init(void);
void bridge_client_set_voice_enabled(int enabled);
int bridge_client_request(const char *message);
/* Returns 1 when a request finishes, 0 while idle/running. */
int bridge_client_poll(char *reply, size_t reply_size);
int bridge_client_plugins(int enabled[3]);
int bridge_client_plugin_toggle(int index, int enabled, int states[3]);
/* Fetches the imported, metadata-only YouTube Music library from the bridge. */
int bridge_client_music_library(ps3ai_music_track *tracks, size_t capacity,
                                size_t *track_count);
void bridge_client_shutdown(void);

#endif
