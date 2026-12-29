/* The interpreter: expressions, variables and statements. Everything the eleven games use, with the behaviour of
 * GWBASIC.EXE 2.0; statements that none of them needs raise "Advanced feature". */
#include "basic.h"
#include "interp.h"
#include "host.h"
#include "program.h"
#include "screen.h"

#include <ctype.h>
#include <math.h>
#include <setjmp.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char name[41]; uint8_t type; } Name;
typedef struct { Name name; Val v; } Var;
typedef struct { Name name; int dims, size[8], count; uint8_t *raw; Val *text; } Array;
typedef struct { uint8_t type; Val *v; uint8_t *raw; } Ref; /* where a value is kept */
typedef struct { Name name; int line; const uint8_t *p; } Function;
typedef enum { FRAME_FOR, FRAME_GOSUB, FRAME_WHILE } Kind;
typedef struct { Kind kind; int line, trap; const uint8_t *p; Val *v; double limit, step; } Frame;
typedef struct { int line; enum { TRAP_OFF, TRAP_ON, TRAP_STOP } state; int pending; uint8_t shift, scan; } Trap;

#define VARS 1500
#define ARRAYS 200
#define FRAMES 400
#define DS 0x1A00 /* the data segment of BASIC, as PEEK(&H510) tells it */

static Var *vars[VARS];
static Array arrays[ARRAYS];
static Function functions[32];
static Frame frames[FRAMES];
static Trap traps[21]; /* ON KEY(1) to ON KEY(20) */
static int var_count, array_count, function_count, frame_count, array_base;
static uint8_t default_type[26];

static const uint8_t *p, *statement; /* where we are; start of the statement, for RESUME */
static int line, statement_line;
static int data_line;
static const uint8_t *data_p;

static int error_line, error_active, error_code, error_at; /* ON ERROR GOTO, ERR, ERL */
static const uint8_t *resume_p;
static int resume_line;
static jmp_buf escape;
enum { JUMP_ERROR = 1, JUMP_END, JUMP_LEAVE };

static wchar_t folder[1024];
static int segment;
static double day_shift; /* TIME$="..." */
static char soft_key[10][16];
static struct { FILE *f; char mode; int col; } files[16];
static int out_file; /* file that PRINT writes to, 0 = screen */

void cost(double us) { host_cost(us); }

void fail(int code)
{
    error_code = code;
    longjmp(escape, JUMP_ERROR);
}

/* ---- keyboard ---- */

static int keys[15], key_count;
static const char *soft; /* rest of the text of a function key */

static void keys_flush(void) { key_count = 0; soft = ""; }

/* Takes the new key presses: trapped keys set their event, the others go to the 15 places of the BIOS buffer. */
static const int *arrow_keys; /* see basic_run */

static void keys_poll(void)
{
    int k;
    if (host_leaving()) longjmp(escape, JUMP_LEAVE);
    while ((k = host_key()) != -1) {
        static const uint8_t arrows[4] = { 72, 75, 77, 80 };
        int scan, trap = 0;
        for (int i = 0; arrow_keys && i < 4; i++)
            if (k == arrows[i] << 8 && arrow_keys[i]) { k = arrow_keys[i]; break; }
        scan = k >> 8;
        if (mem[0x417] & 0x40 && islower(k & 255)) k -= 32;
        if ((k & 255) == 0) {
            if (scan >= 59 && scan <= 68) trap = scan - 58;
            for (int i = 0; i < 4; i++) if (scan == arrows[i]) trap = 11 + i;
        }
        for (int i = 15; i <= 20; i++) if (traps[i].scan && traps[i].scan == scan) trap = i;
        if (trap && traps[trap].state != TRAP_OFF && traps[trap].line >= 0) { traps[trap].pending = 1; continue; }
        if (key_count < 15) keys[key_count++] = k;
    }
}

/* The next character, 0x100 + scan code for a key without character, -1 if none. */
static int key_next(void)
{
    if (*soft) return (uint8_t)*soft++;
    keys_poll();
    if (!key_count) return -1;
    int k = keys[0], scan = k >> 8;
    memmove(keys, keys + 1, sizeof keys[0] * (size_t)--key_count);
    if (k & 255) return k & 255;
    if (scan >= 59 && scan <= 68 && *soft_key[scan - 59]) { soft = soft_key[scan - 59]; return (uint8_t)*soft++; }
    return 0x100 + scan;
}

static int key_wait(void)
{
    int k;
    if (!scr.cursor_on) scr.cursor_since = 1;
    while ((k = key_next()) < 0) host_wait(0.01);
    scr.cursor_since = 0;
    return k;
}

/* ---- values and variables ---- */

static void copy(Val *to, const Val *from)
{
    if (to != from) memcpy(to, from, from->type == STR ? offsetof(Val, s) + from->len : offsetof(Val, s));
}

static void number(Val *v, int type, double n) { v->type = (uint8_t)type; v->n = n; }
static void text(Val *v, const char *s) { v->type = STR; v->len = (uint8_t)strlen(s); memcpy(v->s, s, v->len); }

static void convert(Val *v, int type)
{
    if (v->type == type) return;
    if (v->type == STR || type == STR) fail(E_TYPE);
    if (type == INT) v->n = to_int(v->n);
    else if (type == SNG) v->n = to_single(v->n);
    if (v->type == INT || type == INT) cost(480);
    v->type = (uint8_t)type;
}

static void blanks(void) { while (*p == ' ' || *p == '\t' || *p == '\n') p++; }
static int peek(void) { blanks(); return *p; }
static int accept(int token) { if (peek() != token) return 0; p++; return 1; }
static void expect(int token) { if (!accept(token)) fail(E_SYNTAX); }
static int ended(void) { int c = peek(); return c == 0 || c == ':' || c == T_ELSE; }
static int accept_word(const char *w)
{
    size_t n = strlen(w);
    blanks();
    if (strncmp((const char *)p, w, n)) return 0;
    p += n;
    return 1;
}
static int token2(void) { return *p >= 0xFD ? p[0] << 8 | p[1] : *p; }

static void read_name(Name *n)
{
    int k = 0;
    memset(n, 0, sizeof *n);
    if (!isalpha(peek())) fail(E_SYNTAX);
    while (isalnum(*p) || *p == '.') { if (k < 40) n->name[k++] = (char)toupper(*p); p++; }
    switch (*p) {
    case '%': n->type = INT; p++; break;
    case '$': n->type = STR; p++; break;
    case '!': n->type = SNG; p++; break;
    case '#': n->type = DBL; p++; break;
    default: n->type = default_type[n->name[0] - 'A'];
    }
}

static Val *find_var(const Name *n)
{
    int i = 0;
    while (i < var_count && memcmp(&vars[i]->name, n, sizeof *n)) i++;
    cost(230 + i * 36);
    if (i == var_count) {
        if (var_count == VARS) fail(E_MEMORY);
        vars[var_count++] = calloc(1, sizeof(Var));
        vars[i]->name = *n;
        vars[i]->v.type = n->type;
    }
    return &vars[i]->v;
}

static Array *find_array(const Name *n)
{
    for (int i = 0; i < array_count; i++) if (!memcmp(&arrays[i].name, n, sizeof *n)) return &arrays[i];
    return NULL;
}

static Array *make_array(const Name *n, int dims, const int *size)
{
    if (array_count == ARRAYS) fail(E_MEMORY);
    Array *a = &arrays[array_count];
    memset(a, 0, sizeof *a);
    a->name = *n;
    a->dims = dims;
    a->count = 1;
    for (int i = 0; i < dims; i++) {
        a->size[i] = size[i];
        a->count *= size[i];
        if (a->count > 65535) fail(E_MEMORY);
    }
    if (n->type == STR) {
        a->text = calloc((size_t)a->count, sizeof(Val));
        for (int i = 0; i < a->count; i++) a->text[i].type = STR;
    } else {
        if (a->count * n->type > 65535) fail(E_MEMORY);
        a->raw = calloc((size_t)a->count, n->type);
    }
    array_count++;
    return a;
}

static void expression(Val *v, int level);
static double real(void) { Val v; expression(&v, 0); if (v.type == STR) fail(E_TYPE); return v.n; }
static int integer(void) { return to_int(real()); }
static void string(Val *v) { expression(v, 0); if (v->type != STR) fail(E_TYPE); }
static int within(int n, int from, int to) { if (n < from || n > to) fail(E_CALL); return n; }

/* The subscripts of an array, after its name; the closing bracket included. */
static int subscripts(int *index)
{
    int n = 0;
    if (*p != '(' && *p != '[') fail(E_SYNTAX);
    p++;
    do {
        if (n == 8) fail(E_SUBSCRIPT);
        index[n] = integer();
        if (index[n++] < 0) fail(E_CALL);
        cost(700);
    } while (accept(','));
    if (!accept(')')) expect(']');
    return n;
}

static void element(const Name *n, Ref *r)
{
    int index[8], size[8], dims = subscripts(index), at = 0, step = 1;
    Array *a = find_array(n);
    if (!a) {
        for (int i = 0; i < dims; i++) size[i] = 11 - array_base;
        a = make_array(n, dims, size);
    }
    cost(400);
    if (dims != a->dims) fail(E_SUBSCRIPT);
    for (int i = 0; i < dims; i++) {
        index[i] -= array_base;
        if (index[i] < 0 || index[i] >= a->size[i]) fail(E_SUBSCRIPT);
        at += index[i] * step;
        step *= a->size[i];
    }
    r->type = n->type;
    r->v = a->text ? &a->text[at] : NULL;
    r->raw = a->raw ? a->raw + at * n->type : NULL;
}

static void variable(Ref *r)
{
    Name n;
    read_name(&n);
    if (*p == '(' || *p == '[') { element(&n, r); return; }
    r->type = n.type;
    r->v = find_var(&n);
    r->raw = NULL;
}

static void load(const Ref *r, Val *v)
{
    if (r->v) { copy(v, r->v); return; }
    v->type = r->type;
    if (r->type == INT) v->n = (int16_t)(r->raw[0] | r->raw[1] << 8);
    else mbf_read(r->raw, r->type, &v->n);
}

static void store(const Ref *r, Val *v)
{
    convert(v, r->type);
    if (v->type == STR) cost(20 + v->len * 10);
    if (r->v) copy(r->v, v);
    else if (r->type == INT) { int n = (int)v->n; r->raw[0] = (uint8_t)n; r->raw[1] = (uint8_t)(n >> 8); }
    else mbf_write(r->raw, r->type, v->n);
}

/* A variable named inside a DRAW or PLAY string. */
void variable_named(const uint8_t *s, int len, Val *v)
{
    uint8_t name[64];
    const uint8_t *keep = p;
    Ref r;
    if (len > 63) fail(E_CALL);
    memcpy(name, s, (size_t)len);
    name[len] = 0;
    p = name;
    variable(&r);
    load(&r, v);
    p = keep;
}

/* ---- expressions ---- */

static double seconds_today(void)
{
    double t = fmod(host_day() + host_time() + day_shift, 86400);
    return t < 0 ? t + 86400 : t;
}

/* Overflow and Division by zero stop the program only if it traps errors; else BASIC prints them and goes on. */
static double beyond(int code, double sign)
{
    if (error_line >= 0) fail(code);
    screen_text(code == E_ZERO ? "Division by zero" : "Overflow");
    screen_newline();
    return sign < 0 ? -1.7014118e38 : 1.7014118e38;
}

static double limited(double x, int type)
{
    if (fabs(x) > 1.70141183e38) return beyond(E_OVERFLOW, x);
    return type == DBL ? x : to_single(x);
}

static int compare(const Val *a, const Val *b)
{
    if (a->type == STR) {
        int n = a->len < b->len ? a->len : b->len, c = memcmp(a->s, b->s, (size_t)n);
        cost(400 + n * 15);
        return c ? c : a->len - b->len;
    }
    cost(560);
    return a->n < b->n ? -1 : a->n > b->n;
}

enum { LT = 1, EQ = 2, GT = 4 };
static int relation(void) /* < = > and their combinations, with blanks between */
{
    int r = 0;
    for (;;) {
        int c = peek();
        if (c == T_LT) r |= LT; else if (c == T_EQ) r |= EQ; else if (c == T_GT) r |= GT; else return r;
        p++;
    }
}

static int priority(int token)
{
    switch (token) {
    case T_POWER: return 12;
    case T_MUL: case T_DIV: return 10;
    case T_INTDIV: return 9;
    case T_MOD: return 8;
    case T_PLUS: case T_MINUS: return 7;
    case T_GT: case T_EQ: case T_LT: return 6;
    case T_AND: return 4;
    case T_OR: return 3;
    case T_XOR: return 2;
    case T_EQV: return 1;
    case T_IMP: return 0;
    }
    return -1;
}

static void operate(Val *a, int op, Val *b)
{
    int type = a->type == DBL || b->type == DBL ? DBL : a->type == INT && b->type == INT ? INT : SNG, x, y;
    if (op == T_PLUS && a->type == STR && b->type == STR) {
        if (a->len + b->len > 255) fail(E_LONG);
        memcpy(a->s + a->len, b->s, b->len);
        a->len = (uint8_t)(a->len + b->len);
        cost(950);
        return;
    }
    if (a->type == STR || b->type == STR) fail(E_TYPE);
    if ((a->type == INT) != (b->type == INT) && op != T_POWER) cost(480);
    switch (op) {
    case T_PLUS: case T_MINUS: case T_MUL: {
        double n = op == T_PLUS ? a->n + b->n : op == T_MINUS ? a->n - b->n : a->n * b->n;
        if (type == INT && (n < -32768 || n > 32767)) type = SNG;
        number(a, type, limited(n, type));
        cost(type == INT ? 790 : type == DBL ? (op == T_MUL ? 2600 : 1450) : op == T_MUL ? 1130 : 860);
        return;
    }
    case T_DIV:
        if (type == INT) type = SNG;
        number(a, type, b->n == 0 ? beyond(E_ZERO, a->n) : limited(a->n / b->n, type));
        cost(type == DBL ? 6000 : 1100);
        return;
    case T_POWER:
        if (a->n == 0 && b->n < 0) number(a, SNG, beyond(E_ZERO, 1));
        else if (a->n < 0 && b->n != floor(b->n)) fail(E_CALL);
        else number(a, SNG, limited(pow(a->n, b->n), SNG));
        cost(3800);
        return;
    }
    x = to_int(a->n);
    y = to_int(b->n);
    cost(770);
    switch (op) {
    case T_INTDIV: case T_MOD:
        if (!y) { number(a, INT, beyond(E_ZERO, x) > 0 ? 32767 : -32768); return; }
        x = op == T_MOD ? x % y : x / y;
        break;
    case T_AND: x &= y; break;
    case T_OR: x |= y; break;
    case T_XOR: x ^= y; break;
    case T_EQV: x = ~(x ^ y); break;
    case T_IMP: x = ~x | y; break;
    }
    number(a, INT, x);
}

static void bracket(Val *v) { expect('('); expression(v, 0); expect(')'); }
static double bracket_number(void) { Val v; bracket(&v); if (v.type == STR) fail(E_TYPE); return v.n; }
static void bracket_string(Val *v) { bracket(v); if (v->type != STR) fail(E_TYPE); }

static int memory_read(int offset)
{
    int a = segment * 16 + (offset & 0xFFFF), ticks;
    switch (a) {
    case 0x46C: case 0x46D: case 0x46E:
        ticks = (int)(seconds_today() * 18.2065);
        return ticks >> ((a - 0x46C) * 8) & 255;
    }
    return mem[a];
}

static int address(void)
{
    double n = floor(real() + 0.5);
    if (n < -32768 || n > 65535) fail(E_OVERFLOW);
    return (int)n & 0xFFFF;
}

static void call_function(Val *v) /* FN name(arguments) */
{
    Name n, parameter[8];
    Val value[8], kept[8], *where[8];
    int count = 0, args = 0;
    read_name(&n);
    Function *f = functions;
    while (f < functions + function_count && memcmp(&f->name, &n, sizeof n)) f++;
    if (f == functions + function_count) fail(E_FUNCTION);
    if (accept('(')) {
        do { if (args == 8) fail(E_SYNTAX); expression(&value[args++], 0); } while (accept(','));
        expect(')');
    }
    const uint8_t *back = p;
    p = f->p;
    if (accept('(')) {
        do {
            if (count >= args) fail(E_SYNTAX);
            read_name(&parameter[count]);
            where[count] = find_var(&parameter[count]);
            convert(&value[count], parameter[count].type);
            count++;
        } while (accept(','));
        expect(')');
    }
    for (int i = 0; i < count; i++) { copy(&kept[i], where[i]); copy(where[i], &value[i]); }
    expect(T_EQ);
    expression(v, 0);
    convert(v, n.type);
    for (int i = 0; i < count; i++) copy(where[i], &kept[i]);
    p = back;
    cost(1200);
}

static int file_number(void)
{
    accept('#');
    int n = integer();
    if (n < 1 || n > 15 || !files[n].f) fail(E_BADFILE);
    return n;
}

static int at_end(FILE *f)
{
    int c = fgetc(f);
    if (c == EOF || c == 26) return 1;
    ungetc(c, f);
    return 0;
}

static void part(Val *v, int from, int count) /* from 0 */
{
    if (from > v->len) from = v->len;
    if (count > v->len - from) count = v->len - from;
    memmove(v->s, v->s + from, (size_t)count);
    v->len = (uint8_t)count;
}

static void function(Val *v, int f)
{
    Val a;
    char t[64];
    int n;
    double x;
    p += 2;
    switch (f) {
    case X_TIME:
        n = (int)seconds_today();
        snprintf(t, sizeof t, "%02d:%02d:%02d", n / 3600, n / 60 % 60, n % 60);
        text(v, t);
        cost(1050);
        return;
    case X_DATE: text(v, host_date()); return;
    case X_TIMER: number(v, SNG, to_single(floor(floor(seconds_today() * 18.2065) / 18.2065 * 100 + 0.5) / 100)); cost(900); return;
    case F_LEFT: case F_RIGHT: case F_MID:
        expect('(');
        string(v);
        expect(',');
        n = integer();
        if (f == F_MID) {
            int count = 255;
            within(n, 1, 255);
            if (accept(',')) count = within(integer(), 0, 255);
            part(v, n - 1, count);
        } else {
            within(n, 0, 255);
            if (f == F_LEFT) part(v, 0, n);
            else part(v, n > v->len ? 0 : v->len - n, n);
        }
        expect(')');
        cost(1300);
        return;
    case F_RND:
        x = 1;
        if (peek() == '(') x = bracket_number();
        number(v, SNG, rnd_next(x));
        cost(150);
        return;
    case F_SGN: x = bracket_number(); number(v, INT, x > 0 ? 1 : x < 0 ? -1 : 0); cost(450); return;
    case F_INT: case F_ABS: case F_FIX:
        bracket(v);
        if (v->type == STR) fail(E_TYPE);
        v->n = f == F_INT ? floor(v->n) : f == F_ABS ? fabs(v->n) : v->n < 0 ? ceil(v->n) : floor(v->n);
        if (v->n > 32767 && v->type == INT) v->type = SNG;
        cost(f == F_ABS ? 500 : v->type == INT ? 230 : 1200);
        return;
    case F_SQR: x = bracket_number(); if (x < 0) fail(E_CALL); number(v, SNG, to_single(sqrt(x))); cost(2950); return;
    case F_SIN: number(v, SNG, to_single(sin(bracket_number()))); cost(18500); return;
    case F_COS: number(v, SNG, to_single(cos(bracket_number()))); cost(17800); return;
    case F_TAN: number(v, SNG, limited(tan(bracket_number()), SNG)); cost(36000); return;
    case F_ATN: number(v, SNG, to_single(atan(bracket_number()))); cost(16000); return;
    case F_LOG: x = bracket_number(); if (x <= 0) fail(E_CALL); number(v, SNG, to_single(log(x))); cost(13000); return;
    case F_EXP: number(v, SNG, limited(exp(bracket_number()), SNG)); cost(15000); return;
    case F_FRE: bracket(&a); number(v, SNG, 54000); cost(a.type == STR ? 30000 : 500); return;
    case F_INP: bracket_number(); number(v, INT, 0); return;
    case F_POS: bracket(&a); number(v, INT, screen_pos()); cost(700); return;
    case F_LPOS: bracket(&a); number(v, INT, 1); return;
    case F_LEN: bracket_string(&a); number(v, INT, a.len); cost(450); return;
    case F_ASC: bracket_string(&a); if (!a.len) fail(E_CALL); number(v, INT, a.s[0]); cost(450); return;
    case F_STR: bracket(&a); if (a.type == STR) fail(E_TYPE); number_text(&a, t); text(v, t); cost(4800); return;
    case F_VAL: bracket_string(&a); number_parse(a.s, a.len, v); cost(3900 + a.len * 150); return;
    case F_CHR: n = within(to_int(bracket_number()), 0, 255); v->type = STR; v->len = 1; v->s[0] = (uint8_t)n; cost(780); return;
    case F_SPACE: n = within(to_int(bracket_number()), 0, 255); v->type = STR; v->len = (uint8_t)n; memset(v->s, ' ', (size_t)n); cost(800); return;
    case F_HEX: case F_OCT:
        x = floor(bracket_number() + 0.5);
        if (x < -32768 || x > 65535) fail(E_OVERFLOW);
        snprintf(t, sizeof t, f == F_HEX ? "%X" : "%o", (int)x & 0xFFFF);
        text(v, t);
        return;
    case F_PEEK: expect('('); n = address(); expect(')'); number(v, INT, memory_read(n)); cost(950); return;
    case F_CINT: number(v, INT, to_int(bracket_number())); cost(400); return;
    case F_CSNG: number(v, SNG, to_single(bracket_number())); cost(400); return;
    case F_CDBL: number(v, DBL, bracket_number()); cost(400); return;
    case F_STICK: case F_STRIG: case F_PEN: bracket_number(); number(v, INT, 0); cost(1000); return; /* no joystick */
    case F_EOF: expect('('); n = file_number(); expect(')'); number(v, INT, at_end(files[n].f) ? -1 : 0); return;
    case F_LOF:
        expect('('); n = file_number(); expect(')');
        { long at = ftell(files[n].f); fseek(files[n].f, 0, SEEK_END); number(v, SNG, ftell(files[n].f)); fseek(files[n].f, at, SEEK_SET); }
        return;
    }
    fail(E_ADVANCED);
}

static void primary(Val *v)
{
    Val a, b;
    Ref r;
    int c = peek(), n;
    switch (c) {
    case '"':
        n = 0;
        for (p++; *p && *p != '"'; p++) if (n < 255) v->s[n++] = *p;
        if (*p) p++;
        v->type = STR;
        v->len = (uint8_t)n;
        cost(250);
        return;
    case '(': bracket(v); cost(150); return;
    case T_MINUS:
        p++;
        expression(v, 11);
        if (v->type == STR) fail(E_TYPE);
        number(v, v->type == INT && v->n == -32768 ? SNG : v->type, v->n == 0 ? 0 : -v->n);
        cost(250);
        return;
    case T_PLUS: p++; expression(v, 11); return;
    case T_NOT: p++; expression(v, 5); number(v, INT, ~(v->type == STR ? (fail(E_TYPE), 0) : to_int(v->n))); cost(300); return;
    case K_OCT: case K_HEX: case K_INT: number(v, INT, (int16_t)(p[1] | p[2] << 8)); p += 3; cost(150); return;
    case K_LINE: number(v, SNG, p[1] | p[2] << 8); if (v->n < 32768) v->type = INT; p += 3; return;
    case K_BYTE: number(v, INT, p[1]); p += 2; cost(150); return;
    case K_SINGLE: v->type = SNG; mbf_read(p + 1, 4, &v->n); p += 5; cost(230); return;
    case K_DOUBLE: v->type = DBL; mbf_read(p + 1, 8, &v->n); p += 9; cost(300); return;
    case T_FN: p++; call_function(v); return;
    case T_ERL: p++; number(v, error_at > 32767 ? SNG : INT, error_at); cost(200); return;
    case T_ERR: p++; number(v, INT, error_code); cost(200); return;
    case T_CSRLIN: p++; number(v, INT, screen_line()); cost(500); return;
    case T_INKEY:
        p++;
        n = key_next();
        v->type = STR;
        v->len = (uint8_t)(n < 0 ? 0 : n < 0x100 ? 1 : 2);
        v->s[0] = (uint8_t)(n < 0x100 ? n : 0);
        v->s[1] = (uint8_t)n;
        cost(1150);
        return;
    case T_STRING:
        p++;
        expect('('); n = within(integer(), 0, 255); expect(','); expression(&a, 0); expect(')');
        if (a.type == STR && !a.len) fail(E_CALL);
        v->type = STR;
        v->len = (uint8_t)n;
        memset(v->s, a.type == STR ? a.s[0] : within(to_int(a.n), 0, 255), (size_t)n);
        cost(900 + n * 6);
        return;
    case T_INSTR: {
        int from = 1, at = 0;
        p++;
        expect('(');
        expression(&a, 0);
        if (a.type != STR) { from = within(to_int(a.n), 1, 255); expect(','); string(&a); }
        expect(','); string(&b); expect(')');
        if (from <= a.len) {
            if (!b.len) at = from;
            for (int i = from; !at && i + b.len - 1 <= a.len; i++) if (!memcmp(a.s + i - 1, b.s, b.len)) at = i;
        }
        number(v, INT, at);
        cost(1200 + a.len * 40);
        return;
    }
    case T_POINT: {
        p++;
        expect('('); int x = integer(); expect(','); int y = integer(); expect(')');
        if (!scr.mode) fail(E_CALL);
        number(v, INT, x < 0 || y < 0 || x >= gfx_width() || y >= 200 ? -1 : gfx_get(x, y));
        cost(2300);
        return;
    }
    case T_SCREEN: {
        int attribute = 0;
        p++;
        expect('('); int row = within(integer(), 1, 25); expect(','); int col = within(integer(), 1, scr.cols);
        if (accept(',')) attribute = integer();
        expect(')');
        number(v, INT, screen_char(row, col, attribute));
        cost(1100);
        return;
    }
    case T_INPUT: /* INPUT$(n[,#file]) */
        p++;
        if (*p != '$') fail(E_SYNTAX);
        p++;
        expect('('); n = within(integer(), 1, 255);
        c = 0;
        if (accept(',')) c = file_number();
        expect(')');
        v->type = STR;
        for (int i = 0; i < n; i++) {
            int k = c ? fgetc(files[c].f) : key_wait();
            if (c && k == EOF) fail(E_PASTEND);
            v->s[i] = (uint8_t)(k < 0x100 ? k : 0);
        }
        v->len = (uint8_t)n;
        return;
    }
    if (c >= K_ZERO && c <= K_TEN) { p++; number(v, INT, c - K_ZERO); cost(140); return; }
    if (isalpha(c)) { variable(&r); load(&r, v); if (r.type == STR) cost(80); return; }
    if (isdigit(c) || c == '.' || c == '&') { p += number_parse(p, (int)strlen((const char *)p), v); return; }
    if (c >= 0xFD) { function(v, token2()); return; }
    fail(E_SYNTAX);
}

static void expression(Val *v, int level)
{
    Val b;
    primary(v);
    for (;;) {
        int op = peek(), q = priority(op);
        if (q < level) return;
        if (q == 6) {
            int r = relation();
            expression(&b, 7);
            if ((v->type == STR) != (b.type == STR)) fail(E_TYPE);
            if ((v->type == INT) != (b.type == INT)) cost(480);
            int c = compare(v, &b);
            number(v, INT, r & (c < 0 ? LT : c ? GT : EQ) ? -1 : 0);
            continue;
        }
        p++;
        expression(&b, q + 1);
        operate(v, op, &b);
    }
}

/* ---- flow ---- */

static void go(int number_wanted)
{
    int n = program_find(number_wanted);
    if (n < 0) fail(E_LINE);
    line = n;
    p = lines[n].code;
    cost(150);
}

static int line_number(void)
{
    if (peek() != K_LINE && *p != K_POINTER) fail(E_SYNTAX);
    int n = p[1] | p[2] << 8;
    p += 3;
    return n;
}

static Frame *push(Kind kind)
{
    if (frame_count == FRAMES) fail(E_MEMORY);
    Frame *f = &frames[frame_count++];
    memset(f, 0, sizeof *f);
    f->kind = kind;
    f->line = line;
    f->p = p;
    return f;
}

static void gosub(int target)
{
    push(FRAME_GOSUB);
    go(target);
}

/* Looks for the end of a loop that is not run, from here on; returns with p after NEXT or WEND. */
static void skip_loop(int open, int close, int missing)
{
    int depth = 0, from = line, first = 1; /* first: at the start of a statement */
    for (;;) {
        int c = *p;
        if (!c) {
            if (++line >= line_count) { line = from; fail(missing); }
            p = lines[line].code;
            first = 1;
            continue;
        }
        if (first && c == open) depth++;
        if (first && c == close) {
            p++;
            if (!depth) return;
            depth--;
            if (close == T_NEXT) /* NEXT I,J closes more than one */
                for (;;) {
                    while (!ended() && *p != ',') p = token_skip(p);
                    if (*p != ',') break;
                    p++;
                    if (!depth) { return; }
                    depth--;
                }
            first = 0;
            continue;
        }
        p = token_skip(p);
        if (c != ' ') first = c == ':' || c == T_THEN || c == T_ELSE;
    }
}

static int finished(const Frame *f)
{
    return f->step >= 0 ? f->v->n > f->limit : f->v->n < f->limit;
}

static void next_statement(void);

static void for_statement(void)
{
    Name n;
    Val v;
    Ref r;
    read_name(&n);
    if (n.type == STR || *p == '(') fail(n.type == STR ? E_TYPE : E_SYNTAX);
    r.type = n.type;
    r.v = find_var(&n);
    r.raw = NULL;
    expect(T_EQ);
    expression(&v, 0);
    Val start;
    copy(&start, &v);
    expect(T_TO);
    expression(&v, 0);
    convert(&v, n.type);
    double limit = v.n, step = 1;
    if (accept(T_STEP)) { expression(&v, 0); convert(&v, n.type); step = v.n; }
    store(&r, &start);
    if (!ended()) fail(E_SYNTAX);
    for (int i = frame_count - 1; i >= 0 && frames[i].kind != FRAME_GOSUB; i--)
        if (frames[i].kind == FRAME_FOR && frames[i].v == r.v) { frame_count = i; break; }
    Frame *f = push(FRAME_FOR);
    f->v = r.v;
    f->limit = limit;
    f->step = step;
    cost(1500);
    if (finished(f)) {
        frame_count--;
        skip_loop(T_FOR, T_NEXT, E_FORNEXT);
        if (!ended() && *p != ',') { Ref skipped; variable(&skipped); }
        if (accept(',')) next_statement();
    }
}

static void next_statement(void)
{
    do {
        Val *v = NULL;
        if (!ended()) { Name n; read_name(&n); v = find_var(&n); }
        int i = frame_count - 1;
        while (i >= 0 && frames[i].kind != FRAME_GOSUB && (frames[i].kind != FRAME_FOR || (v && frames[i].v != v))) i--;
        if (i < 0 || frames[i].kind != FRAME_FOR) fail(E_NEXT);
        frame_count = i + 1;
        Frame *f = &frames[i];
        double x = f->v->n + f->step;
        f->v->n = f->v->type == INT ? to_int(x) : f->v->type == SNG ? to_single(x) : x;
        cost(v ? 380 : 550);
        if (!finished(f)) { p = f->p; line = f->line; return; }
        frame_count = i;
    } while (accept(','));
}

static void skip_else(void) /* IF false: to the statement after the matching ELSE, or to the end of the line */
{
    int depth = 0;
    while (*p) {
        int c = *p;
        p = token_skip(p);
        if (c == T_IF) depth++;
        else if (c == T_ELSE && !depth--) {
            if (peek() == K_LINE) go(line_number());
            return;
        }
    }
}

static void if_statement(void)
{
    Val v;
    expression(&v, 0);
    if (v.type == STR) fail(E_TYPE);
    accept(',');
    cost(900);
    int jump = accept(T_GOTO);
    if (!jump) expect(T_THEN);
    if (v.n == 0) { skip_else(); return; }
    if (peek() == K_LINE || jump) go(line_number());
}

static void on_statement(void)
{
    if (accept(T_ERROR)) {
        expect(T_GOTO);
        int n = line_number();
        if (n && program_find(n) < 0) fail(E_LINE);
        error_line = n ? n : -1;
        if (!n && error_active) { error_active = 0; line = resume_line; fail(error_code); }
        return;
    }
    if (accept(T_KEY)) {
        expect('('); int k = within(integer(), 1, 20); expect(')'); expect(T_GOSUB);
        int n = line_number();
        traps[k].line = n ? n : -1;
        return;
    }
    int n = within(integer(), 0, 255), sub = accept(T_GOSUB), target = -1;
    if (!sub) expect(T_GOTO);
    for (int i = 1;; i++) {
        int l = line_number();
        if (i == n) target = l;
        if (!accept(',')) break;
    }
    cost(500);
    if (target >= 0) { if (sub) gosub(target); else go(target); }
}

static void resume_statement(void)
{
    if (!error_active) fail(E_RESUME);
    int next = accept(T_NEXT), n = 0;
    if (!next && peek() == K_LINE) n = line_number();
    else if (!next && *p == K_ZERO) p++;
    error_active = 0;
    if (n) { go(n); return; }
    line = resume_line;
    p = resume_p;
    if (next) while (*p && *p != ':') p = token_skip(p);
}

static void return_statement(void)
{
    int target = ended() ? -1 : line_number();
    while (frame_count && frames[frame_count - 1].kind != FRAME_GOSUB) frame_count--;
    if (!frame_count) fail(E_RETURN);
    Frame f = frames[--frame_count];
    if (f.trap && traps[f.trap].state == TRAP_STOP) traps[f.trap].state = TRAP_ON;
    p = f.p;
    line = f.line;
    cost(200);
    if (target >= 0) go(target);
}

/* Between statements: the player leaves, a trapped key calls its subroutine. */
static void events(void)
{
    keys_poll();
    if (error_active) return;
    for (int i = 1; i <= 20; i++)
        if (traps[i].pending && traps[i].state == TRAP_ON) {
            traps[i].pending = 0;
            traps[i].state = TRAP_STOP;
            push(FRAME_GOSUB)->trap = i;
            go(traps[i].line);
            return;
        }
}

/* ---- output ---- */

static int out_width(void) { return out_file ? 255 : scr.cols; }
static int out_pos(void) { return out_file ? files[out_file].col : screen_pos(); }

static void beep(void) { music_sound(800, 4.5); }

static void out_char(int c)
{
    if (out_file) {
        fputc(c, files[out_file].f);
        files[out_file].col = c == 13 ? 1 : files[out_file].col + 1;
        return;
    }
    if (c == 7) beep();
    else screen_put(c);
    cost(1200);
}

static void out_newline(void)
{
    if (out_file) { fputs("\r\n", files[out_file].f); files[out_file].col = 1; return; }
    cost((screen_line() == 24 && scr.row == 24 ? scr.mode ? 4900 : 3150 : 300) + 700);
    screen_newline();
}

/* What does not fit in the rest of the line starts on a new one. */
static void out_text(const uint8_t *s, int len)
{
    if (out_pos() > 1 && out_pos() - 1 + len > out_width()) out_newline();
    for (int i = 0; i < len; i++) out_char(s[i]);
}

static void out_value(const Val *v)
{
    char t[40];
    if (v->type == STR) { out_text(v->s, v->len); return; }
    int n = number_text(v, t);
    cost(4350);
    out_text((const uint8_t *)t, n);
    out_char(' ');
}

static int using_length(const uint8_t *f, int len) /* the field at f, 0 if it is plain text */
{
    int used = 0;
    if (!len) return 0;
    if (*f == '!' || *f == '&') return 1;
    if (*f == '\\') { for (int i = 1; i < len; i++) if (f[i] == '\\') return i + 1; else if (f[i] != ' ') return 0; return 0; }
    using_number(f, len, NULL, NULL, &used);
    return used;
}

static void print_using(void)
{
    Val f, v;
    char t[128];
    int at = 0, found = 0, more = 1;
    string(&f);
    if (!accept(';')) expect(',');
    if (!f.len) fail(E_CALL);
    while (!ended()) {
        expression(&v, 0);
        for (;;) { /* plain text up to the field of this value */
            if (at >= f.len) { if (!found) fail(E_CALL); at = found = 0; }
            if (using_length(f.s + at, f.len - at)) break;
            if (f.s[at] == '_' && at + 1 < f.len) at++;
            out_char(f.s[at++]);
        }
        int n = using_length(f.s + at, f.len - at), c = f.s[at];
        found = 1;
        if (c == '!' || c == '&' || c == '\\') {
            if (v.type != STR) fail(E_TYPE);
            for (int i = 0; i < (c == '&' ? v.len : n); i++) out_char(i < v.len ? v.s[i] : ' ');
        } else {
            int used;
            if (v.type == STR) fail(E_TYPE);
            int k = using_number(f.s + at, f.len - at, &v, t, &used);
            cost(9600);
            for (int i = 0; i < k; i++) out_char((uint8_t)t[i]);
        }
        at += n;
        more = accept(';') || accept(',');
        if (!more) break;
    }
    while (at < f.len && !using_length(f.s + at, f.len - at)) {
        if (f.s[at] == '_' && at + 1 < f.len) at++;
        out_char(f.s[at++]);
    }
    if (!more) out_newline();
}

static void print_statement(void)
{
    Val v;
    int newline = 1;
    out_file = 0;
    if (accept('#')) {
        out_file = file_number();
        if (files[out_file].mode == 'I') fail(E_MODE);
        accept(',');
    }
    cost(850);
    if (accept(T_USING)) { print_using(); return; }
    while (!ended()) {
        int c = *p;
        newline = 1;
        if (c == ';') { p++; newline = 0; continue; }
        if (c == ',') {
            int zones = out_width() / 14;
            p++;
            newline = 0;
            if (!out_file && out_pos() >= (zones - 1) * 14 + 1) out_newline();
            else do out_char(' '); while ((out_pos() - 1) % 14);
            continue;
        }
        if (c == T_TAB || c == T_SPC) {
            p++;
            int n = integer();
            expect(')');
            newline = 0;
            if (n < 0) n = 0;
            if (n > out_width()) n %= out_width();
            if (c == T_TAB) {
                if (n < 1) n = 1;
                if (n < out_pos()) out_newline();
                n -= out_pos();
            }
            while (n-- > 0) out_char(' ');
            continue;
        }
        expression(&v, 0);
        out_value(&v);
    }
    if (newline) out_newline();
}

static void write_statement(void)
{
    Val v;
    char t[40];
    out_file = 0;
    if (accept('#')) { out_file = file_number(); accept(','); }
    while (!ended()) {
        expression(&v, 0);
        if (v.type == STR) { out_char('"'); out_text(v.s, v.len); out_char('"'); }
        else { int n = number_text(&v, t); out_text((uint8_t *)t + (t[0] == ' '), n - (t[0] == ' ')); }
        if (!accept(',') && !accept(';')) break;
        out_char(',');
    }
    out_newline();
}

/* ---- input ---- */

static void cursor_block(void) /* the cursor of the graphics modes: an inverted cell */
{
    if (!scr.mode) return;
    int row = screen_line(), col = screen_pos();
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
            int a = (col - 1) * 8 + x, b = (row - 1) * 8 + y;
            gfx_set(a, b, ~gfx_get(a, b));
        }
}

/* A line typed by the player; the text stays on the screen as with the editor of BASIC. */
static int type_line(uint8_t *s)
{
    int n = 0, k;
    int start = scr.cursor_start;
    for (;;) {
        cursor_block();
        k = key_wait();
        cursor_block();
        if (k == 13) break;
        if ((k == 8 || k == 0x14B) && n) { n--; screen_put(29); screen_put(' '); screen_put(29); }
        else if (k == 27) for (; n; n--) { screen_put(29); screen_put(' '); screen_put(29); }
        else if (k == 7) beep();
        else if (k >= 32 && k < 256 && n < 255) { s[n++] = (uint8_t)k; screen_put(k); }
    }
    scr.cursor_start = start;
    return n;
}

static int file_item(int file, uint8_t *s, int is_text) /* one value of INPUT# */
{
    FILE *f = files[file].f;
    int c, n = 0;
    if (at_end(f)) fail(E_PASTEND);
    while ((c = fgetc(f)) == ' ' || c == '\r' || c == '\n') {}
    int quoted = is_text && c == '"';
    if (quoted) c = fgetc(f);
    while (c != EOF && c != 26) {
        if (quoted ? c == '"' : c == ',' || c == '\r' || (!is_text && c == ' ')) break;
        if (n < 255) s[n++] = (uint8_t)c;
        c = fgetc(f);
    }
    if (quoted) c = fgetc(f);
    while (c == ' ') c = fgetc(f);
    if (c == '\r') { if ((c = fgetc(f)) != '\n') ungetc(c, f); }
    else if (c != ',' && c != EOF) ungetc(c, f);
    return n;
}

static void input_statement(void)
{
    Val v;
    Ref r;
    if (accept('#')) {
        int f = file_number();
        while (accept(',')) {
            variable(&r);
            v.len = (uint8_t)file_item(f, v.s, r.type == STR);
            v.type = STR;
            if (r.type != STR) number_parse(v.s, v.len, &v);
            store(&r, &v);
        }
        return;
    }
    int stay = accept(';'), question = 1;
    Val prompt;
    prompt.len = 0;
    if (peek() == '"') { primary(&prompt); if (accept(',')) question = 0; else expect(';'); }
    const uint8_t *list = p;
    uint8_t s[256];
    out_file = 0;
    for (;;) {
        out_text(prompt.s, prompt.len);
        if (question) screen_text("? ");
        int n = type_line(s), at = 0, good = 1;
        if (!stay) screen_newline();
        for (int pass = 0; pass < 2 && good; pass++) { /* first check everything, then assign */
            p = list;
            at = 0;
            for (;;) {
                int from, len;
                variable(&r);
                while (at < n && s[at] == ' ') at++;
                if (r.type == STR && at < n && s[at] == '"') {
                    from = ++at;
                    while (at < n && s[at] != '"') at++;
                    len = at - from;
                    if (at < n) at++;
                    while (at < n && s[at] == ' ') at++;
                } else {
                    from = at;
                    while (at < n && s[at] != ',') at++;
                    len = at - from;
                    while (len && s[from + len - 1] == ' ') len--;
                }
                if (r.type == STR) { v.type = STR; v.len = (uint8_t)len; memcpy(v.s, s + from, (size_t)len); }
                else if (number_parse(s + from, len, &v) < len) good = 0;
                if (pass) store(&r, &v);
                int another = accept(',');
                if (another != (at < n)) good = 0;
                if (!another || !good) break;
                at++;
            }
        }
        if (good) return;
        screen_text("?Redo from start");
        screen_newline();
    }
}

static void line_input(void)
{
    Val v;
    Ref r;
    int n = 0;
    if (accept('#')) {
        int f = file_number(), c;
        expect(',');
        variable(&r);
        if (at_end(files[f].f)) fail(E_PASTEND);
        while ((c = fgetc(files[f].f)) != EOF && c != 26 && c != '\r') if (n < 255) v.s[n++] = (uint8_t)c;
        if (c == '\r' && (c = fgetc(files[f].f)) != '\n') ungetc(c, files[f].f);
    } else {
        int stay = accept(';');
        if (peek() == '"') { primary(&v); out_file = 0; out_text(v.s, v.len); if (!accept(';')) expect(','); }
        variable(&r);
        n = type_line(v.s);
        if (!stay) screen_newline();
    }
    v.type = STR;
    v.len = (uint8_t)n;
    store(&r, &v);
}

static void read_statement(void)
{
    do {
        Ref r;
        Val v;
        variable(&r);
        for (;;) { /* data_p: after DATA or a comma, or anywhere before the next DATA */
            if (*data_p == ',' ) { data_p++; break; }
            while (*data_p && *data_p != T_DATA) data_p = token_skip(data_p);
            if (*data_p) { data_p++; break; }
            if (data_line + 1 >= line_count) fail(E_DATA);
            data_p = lines[++data_line].code;
        }
        while (*data_p == ' ') data_p++;
        int n = 0;
        if (*data_p == '"') {
            for (data_p++; *data_p && *data_p != '"'; data_p++) if (n < 255) v.s[n++] = *data_p;
            if (*data_p) data_p++;
            while (*data_p == ' ') data_p++;
        } else {
            while (*data_p && *data_p != ',' && *data_p != ':') { if (n < 255) v.s[n++] = *data_p; data_p++; }
            while (n && v.s[n - 1] == ' ') n--;
        }
        v.type = STR;
        v.len = (uint8_t)n;
        if (r.type != STR && number_parse(v.s, n, &v) < n) { line = data_line; fail(E_SYNTAX); }
        cost(r.type == STR ? 900 : 2500);
        store(&r, &v);
    } while (accept(','));
}

/* ---- the other statements ---- */

static void files_close(int n)
{
    if (files[n].f) fclose(files[n].f);
    files[n].f = NULL;
}

static void clear(void)
{
    for (int i = 0; i < var_count; i++) free(vars[i]);
    for (int i = 0; i < array_count; i++) { free(arrays[i].raw); free(arrays[i].text); }
    for (int i = 1; i < 16; i++) files_close(i);
    var_count = array_count = function_count = frame_count = array_base = 0;
    memset(default_type, SNG, sizeof default_type);
    for (int i = 0; i <= 20; i++) { traps[i].state = TRAP_OFF; traps[i].line = -1; traps[i].pending = 0; }
    error_line = -1;
    error_active = 0;
    data_line = 0;
    data_p = lines[0].code;
    segment = DS;
    rnd_reset();
}

static void file_path(const Val *name, wchar_t *path) /* only plain names, in the folder of the game */
{
    int n = (int)wcslen(folder);
    wcscpy(path, folder);
    if (!name->len || name->len > 12) fail(E_BADFILE);
    for (int i = 0; i < name->len; i++) {
        if (!isalnum(name->s[i]) && !strchr("._-", name->s[i])) fail(E_BADFILE);
        path[n++] = name->s[i];
    }
    path[n] = 0;
}

static void open_statement(void)
{
    Val name;
    wchar_t path[1100];
    int mode = 'R', n;
    string(&name);
    if (accept(',')) { /* OPEN "I",#1,"NAME" */
        mode = name.len ? toupper(name.s[0]) : 0;
        accept('#');
        n = integer();
        expect(',');
        string(&name);
    } else {
        if (accept(T_FOR)) {
            if (accept(T_INPUT)) mode = 'I';
            else if (accept_word("OUTPUT")) mode = 'O';
            else if (accept_word("APPEND")) mode = 'A';
            else fail(E_SYNTAX);
        }
        if (!accept_word("AS")) fail(E_SYNTAX);
        accept('#');
        n = integer();
    }
    if (n < 1 || n > 15) fail(E_BADFILE);
    if (files[n].f) fail(E_OPEN);
    file_path(&name, path);
    files[n].f = _wfopen(path, mode == 'I' ? L"rb" : mode == 'O' ? L"wb" : mode == 'A' ? L"ab" : L"r+b");
    if (!files[n].f && mode == 'R') files[n].f = _wfopen(path, L"w+b");
    if (!files[n].f) fail(E_NOFILE);
    files[n].mode = (char)mode;
    files[n].col = 1;
}

static void optional(int *value, int from, int to) /* one of the arguments that may be left out */
{
    if (ended() || *p == ',') return;
    *value = within(integer(), from, to);
}

static void show_keys(void)
{
    const char *names[10];
    for (int i = 0; i < 10; i++) names[i] = soft_key[i];
    screen_keys(scr.keys_line ? names : NULL);
}

static void mode_change(int mode, int cols)
{
    screen_mode(mode, cols);
    gfx_reset();
    if (scr.keys_line) show_keys();
}

static void screen_statement(void)
{
    int mode = scr.mode, burst = 0, active = -1, visible = -1;
    optional(&mode, 0, 255);
    if (accept(',')) optional(&burst, 0, 255);
    if (accept(',')) optional(&active, 0, 7);
    if (accept(',')) optional(&visible, 0, 7);
    if (mode > 2) fail(E_CALL);
    cost(5000);
    if (mode != scr.mode) mode_change(mode, scr.mode == 2 ? 80 : scr.cols);
    if (active >= 0) { scr.apage = active; if (visible < 0) visible = active; }
    if (visible >= 0) scr.vpage = visible;
}

static void color_statement(void)
{
    int a = -1, b = -1, c = -1;
    optional(&a, 0, 255);
    if (accept(',')) optional(&b, 0, 255);
    if (accept(',')) optional(&c, 0, 255);
    cost(1250);
    if (scr.mode == 2) fail(E_CALL);
    if (scr.mode == 1) { /* background + 16 = bright colours, palette */
        if (a >= 0) { scr.back = a & 15; scr.palette = (scr.palette & 1) | (a & 16 ? 2 : 0); }
        if (b >= 0) scr.palette = (scr.palette & 2) | (b & 1);
        return;
    }
    if (a > 31 || b > 15 || c > 15) fail(E_CALL);
    if (a >= 0) scr.fore = a;
    if (b >= 0) scr.back = b & 7;
    if (c >= 0) scr.border = c;
}

static void locate_statement(void)
{
    int row = screen_line(), col = screen_pos(), cursor = -1, first = scr.cursor_start, last = -1;
    optional(&row, 1, 25);
    if (accept(',')) optional(&col, 1, scr.cols);
    if (accept(',')) optional(&cursor, 0, 1);
    if (accept(',')) { optional(&first, 0, 31); last = first; }
    if (accept(',')) optional(&last, 0, 31);
    screen_locate(row, col);
    if (cursor >= 0) scr.cursor_on = cursor;
    if (last >= 0) { scr.cursor_start = first; scr.cursor_stop = last; }
    cost(1300);
}

static void width_statement(void)
{
    int n = integer();
    if (n != 40 && n != 80) fail(E_CALL);
    if (scr.cols == n) return;
    mode_change(scr.mode == 1 ? 2 : scr.mode == 2 ? 1 : 0, n);
}

static void key_statement(void)
{
    if (accept(T_ON)) { scr.keys_line = 1; show_keys(); return; }
    if (accept(T_OFF)) { if (scr.keys_line) { scr.keys_line = 0; show_keys(); } return; }
    if (accept('(')) {
        int n = within(integer(), 0, 20);
        expect(')');
        int state = accept(T_ON) ? TRAP_ON : accept(T_OFF) ? TRAP_OFF : accept(T_STOP) ? TRAP_STOP : -1;
        if (state < 0) fail(E_SYNTAX);
        for (int i = n ? n : 1; i <= (n ? n : 20); i++) {
            traps[i].state = state;
            if (state == TRAP_OFF) traps[i].pending = 0;
        }
        return;
    }
    int n = within(integer(), 1, 20);
    Val v;
    expect(',');
    string(&v);
    if (n > 10) {
        if (n < 15 || v.len != 2) fail(E_CALL);
        traps[n].shift = v.s[0];
        traps[n].scan = v.s[1];
        return;
    }
    if (v.len > 15) v.len = 15;
    memcpy(soft_key[n - 1], v.s, v.len);
    soft_key[n - 1][v.len] = 0;
    if (scr.keys_line) show_keys();
}

/* [STEP](x,y): the point becomes the last one */
static void point(int *x, int *y)
{
    int step = accept(T_STEP);
    expect('(');
    double a = real();
    expect(',');
    double b = real();
    expect(')');
    if (step) { a += gfx_x; b += gfx_y; }
    *x = to_int(a);
    *y = to_int(b);
    gfx_x = *x;
    gfx_y = *y;
}

static int colour(int missing)
{
    int c = missing;
    if (accept(',')) optional(&c, 0, 255);
    return c;
}

static void graphics(void) { if (!scr.mode) fail(E_CALL); }

static void line_statement(void)
{
    int x0 = (int)gfx_x, y0 = (int)gfx_y, x1, y1, box = 0, style = 0xFFFF;
    graphics();
    if (peek() != T_MINUS) point(&x0, &y0);
    expect(T_MINUS);
    point(&x1, &y1);
    int c = colour(scr.fore);
    if (accept(',')) {
        if (accept_word("BF")) box = 2;
        else if (accept_word("B")) box = 1;
        if (accept(',')) style = address();
    }
    cost(2600);
    if (box) gfx_box(x0, y0, x1, y1, c, box == 2);
    else gfx_line(x0, y0, x1, y1, c, style);
}

static Array *graphic_array(int *offset)
{
    Name n;
    Ref r;
    read_name(&n);
    Array *a = find_array(&n);
    if (!a || !a->raw) fail(E_CALL);
    *offset = 0;
    if (*p == '(') { element(&n, &r); *offset = (int)(r.raw - a->raw); }
    return a;
}

static void get_put(int put)
{
    int x0, y0, x1 = 0, y1 = 0, at, action = PUT_XOR;
    graphics();
    point(&x0, &y0);
    if (!put) { expect(T_MINUS); point(&x1, &y1); }
    expect(',');
    Array *a = graphic_array(&at);
    if (!put) { gfx_pick(x0, y0, x1, y1, a->raw + at, a->count * a->name.type - at); return; }
    if (accept(',')) {
        switch (*p++) {
        case T_PSET: action = PUT_PSET; break;
        case T_PRESET: action = PUT_PRESET; break;
        case T_AND: action = PUT_AND; break;
        case T_OR: action = PUT_OR; break;
        case T_XOR: break;
        default: fail(E_SYNTAX);
        }
    }
    gfx_stamp(x0, y0, a->raw + at, a->count * a->name.type - at, action);
}

static void circle_statement(void)
{
    int x, y, steps, c;
    double from = 0, to = 6.283185307, aspect = scr.mode == 2 ? 5.0 / 12 : 5.0 / 6;
    graphics();
    point(&x, &y);
    expect(',');
    double r = real();
    c = colour(scr.fore);
    if (accept(',') && *p != ',' && !ended()) from = real();
    if (accept(',') && *p != ',' && !ended()) to = real();
    if (accept(',')) aspect = real();
    int spoke_from = from < 0, spoke_to = to < 0;
    from = fabs(from); to = fabs(to);
    if (to < from) to += 6.283185307;
    double rx = aspect > 1 ? r / aspect : r, ry = aspect > 1 ? r : r * aspect;
    steps = (int)((to - from) * (r + 1) * 1.5) + 1;
    for (int i = 0; i <= steps; i++) {
        double a = from + (to - from) * i / steps;
        int px = (int)floor(x + rx * cos(a) + 0.5), py = (int)floor(y - ry * sin(a) + 0.5);
        if ((i == 0 && spoke_from) || (i == steps && spoke_to)) gfx_line(x, y, px, py, c, 0xFFFF);
        gfx_plot(px, py, c);
    }
    cost(500 + r * 3200);
}

static void def_statement(void)
{
    if (accept(T_FN)) {
        Name n;
        read_name(&n);
        int i = 0;
        while (i < function_count && memcmp(&functions[i].name, &n, sizeof n)) i++;
        if (i == 32) fail(E_MEMORY);
        if (i == function_count) function_count++;
        functions[i].name = n;
        functions[i].line = line;
        functions[i].p = p;
        while (!ended()) p = token_skip(p);
        return;
    }
    if (accept_word("SEG")) { segment = accept(T_EQ) ? address() : DS; return; }
    fail(E_ADVANCED);
}

static void def_type(int type)
{
    do {
        int a = toupper(peek()), b;
        if (!isalpha(a)) fail(E_SYNTAX);
        p++;
        b = a;
        if (accept(T_MINUS)) { b = toupper(peek()); p++; }
        for (; a <= b; a++) default_type[a - 'A'] = (uint8_t)type;
    } while (accept(','));
}

static void dim_statement(void)
{
    do {
        Name n;
        int size[8], dims = 0;
        read_name(&n);
        if (*p != '(' && *p != '[') { find_var(&n); continue; }
        dims = subscripts(size);
        for (int i = 0; i < dims; i++) size[i] += 1 - array_base;
        if (find_array(&n)) fail(E_DUPLICATE);
        make_array(&n, dims, size);
        cost(1500);
    } while (accept(','));
}

static void erase_statement(void)
{
    do {
        Name n;
        read_name(&n);
        Array *a = find_array(&n);
        if (!a) fail(E_CALL);
        free(a->raw);
        free(a->text);
        *a = arrays[--array_count];
    } while (accept(','));
}

static void poke_statement(void)
{
    int offset = address();
    expect(',');
    int v = within(integer(), 0, 255), a = segment * 16 + offset;
    cost(900);
    if (a == 0x41A || a == 0x41C || a == DS * 16 + 106) { keys_flush(); return; } /* the usual ways to empty the keyboard buffer */
    if (a >= 0xB0000 && a < 0xB8000) return; /* no monochrome adapter */
    if (a < 0x500 && a != 0x417 && a != 0x410) return;
    mem[a] = (uint8_t)v;
}

/* CALL: the two machine code routines of the games, recognised by their first bytes and done here. */
static void call_statement(void)
{
    static const uint8_t lanes[] = { 0xEB, 0x12, 0x90 }, scroll[] = { 0xFD, 0xFC, 0x27 };
    Ref r;
    Val v;
    int a[6], n = 0;
    variable(&r);
    load(&r, &v);
    const uint8_t *code = mem + segment * 16 + ((int)floor(v.n + 0.5) & 0xFFFF);
    if (accept('(')) {
        do { variable(&r); load(&r, &v); if (n < 6) a[n++] = to_int(v.n); } while (accept(','));
        expect(')');
    }
    if (!memcmp(code, lanes, sizeof lanes)) { /* HOPPER: moves the lanes of cars and logs, 256 pixels wide */
        const int8_t *shift = (const int8_t *)code + 5;
        for (int lane = 10; lane >= 0; lane--)
            for (int y = 34 + 12 * lane; y < 46 + 12 * lane; y++) {
                uint8_t *row = VRAM + (y & 1) * 0x2000 + (y >> 1) * 80, old[64];
                memcpy(old, row, 64);
                for (int i = 0; i < 64; i++) row[(i + shift[lane] * 2) & 63] = old[i];
            }
        cost(25000);
    } else if (!memcmp(code, scroll, sizeof scroll) && n == 6) { /* BREAK: scrolls a window of the text screen */
        int top = a[0], left = a[1], bottom = a[2], right = a[3], lines_up = a[5], down = lines_up < 0;
        if (down) lines_up = -lines_up;
        if (scr.mode || top < 1 || bottom > 25 || left < 1 || right > scr.cols || top > bottom) return;
        if (!lines_up || lines_up > bottom - top) lines_up = bottom - top + 1;
        for (int i = 0; i <= bottom - top; i++)
            for (int col = left; col <= right; col++) {
                int row = down ? bottom - i : top + i, from = down ? row - lines_up : row + lines_up, blank = from < top || from > bottom;
                screen_cell(row, col, blank ? ' ' : screen_char(from, col, 0), blank ? a[4] : screen_char(from, col, 1));
            }
        cost(4000);
    } else fail(E_ADVANCED);
}

static void swap_statement(void)
{
    Ref a, b;
    Val x, y;
    variable(&a); expect(','); variable(&b);
    if (a.type != b.type) fail(E_TYPE);
    load(&a, &x); load(&b, &y);
    store(&a, &y); store(&b, &x);
}

static void mid_statement(void) /* MID$(A$,n[,m])=B$ */
{
    Ref r;
    Val v, w;
    int count = 255;
    expect('('); variable(&r); expect(',');
    int from = within(integer(), 1, 255);
    if (accept(',')) count = within(integer(), 0, 255);
    expect(')'); expect(T_EQ);
    string(&w);
    if (r.type != STR) fail(E_TYPE);
    load(&r, &v);
    if (from > v.len) fail(E_CALL);
    if (count > w.len) count = w.len;
    if (count > v.len - from + 1) count = v.len - from + 1;
    memcpy(v.s + from - 1, w.s, (size_t)count);
    store(&r, &v);
    cost(1500);
}

static void randomize_statement(void)
{
    Val v;
    if (!ended()) { expression(&v, 0); if (v.type == STR) fail(E_TYPE); rnd_seed(&v); return; }
    uint8_t s[256];
    do {
        screen_text("Random number seed (-32768 to 32767)? ");
        int n = type_line(s);
        screen_newline();
        number_parse(s, n, &v);
    } while (v.n < -32768 || v.n > 32767);
    convert(&v, INT);
    rnd_seed(&v);
}

static void time_statement(void)
{
    Val v;
    int h = 0, m = 0, s = 0;
    char t[256];
    expect(T_EQ);
    string(&v);
    memcpy(t, v.s, v.len);
    t[v.len] = 0;
    if (sscanf(t, "%d:%d:%d", &h, &m, &s) < 1 || h > 23 || m > 59 || s > 59) fail(E_CALL);
    day_shift = 0;
    day_shift = h * 3600 + m * 60 + s - seconds_today();
}

static void bsave_statement(void) /* only for the comparison with the original (tests) */
{
    Val v;
    wchar_t path[1100];
    string(&v); expect(',');
    int from = address(); expect(',');
    int n = address();
    file_path(&v, path);
    FILE *f = _wfopen(path, L"wb");
    if (!f) fail(E_NOFILE);
    uint8_t head[7] = { 0xFD, (uint8_t)segment, (uint8_t)(segment >> 8), (uint8_t)from, (uint8_t)(from >> 8), (uint8_t)n, (uint8_t)(n >> 8) };
    fwrite(head, 1, 7, f);
    fwrite(mem + segment * 16 + from, 1, (size_t)n, f);
    fclose(f);
}

static void run_statement(int first)
{
    if (peek() == K_LINE) { int n = line_number(); clear(); go(n); return; }
    if (!first && !ended()) longjmp(escape, JUMP_LEAVE); /* RUN "another program" */
    clear();
    line = 0;
    p = lines[0].code;
}

static void let(void)
{
    Ref r;
    Val v;
    variable(&r);
    expect(T_EQ);
    expression(&v, 0);
    store(&r, &v);
    cost(400);
}

static void extended_statement(int t)
{
    Val v;
    int x, y, c;
    p += 2;
    switch (t) {
    case X_SYSTEM: longjmp(escape, JUMP_LEAVE);
    case X_KILL: { wchar_t path[1100]; string(&v); file_path(&v, path); if (_wremove(path)) fail(E_NOFILE); return; }
    case X_PUT: get_put(1); return;
    case X_GET: get_put(0); return;
    case X_RESET: for (int i = 1; i < 16; i++) files_close(i); return;
    case X_COMMON: while (!ended()) p = token_skip(p); return;
    case X_CHAIN: longjmp(escape, JUMP_LEAVE); /* the menu of the floppy: ours */
    case X_TIME: time_statement(); return;
    case X_PAINT:
        graphics();
        point(&x, &y);
        c = colour(scr.fore);
        gfx_paint(x, y, c, colour(c));
        return;
    case X_CIRCLE: circle_statement(); return;
    case X_DRAW: graphics(); string(&v); gfx_draw(v.s, v.len); return;
    case X_PLAY: string(&v); music_play(v.s, v.len); return;
    case F_MID: mid_statement(); return;
    }
    fail(E_ADVANCED);
}

static void execute(void)
{
    Val v;
    int x, y, c = *p;
    if (isalpha(c)) { let(); return; }
    if (c >= 0xFD) { extended_statement(token2()); return; }
    if (c < 0x80) fail(E_SYNTAX);
    p++;
    switch (c) {
    case T_END: longjmp(escape, JUMP_END);
    case T_STOP: screen_newline(); screen_text("Break"); longjmp(escape, JUMP_END);
    case T_FOR: for_statement(); return;
    case T_NEXT: next_statement(); return;
    case T_DATA: p = token_skip(p - 1); return;
    case T_REM: while (*p) p++; return;
    case T_INPUT: input_statement(); return;
    case T_DIM: dim_statement(); return;
    case T_READ: read_statement(); return;
    case T_LET: blanks(); let(); return;
    case T_GOTO: go(line_number()); return;
    case T_GOSUB: { int n = line_number(); gosub(n); cost(120); return; }
    case T_RETURN: return_statement(); return;
    case T_RUN: run_statement(0); return;
    case T_IF: if_statement(); return;
    case T_RESTORE:
        data_line = 0;
        if (!ended() && (data_line = program_find(line_number())) < 0) { data_line = 0; fail(E_LINE); }
        data_p = lines[data_line].code;
        return;
    case T_PRINT: print_statement(); return;
    case T_WRITE: write_statement(); return;
    case T_CLEAR: while (!ended()) p = token_skip(p); clear(); return;
    case T_ON: on_statement(); return;
    case T_DEF: def_statement(); return;
    case T_DEFSTR: def_type(STR); return;
    case T_DEFINT: def_type(INT); return;
    case T_DEFSNG: def_type(SNG); return;
    case T_DEFDBL: def_type(DBL); return;
    case T_POKE: poke_statement(); return;
    case T_OUT: address(); expect(','); integer(); return;
    case T_WIDTH: width_statement(); return;
    case T_TRON: case T_TROFF: return;
    case T_SWAP: swap_statement(); return;
    case T_ERASE: erase_statement(); return;
    case T_ERROR: fail(within(integer(), 1, 255)); return;
    case T_RESUME: resume_statement(); return;
    case T_LINE: if (accept(T_INPUT)) line_input(); else line_statement(); return;
    case T_WHILE: {
        accept(T_PLUS);
        const uint8_t *condition = p;
        if (real() != 0) { push(FRAME_WHILE)->p = condition; return; }
        skip_loop(T_WHILE, T_WEND, E_WHILE);
        return;
    }
    case T_WEND: {
        int i = frame_count - 1;
        while (i >= 0 && frames[i].kind == FRAME_FOR) i--;
        if (i < 0 || frames[i].kind != FRAME_WHILE) fail(E_WEND);
        const uint8_t *here = p;
        frame_count = i + 1;
        p = frames[i].p;
        if (real() != 0) { line = frames[i].line; return; }
        p = here;
        frame_count = i;
        return;
    }
    case T_CALL: call_statement(); return;
    case T_OPTION: if (!accept_word("BASE")) fail(E_SYNTAX); array_base = within(integer(), 0, 1); return;
    case T_RANDOMIZE: randomize_statement(); return;
    case T_OPEN: open_statement(); return;
    case T_CLOSE:
        if (ended()) { for (int i = 1; i < 16; i++) files_close(i); return; }
        do { accept('#'); files_close(within(integer(), 1, 15)); } while (accept(','));
        return;
    case T_COLOR: color_statement(); return;
    case T_CLS: screen_cls(); if (scr.mode) { gfx_x = gfx_width() / 2; gfx_y = 100; } if (scr.keys_line) show_keys(); cost(scr.mode ? 3650 : 1150); return;
    case T_BSAVE: bsave_statement(); return;
    case T_SOUND: {
        double freq = real();
        expect(',');
        cost(700);
        music_sound(freq, real());
        return;
    }
    case T_BEEP: beep(); return;
    case T_PSET: case T_PRESET:
        graphics();
        point(&x, &y);
        gfx_plot(x, y, colour(c == T_PSET ? scr.fore : 0));
        cost(1800);
        return;
    case T_SCREEN: screen_statement(); return;
    case T_KEY: key_statement(); return;
    case T_LOCATE: locate_statement(); return;
    }
    (void)v;
    fail(E_ADVANCED);
}

static const char *message(int code)
{
    static const struct { int code; const char *text; } all[] = {
        { 1, "NEXT without FOR" }, { 2, "Syntax error" }, { 3, "RETURN without GOSUB" }, { 4, "Out of DATA" },
        { 5, "Illegal function call" }, { 6, "Overflow" }, { 7, "Out of memory" }, { 8, "Undefined line number" },
        { 9, "Subscript out of range" }, { 10, "Duplicate Definition" }, { 11, "Division by zero" },
        { 13, "Type mismatch" }, { 15, "String too long" }, { 18, "Undefined user function" }, { 20, "RESUME without error" },
        { 26, "FOR without NEXT" }, { 29, "WHILE without WEND" }, { 30, "WEND without WHILE" }, { 52, "Bad file number" },
        { 53, "File not found" }, { 54, "Bad file mode" }, { 55, "File already open" }, { 62, "Input past end" },
        { 73, "Advanced Feature" },
    };
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (all[i].code == code) return all[i].text;
    return "Unprintable error";
}

static void loop(void)
{
    for (;;) {
        events();
        int c = peek();
        if (c == ':') { p++; continue; }
        if (c == 0 || c == T_ELSE) { /* end of the line, or of the THEN part */
            if (++line >= line_count) longjmp(escape, JUMP_END);
            p = lines[line].code;
            cost(90);
            continue;
        }
        statement = p;
        statement_line = line;
        cost(270);
        execute();
        int jumped = p == lines[line].code;
        c = peek();
        if (!jumped && c && c != ':' && c != T_ELSE) {
            /* after THEN or ELSE a statement follows without a colon */
            const uint8_t *q = p - 1;
            while (*q == ' ') q--;
            if (*q != T_THEN && *q != T_ELSE) fail(E_SYNTAX);
        }
    }
}

EndReason basic_run(const wchar_t *where, const char *program, const int *arrows)
{
    static const char *const names[10] = { "LIST ", "RUN\r", "LOAD\"", "SAVE\"", "CONT\r", ",\"LPT1:\"\r", "TRON\r", "TROFF\r", "KEY ", "SCREEN 0,0,0\r" };
    wchar_t path[1100];
    volatile EndReason reason = END_LEFT;
    wcscpy(folder, where);
    arrow_keys = arrows;
    swprintf(path, 1100, L"%ls%hs", where, program);
    if (!program_load(path) || !line_count) return END_LEFT;
    memset(mem, 0, sizeof mem);
    mem[0x410] = 0x26;
    mem[0x417] = 0x40; /* Caps Lock: some of the games only know capital letters */
    mem[0x413] = 640 & 255; mem[0x414] = 640 >> 8;
    mem[0x510] = DS & 255; mem[0x511] = DS >> 8;
    mem[DS * 16 + 779] = 0xE0;
    for (int i = 0; i < 10; i++) strcpy(soft_key[i], names[i]);
    memset(traps, 0, sizeof traps);
    day_shift = 0;
    keys_flush();
    screen_reset();
    gfx_reset();
    music_reset();
    clear();
    line = 0;
    p = lines[0].code;

    int jump = setjmp(escape);
    if (jump == JUMP_ERROR) {
        error_at = statement_line < line_count ? lines[statement_line].number : 0;
        host_log("error %d in %d", error_code, error_at);
        if (error_line >= 0 && !error_active) {
            error_active = 1;
            resume_p = statement;
            resume_line = statement_line;
            line = program_find(error_line);
            p = lines[line].code;
            jump = 0;
        }
    }
    if (!jump) loop();
    if (jump == JUMP_ERROR) {
        char t[80];
        if (screen_pos() > 1) screen_newline();
        snprintf(t, sizeof t, "%s in %d", message(error_code), error_at);
        screen_text(t);
        screen_newline();
        reason = END_ERROR;
    } else if (jump == JUMP_END) reason = END_NORMAL;
    for (int i = 1; i < 16; i++) files_close(i);
    return reason;
}
