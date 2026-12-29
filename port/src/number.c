/* Numbers as GW-BASIC 2.0 reads, rounds and prints them, and its random number generator. */
#include "interp.h"

#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define BIGGEST 1.7014118e38

double to_single(double x)
{
    if (fabs(x) > BIGGEST) fail(E_OVERFLOW);
    if (fabs(x) < 2.9387359e-39) return 0;
    return (double)(float)x;
}

int to_int(double x)
{
    x = x < 0 ? -floor(-x + 0.5) : floor(x + 0.5);
    if (x < -32768 || x > 32767) fail(E_OVERFLOW);
    return (int)x;
}

void mbf_read(const uint8_t *p, int bytes, double *x)
{
    int e = p[bytes - 1];
    if (!e) { *x = 0; return; }
    double m = (p[bytes - 2] | 0x80) / 256.0, scale = 1.0 / 65536;
    for (int i = bytes - 3; i >= 0; i--, scale /= 256) m += p[i] * scale;
    m = ldexp(m, e - 128);
    *x = p[bytes - 2] & 0x80 ? -m : m;
}

void mbf_write(uint8_t *p, int bytes, double x)
{
    memset(p, 0, (size_t)bytes);
    if (x == 0) return;
    int e;
    double m = frexp(fabs(x), &e);
    if (e < -127) return;
    if (e > 127) fail(E_OVERFLOW);
    for (int i = bytes - 2; i >= 0; i--) {
        m *= 256;
        int b = (int)m;
        m -= b;
        p[i] = (uint8_t)b;
    }
    p[bytes - 2] = (uint8_t)((p[bytes - 2] & 0x7F) | (x < 0 ? 0x80 : 0));
    p[bytes - 1] = (uint8_t)(e + 128);
}

/* The significant digits of |x| (7 for a single, 16 for a double) and the exponent of the first. */
static int digits_of(double x, int type, char *d)
{
    int n = type == DBL ? 16 : 7, e;
    char t[40];
    x = fabs(x);
    if (type == DBL) {
        snprintf(t, sizeof t, "%.15e", x);
        e = atoi(strchr(t, 'e') + 1);
        d[0] = t[0];
        memcpy(d + 1, t + 2, 15);
    } else { /* scaled to seven digits in single precision, as the original does: 1/3 prints .3333334 */
        e = (int)floor(log10(x));
        float f = (float)(e <= 6 ? x * pow(10, 6 - e) : x / pow(10, e - 6));
        if (f < 1e6f) { e--; f = (float)(x * pow(10, 6 - e)); }
        long v = (long)floor((double)f + 0.5);
        if (v >= 10000000) { v /= 10; e++; }
        snprintf(t, sizeof t, "%07ld", v);
        memcpy(d, t, 7);
    }
    d[n] = 0;
    return e;
}

int number_text(const Val *v, char *out)
{
    char d[24], *o = out;
    if (v->type == INT) return snprintf(out, 32, "%s%d", v->n < 0 ? "" : " ", (int)v->n);
    *o++ = v->n < 0 ? '-' : ' ';
    if (v->n == 0) { strcpy(o, "0"); return 2; }
    int e = digits_of(v->n, v->type, d), max = v->type == DBL ? 16 : 7, n = max;
    while (n > 1 && d[n - 1] == '0') n--;
    d[n] = 0;
    if (e >= 0 && e < max) {
        for (int i = 0; i <= e || i < n; i++) {
            if (i == e + 1) *o++ = '.';
            *o++ = i < n ? d[i] : '0';
        }
    } else if (e < 0 && n - e - 1 <= max) {
        *o++ = '.';
        for (int i = -1; i > e; i--) *o++ = '0';
        for (int i = 0; i < n; i++) *o++ = d[i];
    } else {
        *o++ = d[0];
        if (n > 1) { *o++ = '.'; memcpy(o, d + 1, (size_t)n - 1); o += n - 1; }
        o += snprintf(o, 8, "%c%c%02d", v->type == DBL ? 'D' : 'E', e < 0 ? '-' : '+', e < 0 ? -e : e);
    }
    *o = 0;
    return (int)(o - out);
}

int number_parse(const uint8_t *s, int len, Val *v)
{
    int i = 0, k = 0, digits = 0, point = 0, type = 0, used = 0;
    char t[80];
#define SKIP while (i < len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n')) i++
    v->type = INT;
    v->n = 0;
    SKIP;
    if (i < len && s[i] == '&') {
        int base = 8, c = 0, n = 0;
        i++;
        if (i < len && toupper(s[i]) == 'H') { base = 16; i++; }
        else if (i < len && toupper(s[i]) == 'O') i++;
        while (i < len) {
            c = toupper(s[i]);
            c = isdigit(c) ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 99;
            if (c >= base) break;
            n = n * base + c;
            if (n > 0xFFFF) fail(E_OVERFLOW);
            i++;
        }
        v->n = (int16_t)n;
        return i;
    }
    if (i < len && (s[i] == '-' || s[i] == '+')) { t[k++] = (char)s[i++]; }
    for (;;) {
        SKIP;
        if (i >= len || k > 60) break;
        if (isdigit(s[i])) { t[k++] = (char)s[i++]; if (digits || t[k - 1] != '0' ) digits++; used = i; continue; }
        if (s[i] == '.' && !point) { point = 1; t[k++] = (char)s[i++]; used = i; continue; }
        break;
    }
    if (!used) return 0;
    int letter = i + 1 < len ? toupper(s[i + 1]) : 0; /* the E of ELSE and EQV is not an exponent */
    if (i < len && (toupper(s[i]) == 'E' || toupper(s[i]) == 'D') && letter != 'L' && letter != 'Q') {
        int j = i + 1, e = k;
        t[e++] = 'e';
        if (j < len && (s[j] == '-' || s[j] == '+')) t[e++] = (char)s[j++];
        while (j < len && isdigit(s[j]) && e < 70) t[e++] = (char)s[j++];
        type = toupper(s[i]) == 'D' ? DBL : SNG;
        if (isdigit((uint8_t)t[e - 1])) k = e;
        used = i = j;
    } else if (i < len && s[i] == '%') { type = INT; used = i + 1; }
    else if (i < len && s[i] == '!') { type = SNG; used = i + 1; }
    else if (i < len && s[i] == '#') { type = DBL; used = i + 1; }
    t[k] = 0;
    double n = strtod(t, NULL);
    if (!type) type = digits > 7 ? DBL : point || fabs(n) > 32767 ? SNG : INT;
    v->type = (uint8_t)type;
    v->n = type == INT ? to_int(n) : type == SNG ? to_single(n) : n;
    return used;
}

/* A field of PRINT USING: [+][**|$$|**$]###,###.##[^^^^][+|-]. Returns the length of the result; *used = length of
 * the field in the format, 0 if there is no number field here. */
int using_number(const uint8_t *f, int flen, const Val *v, char *out, int *used)
{
    int i = 0, plus = 0, stars = 0, dollar = 0, comma = 0, before = 0, after = -1, power = 0, tail = 0;
    if (i < flen && f[i] == '+') { plus = 1; i++; }
    if (i + 1 < flen && f[i] == '*' && f[i + 1] == '*') {
        stars = 1; before = 2; i += 2;
        if (i < flen && f[i] == '$') { dollar = 1; before++; i++; }
    } else if (i + 1 < flen && f[i] == '$' && f[i + 1] == '$') { dollar = 1; before = 2; i += 2; }
    while (i < flen && (f[i] == '#' || (f[i] == ',' && before))) { if (f[i] == ',') comma = 1; before++; i++; }
    if (i < flen && f[i] == '.' && (before || (i + 1 < flen && f[i + 1] == '#'))) {
        after = 0; i++;
        while (i < flen && f[i] == '#') { after++; i++; }
    }
    if (!before && after < 0) { *used = 0; return 0; }
    if (i + 3 < flen && !memcmp(f + i, "^^^^", 4)) { power = 1; i += 4; }
    if (!plus && i < flen && (f[i] == '+' || f[i] == '-')) tail = f[i++];
    *used = i;
    if (!v) return 0;

    char num[80], body[96];
    int decimals = after > 0 ? after : 0, neg = v->n < 0, n;
    double x = fabs(v->n);
    if (power) {
        int left = before - (plus || tail ? 0 : 1), e = x > 0 ? (int)floor(log10(x) + 1e-12) + 1 - left : 0;
        if (left < 0) left = 0;
        n = snprintf(num, sizeof num, "%.*f", decimals, x / pow(10, e));
        snprintf(num + n, 8, "%c%c%02d", v->type == DBL ? 'D' : 'E', e < 0 ? '-' : '+', abs(e));
    } else {
        /* round the seven (or sixteen) digits that count, half up */
        Val a = *v;
        a.n = x;
        char d[24] = "0";
        int e = x > 0 && v->type != INT ? digits_of(x, v->type, d) : 0, max = v->type == DBL ? 16 : 7;
        if (v->type == INT || x == 0) snprintf(num, sizeof num, "%.*f", decimals, x);
        else {
            int keep = e + 1 + decimals; /* digits that stay */
            double m = 0;
            if (keep < 0) keep = -1;
            if (keep < max && keep >= 0) {
                int up = d[keep] >= '5';
                d[keep] = 0;
                m = keep ? strtod(d, NULL) : 0;
                m += up;
                m *= pow(10, -decimals);
            } else if (keep >= max) m = strtod(d, NULL) * pow(10, e + 1 - max);
            snprintf(num, sizeof num, "%.*f", decimals, m);
        }
    }
    if (after == 0) strcat(num, ".");
    char *dot = strchr(num, '.');
    int whole = dot ? (int)(dot - num) : (int)strcspn(num, "ED"), k = 0;
    const char *digits = num;
    if (whole == 1 && num[0] == '0' && before == 0) { digits++; whole = 0; }
    else if (whole == 1 && num[0] == '0' && neg && before == 1 && !tail && !plus) { digits++; whole = 0; }
    if (neg && !tail) body[k++] = '-';
    else if (plus) body[k++] = '+';
    if (dollar) body[k++] = '$';
    for (int j = 0; j < whole; j++) {
        body[k++] = digits[j];
        if (comma && !power && (whole - 1 - j) % 3 == 0 && j != whole - 1) body[k++] = ',';
    }
    strcpy(body + k, digits + whole);
    k += (int)strlen(digits + whole);
    int width = plus + before + (after >= 0 ? after + 1 : 0) + (power ? 4 : 0), o = 0;
    if (k > width) out[o++] = '%';
    for (int j = k; j < width; j++) out[o++] = stars ? '*' : ' ';
    memcpy(out + o, body, (size_t)k);
    o += k;
    if (tail) out[o++] = neg ? '-' : tail == '+' ? '+' : ' ';
    out[o] = 0;
    return o;
}

/* RND: a 24-bit linear congruential generator; formulas checked against GWBASIC.EXE. */
static uint32_t seed;
static uint32_t step(uint32_t s) { return (s * 214013u + 2531011u) & 0xFFFFFF; }

void rnd_reset(void) { seed = 5228370; }

double rnd_next(double argument)
{
    if (argument < 0) {
        uint8_t b[4];
        mbf_write(b, 4, argument);
        seed = (uint32_t)(b[0] | b[1] << 8 | b[2] << 16);
    }
    if (argument != 0) seed = step(seed);
    return seed / 16777216.0;
}

void rnd_seed(const Val *v)
{
    uint8_t b[8];
    uint32_t n = (uint32_t)((int)v->n & 0xFFFF);
    if (v->type != INT) {
        int k = v->type;
        mbf_write(b, k, v->n);
        n = (uint32_t)((b[k - 1] ^ b[k - 3]) << 8 | (b[k - 2] ^ b[k - 4]));
    }
    seed = step((seed & 0xFF) | n << 8);
}
