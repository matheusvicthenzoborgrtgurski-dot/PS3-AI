#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "minimp3.h"
#include "audio_player.h"

#include <audio/audio.h>
#include <sys/thread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AUDIO_RATE 48000.0
#define AUDIO_STACK (128 * 1024)
#define TRACK_COUNT 2
#define OUT_CAPACITY 4096

static const char *g_track_paths[TRACK_COUNT] = {
    "/dev_hdd0/game/PS3AI0001/music/AudioCleaner_Download_dvd.mp3",
    "/dev_hdd0/game/PS3AI0001/music/AudioCleaner_Download_манго нектар.mp3"
};

typedef struct {
    unsigned char *data;
    size_t size;
} audio_track;

static audio_track g_tracks[TRACK_COUNT];
static mp3dec_t g_decoder;
static int g_track_index;
static size_t g_track_offset;
static double g_resample_pos;
static float g_out[OUT_CAPACITY * 2];
static unsigned int g_out_count;
static unsigned int g_out_pos;
static u32 g_port;
static audioPortConfig g_config;
static sys_ppu_thread_t g_thread;
static int g_thread_valid;
static volatile int g_stop;
static int g_audio_ready;
static int g_port_open;

static int load_track(int index)
{
    FILE *file;
    long length;
    size_t got;
    file = fopen(g_track_paths[index], "rb");
    if (!file) return -1;
    if (fseek(file, 0, SEEK_END) != 0) { fclose(file); return -1; }
    length = ftell(file);
    if (length <= 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return -1;
    }
    g_tracks[index].data = (unsigned char *)malloc((size_t)length);
    if (!g_tracks[index].data) { fclose(file); return -1; }
    got = fread(g_tracks[index].data, 1, (size_t)length, file);
    fclose(file);
    if (got != (size_t)length) {
        free(g_tracks[index].data);
        g_tracks[index].data = NULL;
        return -1;
    }
    g_tracks[index].size = got;
    return 0;
}

static void select_track(int index)
{
    g_track_index = index % TRACK_COUNT;
    g_track_offset = 0;
    g_resample_pos = 0.0;
    g_out_count = 0;
    g_out_pos = 0;
    mp3dec_init(&g_decoder);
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
        if (info.frame_bytes > 0)
            g_track_offset += (size_t)info.frame_bytes;
        if (samples <= 0) {
            if (info.frame_bytes > 0) continue;
            break;
        }
        channels = info.channels == 1 ? 1 : 2;
        if (info.hz <= 0) continue;
        step = (double)info.hz / AUDIO_RATE;
        g_out_count = 0;
        g_out_pos = 0;
        while (g_resample_pos < (double)samples &&
               g_out_count < OUT_CAPACITY) {
            int at = (int)g_resample_pos;
            int left = pcm[at * channels];
            int right = channels == 1 ? left : pcm[at * 2 + 1];
            g_out[g_out_count * 2] = ((float)left / 32768.0f) * 0.22f;
            g_out[g_out_count * 2 + 1] = ((float)right / 32768.0f) * 0.22f;
            ++g_out_count;
            g_resample_pos += step;
        }
        g_resample_pos -= (double)samples;
        if (g_out_count) return 1;
    }

    select_track((g_track_index + 1) % TRACK_COUNT);
    return 0;
}

static void next_stereo_sample(float *left, float *right)
{
    while (g_out_pos >= g_out_count) {
        if (!decode_output_frame()) continue;
    }
    *left = g_out[g_out_pos * 2];
    *right = g_out[g_out_pos * 2 + 1];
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
        if (audioGetPortConfig(g_port, &g_config) != 0) {
            sysThreadYield();
            continue;
        }
        /* PSL1GHT exposes readIndex as the address of the hardware index. */
        read_index = (u32)(*(volatile u64 *)(u64)g_config.readIndex);
        if (write_index == read_index) {
            sysThreadYield();
            continue;
        }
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
    int i;
    memset(g_tracks, 0, sizeof(g_tracks));
    for (i = 0; i < TRACK_COUNT; ++i) {
        if (load_track(i) != 0) goto fail;
    }

    if (audioInit() != 0) goto fail;
    g_audio_ready = 1;
    memset(&params, 0, sizeof(params));
    params.numChannels = AUDIO_PORT_2CH;
    params.numBlocks = AUDIO_BLOCK_8;
    params.attrib = 0;
    params.level = 1.0f;
    if (audioPortOpen(&params, &g_port) != 0) goto fail;
    g_port_open = 1;
    if (audioGetPortConfig(g_port, &g_config) != 0) goto fail;
    select_track(0);
    g_stop = 0;
    if (audioPortStart(g_port) != 0) goto fail;
    if (sysThreadCreate(&g_thread, audio_worker, NULL, 1600,
                        AUDIO_STACK, THREAD_JOINABLE,
                        "ps3ai_audio") != 0) goto fail;
    g_thread_valid = 1;
    return 0;

fail:
    audio_player_shutdown();
    return -1;
}

void audio_player_shutdown(void)
{
    int i;
    g_stop = 1;
    if (g_thread_valid) {
        u64 result = 0;
        sysThreadJoin(g_thread, &result);
        g_thread_valid = 0;
    }
    if (g_port_open) {
        audioPortStop(g_port);
        audioPortClose(g_port);
        g_port_open = 0;
    }
    if (g_audio_ready) {
        audioQuit();
        g_audio_ready = 0;
    }
    for (i = 0; i < TRACK_COUNT; ++i) {
        free(g_tracks[i].data);
        g_tracks[i].data = NULL;
        g_tracks[i].size = 0;
    }
}
