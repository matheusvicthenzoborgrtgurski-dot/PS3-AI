#include "bridge_client.h"
#include "audio_player.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <net/net.h>
#include <net/socket.h>
#include <sys/thread.h>

#define BRIDGE_HOST "192.168.1.102"
#define BRIDGE_PORT 8765
#define TOKEN_FILE "/dev_hdd0/game/PS3AI0001/USRDIR/PS3-AI.CFG"
#define TOKEN_FILE_LEGACY "/dev_hdd0/game/PS3AI0001/USRDIR/ps3ai.cfg"
#define TOKEN_SIZE 256
#define REQUEST_SIZE 8192
#define HISTORY_LIMIT 8
#define RESPONSE_SIZE 16384
#define THREAD_STACK (64 * 1024)
#define MUSIC_CACHE_FILE "/dev_hdd0/data/PS3-AI/library/youtube_music.tsv"
#define SPEECH_FILE "/dev_hdd0/tmp/ps3ai_speech.mp3"
#define SPEECH_RESPONSE_LIMIT (4 * 1024 * 1024)

static char g_token[TOKEN_SIZE];
static char g_message[1024];
static char g_history[HISTORY_LIMIT][384];
static char g_history_role[HISTORY_LIMIT];
static u32 g_history_count;
static char g_reply[RESPONSE_SIZE];
static volatile int g_state;
static int g_reply_is_ai;
static volatile int g_voice_enabled = 1;
static int g_net_ready;
static int g_thread_valid;
static sys_ppu_thread_t g_thread;
static sys_ppu_thread_t g_speech_thread;
static int g_speech_thread_valid;
static char g_speech_text[RESPONSE_SIZE];

static void history_add(char role, const char *message)
{
    u32 i;
    if (!message || !message[0]) return;
    if (g_history_count >= HISTORY_LIMIT) {
        for (i = 1; i < HISTORY_LIMIT; ++i) {
            memcpy(g_history[i - 1], g_history[i], sizeof(g_history[i]));
            g_history_role[i - 1] = g_history_role[i];
        }
        g_history_count = HISTORY_LIMIT - 1;
    }
    strncpy(g_history[g_history_count], message, sizeof(g_history[0]) - 1);
    g_history[g_history_count][sizeof(g_history[0]) - 1] = '\0';
    g_history_role[g_history_count] = role;
    ++g_history_count;
}

static int send_all(int fd, const char *data, size_t length)
{
    size_t sent = 0;
    while (sent < length) {
        ssize_t n = send(fd, data + sent, length - sent, 0);
        if (n <= 0) return -1;
        sent += (size_t)n;
    }
    return 0;
}

static int json_escape(const char *src, char *dst, size_t cap)
{
    size_t used = 0;
    while (*src) {
        unsigned char c = (unsigned char)*src++;
        const char *escape = NULL;
        char pair[3];
        if (c == '"' || c == '\\') {
            pair[0] = '\\'; pair[1] = (char)c; pair[2] = '\0';
            escape = pair;
        } else if (c == '\n') escape = "\\n";
        else if (c == '\r') escape = "\\r";
        else if (c == '\t') escape = "\\t";
        if (escape) {
            size_t n = strlen(escape);
            if (used + n >= cap) return -1;
            memcpy(dst + used, escape, n); used += n;
        } else {
            if (used + 1 >= cap) return -1;
            dst[used++] = (char)c;
        }
    }
    if (used >= cap) return -1;
    dst[used] = '\0';
    return (int)used;
}

static int extract_reply(const char *json, char *out, size_t cap)
{
    const char *p = strstr(json, "\"reply\"");
    size_t used = 0;
    if (!p || !out || cap == 0) return -1;
    p = strchr(p, ':');
    if (!p) return -1;
    while (*++p == ' ' || *p == '\t') {}
    if (*p++ != '"') return -1;

    while (*p && *p != '"') {
        unsigned char c = (unsigned char)*p++;
        if (c == '\\') {
            c = (unsigned char)*p++;
            if (!c) return -1;
            if (c == 'n') c = '\n';
            else if (c == 'r') c = '\r';
            else if (c == 't') c = '\t';
            else if (c == 'b' || c == 'f') c = ' ';
            else if (c == 'u') {
                /* Keep the response readable if a provider emits a Unicode escape. */
                if (!p[0] || !p[1] || !p[2] || !p[3]) return -1;
                p += 4;
                c = '?';
            }
        }
        if (used + 1 >= cap) break;
        out[used++] = (char)c;
    }
    out[used] = '\0';
    return used ? 0 : -1;
}


static int plugin_http_request(const char *method, const char *path,
                               const char *body, char *out, size_t out_size)
{
    int fd, status = 0, request_length;
    struct sockaddr_in address;
    char request[4096], response[8192];
    const char *body_text = body ? body : "";
    size_t received = 0;
    char *body_start;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(BRIDGE_PORT);
    address.sin_addr.s_addr = inet_addr(BRIDGE_HOST);
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        close(fd);
        return -2;
    }
    request_length = snprintf(request, sizeof(request),
        "%s %s HTTP/1.0\r\nHost: " BRIDGE_HOST ":8765\r\n"
        "Content-Type: application/json; charset=utf-8\r\n"
        "X-PS3AI-Token: %s\r\nContent-Length: %lu\r\n"
        "Connection: close\r\n\r\n%s",
        method, path, g_token, (unsigned long)strlen(body_text), body_text);
    if (request_length <= 0 || (size_t)request_length >= sizeof(request) ||
        send_all(fd, request, (size_t)request_length) != 0) {
        close(fd);
        return -3;
    }
    while (received + 1 < sizeof(response)) {
        ssize_t n = recv(fd, response + received,
                         sizeof(response) - received - 1, 0);
        if (n <= 0) break;
        received += (size_t)n;
    }
    close(fd);
    response[received] = '\0';
    if (!received || sscanf(response, "HTTP/%*s %d", &status) != 1)
        return -4;
    body_start = strstr(response, "\r\n\r\n");
    if (!body_start || status != 200) return -5;
    body_start += 4;
    if (out && out_size) {
        strncpy(out, body_start, out_size - 1);
        out[out_size - 1] = '\0';
    }
    return 0;
}

static void parse_plugin_states(const char *json, int enabled[3])
{
    static const char *ids[3] = {"web_search", "github", "brewology"};
    int i;
    for (i = 0; i < 3; ++i) {
        const char *p = strstr(json, ids[i]);
        const char *end = p ? strchr(p, '}') : NULL;
        const char *flag = p ? strstr(p, "\"enabled\"") : NULL;
        enabled[i] = 0;
        if (flag && (!end || flag < end)) {
            flag = strchr(flag, ':');
            if (flag) {
                ++flag;
                while (*flag == ' ' || *flag == '\t') ++flag;
                enabled[i] = strncmp(flag, "true", 4) == 0;
            }
        }
    }
}

int bridge_client_plugins(int enabled[3])
{
    char response[4096];
    if (!enabled || plugin_http_request("GET", "/plugins", NULL,
                                        response, sizeof(response)) != 0)
        return -1;
    parse_plugin_states(response, enabled);
    return 0;
}

int bridge_client_plugin_toggle(int index, int enabled, int states[3])
{
    static const char *ids[3] = {"web_search", "github", "brewology"};
    char body[128], response[4096];
    if (index < 0 || index >= 3 || !states) return -1;
    snprintf(body, sizeof(body), "{\"id\":\"%s\",\"enabled\":%s}",
             ids[index], enabled ? "true" : "false");
    if (plugin_http_request("POST", "/plugins/toggle", body,
                            response, sizeof(response)) != 0)
        return -2;
    parse_plugin_states(response, states);
    return 0;
}

static void music_copy_field(char *dst, size_t capacity,
                             const char *src, size_t length)
{
    size_t n;
    if (!dst || capacity == 0) return;
    n = length < capacity - 1 ? length : capacity - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

int bridge_client_music_library(ps3ai_music_track *tracks, size_t capacity,
                                size_t *track_count)
{
    char response[8192];
    char *line, *next;
    size_t count = 0;
    if (!tracks || capacity == 0 || !track_count) return -1;
    *track_count = 0;
    if (plugin_http_request("GET", "/music/library", NULL,
                            response, sizeof(response)) == 0) {
        FILE *cache = fopen(MUSIC_CACHE_FILE, "w");
        if (cache) {
            (void)fwrite(response, 1, strlen(response), cache);
            fclose(cache);
        }
    } else {
        FILE *cache = fopen(MUSIC_CACHE_FILE, "r");
        size_t cached;
        if (!cache) return -2;
        cached = fread(response, 1, sizeof(response) - 1, cache);
        fclose(cache);
        response[cached] = '\0';
        if (cached == 0) return -2;
    }

    line = response;
    while (*line && count < capacity && count < PS3AI_MUSIC_MAX_TRACKS) {
        char *fields[5];
        char *cursor;
        int field;
        next = strchr(line, '\n');
        if (next) *next++ = '\0';
        {
            size_t n = strlen(line);
            if (n && line[n - 1] == '\r') line[n - 1] = '\0';
        }
        cursor = line;
        fields[0] = cursor;
        for (field = 1; field < 5; ++field) {
            char *tab = strchr(cursor, '\t');
            if (!tab) break;
            *tab = '\0';
            cursor = tab + 1;
            fields[field] = cursor;
        }
        if (field >= 4 && fields[0][0] && fields[1][0]) {
            music_copy_field(tracks[count].video_id,
                             sizeof(tracks[count].video_id),
                             fields[0], strlen(fields[0]));
            music_copy_field(tracks[count].title,
                             sizeof(tracks[count].title),
                             fields[1], strlen(fields[1]));
            music_copy_field(tracks[count].artist,
                             sizeof(tracks[count].artist),
                             fields[2], strlen(fields[2]));
            tracks[count].duration_seconds = atoi(fields[3]);
            tracks[count].kind[0] = (field >= 5 && fields[4][0]) ? fields[4][0] : 'M';
            tracks[count].kind[1] = '\0';
            ++count;
        }
        if (!next) break;
        line = next;
    }
    *track_count = count;
    return count ? 0 : -3;
}

void bridge_client_set_voice_enabled(int enabled)
{
    g_voice_enabled = enabled ? 1 : 0;
}

static int perform_request(void)
{
    int fd = -1;
    struct sockaddr_in address;
    char escaped[2048];
    char body[REQUEST_SIZE];
    char request[REQUEST_SIZE + 1024];
    char response[RESPONSE_SIZE];
    char *body_start;
    int body_length, request_length, status = 0;
    size_t received = 0;

    /* Refresh DHCP discovery on every request before sending chat. */
    (void)plugin_http_request("POST", "/register", "{}", NULL, 0);

    if (json_escape(g_message, escaped, sizeof(escaped)) < 0)
        return -1;
    body_length = snprintf(body, sizeof(body), "{\"messages\":[");
    if (body_length <= 0 || (size_t)body_length >= sizeof(body)) return -1;
    {
        u32 i;
        for (i = 0; i < g_history_count; ++i) {
            char item[1024];
            int item_length;
            if (json_escape(g_history[i], escaped, sizeof(escaped)) < 0) return -1;
            item_length = snprintf(item, sizeof(item),
                "%s{\"role\":\"%s\",\"content\":\"%s\"}",
                i ? "," : "",
                g_history_role[i] == 'a' ? "assistant" : "user", escaped);
            if (item_length <= 0 || (size_t)item_length >= sizeof(item) ||
                (size_t)body_length + (size_t)item_length + 2 >= sizeof(body)) return -1;
            memcpy(body + body_length, item, (size_t)item_length);
            body_length += item_length;
        }
    }
    if ((size_t)body_length + 2 >= sizeof(body)) return -1;
    body[body_length++] = ']';
    body[body_length++] = '}';
    body[body_length] = '\0';

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -2;

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(BRIDGE_PORT);
    address.sin_addr.s_addr = inet_addr(BRIDGE_HOST);
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        close(fd);
        return -3;
    }

    request_length = snprintf(request, sizeof(request),
        "POST /chat HTTP/1.0\r\n"
        "Host: " BRIDGE_HOST ":8765\r\n"
        "Content-Type: application/json; charset=utf-8\r\n"
        "X-PS3AI-Token: %s\r\n"
        "Content-Length: %d\r\n"
        "Connection: close\r\n\r\n%s",
        g_token, body_length, body);
    if (request_length <= 0 || (size_t)request_length >= sizeof(request) ||
        send_all(fd, request, (size_t)request_length) != 0) {
        close(fd);
        return -4;
    }

    while (received + 1 < sizeof(response)) {
        ssize_t n = recv(fd, response + received,
                         sizeof(response) - received - 1, 0);
        if (n <= 0) break;
        received += (size_t)n;
    }
    close(fd);
    response[received] = '\0';

    if (received == 0) return -5;
    body_start = strstr(response, "\r\n\r\n");
    if (!body_start) return -6;
    if (sscanf(response, "HTTP/%*s %d", &status) != 1) return -6;
    body_start += 4;
    if (status != 200) {
        if (status == 401) return -7;
        if (status == 429) return -8;
        return -9;
    }
    return extract_reply(body_start, g_reply, sizeof(g_reply));
}


static int download_speech_mp3(const char *text)
{
    int fd, request_length, status = 0;
    struct sockaddr_in address;
    char escaped[RESPONSE_SIZE * 2];
    char body[REQUEST_SIZE];
    char request[REQUEST_SIZE + 1024];
    char header[4096];
    char chunk[4096];
    char *header_end;
    char *length_header;
    long content_length = -1;
    size_t header_used = 0, written = 0;
    FILE *file = NULL;
    header[0] = '\0';

    if (json_escape(text, escaped, sizeof(escaped)) < 0) return -1;
    request_length = snprintf(body, sizeof(body), "{\"text\":\"%s\"}", escaped);
    if (request_length <= 0 || (size_t)request_length >= sizeof(body)) return -1;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -2;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(BRIDGE_PORT);
    address.sin_addr.s_addr = inet_addr(BRIDGE_HOST);
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        close(fd); return -3;
    }
    request_length = snprintf(request, sizeof(request),
        "POST /speech HTTP/1.0\r\nHost: " BRIDGE_HOST ":8765\r\n"
        "Content-Type: application/json; charset=utf-8\r\n"
        "X-PS3AI-Token: %s\r\nContent-Length: %lu\r\n"
        "Connection: close\r\n\r\n%s",
        g_token, (unsigned long)strlen(body), body);
    if (request_length <= 0 || (size_t)request_length >= sizeof(request) ||
        send_all(fd, request, (size_t)request_length) != 0) {
        close(fd); return -4;
    }

    while (header_used + 1 < sizeof(header) && !strstr(header, "\r\n\r\n")) {
        ssize_t n = recv(fd, header + header_used, sizeof(header) - header_used - 1, 0);
        if (n <= 0) { close(fd); return -5; }
        header_used += (size_t)n;
        header[header_used] = '\0';
    }
    header_end = strstr(header, "\r\n\r\n");
    if (!header_end || sscanf(header, "HTTP/%*s %d", &status) != 1 || status != 200) {
        close(fd); return -6;
    }
    length_header = strstr(header, "Content-Length:");
    if (!length_header) length_header = strstr(header, "content-length:");
    if (length_header) content_length = atol(strchr(length_header, ':') + 1);
    if (content_length <= 0 || content_length > SPEECH_RESPONSE_LIMIT) {
        close(fd); return -7;
    }
    file = fopen(SPEECH_FILE, "wb");
    if (!file) { close(fd); return -8; }

    {
        char *body_start = header_end + 4;
        size_t initial = header_used - (size_t)(body_start - header);
        if (initial > 0) {
            if (initial > (size_t)content_length) initial = (size_t)content_length;
            if (fwrite(body_start, 1, initial, file) != initial) {
                fclose(file); close(fd); unlink(SPEECH_FILE); return -9;
            }
            written += initial;
        }
    }
    while (written < (size_t)content_length) {
        size_t want = sizeof(chunk);
        ssize_t n;
        if (want > (size_t)content_length - written)
            want = (size_t)content_length - written;
        n = recv(fd, chunk, want, 0);
        if (n <= 0) {
            fclose(file); close(fd); unlink(SPEECH_FILE); return -10;
        }
        if (fwrite(chunk, 1, (size_t)n, file) != (size_t)n) {
            fclose(file); close(fd); unlink(SPEECH_FILE); return -11;
        }
        written += (size_t)n;
    }
    fclose(file);
    close(fd);
    return 0;
}

static void speech_worker(void *arg)
{
    (void)arg;
    if (download_speech_mp3(g_speech_text) == 0) {
        if (audio_player_queue_speech(SPEECH_FILE) != 0)
            (void)unlink(SPEECH_FILE);
    }
    sysThreadExit(0);
}

static void network_worker(void *arg)
{
    int result;
    (void)arg;
    result = perform_request();
    g_reply_is_ai = (result == 0);
    if (result == 0) g_state = 2;
    else {
        switch (result) {
            case -2: strcpy(g_reply, "Nao foi possivel criar o socket de rede."); break;
            case -3: strcpy(g_reply, "Nao conectou ao celular. Confira Wi-Fi e IP."); break;
            case -4: strcpy(g_reply, "Falha ao enviar a mensagem para a ponte."); break;
            case -5: strcpy(g_reply, "A ponte nao enviou uma resposta."); break;
            case -6: strcpy(g_reply, "Resposta HTTP invalida da ponte."); break;
            case -7: strcpy(g_reply, "Token incorreto. Confira o arquivo ps3ai.cfg."); break;
            case -8: strcpy(g_reply, "Limite gratuito temporario atingido. Tente mais tarde."); break;
            default: strcpy(g_reply, "Erro na ponte ou no provedor de IA."); break;
        }
        g_state = 2;
    }
    sysThreadExit(0);
}

int bridge_client_init(void)
{
    FILE *file;
    size_t n;
    if (g_net_ready) return 0;

    /* The shared bridge token is optional. If the bridge on the phone
     * has PS3AI_BRIDGE_TOKEN configured, place that same token on the first
     * line of USRDIR/ps3ai.cfg. Without a token, the local bridge may allow
     * requests on a trusted home network. */
    g_token[0] = '\0';
    /* Accept the documented uppercase filename and the earlier lowercase
     * filename so existing installations remain compatible. */
    file = fopen(TOKEN_FILE, "r");
    if (!file) file = fopen(TOKEN_FILE_LEGACY, "r");
    if (file) {
        if (fgets(g_token, sizeof(g_token), file)) {
            char *start = g_token;
            n = strlen(g_token);
            while (n && (g_token[n - 1] == '\n' || g_token[n - 1] == '\r' ||
                         g_token[n - 1] == ' ' || g_token[n - 1] == '\t'))
                g_token[--n] = '\0';
            /* Accept a literal escaped newline suffix (slash + n) from older config editors. */
            n = strlen(g_token);
            if (n >= 2 && g_token[n - 2] == '/' && g_token[n - 1] == 'n') {
                g_token[n - 2] = '\0';
            }
            while (*start == ' ' || *start == '\t') ++start;
            if (start != g_token) memmove(g_token, start, strlen(start) + 1);
            /* Ignore a UTF-8 BOM sometimes added by mobile text editors. */
            if ((unsigned char)g_token[0] == 0xEF &&
                (unsigned char)g_token[1] == 0xBB &&
                (unsigned char)g_token[2] == 0xBF)
                memmove(g_token, g_token + 3, strlen(g_token + 3) + 1);
        }
        fclose(file);
    }

    if (netInitialize() != 0) return -2;
    g_net_ready = 1;
    return 0;
}

int bridge_client_request(const char *message)
{
    if (!g_net_ready || !message || !message[0] || g_state != 0)
        return -1;
    if (strlen(message) >= sizeof(g_message)) return -1;
    strcpy(g_message, message);
    history_add('u', g_message);
    g_reply[0] = '\0';
    g_state = 1;
    if (sysThreadCreate(&g_thread, network_worker, NULL, 1500,
                        THREAD_STACK, THREAD_JOINABLE, "ps3ai_http") != 0) {
        g_state = 0;
        return -1;
    }
    g_thread_valid = 1;
    return 0;
}

int bridge_client_poll(char *reply, size_t reply_size)
{
    if (g_state != 2) return 0;
    if (g_thread_valid) {
        u64 retval = 0;
        sysThreadJoin(g_thread, &retval);
        g_thread_valid = 0;
    }
    if (reply && reply_size) {
        strncpy(reply, g_reply, reply_size - 1);
        reply[reply_size - 1] = '\0';
    }
    if (g_reply[0] && g_reply_is_ai) {
        history_add('a', g_reply);
    }
    if (g_reply[0] && g_reply_is_ai && g_voice_enabled) {
        if (g_speech_thread_valid) {
            u64 speech_result = 0;
            sysThreadJoin(g_speech_thread, &speech_result);
            g_speech_thread_valid = 0;
        }
        strncpy(g_speech_text, g_reply, sizeof(g_speech_text) - 1);
        g_speech_text[sizeof(g_speech_text) - 1] = '\0';
        if (sysThreadCreate(&g_speech_thread, speech_worker, NULL, 1500,
                            THREAD_STACK, THREAD_JOINABLE, "ps3ai_speech") == 0)
            g_speech_thread_valid = 1;
    }
    g_reply_is_ai = 0;
    g_state = 0;
    return 1;
}

void bridge_client_shutdown(void)
{
    if (g_thread_valid) {
        u64 retval = 0;
        sysThreadJoin(g_thread, &retval);
        g_thread_valid = 0;
    }
    if (g_speech_thread_valid) {
        u64 speech_result = 0;
        sysThreadJoin(g_speech_thread, &speech_result);
        g_speech_thread_valid = 0;
    }
    if (g_net_ready) {
        netDeinitialize();
        g_net_ready = 0;
    }
    memset(g_token, 0, sizeof(g_token));
    memset(g_history, 0, sizeof(g_history));
    memset(g_history_role, 0, sizeof(g_history_role));
    g_history_count = 0;
}
