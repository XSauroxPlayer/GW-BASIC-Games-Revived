#include "program.h"
#include "interp.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Line *lines;
int line_count;
static uint8_t *file, *made;
static int room;

static const struct { const char *word; int token; } words[] = {
    { "END", 0x81 }, { "FOR", 0x82 }, { "NEXT", 0x83 }, { "DATA", 0x84 }, { "INPUT", 0x85 }, { "DIM", 0x86 },
    { "READ", 0x87 }, { "LET", 0x88 }, { "GOTO", 0x89 }, { "GO TO", 0x89 }, { "RUN", 0x8A }, { "IF", 0x8B },
    { "RESTORE", 0x8C }, { "GOSUB", 0x8D }, { "RETURN", 0x8E }, { "REM", 0x8F }, { "STOP", 0x90 }, { "PRINT", 0x91 },
    { "CLEAR", 0x92 }, { "LIST", 0x93 }, { "NEW", 0x94 }, { "ON", 0x95 }, { "WAIT", 0x96 }, { "DEF", 0x97 },
    { "POKE", 0x98 }, { "CONT", 0x99 }, { "OUT", 0x9C }, { "LPRINT", 0x9D }, { "LLIST", 0x9E }, { "WIDTH", 0xA0 },
    { "ELSE", 0xA1 }, { "TRON", 0xA2 }, { "TROFF", 0xA3 }, { "SWAP", 0xA4 }, { "ERASE", 0xA5 }, { "EDIT", 0xA6 },
    { "ERROR", 0xA7 }, { "RESUME", 0xA8 }, { "DELETE", 0xA9 }, { "AUTO", 0xAA }, { "RENUM", 0xAB }, { "DEFSTR", 0xAC },
    { "DEFINT", 0xAD }, { "DEFSNG", 0xAE }, { "DEFDBL", 0xAF }, { "LINE", 0xB0 }, { "WHILE", 0xB1 }, { "WEND", 0xB2 },
    { "CALL", 0xB3 }, { "WRITE", 0xB7 }, { "OPTION", 0xB8 }, { "RANDOMIZE", 0xB9 }, { "OPEN", 0xBA }, { "CLOSE", 0xBB },
    { "LOAD", 0xBC }, { "MERGE", 0xBD }, { "SAVE", 0xBE }, { "COLOR", 0xBF }, { "CLS", 0xC0 }, { "MOTOR", 0xC1 },
    { "BSAVE", 0xC2 }, { "BLOAD", 0xC3 }, { "SOUND", 0xC4 }, { "BEEP", 0xC5 }, { "PSET", 0xC6 }, { "PRESET", 0xC7 },
    { "SCREEN", 0xC8 }, { "KEY", 0xC9 }, { "LOCATE", 0xCA }, { "TO", 0xCC }, { "THEN", 0xCD }, { "TAB(", 0xCE },
    { "STEP", 0xCF }, { "USR", 0xD0 }, { "FN", 0xD1 }, { "SPC(", 0xD2 }, { "NOT", 0xD3 }, { "ERL", 0xD4 }, { "ERR", 0xD5 },
    { "STRING$", 0xD6 }, { "USING", 0xD7 }, { "INSTR", 0xD8 }, { "VARPTR", 0xDA }, { "CSRLIN", 0xDB }, { "POINT", 0xDC },
    { "OFF", 0xDD }, { "INKEY$", 0xDE }, { "AND", 0xEE }, { "OR", 0xEF }, { "XOR", 0xF0 }, { "EQV", 0xF1 }, { "IMP", 0xF2 },
    { "MOD", 0xF3 }, { "CVI", 0xFD81 }, { "CVS", 0xFD82 }, { "CVD", 0xFD83 }, { "MKI$", 0xFD84 }, { "MKS$", 0xFD85 },
    { "MKD$", 0xFD86 }, { "FILES", 0xFE81 }, { "FIELD", 0xFE82 }, { "SYSTEM", 0xFE83 }, { "NAME", 0xFE84 },
    { "LSET", 0xFE85 }, { "RSET", 0xFE86 }, { "KILL", 0xFE87 }, { "PUT", 0xFE88 }, { "GET", 0xFE89 }, { "RESET", 0xFE8A },
    { "COMMON", 0xFE8B }, { "CHAIN", 0xFE8C }, { "DATE$", 0xFE8D }, { "TIME$", 0xFE8E }, { "PAINT", 0xFE8F },
    { "COM", 0xFE90 }, { "CIRCLE", 0xFE91 }, { "DRAW", 0xFE92 }, { "PLAY", 0xFE93 }, { "TIMER", 0xFE94 },
    { "VIEW", 0xFE9C }, { "WINDOW", 0xFE9D }, { "PMAP", 0xFE9E }, { "PALETTE", 0xFE9F }, { "LEFT$", 0xFF81 },
    { "RIGHT$", 0xFF82 }, { "MID$", 0xFF83 }, { "SGN", 0xFF84 }, { "INT", 0xFF85 }, { "ABS", 0xFF86 }, { "SQR", 0xFF87 },
    { "RND", 0xFF88 }, { "SIN", 0xFF89 }, { "LOG", 0xFF8A }, { "EXP", 0xFF8B }, { "COS", 0xFF8C }, { "TAN", 0xFF8D },
    { "ATN", 0xFF8E }, { "FRE", 0xFF8F }, { "INP", 0xFF90 }, { "POS", 0xFF91 }, { "LEN", 0xFF92 }, { "STR$", 0xFF93 },
    { "VAL", 0xFF94 }, { "ASC", 0xFF95 }, { "CHR$", 0xFF96 }, { "PEEK", 0xFF97 }, { "SPACE$", 0xFF98 }, { "OCT$", 0xFF99 },
    { "HEX$", 0xFF9A }, { "LPOS", 0xFF9B }, { "CINT", 0xFF9C }, { "CSNG", 0xFF9D }, { "CDBL", 0xFF9E }, { "FIX", 0xFF9F },
    { "PEN", 0xFFA0 }, { "STICK", 0xFFA1 }, { "STRIG", 0xFFA2 }, { "EOF", 0xFFA3 }, { "LOC", 0xFFA4 }, { "LOF", 0xFFA5 },
};

const uint8_t *token_skip(const uint8_t *p)
{
    int c = *p, quoted = 0;
    if (!c) return p;
    if (c == '"') { for (p++; *p && *p != '"'; p++) {} return *p ? p + 1 : p; }
    if (c == T_REM || c == T_QUOTE) { while (*p) p++; return p; }
    if (c == T_DATA) { for (; *p && (quoted || *p != ':'); p++) if (*p == '"') quoted = !quoted; return p; }
    if (c >= K_OCT && c <= K_LINE) return p + 3;
    if (c == K_BYTE) return p + 2;
    if (c == K_INT) return p + 3;
    if (c == K_SINGLE) return p + 5;
    if (c == K_DOUBLE) return p + 9;
    return p + (c >= 0xFD ? 2 : 1);
}

int program_find(int number)
{
    int a = 0, b = line_count - 1;
    while (a <= b) {
        int m = (a + b) / 2;
        if (lines[m].number == number) return m;
        if (lines[m].number < number) a = m + 1; else b = m - 1;
    }
    return -1;
}

static void add(int number, const uint8_t *code)
{
    if (line_count == room) lines = realloc(lines, sizeof *lines * (size_t)(room = room * 2 + 256));
    lines[line_count].number = number;
    lines[line_count++].code = code;
}

/* One line of text, without its number, into tokens. Returns the end of the tokens. */
static uint8_t *tokenise(const uint8_t *s, uint8_t *o)
{
    int target = 0; /* the next numbers are line numbers (after GOTO, THEN...) */
    while (*s) {
        int c = *s;
        if (c == '"') { do *o++ = *s++; while (*s && *s != '"'); if (*s) *o++ = *s++; continue; }
        if (c == '\'') { *o++ = ':'; *o++ = T_REM; *o++ = T_QUOTE; for (s++; *s;) *o++ = *s++; break; }
        if (c == '?') { *o++ = T_PRINT; s++; target = 0; continue; }
        if (isdigit(c) || c == '.' || c == '&') {
            if (target && isdigit(c)) {
                int n = 0;
                while (isdigit(*s)) n = n * 10 + *s++ - '0';
                *o++ = K_LINE; *o++ = (uint8_t)n; *o++ = (uint8_t)(n >> 8);
                continue;
            }
            Val v;
            int used = number_parse(s, (int)strlen((const char *)s), &v), n = (int)v.n;
            if (c == '.' && !isdigit(s[1])) used = 0;
            if (!used) { *o++ = *s++; continue; }
            while (used > 1 && s[used - 1] == ' ') used--;
            s += used;
            if (c == '&') { *o++ = K_HEX; *o++ = (uint8_t)n; *o++ = (uint8_t)(n >> 8); }
            else if (v.type == INT && n < 10) *o++ = (uint8_t)(K_ZERO + n);
            else if (v.type == INT && n < 256) { *o++ = K_BYTE; *o++ = (uint8_t)n; }
            else if (v.type == INT) { *o++ = K_INT; *o++ = (uint8_t)n; *o++ = (uint8_t)(n >> 8); }
            else { *o++ = v.type == SNG ? K_SINGLE : K_DOUBLE; mbf_write(o, v.type, v.n); o += v.type; }
            continue;
        }
        if (isalpha(c)) {
            char name[48];
            int n = 0, token = 0, length = 0;
            while (s[n] && n < 47) { name[n] = (char)toupper(s[n]); n++; }
            name[n] = 0;
            for (size_t i = 0; i < sizeof words / sizeof *words; i++) {
                int k = (int)strlen(words[i].word), end = words[i].word[k - 1];
                if (k <= length || strncmp(name, words[i].word, (size_t)k)) continue;
                if (isalpha(end) && isalpha((uint8_t)name[k]) && words[i].token != T_FN) continue;
                if (isalpha(end) && (name[k] == '$' || name[k] == '%') && words[i].token != T_INPUT) continue;
                token = words[i].token;
                length = k;
            }
            if (token) {
                s += length;
                if (token == T_ELSE) *o++ = ':';
                if (token > 0xFF) *o++ = (uint8_t)(token >> 8);
                *o++ = (uint8_t)token;
                if (token == T_WHILE) *o++ = T_PLUS;
                if (token == T_REM) { while (*s) *o++ = *s++; break; }
                if (token == T_DATA) { int q = 0; for (; *s && (q || *s != ':'); s++) { if (*s == '"') q = !q; *o++ = *s; } }
                target = token == T_GOTO || token == T_GOSUB || token == T_THEN || token == T_ELSE || token == T_RUN ||
                         token == T_RESTORE || token == T_RESUME || token == T_RETURN;
            } else {
                while (isalnum(*s) || *s == '.') *o++ = (uint8_t)toupper(*s++);
                if (*s == '$' || *s == '%' || *s == '!' || *s == '#') *o++ = *s++;
                target = 0;
            }
            continue;
        }
        static const char signs[] = "><=+-*/^\\";
        static const uint8_t tokens[] = { T_GT, T_LT, T_EQ, T_PLUS, T_MINUS, T_MUL, T_DIV, T_POWER, T_INTDIV };
        const char *k = strchr(signs, c);
        if (k) *o++ = tokens[k - signs];
        else *o++ = (uint8_t)c;
        if (c != ' ' && c != ',') target = 0;
        s++;
    }
    *o++ = 0;
    return o;
}

int program_load(const wchar_t *path)
{
    FILE *f = _wfopen(path, L"rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);
    free(file);
    free(made);
    made = NULL;
    file = calloc(1, (size_t)size + 8);
    size = (long)fread(file, 1, (size_t)size, f);
    fclose(f);
    line_count = 0;
    if (file[0] == 0xFF) {
        const uint8_t *p = file + 1, *end = file + size;
        while (p + 4 < end && (p[0] | p[1])) {
            int number = p[2] | p[3] << 8;
            const uint8_t *q = p += 4;
            while (*q) q = token_skip(q);
            add(number, p);
            p = q + 1;
        }
        return 1;
    }
    uint8_t *o = made = malloc((size_t)size * 5 + 16), text[1024];
    for (long i = 0; i < size && file[i] != 26;) {
        int n = 0, number = 0;
        while (i < size && file[i] != '\r' && file[i] != '\n' && file[i] != 26) { if (n < 1023) text[n++] = file[i]; i++; }
        while (i < size && (file[i] == '\r' || file[i] == '\n')) i++;
        text[n] = 0;
        const uint8_t *s = text;
        while (*s == ' ') s++;
        if (!isdigit(*s)) continue;
        while (isdigit(*s)) number = number * 10 + *s++ - '0';
        if (*s == ' ') s++;
        if (!*s) continue;
        add(number, o);
        o = tokenise(s, o);
    }
    return 1;
}
