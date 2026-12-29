/* What the interpreter needs from the program around it (main.c): time, keys, settings, end of the game. */
#ifndef HOST_H
#define HOST_H

#include <stdint.h>

typedef struct {
    double speed;        /* 1 = IBM PC, 8088 at 4.77 MHz */
    int volume;          /* 0..100 */
    int fullscreen;
    int italian;         /* language of our own texts */
    wchar_t folder[1024];/* folder of the exe, with the final backslash */
} Settings;

extern Settings settings;

/* A key press: low byte ASCII (0 for keys without a character), high byte scan code. */
int host_key(void);          /* next key press from the window, -1 if none */
int host_leaving(void);      /* the player wants to leave the game or close the window */

/* Emulated time in seconds. In a test run (--test) it does not follow the real clock. */
double host_time(void);
double host_day(void);              /* time of day, in seconds, when host_time() was 0 */
const char *host_date(void);        /* MM-DD-YYYY */
void host_cost(double microseconds); /* work that the 8088 did: time passes and the game waits for it */
void host_wait(double seconds);      /* real waiting (music, keys) */
void host_log(const char *format, ...);
void host_message(const char *text); /* a line below the picture, in the border; NULL = none */
void host_settings_changed(void);    /* fullscreen; saves the ini file */

#endif
