/* SOUND and PLAY. The original counts whole clock ticks (18.2 a second), aligned to the clock: the lengths here
 * were measured on GWBASIC.EXE (see NOTES.md). */
#include "interp.h"
#include "host.h"
#include "sound.h"

#include <ctype.h>
#include <math.h>
#include <string.h>

#define TICK (65536 / 1193182.0)
#define FULL 255 /* notes that may wait in the background */

static int octave, length, tempo, eighths, foreground;

void music_reset(void)
{
    octave = 4;
    length = 4;
    tempo = 120;
    eighths = 7;
    foreground = 1;
    sound_stop();
}

/* A part of a note, in ticks: at least one, none if next to nothing. */
static int whole(double ticks)
{
    ticks *= 1.0499;
    return ticks < 0.05 ? 0 : ticks < 1 ? 1 : (int)floor(ticks + 0.501);
}

static void add(double freq, int on, int off)
{
    double start = sound_end(), clock = floor(start / TICK + 0.001) * TICK;
    sound_add(freq, clock + on * TICK - start, clock + (on + off) * TICK - start);
}

static void settle(void)
{
    if (foreground) while (sound_waiting() && !host_leaving()) host_wait(sound_end() - host_time());
    else while (sound_waiting() > FULL && !host_leaving()) host_wait(TICK);
}

void music_sound(double freq, double ticks)
{
    if (freq < 37 || freq > 32767 || ticks < 0 || ticks > 65535) fail(E_CALL);
    if (ticks == 0) { sound_stop(); return; }
    add(freq >= 32767 ? 0 : freq, whole(ticks), 0);
    settle();
}

static void note(int n, int len, int dots, int rest)
{
    double ticks = 240.0 / tempo / len / TICK;
    while (dots--) ticks *= 1.5;
    int on = whole(rest ? ticks : ticks * eighths / 8), off = rest ? 0 : whole(ticks * (8 - eighths) / 8);
    add(rest ? 0 : 440 * pow(2, (n - 33 - 12) / 12.0), on, off);
}

void music_play(const uint8_t *s, int slen)
{
    static const int semitone[7] = { 9, 11, 0, 2, 4, 5, 7 }; /* A..G */
    const uint8_t *p = s, *end = s + slen;
#define PEEKC(var) do { while (p < end && *p == ' ') p++; var = p < end ? toupper(*p) : 0; } while (0)
    int c;
    while (p < end) {
        c = toupper(*p++);
        cost(400);
        if (c == ' ' || c == ';') continue;
        int n = -1, m, dots = 0, sharp = 0;
        PEEKC(m);
        if (c >= 'A' && c <= 'G' && (m == '#' || m == '+' || m == '-')) { sharp = m == '-' ? -1 : 1; p++; PEEKC(m); }
        if (m == '=') {
            const uint8_t *name = ++p;
            Val v;
            while (p < end && *p != ';') p++;
            variable_named(name, (int)(p - name), &v);
            if (v.type == STR) fail(E_TYPE);
            n = to_int(v.n);
            if (p < end) p++;
        } else if (isdigit(m) && !strchr("M<>X", c)) {
            n = 0;
            while (p < end && isdigit(*p)) n = n * 10 + *p++ - '0';
        }
        if ((c >= 'A' && c <= 'G') || c == 'N' || c == 'P')
            while (p < end && *p == '.') { p++; dots++; }
        switch (c) {
        case 'A': case 'B': case 'C': case 'D': case 'E': case 'F': case 'G':
            if (n > 64) fail(E_CALL);
            note(octave * 12 + semitone[c - 'A'] + sharp, n > 0 ? n : length, dots, 0);
            break;
        case 'N':
            if (n < 0 || n > 84) fail(E_CALL);
            note(n - 1, length, dots, n == 0);
            break;
        case 'P':
            if (n > 64) fail(E_CALL);
            if (n) note(0, n > 0 ? n : length, dots, 1);
            break;
        case 'O': if (n < 0 || n > 6) fail(E_CALL); octave = n; break;
        case 'L': if (n < 1 || n > 64) fail(E_CALL); length = n; break;
        case 'T': if (n < 32 || n > 255) fail(E_CALL); tempo = n; break;
        case '>': if (octave < 6) octave++; break;
        case '<': if (octave > 0) octave--; break;
        case 'M':
            if (p < end) p++;
            if (m == 'F') foreground = 1;
            else if (m == 'B') foreground = 0;
            else if (m == 'N') eighths = 7;
            else if (m == 'L') eighths = 8;
            else if (m == 'S') eighths = 6;
            else fail(E_CALL);
            break;
        default: fail(E_CALL);
        }
    }
    settle();
}
