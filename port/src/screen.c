#include "screen.h"
#include "font_cga.h"

#include <string.h>

uint8_t mem[MEM_SIZE];
Screen scr;

static uint8_t *page(int n)
{
    return VRAM + ((n * (scr.cols == 80 ? 4096 : 2048)) & 0x3FFF);
}

static int attribute(void)
{
    return (scr.fore & 15) | (scr.back & 7) << 4 | (scr.fore & 16) << 3;
}

void screen_mode(int mode, int cols)
{
    scr.mode = mode;
    scr.cols = mode == 1 ? 40 : mode == 2 ? 80 : cols;
    scr.apage = scr.vpage = 0;
    if (mode == 0) { scr.fore = 7; scr.back = 0; }
    else { scr.fore = 3; scr.back = 0; scr.palette = 3; }
    scr.border = 0;
    memset(VRAM, 0, 0x4000);
    screen_cls();
}

void screen_reset(void)
{
    memset(&scr, 0, sizeof scr);
    scr.cursor_start = 6;
    scr.cursor_stop = 7;
    screen_mode(0, 80);
}

static void blank(uint8_t *row_start, int cells)
{
    for (int i = 0; i < cells; i++) { row_start[i * 2] = ' '; row_start[i * 2 + 1] = (uint8_t)attribute(); }
}

void screen_cls(void)
{
    if (scr.mode == 0) blank(page(scr.apage), scr.cols * 25);
    else memset(VRAM, 0, 0x4000);
    screen_locate(1, 1);
}

int gfx_width(void) { return scr.mode == 1 ? 320 : 640; }

int gfx_get(int x, int y)
{
    int b = VRAM[(y & 1) * 0x2000 + (y >> 1) * 80 + (scr.mode == 1 ? x >> 2 : x >> 3)];
    return scr.mode == 1 ? b >> (6 - (x & 3) * 2) & 3 : b >> (7 - (x & 7)) & 1;
}

void gfx_set(int x, int y, int colour)
{
    uint8_t *b = VRAM + (y & 1) * 0x2000 + (y >> 1) * 80 + (scr.mode == 1 ? x >> 2 : x >> 3);
    int shift = scr.mode == 1 ? 6 - (x & 3) * 2 : 7 - (x & 7), mask = scr.mode == 1 ? 3 : 1;
    *b = (uint8_t)((*b & ~(mask << shift)) | (colour & mask) << shift);
}

/* Scrolls the lines top..bottom (from 1) up by one. */
void screen_scroll(int top, int bottom)
{
    if (scr.mode == 0) {
        uint8_t *p = page(scr.apage);
        int row = scr.cols * 2;
        memmove(p + (top - 1) * row, p + top * row, (size_t)(bottom - top) * row);
        blank(p + (bottom - 1) * row, scr.cols);
        return;
    }
    for (int bank = 0; bank < 0x4000; bank += 0x2000) { /* a text line is 4 scan lines in each bank */
        uint8_t *p = VRAM + bank;
        memmove(p + (top - 1) * 320, p + top * 320, (size_t)(bottom - top) * 320);
        memset(p + (bottom - 1) * 320, 0, 320);
    }
}

void screen_locate(int row, int col)
{
    scr.row = row;
    scr.col = col;
    scr.wrapped = 0;
}

int screen_pos(void) { return scr.wrapped ? 1 : scr.col; }
int screen_line(void) { return scr.wrapped ? (scr.row >= 24 ? 24 : scr.row + 1) : scr.row; }

/* Line 25 never scrolls: from there the cursor goes back to line 24. */
void screen_newline(void)
{
    if (scr.row == 24) screen_scroll(1, 24);
    else if (scr.row == 25) scr.row = 24;
    else scr.row++;
    scr.col = 1;
    scr.wrapped = 0;
}

void screen_cell(int row, int col, int c, int attr)
{
    uint8_t *p = page(scr.apage) + ((row - 1) * scr.cols + col - 1) * 2;
    p[0] = (uint8_t)c;
    p[1] = (uint8_t)attr;
}

static void glyph(int row, int col, int c)
{
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
            gfx_set((col - 1) * 8 + x, (row - 1) * 8 + y, font_cga[c][y] & (0x80 >> x) ? scr.fore : 0);
}

int screen_char(int row, int col, int want_attribute)
{
    if (scr.mode == 0) return page(scr.apage)[((row - 1) * scr.cols + col - 1) * 2 + (want_attribute != 0)];
    if (want_attribute) return 0;
    uint8_t cell[8] = { 0 };
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
            if (gfx_get((col - 1) * 8 + x, (row - 1) * 8 + y)) cell[y] |= 0x80 >> x;
    for (int c = 32; c < 128; c++)
        if (!memcmp(cell, font_cga[c], 8)) return c;
    return 0;
}

void screen_put(int c)
{
    switch (c) {
    case 7: return; /* the bell is a matter of the caller */
    case 9: do screen_put(' '); while ((screen_pos() - 1) % 8); return;
    case 10: case 13: screen_newline(); return;
    case 11: screen_locate(1, 1); return;
    case 12: screen_cls(); return;
    case 28: if (scr.col < scr.cols) scr.col++; return;
    case 29:
        if (scr.wrapped) scr.wrapped = 0;
        else if (scr.col > 1) scr.col--;
        else if (scr.row > 1) { scr.row--; scr.col = scr.cols; }
        return;
    case 30: if (scr.row > 1) scr.row--; return;
    case 31: if (scr.row < 25) scr.row++; return;
    }
    if (scr.wrapped) screen_newline();
    if (scr.mode == 0) screen_cell(scr.row, scr.col, c, attribute());
    else glyph(scr.row, scr.col, c);
    if (scr.col == scr.cols) scr.wrapped = 1;
    else scr.col++;
}

void screen_text(const char *s)
{
    while (*s) screen_put((uint8_t)*s++);
}

/* KEY ON: "1LIST   2RUN<-  ..." on line 25, 8 columns for each key. names = 0 clears the line. */
void screen_keys(const char *const names[10])
{
    int row = scr.row, col = scr.col, wrapped = scr.wrapped, n = scr.cols / 8;
    scr.row = 25; scr.col = 1; scr.wrapped = 0;
    for (int i = 0; i < scr.cols; i++) {
        int key = i / 8, k = i % 8, c = ' ';
        if (names && key < n) {
            if (k == 0) c = '0' + (key + 1) % 10;
            else if (k < 7 && k <= (int)strlen(names[key])) c = (uint8_t)names[key][k - 1];
        }
        if (c == 13) c = 27;
        if (scr.mode == 0) screen_cell(25, i + 1, c, names && k >= 1 && k < 7 ? 0x70 : attribute());
        else glyph(25, i + 1, c);
    }
    scr.row = row; scr.col = col; scr.wrapped = wrapped;
}

static const uint32_t rgb[16] = {
    0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
    0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF,
};

int screen_render(uint32_t *out, double seconds, int force)
{
    static uint8_t seen[0x4000];
    static Screen seen_scr;
    static int seen_phase;
    /* The CGA blinks characters every 16 frames and the cursor every 8, at 59.92 Hz. */
    int phase = (int)(seconds * 59.92 / 8) & 3;
    Screen now = scr;
    if (now.mode) phase = 0;
    if (!force && phase == seen_phase && !memcmp(&now, &seen_scr, sizeof now) && !memcmp(seen, VRAM, sizeof seen)) return 0;
    memcpy(seen, VRAM, sizeof seen);
    seen_scr = now;
    seen_phase = phase;

    uint32_t border = rgb[now.mode == 1 ? now.back & 15 : now.border & 15];
    for (int i = 0; i < VIEW_W * VIEW_H; i++) out[i] = border;
    uint32_t *pic = out + VIEW_Y * VIEW_W + VIEW_X;
    if (now.mode == 0) {
        const uint8_t *p = seen + ((now.vpage * (now.cols == 80 ? 4096 : 2048)) & 0x3FFF);
        int zoom = now.cols == 40 ? 2 : 1;
        int cursor = (now.cursor_on || now.cursor_since > 0) && !(phase & 1);
        int row = now.wrapped ? (now.row >= 24 ? 24 : now.row + 1) : now.row, col = now.wrapped ? 1 : now.col;
        for (int r = 0; r < 25; r++)
            for (int c = 0; c < now.cols; c++, p += 2) {
                uint32_t fg = rgb[p[1] & 15], bg = rgb[p[1] >> 4 & 7];
                int hide = p[1] & 0x80 && phase & 2;
                for (int y = 0; y < 8; y++) {
                    int bits = hide ? 0 : font_cga[p[0]][y];
                    if (cursor && r == row - 1 && c == col - 1 && y >= now.cursor_start && y <= now.cursor_stop) bits = 255;
                    uint32_t *q = pic + (r * 8 + y) * VIEW_W + c * 8 * zoom;
                    for (int x = 0; x < 8 * zoom; x++) q[x] = bits & (0x80 >> x / zoom) ? fg : bg;
                }
            }
    } else {
        int light = now.palette & 2 ? 8 : 0;
        uint32_t c1[4] = { rgb[now.back & 15], rgb[2 + (now.palette & 1) + light], rgb[4 + (now.palette & 1) + light],
                           rgb[6 + (now.palette & 1) + light] };
        for (int y = 0; y < 200; y++) {
            const uint8_t *p = seen + (y & 1) * 0x2000 + (y >> 1) * 80;
            uint32_t *q = pic + y * VIEW_W;
            for (int x = 0; x < 80; x++, q += 8)
                for (int i = 0; i < 8; i++)
                    q[i] = now.mode == 1 ? c1[p[x] >> (6 - (i >> 1) * 2) & 3] : p[x] >> (7 - i) & 1 ? 0xFFFFFF : 0;
        }
    }
    return 1;
}
