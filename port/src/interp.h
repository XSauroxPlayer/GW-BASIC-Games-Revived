/* Shared by the modules of the interpreter. */
#ifndef INTERP_H
#define INTERP_H

#include <stdint.h>

enum { INT = 2, STR = 3, SNG = 4, DBL = 8 }; /* the type codes of GW-BASIC: also the bytes of a value */

typedef struct {
    uint8_t type;
    uint8_t len;
    double n;
    uint8_t s[256];
} Val;

void fail(int code); /* raises a BASIC error; does not return */
enum {
    E_NEXT = 1, E_SYNTAX = 2, E_RETURN = 3, E_DATA = 4, E_CALL = 5, E_OVERFLOW = 6, E_MEMORY = 7, E_LINE = 8,
    E_SUBSCRIPT = 9, E_DUPLICATE = 10, E_ZERO = 11, E_TYPE = 13, E_LONG = 15, E_FUNCTION = 18, E_RESUME = 20,
    E_FORNEXT = 26, E_WHILE = 29, E_WEND = 30, E_BADFILE = 52, E_NOFILE = 53, E_MODE = 54, E_OPEN = 55, E_PASTEND = 62,
    E_ADVANCED = 73,
};

/* number.c */
double to_single(double x);                       /* rounds to the 24 bits of a single; Overflow if too big */
int to_int(double x);                             /* rounds to -32768..32767 or Overflow */
int number_text(const Val *v, char *out);         /* as STR$ writes it, with the leading blank; returns the length */
int number_parse(const uint8_t *s, int len, Val *v); /* reads a number, returns the characters used */
void mbf_read(const uint8_t *p, int bytes, double *x); /* Microsoft Binary Format, 4 or 8 bytes */
void mbf_write(uint8_t *p, int bytes, double x);
int using_number(const uint8_t *f, int flen, const Val *v, char *out, int *used); /* one PRINT USING number field */
void rnd_reset(void);
double rnd_next(double argument);
void rnd_seed(const Val *v);

/* graphics.c: the graphics statements, on already evaluated arguments */
extern double gfx_x, gfx_y; /* last point */
void gfx_reset(void);
void gfx_plot(int x, int y, int colour);
void gfx_line(int x0, int y0, int x1, int y1, int colour, int style);
void gfx_box(int x0, int y0, int x1, int y1, int colour, int filled);
void gfx_paint(int x, int y, int colour, int border);
void gfx_draw(const uint8_t *s, int len);
void gfx_pick(int x0, int y0, int x1, int y1, uint8_t *data, int size);
enum { PUT_XOR, PUT_PSET, PUT_PRESET, PUT_AND, PUT_OR };
void gfx_stamp(int x, int y, const uint8_t *data, int size, int action);

/* music.c */
void music_reset(void);
void music_sound(double freq, double ticks);
void music_play(const uint8_t *s, int len);

/* basic.c: value of the variable named in a DRAW or PLAY string ("=name;" or "Xname;") */
void variable_named(const uint8_t *s, int len, Val *v);

/* What the work costs on the original machine, in microseconds (measured, see NOTES.md) */
void cost(double microseconds);

#endif
