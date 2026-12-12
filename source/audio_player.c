#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "minimp3.h"
#include "audio_player.h"

#include <audio/audio.h>
#include <sys/thread.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

#define AUDIO_RATE 48000.0
#define AUDIO_STACK (128 * 1024)
#define TRACK_COUNT 3
#define OUT_CAPACITY 4096
#define SETTINGS_PATH "/dev_hdd0/game/PS3AI0001/USRDIR/music.cfg"

static const char *g_track_paths[TRACK_COUNT] = {
    "/dev_hdd0/game/PS3AI0001/USRDIR/assets/music/vidssave.com Strobe 256KBPS.mp3",
    "/dev_hdd0/game/PS3AI0001/USRDIR/assets/music/vidssave.com dark fantasy 256KBPS.mp3",
    "/dev_hdd0/game/PS3AI0001/USRDIR/assets/music/vidssave.com dark fantasy II 256KBPS.mp3"
};

typedef struct { unsigned char *data; size_t size; } audio_track;
static audio_track g_tracks[TRACK_COUNT];
static mp3dec_t g_decoder;
static int g_track_index;
static size_t g_track_offset;
static double g_resample_pos;
static float g_out[OUT_CAPACITY * 2];
static unsigned int g_out_count, g_out_pos;
static u32 g_port;
static audioPortConfig g_config;
static sys_ppu_thread_t g_thread;
static int g_thread_valid, g_audio_ready, g_port_open;
static volatile int g_stop;
static volatile unsigned int g_settings_generation;
static volatile int g_master_enabled = 1;
static volatile unsigned int g_enabled_mask = 7;
static volatile unsigned int g_order[3] = {0,1,2};
static unsigned int g_worker_generation;
#define SPEECH_PATH_SIZE 256
static char g_speech_path[SPEECH_PATH_SIZE];
static volatile int g_speech_pending;
static volatile int g_speech_busy;
static unsigned char *g_speech_data;
static size_t g_speech_size, g_speech_offset;
static mp3dec_t g_speech_decoder;
static double g_speech_resample_pos;
static float g_speech_out[OUT_CAPACITY * 2];
static unsigned int g_speech_out_count, g_speech_out_pos;
static int g_speech_active;


static void defaults(ps3ai_music_settings *s)
{
    s->master_enabled = 1;
    s->enabled_mask = 7;
    s->order[0] = 0; s->order[1] = 1; s->order[2] = 2;
    s->voice_enabled = 1;
}
static int valid_order(const ps3ai_music_settings *s)
{
    return s->order[0] < 3 && s->order[1] < 3 && s->order[2] < 3 &&
           s->order[0] != s->order[1] && s->order[0] != s->order[2] &&
           s->order[1] != s->order[2];
}
void audio_player_get_settings(ps3ai_music_settings *s)
{
    FILE *f;
    int master, mask, a, b, c, voice = 1;
    if (!s) return;
    defaults(s);
    f = fopen(SETTINGS_PATH, "r");
    if (!f) return;
    if (fscanf(f, "%d %d %d %d %d", &master, &mask, &a, &b, &c) == 5) {
        (void)fscanf(f, "%d", &voice);
        ps3ai_music_settings loaded;
        loaded.master_enabled = master ? 1 : 0;
        loaded.enabled_mask = (u8)(mask & 7);
        loaded.order[0] = (u8)a; loaded.order[1] = (u8)b; loaded.order[2] = (u8)c;
        loaded.voice_enabled = voice ? 1 : 0;
        if (a >= 0 && b >= 0 && c >= 0 && valid_order(&loaded))
            *s = loaded;
    }
    fclose(f);
}
void audio_player_apply_settings(const ps3ai_music_settings *s)
{
    ps3ai_music_settings clean;
    if (!s || !valid_order(s)) return;
    clean = *s;
    clean.master_enabled = clean.master_enabled ? 1 : 0;
    clean.enabled_mask &= 7;
    g_master_enabled = clean.master_enabled;
    g_enabled_mask = clean.enabled_mask;
    g_order[0] = clean.order[0]; g_order[1] = clean.order[1]; g_order[2] = clean.order[2];
    ++g_settings_generation;
}

int audio_player_set_settings(const ps3ai_music_settings *s)
{
    FILE *f;
    ps3ai_music_settings clean;
    int write_error, close_error;
    if (!s || !valid_order(s)) return -1;
    clean = *s;
    clean.master_enabled = clean.master_enabled ? 1 : 0;
    clean.enabled_mask &= 7;
    clean.voice_enabled = clean.voice_enabled ? 1 : 0;

    /* USRDIR already exists after installation; avoid mkdir/rename on HEN. */
    f = fopen(SETTINGS_PATH, "w");
    if (!f) return -2;
    write_error = fprintf(f, "%d %u %u %u %u %d\n", clean.master_enabled,
                          clean.enabled_mask, clean.order[0],
                          clean.order[1], clean.order[2], clean.voice_enabled) < 0;
    close_error = fclose(f) != 0;
    if (write_error || close_error) return -3;

    audio_player_apply_settings(&clean);
    return 0;
}

static int load_track(int index)
{
    FILE *file;
    long length;
    size_t got;
    /* Music is staged and verified at this exact installed USRDIR path. */
    file = fopen(g_track_paths[index], "rb");
    if (!file) return -1;
    if (fseek(file, 0, SEEK_END) != 0) { fclose(file); return -1; }
    length = ftell(file);
    if (length <= 0 || fseek(file, 0, SEEK_SET) != 0) { fclose(file); return -1; }
    g_tracks[index].data = (unsigned char *)malloc((size_t)length);
    if (!g_tracks[index].data) { fclose(file); return -1; }
    got = fread(g_tracks[index].data, 1, (size_t)length, file);
    fclose(file);
    if (got != (size_t)length) {
        free(g_tracks[index].data); g_tracks[index].data = NULL; return -1;
    }
    g_tracks[index].size = got;
    return 0;
}
static int next_enabled_track(int after)
{
    int step;
    if (!g_master_enabled || !(g_enabled_mask & 7)) return -1;
    for (step = 1; step <= 3; ++step) {
        int pos = (after + step) % 3;
        int track = (int)g_order[pos];
        if (g_enabled_mask & (1u << track)) return track;
    }
    return -1;
}
static void select_track(int index)
{
    g_track_index = index;
    g_track_offset = 0; g_resample_pos = 0.0;
    g_out_count = 0; g_out_pos = 0;
    mp3dec_init(&g_decoder);
}
static void apply_worker_settings(void)
{
    int first = -1, i;
    if (g_worker_generation == g_settings_generation) return;
    g_worker_generation = g_settings_generation;
    if (!g_master_enabled || !(g_enabled_mask & 7)) {
        g_out_count = g_out_pos = 0;
        return;
    }
    for (i = 0; i < 3; ++i) {
        int track = (int)g_order[i];
        if (g_enabled_mask & (1u << track)) { first = track; break; }
    }
    if (first >= 0 && (!(g_enabled_mask & (1u << g_track_index)) ||
                       g_out_pos >= g_out_count))
        select_track(first);
}
static int decode_output_frame(void)
{
    int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    mp3dec_frame_info_t info;
    size_t remaining;
    int samples, channels;
    double step;
    while (g_track_offset < g_tracks[g_track_index].size) {
        remaining = g_tracks[g_track_index].size - g_track_offset;
        samples = mp3dec_decode_frame(&g_decoder,
            g_tracks[g_track_index].data + g_track_offset,
            (int)remaining, pcm, &info);
        if (info.frame_bytes > 0) g_track_offset += (size_t)info.frame_bytes;
        if (samples <= 0) {
            if (info.frame_bytes > 0) continue;
            break;
        }
        channels = info.channels == 1 ? 1 : 2;
        if (info.hz <= 0) continue;
        step = (double)info.hz / AUDIO_RATE;
        g_out_count = 0; g_out_pos = 0;
        while (g_resample_pos < (double)samples && g_out_count < OUT_CAPACITY) {
            int at = (int)g_resample_pos;
            int left = pcm[at * channels];
            int right = channels == 1 ? left : pcm[at * 2 + 1];
            g_out[g_out_count * 2] = ((float)left / 32768.0f) * 0.22f;
            g_out[g_out_count * 2 + 1] = ((float)right / 32768.0f) * 0.22f;
            ++g_out_count; g_resample_pos += step;
        }
        g_resample_pos -= (double)samples;
        if (g_out_count) return 1;
    }
    {
        int next = next_enabled_track(-1);
        int pos;
        if (next >= 0) {
            for (pos = 0; pos < 3; ++pos)
                if ((int)g_order[pos] == g_track_index) break;
            next = next_enabled_track(pos < 3 ? pos : 2);
            if (next < 0) next = g_track_index;
            select_track(next);
        }
    }
    return 0;
}

int audio_player_queue_speech(const char *path)
{
    size_t n;
    if (!g_thread_valid || !path || !path[0] || g_speech_busy) return -1;
    n = strlen(path);
    if (n >= sizeof(g_speech_path)) return -1;
    memcpy(g_speech_path, path, n + 1);
    g_speech_busy = 1;
    g_speech_pending = 1;
    return 0;
}

static void speech_stop(void)
{
    free(g_speech_data);
    g_speech_data = NULL;
    g_speech_size = g_speech_offset = 0;
    g_speech_out_count = g_speech_out_pos = 0;
    g_speech_active = 0;
    g_speech_busy = 0;
}

static void speech_start_pending(void)
{
    FILE *f;
    long length;
    if (!g_speech_pending) return;
    g_speech_pending = 0;
    f = fopen(g_speech_path, "rb");
    if (!f || fseek(f, 0, SEEK_END) != 0) {
        if (f) fclose(f);
        speech_stop();
        return;
    }
    length = ftell(f);
    if (length <= 0 || length > 4 * 1024 * 1024 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f); speech_stop(); return;
    }
    g_speech_data = (unsigned char *)malloc((size_t)length);
    if (!g_speech_data) { fclose(f); speech_stop(); return; }
    if (fread(g_speech_data, 1, (size_t)length, f) != (size_t)length) {
        fclose(f); speech_stop(); return;
    }
    fclose(f);
    (void)unlink(g_speech_path);
    g_speech_size = (size_t)length;
    g_speech_offset = 0;
    g_speech_resample_pos = 0.0;
    g_speech_out_count = g_speech_out_pos = 0;
    mp3dec_init(&g_speech_decoder);
    g_speech_active = 1;
}

static int speech_decode_frame(void)
{
    int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    mp3dec_frame_info_t info;
    int samples, channels;
    double step;
    while (g_speech_offset < g_speech_size) {
        size_t remaining = g_speech_size - g_speech_offset;
        samples = mp3dec_decode_frame(&g_speech_decoder,
            g_speech_data + g_speech_offset, (int)remaining, pcm, &info);
        if (info.frame_bytes > 0) g_speech_offset += (size_t)info.frame_bytes;
        if (samples <= 0) {
            if (info.frame_bytes > 0) continue;
            break;
        }
        channels = info.channels == 1 ? 1 : 2;
        if (info.hz <= 0) continue;
        step = (double)info.hz / AUDIO_RATE;
        g_speech_out_count = 0; g_speech_out_pos = 0;
        while (g_speech_resample_pos < (double)samples &&
               g_speech_out_count < OUT_CAPACITY) {
            int at = (int)g_speech_resample_pos;
            int left = pcm[at * channels];
            int right = channels == 1 ? left : pcm[at * 2 + 1];
            g_speech_out[g_speech_out_count * 2] = ((float)left / 32768.0f) * 0.85f;
            g_speech_out[g_speech_out_count * 2 + 1] = ((float)right / 32768.0f) * 0.85f;
            ++g_speech_out_count;
            g_speech_resample_pos += step;
        }
        g_speech_resample_pos -= (double)samples;
        if (g_speech_out_count) return 1;
    }
    speech_stop();
    return 0;
}

static void next_stereo_sample(float *left, float *right)
{
    if (g_speech_pending) speech_start_pending();
    while (g_speech_active && g_speech_out_pos >= g_speech_out_count) {
        if (!speech_decode_frame()) break;
    }
    if (g_speech_active && g_speech_out_pos < g_speech_out_count) {
        *left = g_speech_out[g_speech_out_pos * 2];
        *right = g_speech_out[g_speech_out_pos * 2 + 1];
        ++g_speech_out_pos;
        return;
    }
    while (g_out_pos >= g_out_count) {
        if (!g_master_enabled || !(g_enabled_mask & 7)) {
            *left = *right = 0.0f; return;
        }
        if (!decode_output_frame()) {
            if (!g_master_enabled || !(g_enabled_mask & 7)) {
                *left = *right = 0.0f; return;
            }
        }
    }
    *left = g_out[g_out_pos * 2]; *right = g_out[g_out_pos * 2 + 1];
    ++g_out_pos;
}
static void audio_worker(void *arg)
{
    u32 write_index = 1;
    float *base;
    (void)arg;
    base = (float *)(u64)g_config.audioDataStart;
    while (!g_stop) {
        u32 read_index;
        apply_worker_settings();
        if (audioGetPortConfig(g_port, &g_config) != 0) { sysThreadYield(); continue; }
        read_index = (u32)(*(volatile u64 *)(u64)g_config.readIndex);
        if (write_index == read_index) { sysThreadYield(); continue; }
        {
            float *block = base + (write_index * 2 * AUDIO_BLOCK_SAMPLES);
            unsigned int i;
            for (i = 0; i < AUDIO_BLOCK_SAMPLES; ++i)
                next_stereo_sample(&block[i * 2], &block[i * 2 + 1]);
        }
        write_index = (write_index + 1) % AUDIO_BLOCK_8;
    }
    sysThreadExit(0);
}
int audio_player_init(void)
{
    audioPortParam params;
    ps3ai_music_settings settings;
    int i;
    int failure_code = -20;
    memset(g_tracks, 0, sizeof(g_tracks));
    audio_player_get_settings(&settings);
    g_master_enabled = settings.master_enabled;
    g_enabled_mask = settings.enabled_mask;
    g_order[0] = settings.order[0]; g_order[1] = settings.order[1]; g_order[2] = settings.order[2];
    for (i = 0; i < TRACK_COUNT; ++i) {
        if (load_track(i) != 0) {
            failure_code = -10 - i;
            goto fail;
        }
    }
    if (audioInit() != 0) goto fail;
    g_audio_ready = 1;
    memset(&params, 0, sizeof(params));
    params.numChannels = AUDIO_PORT_2CH; params.numBlocks = AUDIO_BLOCK_8;
    params.attrib = 0; params.level = 1.0f;
    if (audioPortOpen(&params, &g_port) != 0) goto fail;
    g_port_open = 1;
    if (audioGetPortConfig(g_port, &g_config) != 0) goto fail;
    {
        int first = -1;
        int pos;
        for (pos = 0; pos < 3; ++pos) {
            int track = (int)settings.order[pos];
            if (settings.enabled_mask & (1u << track)) {
                first = track;
                break;
            }
        }
        select_track(first >= 0 ? first : (int)settings.order[0]);
    }
    g_worker_generation = g_settings_generation;
    g_stop = 0;
    if (audioPortStart(g_port) != 0) goto fail;
    if (sysThreadCreate(&g_thread, audio_worker, NULL, 1600, AUDIO_STACK,
                        THREAD_JOINABLE, "ps3ai_audio") != 0) goto fail;
    g_thread_valid = 1;
    return 0;
fail:
    audio_player_shutdown();
    return failure_code;
}
void audio_player_shutdown(void)
{
    int i;
    g_stop = 1;
    if (g_thread_valid) {
        u64 result = 0; sysThreadJoin(g_thread, &result); g_thread_valid = 0;
    }
    if (g_port_open) { audioPortStop(g_port); audioPortClose(g_port); g_port_open = 0; }
    if (g_audio_ready) { audioQuit(); g_audio_ready = 0; }
    speech_stop();
    for (i = 0; i < TRACK_COUNT; ++i) {
        free(g_tracks[i].data); g_tracks[i].data = NULL; g_tracks[i].size = 0;
    }
}
