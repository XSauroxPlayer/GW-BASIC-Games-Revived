/* The IBM Color/Graphics Adapter and the BASIC text screen. The video memory is at B800:0 of mem[], in the
 * layout of the real adapter, so that PEEK, POKE and the machine code routines of the games see it. */
#ifndef SCREEN_H
#define SCREEN_H

#include <stdint.h>

#define MEM_SIZE 0x110000
extern uint8_t mem[MEM_SIZE];
#define VRAM (mem + 0xB8000)

#define VIEW_W 704 /* picture with the overscan border; the 640x200 screen is in the middle */
#define VIEW_H 220
#define VIEW_X 32
#define VIEW_Y 10

typedef struct {
    int mode;            /* SCREEN 0, 1 or 2 */
    int cols;            /* 40 or 80 */
    int row, col;        /* cursor, from 1 */
    int wrapped;         /* a character was just written in the last column: the cursor moves with the next one */
    int fore, back, border;
    int palette;         /* SCREEN 1: 0 green/red/brown, 1 cyan/magenta/white; +2 = high intensity */
    int apage, vpage;
    int cursor_on, cursor_start, cursor_stop;
    int keys_line;       /* KEY ON: line 25 lists the function keys */
    double cursor_since; /* > 0 while an input statement waits */
} Screen;

extern Screen scr;

void screen_reset(void);
void screen_mode(int mode, int cols);
void screen_cls(void);
void screen_put(int c);            /* a character, control codes included */
void screen_text(const char *s);
void screen_newline(void);
void screen_locate(int row, int col);
void screen_scroll(int top, int bottom);
int screen_pos(void);
int screen_line(void);
int screen_char(int row, int col, int attribute);
void screen_cell(int row, int col, int c, int attribute); /* text mode, does not move the cursor */
void screen_keys(const char *const names[10]);

int gfx_width(void);
int gfx_get(int x, int y);
void gfx_set(int x, int y, int colour);

/* Draws the screen into out[VIEW_H][VIEW_W] (0xRRGGBB). Returns 0 if nothing changed since the last call. */
int screen_render(uint32_t *out, double seconds, int force);

#endif
