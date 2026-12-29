/* A GW-BASIC program in memory, always as tokens: read as they are from a tokenised file, made from a text file. */
#ifndef PROGRAM_H
#define PROGRAM_H

#include <stdint.h>
#include <wchar.h>

typedef struct { int number; const uint8_t *code; } Line; /* the code ends with 0 */
extern Line *lines;
extern int line_count;

int program_load(const wchar_t *path);  /* 0 if the file cannot be read */
int program_find(int number);           /* index of the line, -1 if missing */
const uint8_t *token_skip(const uint8_t *p); /* the next token; strings, DATA and remarks count as one */

enum {
    T_END = 0x81, T_FOR, T_NEXT, T_DATA, T_INPUT, T_DIM, T_READ, T_LET, T_GOTO, T_RUN, T_IF, T_RESTORE, T_GOSUB,
    T_RETURN, T_REM, T_STOP, T_PRINT, T_CLEAR, T_LIST, T_NEW, T_ON, T_WAIT, T_DEF, T_POKE, T_CONT,
    T_OUT = 0x9C, T_LPRINT, T_LLIST, T_WIDTH = 0xA0, T_ELSE, T_TRON, T_TROFF, T_SWAP, T_ERASE, T_EDIT, T_ERROR, T_RESUME,
    T_DELETE, T_AUTO, T_RENUM, T_DEFSTR, T_DEFINT, T_DEFSNG, T_DEFDBL, T_LINE, T_WHILE, T_WEND, T_CALL,
    T_WRITE = 0xB7, T_OPTION, T_RANDOMIZE, T_OPEN, T_CLOSE, T_LOAD, T_MERGE, T_SAVE, T_COLOR, T_CLS, T_MOTOR, T_BSAVE,
    T_BLOAD, T_SOUND, T_BEEP, T_PSET, T_PRESET, T_SCREEN, T_KEY, T_LOCATE,
    T_TO = 0xCC, T_THEN, T_TAB, T_STEP, T_USR, T_FN, T_SPC, T_NOT, T_ERL, T_ERR, T_STRING, T_USING, T_INSTR, T_QUOTE,
    T_VARPTR, T_CSRLIN, T_POINT, T_OFF, T_INKEY,
    T_GT = 0xE6, T_EQ, T_LT, T_PLUS, T_MINUS, T_MUL, T_DIV, T_POWER, T_AND, T_OR, T_XOR, T_EQV, T_IMP, T_MOD, T_INTDIV,
    /* after FD, FE, FF */
    X_FILES = 0xFE81, X_FIELD, X_SYSTEM, X_NAME, X_LSET, X_RSET, X_KILL, X_PUT, X_GET, X_RESET, X_COMMON, X_CHAIN, X_DATE,
    X_TIME, X_PAINT, X_COM, X_CIRCLE, X_DRAW, X_PLAY, X_TIMER,
    F_LEFT = 0xFF81, F_RIGHT, F_MID, F_SGN, F_INT, F_ABS, F_SQR, F_RND, F_SIN, F_LOG, F_EXP, F_COS, F_TAN, F_ATN, F_FRE,
    F_INP, F_POS, F_LEN, F_STR, F_VAL, F_ASC, F_CHR, F_PEEK, F_SPACE, F_OCT, F_HEX, F_LPOS, F_CINT, F_CSNG, F_CDBL, F_FIX,
    F_PEN, F_STICK, F_STRIG, F_EOF, F_LOC, F_LOF,
};

/* Constants inside the code */
enum { K_OCT = 0x0B, K_HEX = 0x0C, K_POINTER = 0x0D, K_LINE = 0x0E, K_BYTE = 0x0F, K_ZERO = 0x11, K_TEN = 0x1B,
       K_INT = 0x1C, K_SINGLE = 0x1D, K_DOUBLE = 0x1F };

#endif
