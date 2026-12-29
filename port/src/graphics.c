/* The graphics statements of SCREEN 1 and 2. */
#include "interp.h"
#include "screen.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

double gfx_x, gfx_y;
static int draw_colour, draw_angle;
static double draw_scale;

void gfx_reset(void)
{
    gfx_x = gfx_width() / 2;
    gfx_y = 100;
    draw_colour = 3;
    draw_scale = 4;
    draw_angle = 0;
}

void gfx_plot(int x, int y, int colour)
{
    if (x >= 0 && y >= 0 && x < gfx_width() && y < 200) gfx_set(x, y, colour);
}

void gfx_line(int x0, int y0, int x1, int y1, int colour, int style)
{
    int dx = abs(x1 - x0), dy = abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int steep = dy > dx, n = steep ? dy : dx, e = n / 2, mask = 0x8000;
    for (int i = 0; i <= n; i++) {
        if (style & mask) gfx_plot(x0, y0, colour);
        mask = mask == 1 ? 0x8000 : mask >> 1;
        e -= steep ? dx : dy;
        if (steep) y0 += sy; else x0 += sx;
        if (e < 0) { e += n; if (steep) x0 += sx; else y0 += sy; }
    }
    cost(700 + n * 26.0);
}

void gfx_box(int x0, int y0, int x1, int y1, int colour, int filled)
{
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    if (!filled) {
        gfx_line(x0, y0, x1, y0, colour, 0xFFFF);
        gfx_line(x0, y1, x1, y1, colour, 0xFFFF);
        gfx_line(x0, y0, x0, y1, colour, 0xFFFF);
        gfx_line(x1, y0, x1, y1, colour, 0xFFFF);
        return;
    }
    int w = gfx_width();
    for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < 200; y++)
        for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < w; x++) gfx_set(x, y, colour);
    cost((y1 - y0 + 1) * (330 + (x1 - x0 + 1) * 1.6));
}

void gfx_paint(int x, int y, int colour, int border)
{
    static uint8_t seen[200][640];
    static struct { short x, y; } stack[4096];
    int w = gfx_width(), n = 0, painted = 0;
    if (x < 0 || y < 0 || x >= w || y >= 200) return;
    memset(seen, 0, sizeof seen);
#define OPEN(px, py) (!seen[py][px] && gfx_get(px, py) != border)
    if (!OPEN(x, y)) return;
    stack[n].x = (short)x; stack[n++].y = (short)y;
    while (n) {
        int px = stack[--n].x, py = stack[n].y, l = px, r = px;
        if (!OPEN(px, py)) continue;
        while (l > 0 && OPEN(l - 1, py)) l--;
        while (r < w - 1 && OPEN(r + 1, py)) r++;
        for (int i = l; i <= r; i++) { gfx_set(i, py, colour); seen[py][i] = 1; }
        painted += r - l + 1;
        cost(5000);
        for (int d = -1; d <= 1; d += 2) {
            int q = py + d;
            if (q < 0 || q >= 200) continue;
            for (int i = l; i <= r; i++)
                if (OPEN(i, q) && (i == l || !OPEN(i - 1, q)) && n < 4096) { stack[n].x = (short)i; stack[n++].y = (short)q; }
        }
    }
    cost(painted * 12.0);
}

static int bits(void) { return scr.mode == 1 ? 2 : 1; }

/* GET: the width in bits, the height, then the rows of pixels packed from the left, as in the original. */
void gfx_pick(int x0, int y0, int x1, int y1, uint8_t *data, int size)
{
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    int w = x1 - x0 + 1, h = y1 - y0 + 1, b = bits(), row = (w * b + 7) / 8;
    if (x0 < 0 || y0 < 0 || x1 >= gfx_width() || y1 >= 200 || 4 + row * h > size) fail(E_CALL);
    data[0] = (uint8_t)(w * b); data[1] = (uint8_t)(w * b >> 8);
    data[2] = (uint8_t)h; data[3] = (uint8_t)(h >> 8);
    for (int y = 0; y < h; y++) {
        uint8_t *p = data + 4 + y * row;
        memset(p, 0, (size_t)row);
        for (int x = 0; x < w; x++) p[x * b / 8] |= (uint8_t)(gfx_get(x0 + x, y0 + y) << (8 - b - x * b % 8));
    }
    cost(1500 + h * (330.0 + row * 22));
}

void gfx_stamp(int x0, int y0, const uint8_t *data, int size, int action)
{
    int b = bits(), w = (data[0] | data[1] << 8) / b, h = data[2] | data[3] << 8, row = (w * b + 7) / 8;
    if (x0 < 0 || y0 < 0 || x0 + w > gfx_width() || y0 + h > 200 || 4 + row * h > size) fail(E_CALL);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int c = data[4 + y * row + x * b / 8] >> (8 - b - x * b % 8) & ((1 << b) - 1), old = gfx_get(x0 + x, y0 + y);
            switch (action) {
            case PUT_XOR: c ^= old; break;
            case PUT_AND: c &= old; break;
            case PUT_OR: c |= old; break;
            case PUT_PRESET: c = ~c; break;
            }
            gfx_set(x0 + x, y0 + y, c);
        }
    cost(1500 + h * (330.0 + row * 22));
}

/* ---- DRAW ---- */

static const uint8_t *d, *dend;

static int next(void)
{
    while (d < dend && (*d == ' ' || *d == ';')) d++;
    return d < dend ? toupper(*d) : 0;
}

static double argument(double missing)
{
    int c = next(), sign = 1;
    if (c == '-' || c == '+') { sign = c == '-' ? -1 : 1; d++; c = next(); }
    if (c == '=') {
        const uint8_t *s = ++d;
        Val v;
        while (d < dend && *d != ';') d++;
        variable_named(s, (int)(d - s), &v);
        if (v.type == STR) fail(E_TYPE);
        return sign * v.n;
    }
    if (!isdigit(c)) return missing;
    double n = 0;
    while (d < dend && isdigit(*d)) n = n * 10 + *d++ - '0';
    return sign * n;
}

static void stroke(double dx, double dy, int relative, int pen, int back)
{
    double x = gfx_x, y = gfx_y;
    if (relative) {
        dx = dx * draw_scale / 4;
        dy = dy * draw_scale / 4;
        for (int i = 0; i < draw_angle; i++) { double t = dx; dx = dy; dy = -t; }
        dx += x;
        dy += y;
    }
    if (pen) gfx_line((int)floor(x + 0.5), (int)floor(y + 0.5), (int)floor(dx + 0.5), (int)floor(dy + 0.5), draw_colour, 0xFFFF);
    if (!back) { gfx_x = dx; gfx_y = dy; }
}

void gfx_draw(const uint8_t *s, int len)
{
    static const char way[] = "UDLREFGH";
    static const signed char wx[] = { 0, 0, -1, 1, 1, 1, -1, -1 }, wy[] = { -1, 1, 0, 0, -1, 1, 1, -1 };
    const uint8_t *keep = d, *keep_end = dend;
    int pen = 1, back = 0, c;
    d = s;
    dend = s + len;
    while ((c = next()) != 0) {
        d++;
        cost(250);
        const char *p = strchr(way, c);
        if (p) {
            double n = argument(1);
            stroke(wx[p - way] * n, wy[p - way] * n, 1, pen, back);
            pen = 1; back = 0;
        } else if (c == 'M') {
            int sign = next();
            double x = argument(0);
            if (next() != ',') fail(E_CALL);
            d++;
            double y = argument(0);
            stroke(x, y, sign == '+' || sign == '-', pen, back);
            pen = 1; back = 0;
        } else if (c == 'B') pen = 0;
        else if (c == 'N') back = 1;
        else if (c == 'C') draw_colour = (int)argument(3);
        else if (c == 'S') draw_scale = argument(4);
        else if (c == 'A') draw_angle = (int)argument(0) & 3;
        else if (c == 'P') {
            int colour = (int)argument(3);
            if (next() != ',') fail(E_CALL);
            d++;
            gfx_paint((int)gfx_x, (int)gfx_y, colour, (int)argument(3));
        } else fail(E_CALL);
    }
    d = keep;
    dend = keep_end;
}
