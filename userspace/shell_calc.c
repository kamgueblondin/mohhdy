/* shell_calc.c - Lot 155: expr, calc and factor (see shell_calc.h). */
#include "shell_calc.h"
#include <stddef.h>

static const char *const g_names[SHCL_COUNT] = { "expr", "calc", "factor" };

static int cl_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static int cl_strlen(const char *s) { int n = 0; while (s[n]) n++; return n; }

int shcl_lookup(const char *name) {
    int i;
    if (!name) return -1;
    for (i = 0; i < SHCL_COUNT; i++)
        if (!cl_strcmp(name, g_names[i])) return i;
    return -1;
}

/* ---- 32-bit checked arithmetic ---- */
#define CL_MAX 2147483647L
#define CL_MIN (-2147483647L - 1L)

static int ck_add(long a, long b, long *r) {
    if ((b > 0 && a > CL_MAX - b) || (b < 0 && a < CL_MIN - b)) return -1;
    *r = a + b;
    return 0;
}
static int ck_sub(long a, long b, long *r) {
    if ((b < 0 && a > CL_MAX + b) || (b > 0 && a < CL_MIN + b)) return -1;
    *r = a - b;
    return 0;
}
static int ck_mul(long a, long b, long *r) {
    if (a == 0 || b == 0) { *r = 0; return 0; }
    if (a == -1) { if (b == CL_MIN) return -1; *r = -b; return 0; }
    if (b == -1) { if (a == CL_MIN) return -1; *r = -a; return 0; }
    if (a > 0) {
        if (b > 0 ? a > CL_MAX / b : b < CL_MIN / a) return -1;
    } else {
        if (b > 0 ? a < CL_MIN / b : b < CL_MAX / a) return -1;
    }
    *r = a * b;
    return 0;
}
/* 0 ok, -1 overflow, -2 division by zero; C truncation toward zero */
static int ck_div(long a, long b, long *q, long *m) {
    if (b == 0) return -2;
    if (a == CL_MIN && b == -1) return -1;
    if (q) *q = a / b;
    if (m) *m = a % b;
    return 0;
}

static void fmt_long(long v, char *out) {
    char tmp[16];
    int n = 0, i = 0;
    unsigned long u;
    if (v < 0) { out[i++] = '-'; u = (unsigned long)(-(v + 1)) + 1UL; }
    else u = (unsigned long)v;
    do { tmp[n++] = (char)('0' + (int)(u % 10UL)); u /= 10UL; } while (u);
    while (n) out[i++] = tmp[--n];
    out[i] = 0;
}

/* strict integer: optional sign then digits, fits 32 bits */
static int parse_int(const char *s, long *v) {
    unsigned long r = 0, lim;
    int neg = 0, any = 0;
    if (*s == '-' || *s == '+') { neg = *s == '-'; s++; }
    lim = neg ? 2147483648UL : 2147483647UL;
    while (*s >= '0' && *s <= '9') {
        unsigned long d = (unsigned long)(*s++ - '0');
        if (r > (lim - d) / 10UL) return -1;
        r = r * 10UL + d;
        any = 1;
    }
    if (!any || *s) return -1;
    if (neg) *v = r == 2147483648UL ? CL_MIN : -(long)r;
    else *v = (long)r;
    return 0;
}

/* ================= calc ================= */

typedef struct {
    const char *p;
    const char *msg;
    int depth;
} cl_parser_t;

static const char *const E_SYNTAX = "erreur de syntaxe";
static const char *const E_OVER = "depassement 32 bits";
static const char *const E_DIV = "division par zero";
static const char *const E_DEPTH = "expression trop imbriquee";
static const char *const E_SHIFT = "decalage hors de 0..31";
static const char *const E_POW = "exposant negatif";

static void skip_ws(cl_parser_t *ps) { while (*ps->p == ' ' || *ps->p == '\t') ps->p++; }

static int peek2(cl_parser_t *ps, const char *op) {
    skip_ws(ps);
    return ps->p[0] == op[0] && ps->p[1] == op[1];
}
static int peek1(cl_parser_t *ps, char c, const char *not_next) {
    skip_ws(ps);
    if (ps->p[0] != c) return 0;
    while (not_next && *not_next) { if (ps->p[1] == *not_next) return 0; not_next++; }
    return 1;
}

static int p_ternary(cl_parser_t *ps, long *v);

static int fail(cl_parser_t *ps, const char *m) { if (!ps->msg) ps->msg = m; return -1; }

static int p_number(cl_parser_t *ps, long *v) {
    unsigned long r = 0;
    int base = 10, any = 0;
    const char *s;
    skip_ws(ps);
    s = ps->p;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
    else if (s[0] == '0' && (s[1] == 'b' || s[1] == 'B')) { base = 2; s += 2; }
    for (;;) {
        int d;
        char c = *s;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else break;
        if (d >= base) break;
        /* the literal 2147483648 is accepted only as the operand of unary - */
        if (r > (2147483648UL - (unsigned long)d) / (unsigned long)base) return fail(ps, E_OVER);
        r = r * (unsigned long)base + (unsigned long)d;
        any = 1;
        s++;
    }
    if (!any) return fail(ps, E_SYNTAX);
    if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '_')
        return fail(ps, E_SYNTAX);
    ps->p = s;
    if (r == 2147483648UL) { *v = CL_MIN; return 1; } /* marker: needs unary minus */
    *v = (long)r;
    return 0;
}

static int p_unary(cl_parser_t *ps, long *v) {
    int rc;
    skip_ws(ps);
    if (++ps->depth > SHCL_DEPTH_MAX) return fail(ps, E_DEPTH);
    if (*ps->p == '(') {
        ps->p++;
        if (p_ternary(ps, v) < 0) return -1;
        skip_ws(ps);
        if (*ps->p != ')') return fail(ps, E_SYNTAX);
        ps->p++;
        rc = 0;
    } else if (*ps->p == '-' || *ps->p == '+' || *ps->p == '~' || *ps->p == '!') {
        char op = *ps->p++;
        skip_ws(ps);
        if (op == '-' && *ps->p >= '0' && *ps->p <= '9') {
            const char *save = ps->p;
            long n;
            int k = p_number(ps, &n);
            if (k < 0) return -1;
            if (k == 1) { *v = CL_MIN; ps->depth--; return 0; }
            ps->p = save; /* reparse through the general path: -2**2 = -(2**2) */
        }
        if (p_unary(ps, v) < 0) return -1;
        if (op == '-') { if (*v == CL_MIN) return fail(ps, E_OVER); *v = -*v; }
        else if (op == '~') *v = ~*v;
        else if (op == '!') *v = !*v;
        rc = 0;
    } else {
        rc = p_number(ps, v);
        if (rc == 1) return fail(ps, E_OVER);
        if (rc < 0) return -1;
    }
    /* power binds tighter than unary on its left operand, right associative */
    if (peek2(ps, "**")) {
        long e, r = 1, b = *v;
        ps->p += 2;
        if (p_unary(ps, &e) < 0) return -1;
        if (e < 0) return fail(ps, E_POW);
        if (b == 0) r = e == 0 ? 1 : 0;
        else if (b == 1) r = 1;
        else if (b == -1) r = (e % 2) ? -1 : 1;
        else {
            /* |b| >= 2: at most 31 rounds before the overflow check stops it */
            while (e > 0) {
                if (ck_mul(r, b, &r) < 0) return fail(ps, E_OVER);
                e--;
            }
        }
        *v = r;
    }
    ps->depth--;
    return 0;
}

static int p_mul(cl_parser_t *ps, long *v) {
    if (p_unary(ps, v) < 0) return -1;
    for (;;) {
        long r;
        int k;
        char op;
        skip_ws(ps);
        op = *ps->p;
        if (!(op == '*' && ps->p[1] != '*') && op != '/' && op != '%') return 0;
        ps->p++;
        if (p_unary(ps, &r) < 0) return -1;
        if (op == '*') k = ck_mul(*v, r, v);
        else k = op == '/' ? ck_div(*v, r, v, 0) : ck_div(*v, r, 0, v);
        if (k == -2) return fail(ps, E_DIV);
        if (k < 0) return fail(ps, E_OVER);
    }
}

static int p_add(cl_parser_t *ps, long *v) {
    if (p_mul(ps, v) < 0) return -1;
    for (;;) {
        long r;
        char op;
        skip_ws(ps);
        op = *ps->p;
        if (op != '+' && op != '-') return 0;
        ps->p++;
        if (p_mul(ps, &r) < 0) return -1;
        if ((op == '+' ? ck_add(*v, r, v) : ck_sub(*v, r, v)) < 0) return fail(ps, E_OVER);
    }
}

static int p_shift(cl_parser_t *ps, long *v) {
    if (p_add(ps, v) < 0) return -1;
    for (;;) {
        long r;
        int left;
        if (peek2(ps, "<<")) left = 1;
        else if (peek2(ps, ">>")) left = 0;
        else return 0;
        ps->p += 2;
        if (p_add(ps, &r) < 0) return -1;
        if (r < 0 || r > 31) return fail(ps, E_SHIFT);
        if (left) {
            long lim = CL_MAX >> r;
            if (*v > lim || *v < -lim - 1) return fail(ps, E_OVER);
            *v = (long)((unsigned long)*v << r);
        } else {
            *v = *v >> r; /* arithmetic shift, as gcc does for signed */
        }
    }
}

static int p_rel(cl_parser_t *ps, long *v) {
    if (p_shift(ps, v) < 0) return -1;
    for (;;) {
        long r;
        int op;
        if (peek2(ps, "<=")) op = 1;
        else if (peek2(ps, ">=")) op = 2;
        else if (peek1(ps, '<', "<")) op = 3;
        else if (peek1(ps, '>', ">")) op = 4;
        else return 0;
        ps->p += op <= 2 ? 2 : 1;
        if (p_shift(ps, &r) < 0) return -1;
        *v = op == 1 ? *v <= r : op == 2 ? *v >= r : op == 3 ? *v < r : *v > r;
    }
}

static int p_eq(cl_parser_t *ps, long *v) {
    if (p_rel(ps, v) < 0) return -1;
    for (;;) {
        long r;
        int ne;
        if (peek2(ps, "==")) ne = 0;
        else if (peek2(ps, "!=")) ne = 1;
        else return 0;
        ps->p += 2;
        if (p_rel(ps, &r) < 0) return -1;
        *v = ne ? *v != r : *v == r;
    }
}

static int p_band(cl_parser_t *ps, long *v) {
    if (p_eq(ps, v) < 0) return -1;
    while (peek1(ps, '&', "&")) {
        long r;
        ps->p++;
        if (p_eq(ps, &r) < 0) return -1;
        *v &= r;
    }
    return 0;
}
static int p_bxor(cl_parser_t *ps, long *v) {
    if (p_band(ps, v) < 0) return -1;
    while (peek1(ps, '^', 0)) {
        long r;
        ps->p++;
        if (p_band(ps, &r) < 0) return -1;
        *v ^= r;
    }
    return 0;
}
static int p_bor(cl_parser_t *ps, long *v) {
    if (p_bxor(ps, v) < 0) return -1;
    while (peek1(ps, '|', "|")) {
        long r;
        ps->p++;
        if (p_bxor(ps, &r) < 0) return -1;
        *v |= r;
    }
    return 0;
}
/* && and || evaluate both sides (errors on the right side still count);
 * the value follows C. */
static int p_land(cl_parser_t *ps, long *v) {
    if (p_bor(ps, v) < 0) return -1;
    while (peek2(ps, "&&")) {
        long r;
        ps->p += 2;
        if (p_bor(ps, &r) < 0) return -1;
        *v = *v && r;
    }
    return 0;
}
static int p_lor(cl_parser_t *ps, long *v) {
    if (p_land(ps, v) < 0) return -1;
    while (peek2(ps, "||")) {
        long r;
        ps->p += 2;
        if (p_land(ps, &r) < 0) return -1;
        *v = *v || r;
    }
    return 0;
}
static int p_ternary(cl_parser_t *ps, long *v) {
    long a, b;
    if (++ps->depth > SHCL_DEPTH_MAX) return fail(ps, E_DEPTH);
    if (p_lor(ps, v) < 0) return -1;
    if (peek1(ps, '?', 0)) {
        ps->p++;
        if (p_ternary(ps, &a) < 0) return -1;
        skip_ws(ps);
        if (*ps->p != ':') return fail(ps, E_SYNTAX);
        ps->p++;
        if (p_ternary(ps, &b) < 0) return -1;
        *v = *v ? a : b;
    }
    ps->depth--;
    return 0;
}

int shcl_eval(const char *text, long *value, const char **msg) {
    cl_parser_t ps;
    long v = 0;
    ps.p = text;
    ps.msg = 0;
    ps.depth = 0;
    if (p_ternary(&ps, &v) < 0) { *msg = ps.msg ? ps.msg : E_SYNTAX; return -1; }
    skip_ws(&ps);
    if (*ps.p) { *msg = E_SYNTAX; return -1; }
    *value = v;
    *msg = 0;
    return 0;
}

/* ================= expr ================= */

typedef struct {
    char args[24][128];
    int n, i;
    const char *msg;
    char buf[8][128]; /* result strings */
    int nbuf;
} ex_t;

typedef struct { char s[128]; } ex_val_t;

static int ex_isint(const char *s, long *v) { return parse_int(s, v) == 0; }

static void ex_set(ex_val_t *o, const char *s) {
    int i = 0;
    while (s[i] && i < 127) { o->s[i] = s[i]; i++; }
    o->s[i] = 0;
}
static void ex_setn(ex_val_t *o, long v) { fmt_long(v, o->s); }

static int ex_null(const ex_val_t *v) {
    long n;
    if (!v->s[0]) return 1;
    return ex_isint(v->s, &n) && n == 0;
}

/* S : RE, RE anchored at the start; supports literal chars, '.', 'X*',
 * '.*', '^' (literal after the anchor, as POSIX says), '\(' '\)' once.
 * Returns the matched length or the group text. */
static int re_here(const char *re, const char *s, const char **gs, const char **ge, const char **end) {
    for (;;) {
        if (!*re) { *end = s; return 1; }
        if (re[0] == '\\' && re[1] == '(') { *gs = s; re += 2; continue; }
        if (re[0] == '\\' && re[1] == ')') { *ge = s; re += 2; continue; }
        if (re[0] == '$' && !re[1]) { if (*s) return 0; *end = s; return 1; }
        {
            char c = re[0];
            int lit = 0, adv = 1;
            if (c == '\\' && re[1]) { c = re[1]; lit = 1; adv = 2; }
            if (re[adv] == '*') {
                const char *t = s;
                while (*t && (( !lit && c == '.') || *t == c)) t++;
                for (;;) {
                    const char *g0 = *gs, *g1 = *ge;
                    if (re_here(re + adv + 1, t, gs, ge, end)) return 1;
                    *gs = g0; *ge = g1;
                    if (t == s) return 0;
                    t--;
                }
            }
            if (!*s) return 0;
            if (!((!lit && c == '.') || *s == c)) return 0;
            s++;
            re += adv;
        }
    }
}

static int ex_match(const char *s, const char *re, ex_val_t *out) {
    const char *gs = 0, *ge = 0, *end = 0;
    int has_group = 0, i;
    for (i = 0; re[i]; i++) if (re[i] == '\\' && re[i + 1] == '(') has_group = 1;
    if (!re_here(re, s, &gs, &ge, &end)) {
        if (has_group) ex_set(out, ""); else ex_setn(out, 0);
        return 0;
    }
    if (has_group) {
        int n = 0;
        if (gs && ge && ge >= gs) {
            while (gs + n < ge && n < 127) { out->s[n] = gs[n]; n++; }
        }
        out->s[n] = 0;
    } else {
        ex_setn(out, (long)(end - s));
    }
    return 0;
}

static int ex_or(ex_t *e, ex_val_t *v);

static const char *ex_peek(ex_t *e) { return e->i < e->n ? e->args[e->i] : 0; }

static int ex_primary(ex_t *e, ex_val_t *v) {
    const char *t = ex_peek(e);
    if (!t) { e->msg = "argument manquant"; return -1; }
    if (!cl_strcmp(t, "(")) {
        e->i++;
        if (ex_or(e, v) < 0) return -1;
        t = ex_peek(e);
        if (!t || cl_strcmp(t, ")")) { e->msg = "')' attendu"; return -1; }
        e->i++;
        return 0;
    }
    if (!cl_strcmp(t, "length") && e->i + 1 < e->n) {
        e->i++;
        ex_setn(v, cl_strlen(e->args[e->i++]));
        return 0;
    }
    if (!cl_strcmp(t, "substr") && e->i + 3 < e->n) {
        long p, l;
        const char *s = e->args[e->i + 1];
        int len = cl_strlen(s), k = 0;
        if (!ex_isint(e->args[e->i + 2], &p) || !ex_isint(e->args[e->i + 3], &l)) {
            e->msg = "argument non entier"; return -1;
        }
        e->i += 4;
        v->s[0] = 0;
        if (p < 1 || l < 1 || p > len) return 0;
        while (p - 1 + k < len && k < l && k < 127) { v->s[k] = s[p - 1 + k]; k++; }
        v->s[k] = 0;
        return 0;
    }
    if (!cl_strcmp(t, "index") && e->i + 2 < e->n) {
        const char *s = e->args[e->i + 1], *set = e->args[e->i + 2];
        int k, j;
        long pos = 0;
        e->i += 3;
        for (k = 0; s[k] && !pos; k++)
            for (j = 0; set[j]; j++) if (s[k] == set[j]) { pos = k + 1; break; }
        ex_setn(v, pos);
        return 0;
    }
    if (!cl_strcmp(t, "match") && e->i + 2 < e->n) {
        const char *s = e->args[e->i + 1], *re = e->args[e->i + 2];
        e->i += 3;
        return ex_match(s, re, v);
    }
    if (!cl_strcmp(t, "+") && e->i + 1 < e->n) { e->i++; ex_set(v, e->args[e->i++]); return 0; }
    ex_set(v, t);
    e->i++;
    return 0;
}

static int ex_colon(ex_t *e, ex_val_t *v) {
    if (ex_primary(e, v) < 0) return -1;
    while (ex_peek(e) && !cl_strcmp(ex_peek(e), ":")) {
        ex_val_t r, m;
        e->i++;
        if (ex_primary(e, &r) < 0) return -1;
        ex_match(v->s, r.s, &m);
        *v = m;
    }
    return 0;
}

static int ex_arith(ex_t *e, ex_val_t *v, int mul) {
    if ((mul ? ex_colon(e, v) : ex_arith(e, v, 1)) < 0) return -1;
    for (;;) {
        const char *t = ex_peek(e);
        ex_val_t r;
        long a, b, out = 0;
        int k = 0;
        if (!t) return 0;
        if (mul ? (cl_strcmp(t, "*") && cl_strcmp(t, "/") && cl_strcmp(t, "%"))
                : (cl_strcmp(t, "+") && cl_strcmp(t, "-")))
            return 0;
        e->i++;
        if ((mul ? ex_colon(e, &r) : ex_arith(e, &r, 1)) < 0) return -1;
        if (!ex_isint(v->s, &a) || !ex_isint(r.s, &b)) { e->msg = "argument non entier"; return -1; }
        switch (t[0]) {
        case '+': k = ck_add(a, b, &out); break;
        case '-': k = ck_sub(a, b, &out); break;
        case '*': k = ck_mul(a, b, &out); break;
        case '/': k = ck_div(a, b, &out, 0); break;
        default: k = ck_div(a, b, 0, &out); break;
        }
        if (k == -2) { e->msg = "division par zero"; return -1; }
        if (k < 0) { e->msg = "depassement 32 bits"; return -1; }
        ex_setn(v, out);
    }
}

static int ex_cmp(ex_t *e, ex_val_t *v) {
    static const char *const ops[6] = { "=", "!=", "<", "<=", ">", ">=" };
    if (ex_arith(e, v, 0) < 0) return -1;
    for (;;) {
        const char *t = ex_peek(e);
        int op = -1, k, c;
        ex_val_t r;
        long a, b;
        if (!t) return 0;
        for (k = 0; k < 6; k++) if (!cl_strcmp(t, ops[k])) op = k;
        if (op < 0) return 0;
        e->i++;
        if (ex_arith(e, &r, 0) < 0) return -1;
        if (ex_isint(v->s, &a) && ex_isint(r.s, &b)) c = a < b ? -1 : a > b;
        else c = cl_strcmp(v->s, r.s), c = c < 0 ? -1 : c > 0;
        switch (op) {
        case 0: k = c == 0; break;
        case 1: k = c != 0; break;
        case 2: k = c < 0; break;
        case 3: k = c <= 0; break;
        case 4: k = c > 0; break;
        default: k = c >= 0; break;
        }
        ex_setn(v, k);
    }
}

static int ex_and(ex_t *e, ex_val_t *v) {
    if (ex_cmp(e, v) < 0) return -1;
    while (ex_peek(e) && !cl_strcmp(ex_peek(e), "&")) {
        ex_val_t r;
        e->i++;
        if (ex_cmp(e, &r) < 0) return -1;
        if (ex_null(v) || ex_null(&r)) ex_setn(v, 0);
    }
    return 0;
}

static int ex_or(ex_t *e, ex_val_t *v) {
    if (ex_and(e, v) < 0) return -1;
    while (ex_peek(e) && !cl_strcmp(ex_peek(e), "|")) {
        ex_val_t r;
        e->i++;
        if (ex_and(e, &r) < 0) return -1;
        if (ex_null(v)) {
            if (ex_null(&r)) ex_setn(v, 0); else *v = r;
        }
    }
    return 0;
}

static ex_t g_ex;

static int run_expr(char args[][128], int argc, shcl_out_fn out, shcl_out_fn err) {
    ex_val_t v;
    int i;
    if (argc < 1) { err("expr: argument manquant"); return 2; }
    if (argc > 24) { err("expr: trop d'arguments (24 au plus)"); return 2; }
    g_ex.n = argc;
    g_ex.i = 0;
    g_ex.msg = 0;
    for (i = 0; i < argc; i++) {
        int k = 0;
        while (args[i][k] && k < 127) { g_ex.args[i][k] = args[i][k]; k++; }
        g_ex.args[i][k] = 0;
    }
    if (ex_or(&g_ex, &v) < 0) {
        char m[96] = "expr: ";
        int k = 6, j = 0;
        while (g_ex.msg[j] && k < 94) m[k++] = g_ex.msg[j++];
        m[k] = 0;
        err(m);
        return 2;
    }
    if (g_ex.i != g_ex.n) {
        err("expr: erreur de syntaxe");
        return 2;
    }
    out(v.s);
    out("\n");
    return ex_null(&v) ? 1 : 0;
}

/* ================= calc ================= */

static int run_calc(char args[][128], int argc, shcl_out_fn out, shcl_out_fn err) {
    char text[512];
    int i, k = 0;
    long v;
    const char *msg;
    char num[16];
    if (argc < 1) { err("calc: expression manquante"); return 1; }
    for (i = 0; i < argc; i++) {
        int j = 0;
        if (i && k < 510) text[k++] = ' ';
        while (args[i][j] && k < 510) text[k++] = args[i][j++];
    }
    text[k] = 0;
    if (shcl_eval(text, &v, &msg) < 0) {
        char m[96] = "calc: ";
        int n = 6, j = 0;
        while (msg[j] && n < 94) m[n++] = msg[j++];
        m[n] = 0;
        err(m);
        return 1;
    }
    fmt_long(v, num);
    out(num);
    out("\n");
    return 0;
}

/* ================= factor ================= */

static int run_factor(char args[][128], int argc, shcl_out_fn out, shcl_out_fn err) {
    int i, rc = 0;
    if (argc < 1) { err("factor: nombre manquant"); return 1; }
    for (i = 0; i < argc; i++) {
        long n;
        unsigned long u, d;
        char num[16];
        if (parse_int(args[i], &n) < 0 || n < 1) {
            char m[160] = "factor: ";
            int k = 8, j = 0;
            while (args[i][j] && k < 140) m[k++] = args[i][j++];
            const char *t = ": entier positif 32 bits attendu";
            j = 0;
            while (t[j] && k < 158) m[k++] = t[j++];
            m[k] = 0;
            err(m);
            rc = 1;
            continue;
        }
        fmt_long(n, num);
        out(num);
        out(":");
        u = (unsigned long)n;
        for (d = 2; d * d <= u; d += (d == 2 ? 1 : 2)) {
            while (u % d == 0) {
                fmt_long((long)d, num);
                out(" ");
                out(num);
                u /= d;
            }
        }
        if (u > 1) { fmt_long((long)u, num); out(" "); out(num); }
        out("\n");
    }
    return rc;
}

int shcl_run(int prog, char args[][128], int argc, shcl_out_fn out, shcl_out_fn err) {
    switch (prog) {
    case SHCL_EXPR: return run_expr(args, argc, out, err);
    case SHCL_CALC: return run_calc(args, argc, out, err);
    case SHCL_FACTOR: return run_factor(args, argc, out, err);
    default: return 1;
    }
}
