/* A GW-BASIC interpreter for the original program files (tokenised or text). */
#ifndef BASIC_H
#define BASIC_H

#include <wchar.h>

/* Runs a program from the games folder; returns when it ends, stops with an error or the player leaves.
 * arrows: keys that replace up, left, right and down (0 = no change), or NULL. */
typedef enum { END_NORMAL, END_ERROR, END_LEFT } EndReason;
EndReason basic_run(const wchar_t *folder, const char *program, const int *arrows);

#endif
