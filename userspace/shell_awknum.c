/* shell_awknum.c - Lot 156: binary64 numbers of the shell awk (see
 * shell_awknum.h). Freestanding: no libc, the arithmetic is wf_jsnum.c. */
#include "shell_awknum.h"

#define F_EXP(x)  ((int)(((x) >> 52) & 0x7FF))
#define F_FRAC(x) ((x) & 0x000FFFFFFFFFFFFFULL)

/* 64 by 32 bits with hi < d (the quotient fits 32 bits): one divl, so
 * no libgcc helper (__udivdi3) is needed in the freestanding guest */
static uint32_t div_hi_lo(uint32_t hi, uint32_t lo, uint32_t d, uint32_t *rem) {
    uint32_t q, r;
    __asm__("divl %4" : "=a"(q), "=d"(r) : "a"(lo), "d"(hi), "rm"(d));
    *rem = r;
    return q;
}

/* *u /= d for a small d, returns the remainder */
static uint32_t div64_small(uint64_t *u, uint32_t d) {
    uint32_t hi = (uint32_t)(*u >> 32), lo = (uint32_t)*u, r, qh, ql;
    qh = hi / d;
    r = hi % d;
    ql = div_hi_lo(r, lo, d, &r);
    *u = ((uint64_t)qh << 32) | ql;
    return r;
}

/* ---- exact decimal expansion ---- */

#define BW 96                 /* 3072 bits: 2^53 * 5^1074 needs about 2548 */
static uint32_t g_bn[BW];
static int g_bnn;

static void bn_set64(uint64_t m) {
    g_bn[0] = (uint32_t)m;
    g_bn[1] = (uint32_t)(m >> 32);
    g_bnn = g_bn[1] ? 2 : (g_bn[0] ? 1 : 0);
}

static void bn_mul_small(uint32_t k) {
    uint64_t carry = 0;
    int i;
    for (i = 0; i < g_bnn; i++) {
        uint64_t t = (uint64_t)g_bn[i] * k + carry;
        g_bn[i] = (uint32_t)t;
        carry = t >> 32;
    }
    if (carry && g_bnn < BW) g_bn[g_bnn++] = (uint32_t)carry;
}

static void bn_shl(int bits) {
    int words = bits / 32, b = bits % 32, i;
    if (!g_bnn) return;
    if (b) {
        uint32_t carry = 0;
        for (i = 0; i < g_bnn; i++) {
            uint32_t w = g_bn[i];
            g_bn[i] = (w << b) | carry;
            carry = w >> (32 - b);
        }
        if (carry && g_bnn < BW) g_bn[g_bnn++] = carry;
    }
    if (words) {
        if (g_bnn + words > BW) words = BW - g_bnn;
        for (i = g_bnn - 1; i >= 0; i--) g_bn[i + words] = g_bn[i];
        for (i = 0; i < words; i++) g_bn[i] = 0;
        g_bnn += words;
    }
}

/* g_bn /= d, returns the remainder */
static uint32_t bn_divmod(uint32_t d) {
    uint32_t rem = 0;
    int i;
    for (i = g_bnn - 1; i >= 0; i--) g_bn[i] = div_hi_lo(rem, g_bn[i], d, &rem);
    while (g_bnn > 0 && !g_bn[g_bnn - 1]) g_bnn--;
    return rem;
}

int akn_decimal(jf64 v, char *dig, int *point) {
    static char rev[AKN_DIGITS_MAX + 16];
    int ex = F_EXP(v), e, k = 0, n = 0, i;
    uint64_t m = F_FRAC(v);
    *point = 0;
    dig[0] = 0;
    if (ex == 0x7FF) return -1;
    if (ex == 0) { if (!m) return 0; e = -1074; }
    else { m |= 0x0010000000000000ULL; e = ex - 1075; }
    /* drop the trailing zero bits of m: fewer digits to make */
    while (!(m & 1)) { m >>= 1; e++; }
    bn_set64(m);
    if (e >= 0) bn_shl(e);
    else {
        int left = -e;
        k = left;
        while (left >= 13) { bn_mul_small(1220703125U); left -= 13; }   /* 5^13 */
        while (left-- > 0) bn_mul_small(5);
    }
    /* digits, least significant first */
    while (g_bnn > 0 && n < AKN_DIGITS_MAX) {
        uint32_t r = bn_divmod(1000000000U);
        for (i = 0; i < 9 && n < AKN_DIGITS_MAX; i++) { rev[n++] = (char)('0' + r % 10); r /= 10; }
    }
    while (n > 0 && rev[n - 1] == '0') n--;
    for (i = 0; i < n; i++) dig[i] = rev[n - 1 - i];
    *point = n - k;
    while (n > 0 && dig[n - 1] == '0') n--;
    dig[n] = 0;
    return n;
}

/* Rounds dig[0..n) to keep digits (ties to even, the digits being exact);
 * may add a leading 1 (then *point grows). Returns the new length. */
static int round_keep(char *dig, int n, int *point, int keep) {
    int up = 0, i;
    if (keep >= n) return n;
    if (keep < 0) { dig[0] = 0; return 0; }
    if (dig[keep] > '5') up = 1;
    else if (dig[keep] == '5') {
        int rest = 0;
        for (i = keep + 1; i < n; i++) if (dig[i] != '0') { rest = 1; break; }
        if (rest) up = 1;
        else up = keep > 0 ? ((dig[keep - 1] - '0') & 1) : 0;
    }
    n = keep;
    if (up) {
        for (i = n - 1; i >= 0; i--) {
            if (dig[i] == '9') dig[i] = '0';
            else { dig[i]++; break; }
        }
        if (i < 0) {
            for (i = n; i > 0; i--) dig[i] = dig[i - 1];
            dig[0] = '1';
            n++;
            (*point)++;
        }
    }
    while (n > 0 && dig[n - 1] == '0') n--;
    dig[n] = 0;
    return n;
}

/* ---- output buffer ---- */

typedef struct { char *p; int cap, len, over; } akb_t;

static void put_c(akb_t *b, char c) {
    if (b->len >= b->cap - 1) { b->over = 1; return; }
    b->p[b->len++] = c;
}
static void put_n(akb_t *b, char c, int n) { while (n-- > 0) put_c(b, c); }

#define FL_MINUS 1
#define FL_PLUS  2
#define FL_SPACE 4
#define FL_HASH  8
#define FL_ZERO  16

/* body (digits, without sign) with sign, width and padding */
static void emit(akb_t *b, int flags, int width, char sign, const char *body, int blen, int zero_ok) {
    int total = blen + (sign ? 1 : 0), pad = width > total ? width - total : 0;
    int i;
    if (!(flags & FL_MINUS) && !((flags & FL_ZERO) && zero_ok)) put_n(b, ' ', pad);
    if (sign) put_c(b, sign);
    if (!(flags & FL_MINUS) && (flags & FL_ZERO) && zero_ok) put_n(b, '0', pad);
    for (i = 0; i < blen; i++) put_c(b, body[i]);
    if (flags & FL_MINUS) put_n(b, ' ', pad);
}

static int ak_len(const char *s) { int n = 0; while (s[n]) n++; return n; }

/* fixed: P decimals of dig/point into body */
static int body_fixed(char *body, int max, const char *dig0, int n, int point, int prec, int hash) {
    static char dig[AKN_DIGITS_MAX + 4];
    int k = 0, i;
    for (i = 0; i < n; i++) dig[i] = dig0[i];
    dig[n] = 0;
    n = round_keep(dig, n, &point, point + prec);
    if (point <= 0 || !n) { if (k < max) body[k++] = '0'; }
    else for (i = 0; i < point && k < max; i++) body[k++] = i < n ? dig[i] : '0';
    if (prec > 0 || hash) { if (k < max) body[k++] = '.'; }
    for (i = point; i < point + prec && k < max; i++) body[k++] = (i >= 0 && i < n) ? dig[i] : '0';
    if (!n) {
        /* a value that rounds to 0: every digit is 0 */
        int j;
        for (j = 0; j < k; j++) if (body[j] != '.') body[j] = '0';
    }
    body[k] = 0;
    return k;
}

static int body_exp(char *body, int max, const char *dig0, int n, int point, int prec, int hash, int upper) {
    static char dig[AKN_DIGITS_MAX + 4];
    int k = 0, i, x;
    char et[8];
    int en = 0;
    for (i = 0; i < n; i++) dig[i] = dig0[i];
    dig[n] = 0;
    if (n) n = round_keep(dig, n, &point, prec + 1);
    x = n ? point - 1 : 0;
    if (k < max) body[k++] = n ? dig[0] : '0';
    if (prec > 0 || hash) { if (k < max) body[k++] = '.'; }
    for (i = 1; i <= prec && k < max; i++) body[k++] = i < n ? dig[i] : '0';
    if (k < max) body[k++] = upper ? 'E' : 'e';
    if (k < max) body[k++] = x < 0 ? '-' : '+';
    if (x < 0) x = -x;
    do { et[en++] = (char)('0' + x % 10); x /= 10; } while (x);
    if (en < 2) et[en++] = '0';
    while (en > 0 && k < max) body[k++] = et[--en];
    body[k] = 0;
    return k;
}

static int strip_zeros(char *body, int k) {
    int dot = -1, e = k, i;
    for (i = 0; i < k; i++) { if (body[i] == '.') dot = i; if (body[i] == 'e' || body[i] == 'E') { e = i; break; } }
    if (dot < 0) return k;
    {
        int j = e;
        while (j > dot + 1 && body[j - 1] == '0') j--;
        if (j == dot + 1) j = dot;
        for (i = e; i < k; i++) body[j + i - e] = body[i];
        k = j + (k - e);
        body[k] = 0;
    }
    return k;
}

static void conv_float(akb_t *b, char conv, int flags, int width, int prec, jf64 v) {
    static char dig[AKN_DIGITS_MAX + 4];
    static char body[AKN_DIGITS_MAX + 80];
    int upper = conv == 'E' || conv == 'G' || conv == 'F';
    int n, point, k;
    char sign = jf_signbit(v) ? '-' : (flags & FL_PLUS) ? '+' : (flags & FL_SPACE) ? ' ' : 0;
    if (prec < 0) prec = 6;
    if (prec > AKN_PREC_MAX) prec = AKN_PREC_MAX;
    if (jf_isnan(v) || jf_isinf(v)) {
        const char *t = jf_isnan(v) ? (upper ? "NAN" : "nan") : (upper ? "INF" : "inf");
        emit(b, flags, width, sign, t, 3, 0);
        return;
    }
    n = akn_decimal(v, dig, &point);
    if (conv == 'f' || conv == 'F') k = body_fixed(body, (int)sizeof(body) - 1, dig, n, point, prec, flags & FL_HASH);
    else if (conv == 'e' || conv == 'E') k = body_exp(body, (int)sizeof(body) - 1, dig, n, point, prec, flags & FL_HASH, upper);
    else {
        int p = prec ? prec : 1, x, pt = point, nn = n;
        static char d2[AKN_DIGITS_MAX + 4];
        int i;
        for (i = 0; i < n; i++) d2[i] = dig[i];
        d2[n] = 0;
        if (nn) nn = round_keep(d2, nn, &pt, p);
        x = nn ? pt - 1 : 0;
        if (x < -4 || x >= p) k = body_exp(body, (int)sizeof(body) - 1, dig, n, point, p - 1, flags & FL_HASH, upper);
        else k = body_fixed(body, (int)sizeof(body) - 1, dig, n, point, p - 1 - x, flags & FL_HASH);
        if (!(flags & FL_HASH)) k = strip_zeros(body, k);
    }
    emit(b, flags, width, sign, body, k, 1);
}

static void conv_int(akb_t *b, char conv, int flags, int width, int prec, jf64 v) {
    char body[96], t[80];
    int k = 0, n = 0, neg = 0;
    uint64_t u;
    int64_t s = 0;
    jf64 tv = jf_trunc(v);
    if (jf_isnan(tv)) s = 0;
    else if (!jf_to_i64(tv, &s)) s = jf_signbit(tv) ? (int64_t)0x8000000000000000ULL : (int64_t)0x7FFFFFFFFFFFFFFFLL;
    if (conv == 'd' || conv == 'i') {
        neg = s < 0;
        u = neg ? (uint64_t)0 - (uint64_t)s : (uint64_t)s;
    } else u = (uint64_t)s;
    {
        unsigned base = conv == 'o' ? 8 : (conv == 'x' || conv == 'X') ? 16 : 10;
        const char *dg = conv == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
        while (u) t[n++] = dg[div64_small(&u, base)];
    }
    if (prec < 0 && !n) t[n++] = '0';
    if (prec > AKN_PREC_MAX) prec = AKN_PREC_MAX;
    if ((flags & FL_HASH) && conv == 'o' && (prec <= n) && (n == 0 || t[n - 1] != '0')) t[n++] = '0';
    if ((flags & FL_HASH) && (conv == 'x' || conv == 'X') && s != 0) { body[k++] = '0'; body[k++] = conv; }
    while (prec > n) { body[k++] = '0'; prec--; }
    while (n) body[k++] = t[--n];
    body[k] = 0;
    {
        char sign = 0;
        if (conv == 'd' || conv == 'i') sign = neg ? '-' : (flags & FL_PLUS) ? '+' : (flags & FL_SPACE) ? ' ' : 0;
        emit(b, flags, width, sign, body, k, prec < 0);
    }
}

int akn_printf(const char *fmt, const akn_arg_t *args, int na, char *out, int cap, const char **msg) {
    akb_t b;
    int i = 0, a = 0;
    b.p = out; b.cap = cap; b.len = 0; b.over = 0;
    *msg = 0;
    if (cap <= 0) { *msg = "printf: tampon vide"; return -1; }
    while (fmt[i]) {
        int flags = 0, width = 0, prec = -1;
        char c = fmt[i];
        if (c != '%') { put_c(&b, c); i++; continue; }
        i++;
        if (fmt[i] == '%') { put_c(&b, '%'); i++; continue; }
        for (;; i++) {
            if (fmt[i] == '-') flags |= FL_MINUS;
            else if (fmt[i] == '+') flags |= FL_PLUS;
            else if (fmt[i] == ' ') flags |= FL_SPACE;
            else if (fmt[i] == '#') flags |= FL_HASH;
            else if (fmt[i] == '0') flags |= FL_ZERO;
            else break;
        }
        if (fmt[i] == '*') {
            int32_t w = a < na ? jf_to_i32(jf_trunc(args[a].num)) : 0;
            a++;
            if (w < 0) { flags |= FL_MINUS; w = -w; }
            width = w;
            i++;
        } else while (fmt[i] >= '0' && fmt[i] <= '9') { if (width < 10000) width = width * 10 + (fmt[i] - '0'); i++; }
        if (fmt[i] == '.') {
            i++;
            prec = 0;
            if (fmt[i] == '*') {
                int32_t p = a < na ? jf_to_i32(jf_trunc(args[a].num)) : 0;
                a++;
                prec = p < 0 ? -1 : p;
                i++;
            } else while (fmt[i] >= '0' && fmt[i] <= '9') { if (prec < 10000) prec = prec * 10 + (fmt[i] - '0'); i++; }
        }
        while (fmt[i] == 'l' || fmt[i] == 'h') i++;      /* length modifiers mean nothing in awk */
        if (width > AKN_WIDTH_MAX) width = AKN_WIDTH_MAX;
        c = fmt[i];
        if (!c) { *msg = "printf: format incomplet"; return -1; }
        i++;
        {
            akn_arg_t none;
            const akn_arg_t *ar = a < na ? &args[a] : &none;
            none.isnum = 0; none.num = 0; none.str = "";
            switch (c) {
            case 'd': case 'i': case 'o': case 'u': case 'x': case 'X':
                if (prec >= 0) flags &= ~FL_ZERO;
                conv_int(&b, c, flags, width, prec, ar->num);
                a++;
                break;
            case 'e': case 'E': case 'f': case 'F': case 'g': case 'G':
                conv_float(&b, c, flags, width, prec, ar->num);
                a++;
                break;
            case 'c': {
                char t[2];
                int n = 0;
                if (ar->isnum) {
                    int32_t code = jf_to_i32(jf_trunc(ar->num));
                    t[0] = (char)(code & 255);
                    n = t[0] ? 1 : 0;
                } else if (ar->str[0]) { t[0] = ar->str[0]; n = 1; }
                emit(&b, flags & FL_MINUS, width, 0, t, n, 0);
                a++;
                break;
            }
            case 's': {
                int n = ak_len(ar->str);
                if (prec >= 0 && prec < n) n = prec;
                emit(&b, flags & FL_MINUS, width, 0, ar->str, n, 0);
                a++;
                break;
            }
            default:
                *msg = "printf: conversion inconnue";
                return -1;
            }
        }
    }
    b.p[b.len] = 0;
    if (b.over) { *msg = "printf: sortie trop longue"; return -1; }
    return b.len;
}

int akn_format_num(const char *fmt, jf64 v, char *out, int cap) {
    akn_arg_t a;
    const char *msg;
    int n;
    a.isnum = 1; a.num = v; a.str = "";
    n = akn_printf(fmt, &a, 1, out, cap, &msg);
    if (n < 0) { n = akn_printf("%.6g", &a, 1, out, cap, &msg); }
    return n;
}

void akn_num_to_str(jf64 v, const char *fmt, char *out, int cap) {
    /* integral values in [-2^63, 2^64] print as integers, as mawk does
     * (-LONG_MAX..ULONG_MAX as doubles); the digits are exact */
    if (cap <= 0) return;
    if (jf_isfinite(v) && jf_is_integer(v) && !jf_lt(v, 0xC3E0000000000000ULL) && jf_le(v, 0x43F0000000000000ULL)) {
        static char dig[AKN_DIGITS_MAX + 2];
        int point, n = akn_decimal(v, dig, &point), k = 0, i;
        if (n <= 0) { if (cap > 1) { out[0] = '0'; out[1] = 0; } else out[0] = 0; return; }
        if (jf_signbit(v) && k < cap - 1) out[k++] = '-';
        for (i = 0; i < point && k < cap - 1; i++) out[k++] = i < n ? dig[i] : '0';
        out[k] = 0;
        return;
    }
    (void)akn_format_num(fmt && fmt[0] ? fmt : "%.6g", v, out, cap);
}

jf64 akn_parse_prefix(const char *s, int *used) {
    int i = 0, start, digits = 0, end;
    int u = 0;
    while (s[i] == ' ' || s[i] == '\t' || s[i] == '\n') i++;
    start = i;
    if (s[i] == '+' || s[i] == '-') i++;
    while (s[i] >= '0' && s[i] <= '9') { i++; digits++; }
    if (s[i] == '.') { i++; while (s[i] >= '0' && s[i] <= '9') { i++; digits++; } }
    if (!digits) { *used = 0; return JF_ZERO; }
    end = i;
    if (s[i] == 'e' || s[i] == 'E') {
        int j = i + 1;
        if (s[j] == '+' || s[j] == '-') j++;
        if (s[j] >= '0' && s[j] <= '9') { while (s[j] >= '0' && s[j] <= '9') j++; end = j; }
    }
    {
        jf64 v = jf_parse(s + start, end - start, &u);
        *used = end;
        return v;
    }
}

int akn_looks_num(const char *s, jf64 *v) {
    int used, i;
    jf64 r = akn_parse_prefix(s, &used);
    if (!used) return 0;
    for (i = used; s[i]; i++) if (s[i] != ' ' && s[i] != '\t' && s[i] != '\n') return 0;
    *v = r;
    return 1;
}
