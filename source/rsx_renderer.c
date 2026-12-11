#include "rsx_renderer.h"

#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sysutil/video.h>
#include <rsx/rsx.h>
#include <rsx/gcm_sys.h>

#define RSX_CB_SIZE (0x100000)
#define RSX_HOST_SIZE (32 * 1024 * 1024)
#define RSX_BUFFER_COUNT 2
#define CURSOR_SIZE 12

typedef struct {
    u32 *pixels;
    u32 offset;
    u32 id;
} frame_buffer;

static gcmContextData *g_context;
static void *g_host_memory;
static frame_buffer g_buffers[RSX_BUFFER_COUNT];
static u32 g_width, g_height, g_pitch;
static u32 g_next_buffer;
static int g_ready;
static int g_cursor_visible;
static s32 g_cursor_x, g_cursor_y;
static u32 g_cursor_saved[RSX_BUFFER_COUNT][CURSOR_SIZE * CURSOR_SIZE];
static s32 g_cursor_saved_x[RSX_BUFFER_COUNT];
static s32 g_cursor_saved_y[RSX_BUFFER_COUNT];
static int g_cursor_saved_valid[RSX_BUFFER_COUNT];

static u32 rgb(u8 r, u8 g, u8 b)
{
    return ((u32)r << 16) | ((u32)g << 8) | (u32)b;
}

static void fill_rect(frame_buffer *fb, s32 x, s32 y, s32 w, s32 h, u32 color)
{
    s32 yy, xx;
    if (!fb || !fb->pixels || w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (s32)g_width) w = (s32)g_width - x;
    if (y + h > (s32)g_height) h = (s32)g_height - y;
    if (w <= 0 || h <= 0) return;
    for (yy = y; yy < y + h; ++yy) {
        u32 *row = fb->pixels + (u32)yy * g_width + (u32)x;
        for (xx = 0; xx < w; ++xx) row[xx] = color;
    }
}

/* Compact hand-authored 5x7 uppercase font. One byte stores each row. */
static const u8 *glyph(char c)
{
    static const u8 blank[7] = {0,0,0,0,0,0,0};
    static const u8 comma[7] = {0,0,0,0,0,4,8};
    static const u8 period[7] = {0,0,0,0,0,12,12};
    static const u8 colon[7] = {0,12,12,0,12,12,0};
    static const u8 semicolon[7] = {0,12,12,0,4,8,0};
    static const u8 question[7] = {14,17,1,2,4,0,4};
    static const u8 exclamation[7] = {4,4,4,4,4,0,4};
    static const u8 dash[7] = {0,0,0,31,0,0,0};
    static const u8 underscore[7] = {0,0,0,0,0,0,31};
    static const u8 plus[7] = {0,4,4,31,4,4,0};
    static const u8 equal[7] = {0,0,31,0,31,0,0};
    static const u8 slash[7] = {1,2,2,4,8,8,16};
    static const u8 backslash[7] = {16,8,8,4,2,2,1};
    static const u8 lparen[7] = {2,4,8,8,8,4,2};
    static const u8 rparen[7] = {8,4,2,2,2,4,8};
    static const u8 apostrophe[7] = {4,4,2,0,0,0,0};
    static const u8 quote[7] = {10,10,5,0,0,0,0};
    static const u8 atsign[7] = {14,17,23,21,23,16,14};
    static const u8 letters[36][7] = {
        {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
        {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
        {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
        {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17},
        {14,4,4,4,4,4,14}, {7,2,2,2,18,18,12},
        {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
        {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
        {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
        {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
        {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},
        {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
        {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},
        {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
        {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
        {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14}, {14,17,17,15,1,1,14}
    };
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c >= 'A' && c <= 'Z') return letters[c - 'A'];
    if (c >= '0' && c <= '9') return letters[26 + c - '0'];
    switch (c) {
        case ',': return comma;
        case '.': return period;
        case ':': return colon;
        case ';': return semicolon;
        case '?': return question;
        case '!': return exclamation;
        case '-': return dash;
        case '_': return underscore;
        case '+': return plus;
        case '=': return equal;
        case '/': return slash;
        case '\\': return backslash;
        case '(': return lparen;
        case ')': return rparen;
        case '\'': return apostrophe;
        case '"': return quote;
        case '@': return atsign;
        default: return blank;
    }
}

static void draw_char(frame_buffer *fb, s32 x, s32 y, char c, u32 color, s32 scale)
{
    const u8 *rows = glyph(c);
    s32 row, col, dx, dy;
    if (c == ' ') return;
    for (row = 0; row < 7; ++row) {
        for (col = 0; col < 5; ++col) {
            if (rows[row] & (1u << (4 - col))) {
                for (dy = 0; dy < scale; ++dy)
                    for (dx = 0; dx < scale; ++dx)
                        fill_rect(fb, x + col * scale + dx,
                                  y + row * scale + dy, 1, 1, color);
            }
        }
    }
}

static void draw_text(frame_buffer *fb, s32 x, s32 y, const char *text, u32 color, s32 scale)
{
    s32 start_x = x;
    if (!text) return;
    while (*text) {
        unsigned char ch = (unsigned char)*text;
        if (ch == '\n') {
            x = start_x; y += 10 * scale; ++text;
        } else if (ch == '\t') {
            x += 24 * scale; ++text;
        } else if (ch < 0x80) {
            draw_char(fb, x, y, (char)ch, color, scale);
            x += 6 * scale; ++text;
        } else if ((ch & 0xE0) == 0xC0 && text[1] &&
                   (((unsigned char)text[1] & 0xC0) == 0x80)) {
            unsigned char n = (unsigned char)text[1];
            u32 cp = ((u32)(ch & 0x1F) << 6) | (u32)(n & 0x3F);
            char base = '?';
            int mark = 0;
            switch (cp) {
                case 0x00C0: case 0x00C1: case 0x00C2: case 0x00C3:
                case 0x00E0: case 0x00E1: case 0x00E2: case 0x00E3:
                    base='A'; mark=(cp==0x00C3||cp==0x00E3)?3:
                        ((cp==0x00C2||cp==0x00E2)?2:1); break;
                case 0x00C7: case 0x00E7: base='C'; mark=4; break;
                case 0x00C8: case 0x00C9: case 0x00CA:
                case 0x00E8: case 0x00E9: case 0x00EA:
                    base='E'; mark=(cp==0x00CA||cp==0x00EA)?2:1; break;
                case 0x00CC: case 0x00CD: case 0x00CE:
                case 0x00EC: case 0x00ED: case 0x00EE:
                    base='I'; mark=(cp==0x00CE||cp==0x00EE)?2:1; break;
                case 0x00D2: case 0x00D3: case 0x00D4: case 0x00D5:
                case 0x00F2: case 0x00F3: case 0x00F4: case 0x00F5:
                    base='O'; mark=(cp==0x00D5||cp==0x00F5)?3:
                        ((cp==0x00D4||cp==0x00F4)?2:1); break;
                case 0x00D9: case 0x00DA: case 0x00DB:
                case 0x00F9: case 0x00FA: case 0x00FB:
                    base='U'; mark=(cp==0x00DB||cp==0x00FB)?2:1; break;
                default: base='?'; break;
            }
            draw_char(fb,x,y,base,color,scale);
            if (mark==1) fill_rect(fb,x+2*scale,y-2*scale,2*scale,scale,color);
            else if (mark==2) {
                fill_rect(fb,x+1*scale,y-2*scale,2*scale,scale,color);
                fill_rect(fb,x+3*scale,y-3*scale,2*scale,scale,color);
            } else if (mark==3) fill_rect(fb,x+1*scale,y-2*scale,4*scale,scale,color);
            else if (mark==4) fill_rect(fb,x+2*scale,y+7*scale,2*scale,scale,color);
            x += 6 * scale; text += 2;
        } else {
            draw_char(fb,x,y,'?',color,scale);
            x += 6 * scale; ++text;
        }
        if (x > (s32)g_width - 8 * scale) break;
    }
}

static void draw_cursor_on(frame_buffer *fb, u32 index)
{
    s32 x = g_cursor_x, y = g_cursor_y;
    s32 xx, yy, k = 0;
    if (!fb || !fb->pixels || !g_cursor_visible) return;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > (s32)g_width - CURSOR_SIZE) x = (s32)g_width - CURSOR_SIZE;
    if (y > (s32)g_height - CURSOR_SIZE) y = (s32)g_height - CURSOR_SIZE;

    g_cursor_saved_x[index] = x;
    g_cursor_saved_y[index] = y;
    for (yy = 0; yy < CURSOR_SIZE; ++yy)
        for (xx = 0; xx < CURSOR_SIZE; ++xx)
            g_cursor_saved[index][k++] =
                fb->pixels[(u32)(y + yy) * g_width + (u32)(x + xx)];
    g_cursor_saved_valid[index] = 1;

    /* Small white pointer with a dark outline; no allocation or asset rebuild. */
    for (yy = 0; yy < 10; ++yy) {
        s32 edge = yy / 2;
        for (xx = 0; xx <= edge; ++xx) {
            u32 color = (xx == 0 || xx == edge || yy == 9) ?
                rgb(10, 14, 28) : rgb(235, 245, 255);
            fill_rect(fb, x + xx, y + yy, 1, 1, color);
        }
    }
}

static void restore_cursor_on(frame_buffer *fb, u32 index)
{
    s32 xx, yy, k = 0;
    if (!fb || !fb->pixels || !g_cursor_saved_valid[index]) return;
    for (yy = 0; yy < CURSOR_SIZE; ++yy)
        for (xx = 0; xx < CURSOR_SIZE; ++xx)
            fb->pixels[(u32)(g_cursor_saved_y[index] + yy) * g_width +
                       (u32)(g_cursor_saved_x[index] + xx)] =
                g_cursor_saved[index][k++];
    g_cursor_saved_valid[index] = 0;
}

static u32 wrap_message(const char *text, char lines[16][96], u32 max_chars)
{
    u32 count = 0;
    const char *p = text;
    if (!p || !*p) {
        lines[0][0] = '\0';
        return 1;
    }
    if (max_chars < 8) max_chars = 8;
    if (max_chars > 95) max_chars = 95;

    while (*p && count < 16) {
        u32 used = 0;
        u32 glyphs = 0;
        u32 last_space_used = 0;
        const char *last_space = NULL;
        /* Keep UTF-8 sequences intact when wrapping chat lines. */
        while (*p && *p != '\n' && glyphs < max_chars) {
            u32 bytes = 1;
            unsigned char ch = (unsigned char)p[0];
            if ((ch & 0xE0) == 0xC0 && p[1] &&
                (((unsigned char)p[1] & 0xC0) == 0x80)) bytes = 2;
            else if ((ch & 0xF0) == 0xE0 && p[1] && p[2] &&
                     (((unsigned char)p[1] & 0xC0) == 0x80) &&
                     (((unsigned char)p[2] & 0xC0) == 0x80)) bytes = 3;
            else if ((ch & 0xF8) == 0xF0 && p[1] && p[2] && p[3] &&
                     (((unsigned char)p[1] & 0xC0) == 0x80) &&
                     (((unsigned char)p[2] & 0xC0) == 0x80) &&
                     (((unsigned char)p[3] & 0xC0) == 0x80)) bytes = 4;

            if (used + bytes > 95) break;
            if (ch == ' ') {
                last_space = p;
                last_space_used = used;
            }
            memcpy(&lines[count][used], p, bytes);
            used += bytes;
            p += bytes;
            ++glyphs;
        }

        if (*p && *p != '\n' && glyphs >= max_chars && last_space) {
            p = last_space + 1;
            used = last_space_used;
        } else if (*p == '\n') {
            ++p;
        }

        while (used && lines[count][used - 1] == ' ') --used;
        lines[count][used] = '\0';
        if (used || count == 0) ++count;
    }
    return count ? count : 1;
}
static void draw_suggestion_cards(frame_buffer *fb, s32 scale,
                                   s32 margin, s32 header_h, s32 composer_h)
{
    static const char *titles[7] = {
        "TEMPERATURA", "VENTOINHA", "SISTEMA", "JOGOS",
        "FTP", "REINICIAR", "DESLIGAR"
    };
    static const char *descriptions[7] = {
        "Consultar temperatura", "Consultar e ajustar", "Informacoes do console",
        "Listar e gerenciar", "Integrar FTP", "Com confirmacao", "Com confirmacao"
    };
    const u32 panel2 = rgb(23, 34, 62);
    const u32 aqua = rgb(65, 211, 190);
    const u32 purple = rgb(116, 82, 202);
    const u32 white = rgb(235, 243, 252);
    const u32 muted = rgb(137, 158, 185);
    s32 gap = 8 * scale;
    s32 start_y = header_h + 12 * scale;
    s32 card_w = ((s32)g_width - margin * 2 - gap * 2) / 3;
    s32 available_h = (s32)g_height - composer_h - margin -
                      start_y - gap * 2;
    s32 card_h = available_h / 3;
    s32 max_card_h = 76 * scale;
    s32 i;

    if (card_h > max_card_h) card_h = max_card_h;
    if (card_h < 42 * scale) card_h = 42 * scale;

    draw_text(fb, margin, header_h + 2 * scale,
              "ATALHOS WEBMAN MOD - CLIQUE PARA PREPARAR UMA MENSAGEM",
              aqua, scale);

    for (i = 0; i < 7; ++i) {
        s32 col = i % 3;
        s32 row = i / 3;
        s32 x = margin + col * (card_w + gap);
        s32 y = start_y + row * (card_h + gap);
        fill_rect(fb, x, y, card_w, card_h,
                  (i == 5 || i == 6) ? purple : aqua);
        fill_rect(fb, x + 2 * scale, y + 2 * scale,
                  card_w - 4 * scale, card_h - 4 * scale, panel2);
        fill_rect(fb, x + 2 * scale, y + 2 * scale,
                  4 * scale, card_h - 4 * scale,
                  (i == 5 || i == 6) ? rgb(235, 178, 95) : aqua);
        draw_text(fb, x + 14 * scale, y + 16 * scale,
                  titles[i], white, scale);
        draw_text(fb, x + 14 * scale, y + 38 * scale,
                  descriptions[i], muted, scale);
    }
}

static void draw_chat_frame(frame_buffer *fb, const ps3ai_chat *chat, const char *status)
{
    u32 count;
    s32 scale = g_width >= 1200 ? 2 : 1;
    s32 margin = 28 * scale;
    s32 header_h = 64 * scale;
    s32 composer_h = 82 * scale;
    s32 line_h = 12 * scale;
    s32 y;
    s32 plugin_x = (s32)g_width - margin - 150 * scale;
    const u32 bg = rgb(7, 11, 27);
    const u32 panel = rgb(16, 24, 47);
    const u32 panel2 = rgb(23, 34, 62);
    const u32 aqua = rgb(65, 211, 190);
    const u32 purple = rgb(116, 82, 202);
    const u32 white = rgb(235, 243, 252);
    const u32 muted = rgb(137, 158, 185);

    fill_rect(fb, 0, 0, (s32)g_width, (s32)g_height, bg);
    fill_rect(fb, 0, 0, (s32)g_width, header_h, panel);
    fill_rect(fb, 0, header_h - 3 * scale, (s32)g_width, 3 * scale, aqua);
    fill_rect(fb, margin, 15 * scale, 5 * scale, 34 * scale, aqua);
    draw_text(fb, margin + 16 * scale, 17 * scale, "PS3 AI", white, scale);
    draw_text(fb, margin + 16 * scale, 37 * scale, "ASSISTENTE INTELIGENTE", muted, scale);

    /* Visible mouse target: same position and bounds used by main.c. */
    fill_rect(fb, plugin_x, 11 * scale, 150 * scale, 42 * scale, purple);
    fill_rect(fb, plugin_x, 11 * scale, 4 * scale, 42 * scale, aqua);
    draw_text(fb, plugin_x + 18 * scale, 28 * scale, "PLUGINS", white, scale);

    /* Main conversation surface with a separate fixed composer. */
    fill_rect(fb, margin, header_h + 12 * scale,
              (s32)g_width - margin * 2,
              (s32)g_height - header_h - composer_h - margin - 12 * scale,
              panel);
    fill_rect(fb, margin, header_h + 12 * scale, 3 * scale,
              (s32)g_height - header_h - composer_h - margin - 12 * scale,
              purple);

    count = chat ? chat_visible_count(chat) : 0;
    y = (s32)g_height - composer_h - 12 * scale;
    if (!count) {
        draw_suggestion_cards(fb, scale, margin, header_h, composer_h);
    } else {
        u32 row;
        u32 max_chars = (u32)(((s32)g_width - margin * 4 - 28 * scale) /
                              (6 * scale));
        s32 top_limit = header_h + 22 * scale;
        for (row = count; row > 0; --row) {
            const ps3ai_chat_message *msg = chat_visible_message(chat, row - 1);
            char lines[16][96];
            u32 line_count, line;
            s32 block_height;
            s32 block_y;
            u32 role_color;
            const char *label;
            if (!msg) continue;
            line_count = wrap_message(msg->text, lines, max_chars);
            block_height = (s32)(line_count + 1) * line_h + 10 * scale;
            block_y = y - block_height;
            if (block_y < top_limit) break;

            role_color = msg->role == PS3AI_CHAT_USER ? aqua :
                         (msg->role == PS3AI_CHAT_SYSTEM ? rgb(235, 178, 95) : purple);
            label = msg->role == PS3AI_CHAT_USER ? "VOCE" :
                    (msg->role == PS3AI_CHAT_SYSTEM ? "SISTEMA" : "PS3 AI");

            fill_rect(fb, margin * 2, block_y,
                      (s32)g_width - margin * 4, block_height,
                      (row & 1) ? panel2 : rgb(19, 29, 53));
            fill_rect(fb, margin * 2, block_y, 4 * scale,
                      block_height, role_color);
            draw_text(fb, margin * 2 + 14 * scale, block_y + 5 * scale,
                      label, role_color, scale);
            for (line = 0; line < line_count; ++line)
                draw_text(fb, margin * 2 + 14 * scale,
                          block_y + (s32)(line + 1) * line_h + 4 * scale,
                          lines[line], white, scale);
            y = block_y - 6 * scale;
        }
    }

    if (chat && chat->scroll)
        draw_text(fb, (s32)g_width - margin * 5,
                  (s32)g_height - composer_h - 20 * scale,
                  "ROLAGEM", muted, scale);

    fill_rect(fb, 0, (s32)g_height - composer_h,
              (s32)g_width, composer_h, panel);
    fill_rect(fb, 0, (s32)g_height - composer_h,
              (s32)g_width, 2 * scale, aqua);

    /* Input field and send button have separate, obvious hit areas. */
    fill_rect(fb, margin, (s32)g_height - composer_h + 12 * scale,
              (s32)g_width - margin * 2 - 112 * scale,
              48 * scale, panel2);
    fill_rect(fb, margin, (s32)g_height - composer_h + 12 * scale,
              3 * scale, 48 * scale, purple);
    if (chat && chat->input[0]) {
        u32 max_input_chars = (u32)(((s32)g_width - margin * 4 -
                                      112 * scale) / (6 * scale));
        const char *visible_input = chat->input;
        if (max_input_chars > 0 && chat->input_length > max_input_chars)
            visible_input += chat->input_length - max_input_chars;
        draw_text(fb, margin * 2, (s32)g_height - composer_h + 32 * scale,
                  visible_input, white, scale);
    } else {
        draw_text(fb, margin * 2, (s32)g_height - composer_h + 32 * scale,
                  "ESCREVA SUA MENSAGEM...", muted, scale);
    }

    fill_rect(fb, (s32)g_width - margin - 100 * scale,
              (s32)g_height - composer_h + 12 * scale,
              100 * scale, 48 * scale, purple);
    fill_rect(fb, (s32)g_width - margin - 100 * scale,
              (s32)g_height - composer_h + 12 * scale,
              4 * scale, 48 * scale, aqua);
    draw_text(fb, (s32)g_width - margin - 80 * scale,
              (s32)g_height - composer_h + 32 * scale,
              "ENVIAR", white, scale);

    draw_text(fb, margin, (s32)g_height - 9 * scale,
              status ? status : "X: ENVIAR   O: SAIR   CIMA/BAIXO: HISTORICO",
              muted, scale);
}


static void draw_plugins_frame(frame_buffer *fb, int selected,
                               const int enabled[3], const char *status)
{
    s32 scale = g_width >= 1200 ? 2 : 1;
    s32 margin = 28 * scale;
    s32 header_h = 64 * scale;
    s32 start_y = 88 * scale;
    s32 card_h = 76 * scale;
    s32 gap = 10 * scale;
    s32 i, y;
    const u32 bg = rgb(7, 11, 27);
    const u32 panel = rgb(16, 24, 47);
    const u32 panel2 = rgb(23, 34, 62);
    const u32 aqua = rgb(65, 211, 190);
    const u32 purple = rgb(116, 82, 202);
    const u32 white = rgb(235, 243, 252);
    const u32 muted = rgb(137, 158, 185);

    fill_rect(fb, 0, 0, (s32)g_width, (s32)g_height, bg);
    fill_rect(fb, 0, 0, (s32)g_width, header_h, panel);
    fill_rect(fb, 0, header_h - 3 * scale, (s32)g_width, 3 * scale, aqua);
    draw_text(fb, margin + 100 * scale, 22 * scale, "PS3 AI / PLUGINS", white, scale);

    fill_rect(fb, margin, 12 * scale, 84 * scale, 38 * scale, purple);
    draw_text(fb, margin + 18 * scale, 27 * scale, "CHAT", white, scale);
    fill_rect(fb, (s32)g_width - margin - 112 * scale, 12 * scale,
              112 * scale, 38 * scale, panel2);
    draw_text(fb, (s32)g_width - margin - 94 * scale, 27 * scale,
              "PLUGINS", aqua, scale);

    for (i = 0; i < 4; ++i) {
        const char *name, *desc, *state;
        int active = i < 3 ? enabled[i] : 0;
        u32 edge = (i == selected) ? aqua : panel2;
        y = start_y + i * (card_h + gap);

        fill_rect(fb, margin, y, (s32)g_width - margin * 2, card_h, edge);
        fill_rect(fb, margin + 3 * scale, y + 3 * scale,
                  (s32)g_width - margin * 2 - 6 * scale,
                  card_h - 6 * scale, panel);
        fill_rect(fb, margin + 3 * scale, y + 3 * scale,
                  4 * scale, card_h - 6 * scale, i == selected ? aqua : purple);

        if (i == 0) {
            name = "PESQUISA NA WEB";
            desc = "DUCKDUCKGO / BING / GOOGLE NEWS";
            state = active ? "ATIVADO" : "DESATIVADO";
        } else if (i == 1) {
            name = "PESQUISA GITHUB";
            desc = "REPOSITORIOS PUBLICOS";
            state = active ? "ATIVADO" : "DESATIVADO";
        } else if (i == 2) {
            name = "BREWOLOGY";
            desc = "CATALOGO DE HOMEBREWS PS3";
            state = active ? "ATIVADO" : "DESATIVADO";
        } else {
            name = "YOUTUBE MUSIC";
            desc = "BIBLIOTECA LOCAL - 57 FAIXAS / 7 PLAYLISTS";
            state = "ABRIR";
        }

        draw_text(fb, margin + 20 * scale, y + 18 * scale, name, white, scale);
        draw_text(fb, margin + 20 * scale, y + 48 * scale, desc, muted, scale);

        if (i < 3) {
            s32 bx = (s32)g_width - margin - 116 * scale;
            s32 by = y + 18 * scale;
            fill_rect(fb, bx, by, 96 * scale, 42 * scale,
                      active ? rgb(25, 126, 112) : purple);
            fill_rect(fb, bx, by, 4 * scale, 42 * scale, aqua);
            draw_text(fb, bx + 12 * scale, by + 17 * scale,
                      active ? "LIGADO" : "DESLIGADO", white, scale);
        } else {
            draw_text(fb, (s32)g_width - margin - 132 * scale,
                      y + 32 * scale, state, rgb(235, 178, 95), scale);
        }
    }

    draw_text(fb, margin, (s32)g_height - 24 * scale,
              status ? status : "X: ATIVAR / DESATIVAR   O: VOLTAR",
              muted, scale);
}

static void draw_music_frame(frame_buffer *fb, int selected,
                              const ps3ai_music_track *tracks,
                              size_t track_count, const char *status)
{
    s32 scale = g_width >= 1600 ? 2 : 1;
    s32 margin = 28 * scale;
    s32 header_h = 64 * scale;
    s32 start_y = 82 * scale;
    s32 row_h = 48 * scale;
    s32 footer_h = 34 * scale;
    s32 visible, first, i, y;
    char detail[64];
    const u32 bg = rgb(7, 11, 27);
    const u32 panel = rgb(16, 24, 47);
    const u32 panel2 = rgb(23, 34, 62);
    const u32 aqua = rgb(65, 211, 190);
    const u32 purple = rgb(116, 82, 202);
    const u32 white = rgb(235, 243, 252);
    const u32 muted = rgb(137, 158, 185);

    fill_rect(fb, 0, 0, (s32)g_width, (s32)g_height, bg);
    fill_rect(fb, 0, 0, (s32)g_width, header_h, panel);
    fill_rect(fb, 0, header_h - 3 * scale, (s32)g_width, 3 * scale, aqua);
    draw_text(fb, margin, 22 * scale, "PS3 AI / YOUTUBE MUSIC", white, scale);
    fill_rect(fb, (s32)g_width - margin - 104 * scale, 12 * scale,
              104 * scale, 38 * scale, panel2);
    draw_text(fb, (s32)g_width - margin - 86 * scale, 27 * scale,
              "VOLTAR", aqua, scale);

    visible = ((s32)g_height - start_y - footer_h) / row_h;
    if (visible < 1) visible = 1;
    first = selected - visible + 1;
    if (first < 0) first = 0;
    if ((size_t)first > track_count) first = 0;

    for (i = 0; i < visible && (size_t)(first + i) < track_count; ++i) {
        const ps3ai_music_track *track = &tracks[first + i];
        s32 x = margin;
        s32 w = (s32)g_width - margin * 2;
        y = start_y + i * row_h;
        fill_rect(fb, x, y, w, row_h - 5 * scale,
                  (first + i) == selected ? aqua : panel2);
        fill_rect(fb, x + 2 * scale, y + 2 * scale,
                  w - 4 * scale, row_h - 9 * scale, panel);
        fill_rect(fb, x + 3 * scale, y + 3 * scale,
                  3 * scale, row_h - 11 * scale,
                  (first + i) == selected ? aqua : purple);
        draw_text(fb, x + 18 * scale, y + 8 * scale,
                  track->title, white, scale);
        draw_text(fb, x + 18 * scale, y + 27 * scale,
                  track->artist, muted, scale);
        if (track->kind[0] == 'P')
            snprintf(detail, sizeof(detail), "PLAYLIST");
        else
            snprintf(detail, sizeof(detail), "%02d:%02d",
                     track->duration_seconds / 60,
                     track->duration_seconds % 60);
        draw_text(fb, x + w - 54 * scale, y + 17 * scale,
                  detail, aqua, scale);
    }

    snprintf(detail, sizeof(detail), "ITENS IMPORTADOS: %lu",
             (unsigned long)track_count);
    draw_text(fb, margin, (s32)g_height - 23 * scale, detail, aqua, scale);
    draw_text(fb, margin + 190 * scale, (s32)g_height - 23 * scale,
              status ? status : "SELECIONE UMA FAIXA  |  O: VOLTAR",
              muted, scale);
}

void rsx_renderer_draw_music_library(int selected,
                                     const ps3ai_music_track *tracks,
                                     size_t track_count, const char *status)
{
    frame_buffer *fb;
    u32 id;
    if (!g_ready || !tracks) return;
    id = g_next_buffer;
    fb = &g_buffers[id];
    draw_music_frame(fb, selected, tracks, track_count, status);
    g_cursor_saved_valid[id] = 0;
    draw_cursor_on(fb, id);
    if (gcmSetFlip(g_context, (s32)id) == 0) {
        rsxFlushBuffer(g_context);
        gcmSetWaitFlip(g_context);
        g_next_buffer = (id + 1) % RSX_BUFFER_COUNT;
    }
}

void rsx_renderer_draw_plugins(int selected, const int enabled[3],
                               const char *status)
{
    frame_buffer *fb;
    u32 id;
    static const int defaults[3] = {1, 1, 1};
    if (!g_ready) return;
    id = g_next_buffer;
    fb = &g_buffers[id];
    draw_plugins_frame(fb, selected, enabled ? enabled : defaults, status);
    g_cursor_saved_valid[id] = 0;
    draw_cursor_on(fb, id);
    if (gcmSetFlip(g_context, (s32)id) == 0) {
        rsxFlushBuffer(g_context);
        gcmSetWaitFlip(g_context);
        g_next_buffer = (id + 1) % RSX_BUFFER_COUNT;
    }
}

int rsx_renderer_init(void)
{
    videoState state;
    videoResolution resolution;
    videoConfiguration config;
    u32 i;
    int rc;

    if (g_ready) return 0;

    /*     * Follow the initialization order already validated by PS3-CHATGPT:
     * create the RSX context first, then query/configure the video output.
     */
    memset(g_buffers, 0, sizeof(g_buffers));
    g_context = NULL;
    g_host_memory = memalign(1024 * 1024, RSX_HOST_SIZE);
    if (!g_host_memory) return -3;

    rc = rsxInit(&g_context, RSX_CB_SIZE, RSX_HOST_SIZE, g_host_memory);
    if (rc != 0 || !g_context) {
        g_context = NULL;
        free(g_host_memory);
        g_host_memory = NULL;
        return -4;
    }

    memset(&state, 0, sizeof(state));
    if (videoGetState(VIDEO_PRIMARY, 0, &state) != 0) {
        rsx_renderer_shutdown();
        return -1;
    }
    if (videoGetResolution(state.displayMode.resolution, &resolution) != 0) {
        rsx_renderer_shutdown();
        return -2;
    }

    g_width = resolution.width;
    g_height = resolution.height;
    g_pitch = g_width * sizeof(u32);

    memset(&config, 0, sizeof(config));
    config.resolution = state.displayMode.resolution;
    config.format = VIDEO_BUFFER_FORMAT_XRGB;
    config.aspect = state.displayMode.aspect;
    config.pitch = g_pitch;
    if (videoConfigure(VIDEO_PRIMARY, &config, NULL, 0) != 0) {
        rsx_renderer_shutdown();
        return -5;
    }

    /* Re-read the active mode before allocating display buffers. */
    memset(&state, 0, sizeof(state));
    if (videoGetState(VIDEO_PRIMARY, 0, &state) != 0 ||
        videoGetResolution(state.displayMode.resolution, &resolution) != 0) {
        rsx_renderer_shutdown();
        return -7;
    }

    g_width = resolution.width;
    g_height = resolution.height;
    g_pitch = g_width * sizeof(u32);

    gcmSetFlipMode(GCM_FLIP_VSYNC);
    gcmResetFlipStatus();

    for (i = 0; i < RSX_BUFFER_COUNT; ++i) {
        u32 size = g_height * g_pitch;

        g_buffers[i].pixels = (u32 *)rsxMemalign(64, size);
        if (!g_buffers[i].pixels) {
            rsx_renderer_shutdown();
            return -6;
        }
        if (rsxAddressToOffset(g_buffers[i].pixels,
                               &g_buffers[i].offset) != 0 ||
            gcmSetDisplayBuffer((u8)i, g_buffers[i].offset, g_pitch,
                                g_width, g_height) != 0) {
            rsx_renderer_shutdown();
            return -6;
        }
        g_buffers[i].id = i;
        memset(g_buffers[i].pixels, 0, size);
    }

    g_next_buffer = 0;
    g_cursor_visible = 0;
    memset(g_cursor_saved_valid, 0, sizeof(g_cursor_saved_valid));
    g_ready = 1;
    return 0;
}

void rsx_renderer_draw_chat(const ps3ai_chat *chat, const char *status)
{
    frame_buffer *fb;
    u32 id;
    if (!g_ready) return;
    id = g_next_buffer;
    fb = &g_buffers[id];

    draw_chat_frame(fb, chat, status);
    g_cursor_saved_valid[id] = 0;
    draw_cursor_on(fb, id);

    if (gcmSetFlip(g_context, (s32)id) == 0) {
        rsxFlushBuffer(g_context);
        gcmSetWaitFlip(g_context);
        g_next_buffer = (id + 1) % RSX_BUFFER_COUNT;
    }
}

void rsx_renderer_cursor_update(s32 x, s32 y, int visible)
{
    u32 i;
    if (!g_ready) return;
    for (i = 0; i < RSX_BUFFER_COUNT; ++i)
        restore_cursor_on(&g_buffers[i], i);

    g_cursor_x = x;
    g_cursor_y = y;
    g_cursor_visible = visible ? 1 : 0;

    if (g_cursor_visible) {
        for (i = 0; i < RSX_BUFFER_COUNT; ++i)
            draw_cursor_on(&g_buffers[i], i);
    }
}

u32 rsx_renderer_width(void) { return g_width; }
u32 rsx_renderer_height(void) { return g_height; }

void rsx_renderer_shutdown(void)
{
    u32 i;
    if (g_context) {
        gcmSetWaitFlip(g_context);
        for (i = 0; i < RSX_BUFFER_COUNT; ++i) {
            if (g_buffers[i].pixels) {
                rsxFree(g_buffers[i].pixels);
                g_buffers[i].pixels = 0;
            }
        }
        rsxFinish(g_context, 1);
        g_context = 0;
    }
    if (g_host_memory) {
        free(g_host_memory);
        g_host_memory = 0;
    }
    memset(g_buffers, 0, sizeof(g_buffers));
    memset(g_cursor_saved_valid, 0, sizeof(g_cursor_saved_valid));
    g_ready = 0;
}