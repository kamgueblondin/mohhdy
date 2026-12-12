/* shell_awk.c - Lot 155: integer awk (see shell_awk.h).
 *
 * Tree-walking interpreter: the program is parsed once into a node pool,
 * then BEGIN, each input record and END run over it. Values are a 32-bit
 * integer or a short string (128 bytes, truncated with a bounded copy). */
#include "shell_awk.h"
#include "shell_awknum.h"
#include "shell_sed.h"
#include "shell_more.h"
#include <stddef.h>

static int ak_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static int ak_strlen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void ak_copy(char *d, const char *s, int cap) { int i = 0; while (s[i] && i < cap - 1) { d[i] = s[i]; i++; } d[i] = 0; }

int shawk_lookup(const char *name) { return name && !ak_strcmp(name, "awk") ? 0 : -1; }

/* ---- values ---- */
#define VSTR 128
/* strnum: a field that looks numeric compares as a number (POSIX);
 * string constants and concatenations compare as strings. */
typedef struct { int isnum; int strnum; jf64 num; char str[VSTR]; } val_t;

static void fmt_long(long v, char *out) {
    char t[16];
    int n = 0, i = 0;
    unsigned long u;
    if (v < 0) { out[i++] = '-'; u = (unsigned long)(-(v + 1)) + 1UL; } else u = (unsigned long)v;
    do { t[n++] = (char)('0' + (int)(u % 10UL)); u /= 10UL; } while (u);
    while (n) out[i++] = t[--n];
    out[i] = 0;
}
/* Lot 156: numbers are binary64 (shell_awknum.c on wf_jsnum.c).
 * awk "looks numeric": blanks, a number, blanks */
static int looks_num(const char *s, jf64 *v) { return akn_looks_num(s, v); }
/* numeric value of a string: its leading number, else 0 */
static jf64 str_num(const char *s) { int u; return akn_parse_prefix(s, &u); }
static const char *conv_fmt(void);
static jf64 vnumf(const val_t *v) { return v->isnum ? v->num : str_num(v->str); }
/* an integer for positions, counts and indexes: truncated, clamped */
static long vint(const val_t *v) {
    jf64 t = jf_trunc(vnumf(v));
    if (jf_isnan(t)) return 0;
    if (jf_lt(t, jf_from_i32(-2147483647 - 1))) return -2147483647L - 1;
    if (jf_lt(jf_from_i32(2147483647), t)) return 2147483647L;
    return (long)jf_to_i32(t);
}
static void vstr(const val_t *v, char *out) { if (v->isnum) akn_num_to_str(v->num, conv_fmt(), out, VSTR); else ak_copy(out, v->str, VSTR); }
static void set_num(val_t *v, long n) { v->isnum = 1; v->strnum = 0; v->num = jf_from_i32((int32_t)n); v->str[0] = 0; }
static void set_numf(val_t *v, jf64 n) { v->isnum = 1; v->strnum = 0; v->num = n; v->str[0] = 0; }
static void set_str(val_t *v, const char *s) { v->isnum = 0; v->strnum = 0; v->num = JF_ZERO; ak_copy(v->str, s, VSTR); }
static int vtrue(const val_t *v) { return v->isnum ? !jf_iszero(v->num) : v->str[0] != 0; }

/* ---- lexer ---- */
enum {
    T_EOF, T_NUM, T_STR, T_RE, T_NAME, T_FUNC, T_BEGIN, T_END, T_PRINT, T_PRINTF, T_IF, T_ELSE,
    T_WHILE, T_FOR, T_NEXT, T_EXIT, T_LBRACE, T_RBRACE, T_LPAREN, T_RPAREN, T_SEMI, T_NL, T_COMMA,
    T_DOLLAR, T_ASSIGN, T_ADDA, T_SUBA, T_MULA, T_DIVA, T_MODA, T_INC, T_DEC, T_PLUS, T_MINUS, T_MUL,
    T_DIV, T_MOD, T_LT, T_LE, T_GT, T_GE, T_EQ, T_NE, T_MATCH, T_NOMATCH, T_AND, T_OR, T_NOT,
    T_QUEST, T_COLON,
    T_LBRACK, T_RBRACK, T_IN, T_DELETE,  /* Lot 156: arrays */
    T_FUNCTION, T_RETURN,                /* Lot 156: user functions */
    T_APPEND, T_GETLINE, T_PIPE,         /* Lot 156: >>, getline and cmd | getline */
    T_POW, T_POWA                        /* Lot 156: ^ ** and ^= **= */
};

typedef struct { int t; long num; jf64 f; char s[VSTR]; } tok_t;

typedef struct {
    const char *p;
    tok_t tok;
    const char *err;
    int prev_value; /* last token could end a value: '/' is division */
} lex_t;

/* Lot 156: sprintf, sub, gsub, match and int join the POSIX built-ins */
#define AK_NFUNCS 21
static const char *const g_funcs[AK_NFUNCS] = { "length", "substr", "index", "toupper", "tolower", "split",
                                                "sprintf", "sub", "gsub", "match", "int",
                                                "sin", "cos", "atan2", "exp", "log", "sqrt", "rand", "srand",
                                                "close", "system" };

static void lex_next(lex_t *L) {
    const char *p = L->p;
    tok_t *t = &L->tok;
    t->s[0] = 0;
    while (*p == ' ' || *p == '\t' || (*p == '\\' && p[1] == '\n')) p += *p == '\\' ? 2 : 1;
    if (*p == '#') while (*p && *p != '\n') p++;
    if (!*p) { t->t = T_EOF; L->p = p; return; }
    if (*p == '\n') { t->t = T_NL; L->p = p + 1; L->prev_value = 0; return; }
    if ((*p >= '0' && *p <= '9') || (*p == '.' && p[1] >= '0' && p[1] <= '9')) {
        /* Lot 156: decimal numbers with a fraction and an exponent */
        int used;
        t->f = akn_parse_prefix(p, &used);
        t->t = T_NUM; t->num = 0; L->p = p + used; L->prev_value = 1; return;
    }
    if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '_') {
        int k = 0, i;
        while (((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_') && k < 31)
            t->s[k++] = *p++;
        t->s[k] = 0;
        L->p = p;
        L->prev_value = 1;
        t->t = T_NAME;
        t->num = *p == '(';     /* Lot 156: name( with no blank: a user function call */
        if (!ak_strcmp(t->s, "BEGIN")) t->t = T_BEGIN;
        else if (!ak_strcmp(t->s, "END")) t->t = T_END;
        else if (!ak_strcmp(t->s, "print")) { t->t = T_PRINT; L->prev_value = 0; }
        else if (!ak_strcmp(t->s, "printf")) { t->t = T_PRINTF; L->prev_value = 0; }
        else if (!ak_strcmp(t->s, "getline")) t->t = T_GETLINE;
        else if (!ak_strcmp(t->s, "if")) t->t = T_IF;
        else if (!ak_strcmp(t->s, "else")) t->t = T_ELSE;
        else if (!ak_strcmp(t->s, "while")) t->t = T_WHILE;
        else if (!ak_strcmp(t->s, "for")) t->t = T_FOR;
        else if (!ak_strcmp(t->s, "next")) t->t = T_NEXT;
        else if (!ak_strcmp(t->s, "exit")) t->t = T_EXIT;
        else if (!ak_strcmp(t->s, "function") || !ak_strcmp(t->s, "func")) t->t = T_FUNCTION;
        else if (!ak_strcmp(t->s, "return")) { t->t = T_RETURN; L->prev_value = 0; }
        else if (!ak_strcmp(t->s, "in")) { t->t = T_IN; L->prev_value = 0; }
        else if (!ak_strcmp(t->s, "delete")) { t->t = T_DELETE; L->prev_value = 0; }
        else for (i = 0; i < AK_NFUNCS; i++) if (!ak_strcmp(t->s, g_funcs[i])) { t->t = T_FUNC; t->num = i; }
        return;
    }
    if (*p == '"') {
        int k = 0;
        p++;
        while (*p && *p != '"') {
            char c = *p++;
            if (c == '\\' && *p) {
                c = *p++;
                c = c == 'n' ? '\n' : c == 't' ? '\t' : c;
            }
            if (k < VSTR - 1) t->s[k++] = c;
        }
        if (*p != '"') { L->err = "chaine non terminee"; t->t = T_EOF; L->p = p; return; }
        t->s[k] = 0;
        t->t = T_STR; L->p = p + 1; L->prev_value = 1; return;
    }
    if (*p == '/' && !L->prev_value) {
        int k = 0;
        p++;
        while (*p && *p != '/' && *p != '\n') {
            if (*p == '\\' && p[1] == '/') { if (k < VSTR - 1) t->s[k++] = '/'; p += 2; continue; }
            if (k < VSTR - 1) t->s[k++] = *p;
            p++;
        }
        if (*p != '/') { L->err = "expression reguliere non terminee"; t->t = T_EOF; L->p = p; return; }
        t->s[k] = 0;
        t->t = T_RE; L->p = p + 1; L->prev_value = 1; return;
    }
    {
        int two = 1;
        char c = p[0], d = p[1];
        L->prev_value = 0;
        if (c == '+' && d == '+') { t->t = T_INC; L->prev_value = 1; }
        else if (c == '-' && d == '-') { t->t = T_DEC; L->prev_value = 1; }
        else if (c == '+' && d == '=') t->t = T_ADDA;
        else if (c == '-' && d == '=') t->t = T_SUBA;
        else if (c == '*' && d == '*' && p[2] == '=') { t->t = T_POWA; L->p = p + 3; return; }
        else if (c == '*' && d == '*') t->t = T_POW;
        else if (c == '^' && d == '=') t->t = T_POWA;
        else if (c == '*' && d == '=') t->t = T_MULA;
        else if (c == '/' && d == '=') t->t = T_DIVA;
        else if (c == '%' && d == '=') t->t = T_MODA;
        else if (c == '<' && d == '=') t->t = T_LE;
        else if (c == '>' && d == '=') t->t = T_GE;
        else if (c == '>' && d == '>') t->t = T_APPEND;
        else if (c == '=' && d == '=') t->t = T_EQ;
        else if (c == '!' && d == '=') t->t = T_NE;
        else if (c == '!' && d == '~') t->t = T_NOMATCH;
        else if (c == '&' && d == '&') t->t = T_AND;
        else if (c == '|' && d == '|') t->t = T_OR;
        else {
            two = 0;
            switch (c) {
            case '{': t->t = T_LBRACE; break;
            case '|': t->t = T_PIPE; break;
            case '}': t->t = T_RBRACE; break;
            case '(': t->t = T_LPAREN; break;
            case ')': t->t = T_RPAREN; L->prev_value = 1; break;
            case ';': t->t = T_SEMI; break;
            case ',': t->t = T_COMMA; break;
            case '$': t->t = T_DOLLAR; break;
            case '=': t->t = T_ASSIGN; break;
            case '+': t->t = T_PLUS; break;
            case '-': t->t = T_MINUS; break;
            case '*': t->t = T_MUL; break;
            case '/': t->t = T_DIV; break;
            case '%': t->t = T_MOD; break;
            case '^': t->t = T_POW; break;
            case '<': t->t = T_LT; break;
            case '>': t->t = T_GT; break;
            case '~': t->t = T_MATCH; break;
            case '!': t->t = T_NOT; break;
            case '?': t->t = T_QUEST; break;
            case ':': t->t = T_COLON; break;
            case '[': t->t = T_LBRACK; break;
            case ']': t->t = T_RBRACK; L->prev_value = 1; break;
            default: L->err = "caractere inattendu"; t->t = T_EOF; L->p = p; return;
            }
        }
        L->p = p + (two ? 2 : 1);
    }
}

/* ---- AST ---- */
enum {
    N_NUM, N_STR, N_RE, N_VAR, N_FIELD, N_ASSIGN, N_PREINC, N_POSTINC, N_BIN, N_CONCAT, N_MATCH,
    N_AND, N_OR, N_NOT, N_NEG, N_COND, N_CALL,
    N_PRINT, N_PRINTF, N_IF, N_WHILE, N_FOR, N_BLOCK, N_NEXT, N_EXIT, N_EXPR,
    N_ELEM, N_IN, N_FORIN, N_DELETE,  /* Lot 156: arrays */
    N_LOCAL, N_UCALL, N_RETURN,       /* Lot 156: user functions */
    N_GETLINE                         /* Lot 156: a: target or -1, b: file or -1, c: command or -1 */
};

#define NODES_MAX 1024
typedef struct {
    unsigned char k, op;
    int a, b, c, d;   /* children */
    int next;         /* next statement / argument */
    long num;
    int str;          /* string pool offset */
    jf64 f;           /* Lot 156: the value of N_NUM */
} node_t;

static node_t g_n[NODES_MAX];
static int g_nn;
static char g_pool[4096];
static int g_pl;

static char g_var_name[SHAWK_VARS_MAX][32];
static val_t g_var[SHAWK_VARS_MAX];
static int g_nvar;

/* Lot 156: associative arrays (bounded pool shared by every array) */
typedef struct { int used, arr; char key[SHAWK_KEY_MAX]; val_t v; } elem_t;
static elem_t g_el[SHAWK_ELEMS_MAX];
static int g_nel;
static const char *g_rerr;
static void arr_reset(void) { g_nel = 0; }

/* Lot 156: user functions. Parameters are locals (scalars only: an
 * Lot 156: array parameters by reference), a frame per call, bounded depth. */
#define FN_MAX 16
#define FN_PARAMS 8
#define FN_DEPTH 32
/* Lot 156: parr: bit i set when parameter i is used as an array (then
 * it is passed by reference, or is a local array when no argument is
 * given); lo..hi: the nodes of the body (for the propagation of parr
 * through calls) */
typedef struct { char name[32]; int nparams; char params[FN_PARAMS][32]; int body; int defined; int parr; int lo, hi; } ufn_t;
static ufn_t g_fn[FN_MAX];
static int g_nfn;
static int g_cur_fn = -1;         /* the function being parsed */
static val_t g_frame[FN_DEPTH][FN_PARAMS];
/* Lot 156: the array each parameter of a frame stands for (-1: none) */
static int g_aref[FN_DEPTH][FN_PARAMS];
#define AK_LOCAL_ARR(depth, slot) (SHAWK_VARS_MAX + (depth) * FN_PARAMS + (slot))
static int g_depth;
static int g_ret;
static val_t g_retval;
static int fn_index(const char *name) {
    int i;
    for (i = 0; i < g_nfn; i++) if (!ak_strcmp(g_fn[i].name, name)) return i;
    if (g_nfn >= FN_MAX) return -1;
    ak_copy(g_fn[g_nfn].name, name, 32);
    g_fn[g_nfn].nparams = 0;
    g_fn[g_nfn].body = -1;
    g_fn[g_nfn].defined = 0;
    g_fn[g_nfn].parr = 0;
    g_fn[g_nfn].lo = g_fn[g_nfn].hi = 0;
    return g_nfn++;
}
static int param_index(const char *name) {
    int i;
    if (g_cur_fn < 0) return -1;
    for (i = 0; i < g_fn[g_cur_fn].nparams; i++) if (!ak_strcmp(g_fn[g_cur_fn].params[i], name)) return i;
    return -1;
}

/* Lot 156: an array name: a global (its variable index, >= 0) or a
 * parameter of the function being parsed (-(index + 1)), marked as
 * used as an array */
static int var_index(const char *name);
static int arr_name(const char *name) {
    int pi = param_index(name);
    if (pi >= 0) { g_fn[g_cur_fn].parr |= 1 << pi; return -(pi + 1); }
    return var_index(name);
}

typedef struct { int kind; int pattern; int action; } rule_t; /* kind 0 normal, 1 BEGIN, 2 END */
static rule_t g_rules[32];
static int g_nrules;

static lex_t g_L;
static const char *E_SYN = "erreur de syntaxe";

static int nnew(int k) {
    node_t *x;
    if (g_nn >= NODES_MAX) { g_L.err = "programme trop long"; return -1; }
    x = &g_n[g_nn];
    x->k = (unsigned char)k; x->op = 0; x->a = x->b = x->c = x->d = -1; x->next = -1; x->num = 0; x->str = -1;
    return g_nn++;
}
static int pool_add(const char *s) {
    int n = ak_strlen(s), at = g_pl;
    if (g_pl + n + 1 > (int)sizeof(g_pool)) { g_L.err = "programme trop long"; return -1; }
    ak_copy(g_pool + g_pl, s, n + 1);
    g_pl += n + 1;
    return at;
}
static int var_index(const char *name) {
    int i;
    for (i = 0; i < g_nvar; i++) if (!ak_strcmp(g_var_name[i], name)) return i;
    if (g_nvar >= SHAWK_VARS_MAX) { g_L.err = "plus de 64 variables"; return -1; }
    ak_copy(g_var_name[g_nvar], name, 32);
    set_str(&g_var[g_nvar], "");
    return g_nvar++;
}

#define TK (g_L.tok.t)
static int accept(int t) { if (TK == t) { lex_next(&g_L); return 1; } return 0; }
static int expect(int t) { if (TK == t) { lex_next(&g_L); return 0; } if (!g_L.err) g_L.err = E_SYN; return -1; }
static void skip_nl(void) { while (TK == T_NL || TK == T_SEMI) lex_next(&g_L); }
static void skip_only_nl(void) { while (TK == T_NL) lex_next(&g_L); }

static int p_expr(int no_gt);
static int p_ternary(int no_gt);
static int p_pow(int no_gt);
static int bin_(int op, int a, int b);

/* Lot 156: [expr, expr...] after an array name: the subscript list */
static int p_subscripts(void) {
    int first = -1, last = -1;
    lex_next(&g_L);
    for (;;) {
        int e = p_expr(0);
        if (e < 0) return -1;
        if (last < 0) first = e; else g_n[last].next = e;
        last = e;
        if (!accept(T_COMMA)) break;
    }
    if (expect(T_RBRACK) < 0) return -1;
    return first;
}

static int is_lvalue(int x) { return g_n[x].k == N_VAR || g_n[x].k == N_FIELD || g_n[x].k == N_ELEM || g_n[x].k == N_LOCAL; }

static int p_primary(int no_gt) {
    int x;
    switch (TK) {
    case T_NUM: x = nnew(N_NUM); if (x < 0) return -1; g_n[x].f = g_L.tok.f; lex_next(&g_L); return x;
    case T_STR: x = nnew(N_STR); if (x < 0) return -1; g_n[x].str = pool_add(g_L.tok.s); lex_next(&g_L); return x;
    case T_RE: x = nnew(N_RE); if (x < 0) return -1; g_n[x].str = pool_add(g_L.tok.s); lex_next(&g_L); return x;
    case T_LPAREN:
        lex_next(&g_L);
        x = p_expr(0);
        if (x < 0) return -1;
        if (TK == T_COMMA) {
            /* Lot 156: (i, j) in array: a grouped subscript list */
            int last = x, y, v;
            while (accept(T_COMMA)) {
                y = p_expr(0);
                if (y < 0) return -1;
                g_n[last].next = y;
                last = y;
            }
            if (expect(T_RPAREN) < 0) return -1;
            if (TK != T_IN) { g_L.err = "liste (a, b) hors de in"; return -1; }
            lex_next(&g_L);
            if (TK != T_NAME) { g_L.err = "nom de tableau attendu apres in"; return -1; }
            v = arr_name(g_L.tok.s);
            if (v < 0 && g_L.err) return -1;
            lex_next(&g_L);
            y = nnew(N_IN); if (y < 0) return -1;
            g_n[y].a = x; g_n[y].num = v;
            return y;
        }
        if (expect(T_RPAREN) < 0) return -1;
        return x;
    case T_GETLINE: {
        /* Lot 156: getline [lvalue] [< file] */
        int e;
        x = nnew(N_GETLINE); if (x < 0) return -1;
        g_n[x].a = -1; g_n[x].b = -1;
        lex_next(&g_L);
        if (TK == T_NAME || TK == T_DOLLAR) {
            e = p_primary(no_gt);
            if (e < 0) return -1;
            if (!is_lvalue(e)) { g_L.err = "getline: variable attendue"; return -1; }
            g_n[x].a = e;
        }
        if (TK == T_LT) {
            lex_next(&g_L);
            e = p_primary(no_gt);
            if (e < 0) return -1;
            g_n[x].b = e;
        }
        return x;
    }
    case T_DOLLAR: {
        int e;
        lex_next(&g_L);
        x = nnew(N_FIELD); if (x < 0) return -1;
        if (TK == T_LPAREN) { lex_next(&g_L); e = p_expr(0); if (e < 0 || expect(T_RPAREN) < 0) return -1; }
        else e = p_primary(no_gt);
        if (e < 0) return -1;
        g_n[x].a = e;
        return x;
    }
    case T_NAME: {
        int v, pi;
        if (g_L.tok.num) {
            /* Lot 156: f(args), a user function (defined before or after) */
            int f = fn_index(g_L.tok.s), last = -1, nargs = 0;
            if (f < 0) { g_L.err = "plus de 16 fonctions"; return -1; }
            x = nnew(N_UCALL); if (x < 0) return -1;
            g_n[x].num = f;
            lex_next(&g_L);
            if (expect(T_LPAREN) < 0) return -1;
            if (TK != T_RPAREN) {
                for (;;) {
                    int e = p_ternary(0);
                    if (e < 0) return -1;
                    if (last < 0) g_n[x].a = e; else g_n[last].next = e;
                    last = e;
                    nargs++;
                    if (!accept(T_COMMA)) break;
                }
            }
            if (expect(T_RPAREN) < 0) return -1;
            if (nargs > FN_PARAMS) { g_L.err = "plus de 8 arguments"; return -1; }
            g_n[x].c = nargs;
            return x;
        }
        pi = param_index(g_L.tok.s);
        if (pi >= 0) {
            x = nnew(N_LOCAL); if (x < 0) return -1;
            g_n[x].num = pi;
            lex_next(&g_L);
            if (TK == T_LBRACK) {
                /* Lot 156: p[i] on a parameter: an array parameter */
                int sb = p_subscripts();
                if (sb < 0) return -1;
                g_fn[g_cur_fn].parr |= 1 << pi;
                g_n[x].k = N_ELEM;
                g_n[x].num = -(pi + 1);
                g_n[x].a = sb;
            }
            return x;
        }
        v = var_index(g_L.tok.s);
        if (v < 0) return -1;
        x = nnew(N_VAR); if (x < 0) return -1;
        g_n[x].num = v;
        lex_next(&g_L);
        if (TK == T_LBRACK) {
            /* Lot 156: a[i] or a[i, j] (subscripts joined by SUBSEP) */
            int sub = p_subscripts();
            if (sub < 0) return -1;
            g_n[x].k = N_ELEM;
            g_n[x].a = sub;
        }
        return x;
    }
    case T_FUNC: {
        int f = (int)g_L.tok.num, nargs = 0, last = -1;
        x = nnew(N_CALL); if (x < 0) return -1;
        g_n[x].num = f;
        lex_next(&g_L);
        if (accept(T_LPAREN)) {
            if (TK != T_RPAREN) {
                for (;;) {
                    int e = p_ternary(0);
                    if (e < 0) return -1;
                    if (last < 0) g_n[x].a = e; else g_n[last].next = e;
                    last = e;
                    nargs++;
                    if (!accept(T_COMMA)) break;
                }
            }
            if (expect(T_RPAREN) < 0) return -1;
        }
        {
            static const int lo[AK_NFUNCS] = { 0, 2, 2, 1, 1, 2, 1, 2, 2, 2, 1, 1, 1, 2, 1, 1, 1, 0, 0, 1, 1 };
            static const int hi[AK_NFUNCS] = { 1, 3, 2, 1, 1, 3, 16, 3, 3, 2, 1, 1, 1, 2, 1, 1, 1, 0, 1, 1, 1 };
            if (nargs < lo[f] || nargs > hi[f]) { g_L.err = "nombre d'arguments invalide"; return -1; }
            if (f == 5 && g_cur_fn >= 0) {
                /* Lot 156: split(s, p) on a parameter makes it an array parameter */
                int an = g_n[g_n[x].a].next;
                if (an >= 0 && g_n[an].k == N_LOCAL) g_fn[g_cur_fn].parr |= 1 << g_n[an].num;
            }
            if (f == 7 || f == 8) {
                /* sub/gsub: the target (third argument) must be assignable */
                int tn = g_n[g_n[x].a].next;
                tn = tn >= 0 ? g_n[tn].next : -1;
                if (tn >= 0 && !is_lvalue(tn)) { g_L.err = "sub/gsub: la cible doit etre une variable"; return -1; }
            }
        }
        g_n[x].c = nargs;
        return x;
    }
    case T_INC: case T_DEC: {
        int op = TK == T_INC ? 1 : -1, e;
        lex_next(&g_L);
        e = p_primary(no_gt);
        if (e < 0) return -1;
        if (!is_lvalue(e)) { g_L.err = "++ ou -- sur une non-variable"; return -1; }
        x = nnew(N_PREINC); if (x < 0) return -1;
        g_n[x].a = e; g_n[x].num = op;
        return x;
    }
    case T_MINUS: case T_PLUS: case T_NOT: {
        int t = TK, e;
        lex_next(&g_L);
        e = p_pow(no_gt);           /* Lot 156: -2^2 is -(2^2) */
        if (e < 0) return -1;
        if (t == T_PLUS) { x = nnew(N_NEG); if (x < 0) return -1; g_n[x].a = e; g_n[x].num = 1; return x; }
        x = nnew(t == T_MINUS ? N_NEG : N_NOT); if (x < 0) return -1;
        g_n[x].a = e;
        return x;
    }
    default:
        if (!g_L.err) g_L.err = E_SYN;
        return -1;
    }
}

static int bin(int op, int a, int b) { return bin_(op, a, b); }
static int p_postfix(int no_gt) {
    int x = p_primary(no_gt);
    if (x < 0) return -1;
    if ((TK == T_INC || TK == T_DEC) && is_lvalue(x)) {
        int y = nnew(N_POSTINC);
        if (y < 0) return -1;
        g_n[y].a = x; g_n[y].num = TK == T_INC ? 1 : -1;
        lex_next(&g_L);
        return y;
    }
    return x;
}

static int bin_(int op, int a, int b) {
    int x = nnew(N_BIN);
    if (x < 0) return -1;
    g_n[x].op = (unsigned char)op; g_n[x].a = a; g_n[x].b = b;
    return x;
}

/* Lot 156: exponentiation, right-associative, above the unary
 * operators on its left (-2^2 is -4) but taking one on its right (2^-1) */
static int p_pow(int no_gt) {
    int x = p_postfix(no_gt);
    if (x >= 0 && TK == T_POW) {
        int y;
        lex_next(&g_L);
        if (TK == T_MINUS || TK == T_PLUS || TK == T_NOT) y = p_primary(no_gt);   /* unary, itself on p_pow */
        else y = p_pow(no_gt);
        if (y < 0) return -1;
        x = bin(T_POW, x, y);
    }
    return x;
}

static int p_mul(int no_gt) {
    int x = p_pow(no_gt);
    while (x >= 0 && (TK == T_MUL || TK == T_DIV || TK == T_MOD)) {
        int op = TK, y;
        lex_next(&g_L);
        y = p_pow(no_gt);
        if (y < 0) return -1;
        x = bin(op, x, y);
    }
    return x;
}
static int p_add(int no_gt) {
    int x = p_mul(no_gt);
    while (x >= 0 && (TK == T_PLUS || TK == T_MINUS)) {
        int op = TK, y;
        lex_next(&g_L);
        y = p_mul(no_gt);
        if (y < 0) return -1;
        x = bin(op, x, y);
    }
    return x;
}
static int starts_value(void) {
    return TK == T_NUM || TK == T_STR || TK == T_NAME || TK == T_DOLLAR || TK == T_FUNC || TK == T_LPAREN ||
           TK == T_NOT || TK == T_INC || TK == T_DEC || TK == T_MINUS;
}
static int p_concat(int no_gt) {
    int x = p_add(no_gt);
    while (x >= 0 && starts_value() && TK != T_MINUS) {
        int y = p_add(no_gt), c;
        if (y < 0) return -1;
        c = nnew(N_CONCAT);
        if (c < 0) return -1;
        g_n[c].a = x; g_n[c].b = y;
        x = c;
    }
    return x;
}
/* Lot 156: cmd | getline [lvalue]. The command is the concatenation on
 * the left (awk grammar: "echo " x | getline); print | cmd is not
 * available, so a | not followed by getline is an error. */
static int p_pipe_getline(int x, int no_gt) {
    while (x >= 0 && TK == T_PIPE) {
        int g;
        const char *save = g_L.p;
        tok_t st = g_L.tok;
        int pv = g_L.prev_value;
        lex_next(&g_L);
        if (TK != T_GETLINE) {
            /* print ... | cmd: the | belongs to the print statement */
            if (no_gt) { g_L.p = save; g_L.tok = st; g_L.prev_value = pv; return x; }
            g_L.err = "| : getline attendu";
            return -1;
        }
        g = nnew(N_GETLINE); if (g < 0) return -1;
        g_n[g].c = x;
        lex_next(&g_L);
        if (TK == T_NAME || TK == T_DOLLAR) {
            int e = p_primary(no_gt);
            if (e < 0) return -1;
            if (!is_lvalue(e)) { g_L.err = "getline: variable attendue"; return -1; }
            g_n[g].a = e;
        }
        x = g;
    }
    return x;
}
static int p_cmp(int no_gt) {
    int x = p_pipe_getline(p_concat(no_gt), no_gt);
    while (x >= 0 && (TK == T_LT || TK == T_LE || (TK == T_GT && !no_gt) || TK == T_GE || TK == T_EQ || TK == T_NE)) {
        int op = TK, y;
        lex_next(&g_L);
        y = p_concat(no_gt);
        if (y < 0) return -1;
        x = bin(op, x, y);
    }
    return x;
}
static int p_match(int no_gt) {
    int x = p_cmp(no_gt);
    while (x >= 0 && (TK == T_MATCH || TK == T_NOMATCH)) {
        int neg = TK == T_NOMATCH, y, m;
        lex_next(&g_L);
        y = p_cmp(no_gt);
        if (y < 0) return -1;
        m = nnew(N_MATCH);
        if (m < 0) return -1;
        g_n[m].a = x; g_n[m].b = y; g_n[m].num = neg;
        x = m;
    }
    return x;
}
/* Lot 156: (expr) in array, between ~ and && (POSIX precedence) */
static int p_in(int no_gt) {
    int x = p_match(no_gt);
    while (x >= 0 && TK == T_IN) {
        int y, v;
        lex_next(&g_L);
        if (TK != T_NAME) { g_L.err = "nom de tableau attendu apres in"; return -1; }
        v = arr_name(g_L.tok.s);
        if (v < 0 && g_L.err) return -1;
        lex_next(&g_L);
        y = nnew(N_IN); if (y < 0) return -1;
        g_n[y].a = x; g_n[y].num = v;
        x = y;
    }
    return x;
}
static int p_and(int no_gt) {
    int x = p_in(no_gt);
    while (x >= 0 && TK == T_AND) {
        int y, a;
        lex_next(&g_L);
        skip_only_nl();
        y = p_in(no_gt);
        if (y < 0) return -1;
        a = nnew(N_AND); if (a < 0) return -1;
        g_n[a].a = x; g_n[a].b = y;
        x = a;
    }
    return x;
}
static int p_or(int no_gt) {
    int x = p_and(no_gt);
    while (x >= 0 && TK == T_OR) {
        int y, a;
        lex_next(&g_L);
        skip_only_nl();
        y = p_and(no_gt);
        if (y < 0) return -1;
        a = nnew(N_OR); if (a < 0) return -1;
        g_n[a].a = x; g_n[a].b = y;
        x = a;
    }
    return x;
}
static int p_ternary(int no_gt) {
    int x = p_or(no_gt);
    if (x >= 0 && TK == T_QUEST) {
        int a, b, c;
        lex_next(&g_L);
        a = p_ternary(no_gt);
        if (a < 0 || expect(T_COLON) < 0) return -1;
        b = p_ternary(no_gt);
        if (b < 0) return -1;
        c = nnew(N_COND); if (c < 0) return -1;
        g_n[c].a = x; g_n[c].b = a; g_n[c].c = b;
        x = c;
    }
    return x;
}
static int p_expr(int no_gt) {
    int x = p_ternary(no_gt);
    if (x < 0) return -1;
    if (TK == T_ASSIGN || TK == T_ADDA || TK == T_SUBA || TK == T_MULA || TK == T_DIVA || TK == T_MODA || TK == T_POWA) {
        int op = TK, y, a;
        if (!is_lvalue(x)) { g_L.err = "affectation a une non-variable"; return -1; }
        lex_next(&g_L);
        y = p_expr(no_gt);
        if (y < 0) return -1;
        a = nnew(N_ASSIGN); if (a < 0) return -1;
        g_n[a].op = (unsigned char)op; g_n[a].a = x; g_n[a].b = y;
        return a;
    }
    return x;
}

static int p_stmt(void);

static int p_block(void) {
    int b = nnew(N_BLOCK), last = -1;
    if (b < 0 || expect(T_LBRACE) < 0) return -1;
    skip_nl();
    while (TK != T_RBRACE) {
        int s;
        if (TK == T_EOF) { if (!g_L.err) g_L.err = "} manquant"; return -1; }
        s = p_stmt();
        if (s < 0) return -1;
        if (last < 0) g_n[b].a = s; else g_n[last].next = s;
        last = s;
        skip_nl();
    }
    lex_next(&g_L);
    return b;
}

static int p_simple_or_block(void) {
    skip_only_nl();
    if (TK == T_LBRACE) return p_block();
    return p_stmt();
}

static int end_stmt(void) {
    if (TK == T_SEMI || TK == T_NL) { lex_next(&g_L); return 0; }
    if (TK == T_RBRACE || TK == T_EOF) return 0;
    if (!g_L.err) g_L.err = E_SYN;
    return -1;
}

static int p_stmt(void) {
    int x;
    switch (TK) {
    case T_LBRACE: return p_block();
    case T_PRINT: case T_PRINTF: {
        int k = TK == T_PRINT ? N_PRINT : N_PRINTF, last = -1, paren = 0;
        lex_next(&g_L);
        x = nnew(k); if (x < 0) return -1;
        if (TK == T_LPAREN) {
            /* "print (a, b)" is a parenthesised list only when the closing
             * parenthesis ends the statement; otherwise "(2 < 10) ? ..."
             * is an ordinary expression: parse again from the saved state. */
            const char *save = g_L.p;
            tok_t st = g_L.tok;
            int pv = g_L.prev_value, nn = g_nn, depth = 0, ok = 0;
            lex_next(&g_L);
            for (;;) {
                if (TK == T_EOF || TK == T_NL) break;
                if (TK == T_LPAREN) depth++;
                if (TK == T_RPAREN) {
                    if (!depth) {
                        lex_next(&g_L);
                        ok = TK == T_SEMI || TK == T_NL || TK == T_RBRACE || TK == T_EOF || TK == T_GT ||
                             TK == T_APPEND || TK == T_PIPE;
                        break;
                    }
                    depth--;
                }
                lex_next(&g_L);
            }
            g_L.p = save; g_L.tok = st; g_L.prev_value = pv; g_nn = nn; g_L.err = 0;
            if (ok) { lex_next(&g_L); paren = 1; }
        }
        if (TK != T_SEMI && TK != T_NL && TK != T_RBRACE && TK != T_EOF && TK != T_GT && TK != T_APPEND && TK != T_PIPE &&
            !(paren && TK == T_RPAREN)) {
            for (;;) {
                int e = p_ternary(!paren);
                if (e < 0) return -1;
                if (last < 0) g_n[x].a = e; else g_n[last].next = e;
                last = e;
                if (!accept(T_COMMA)) break;
            }
        }
        if (paren && expect(T_RPAREN) < 0) return -1;
        if (k == N_PRINTF && g_n[x].a < 0) { g_L.err = "printf sans format"; return -1; }
        if (TK == T_GT || TK == T_APPEND || TK == T_PIPE) {
            /* Lot 156: print > "file" (truncated at its first use in the
             * run), print >> "file" (appended) and print | "cmd" (the
             * text goes to cmd as its standard input at close or exit) */
            int f;
            g_n[x].op = TK == T_GT ? 1 : TK == T_APPEND ? 2 : 3;
            lex_next(&g_L);
            f = p_primary(1);
            if (f < 0) return -1;
            g_n[x].d = f;
        }
        if (end_stmt() < 0) return -1;
        return x;
    }
    case T_IF: {
        int c, a, b = -1;
        lex_next(&g_L);
        if (expect(T_LPAREN) < 0) return -1;
        c = p_expr(0);
        if (c < 0 || expect(T_RPAREN) < 0) return -1;
        a = p_simple_or_block();
        if (a < 0) return -1;
        {
            /* look past newlines / ';' for else */
            const char *sp = g_L.p;
            tok_t st = g_L.tok;
            int pv = g_L.prev_value;
            skip_nl();
            if (TK == T_ELSE) {
                lex_next(&g_L);
                b = p_simple_or_block();
                if (b < 0) return -1;
            } else { g_L.p = sp; g_L.tok = st; g_L.prev_value = pv; }
        }
        x = nnew(N_IF); if (x < 0) return -1;
        g_n[x].a = c; g_n[x].b = a; g_n[x].c = b;
        return x;
    }
    case T_WHILE: {
        int c, a;
        lex_next(&g_L);
        if (expect(T_LPAREN) < 0) return -1;
        c = p_expr(0);
        if (c < 0 || expect(T_RPAREN) < 0) return -1;
        a = p_simple_or_block();
        if (a < 0) return -1;
        x = nnew(N_WHILE); if (x < 0) return -1;
        g_n[x].a = c; g_n[x].b = a;
        return x;
    }
    case T_FOR: {
        int i = -1, c = -1, s = -1, a;
        lex_next(&g_L);
        if (expect(T_LPAREN) < 0) return -1;
        if (TK == T_NAME) {
            /* Lot 156: for (key in array) */
            const char *sp = g_L.p;
            tok_t st = g_L.tok;
            int pv = g_L.prev_value, kp = param_index(g_L.tok.s), kv = kp >= 0 ? kp : var_index(g_L.tok.s), av;
            if (kv < 0) return -1;
            lex_next(&g_L);
            if (TK == T_IN) {
                lex_next(&g_L);
                if (TK != T_NAME) { g_L.err = "nom de tableau attendu apres in"; return -1; }
                av = arr_name(g_L.tok.s);
                if (av < 0 && g_L.err) return -1;
                lex_next(&g_L);
                if (expect(T_RPAREN) < 0) return -1;
                a = p_simple_or_block();
                if (a < 0) return -1;
                x = nnew(N_FORIN); if (x < 0) return -1;
                g_n[x].num = kv; g_n[x].c = av; g_n[x].d = a;
                g_n[x].op = kp >= 0;          /* Lot 156: the key is a local */
                return x;
            }
            g_L.p = sp; g_L.tok = st; g_L.prev_value = pv;
        }
        if (TK != T_SEMI) { i = p_expr(0); if (i < 0) return -1; }
        if (expect(T_SEMI) < 0) return -1;
        if (TK != T_SEMI) { c = p_expr(0); if (c < 0) return -1; }
        if (expect(T_SEMI) < 0) return -1;
        if (TK != T_RPAREN) { s = p_expr(0); if (s < 0) return -1; }
        if (expect(T_RPAREN) < 0) return -1;
        a = p_simple_or_block();
        if (a < 0) return -1;
        x = nnew(N_FOR); if (x < 0) return -1;
        g_n[x].a = i; g_n[x].b = c; g_n[x].c = s; g_n[x].d = a;
        return x;
    }
    case T_RETURN:
        lex_next(&g_L);
        if (g_cur_fn < 0) { g_L.err = "return hors d'une fonction"; return -1; }
        x = nnew(N_RETURN); if (x < 0) return -1;
        if (TK != T_SEMI && TK != T_NL && TK != T_RBRACE && TK != T_EOF) { g_n[x].a = p_expr(0); if (g_n[x].a < 0) return -1; }
        if (end_stmt() < 0) return -1;
        return x;
    case T_DELETE: {
        /* Lot 156: delete a[i] or delete a (every element) */
        int v;
        lex_next(&g_L);
        if (TK != T_NAME) { g_L.err = "nom de tableau attendu apres delete"; return -1; }
        v = arr_name(g_L.tok.s);
        if (v < 0 && g_L.err) return -1;
        lex_next(&g_L);
        x = nnew(N_DELETE); if (x < 0) return -1;
        g_n[x].num = v;
        if (TK == T_LBRACK) { g_n[x].a = p_subscripts(); if (g_n[x].a < 0) return -1; }
        if (end_stmt() < 0) return -1;
        return x;
    }
    case T_NEXT:
        lex_next(&g_L);
        x = nnew(N_NEXT);
        if (x < 0 || end_stmt() < 0) return -1;
        return x;
    case T_EXIT:
        lex_next(&g_L);
        x = nnew(N_EXIT); if (x < 0) return -1;
        if (TK != T_SEMI && TK != T_NL && TK != T_RBRACE && TK != T_EOF) { g_n[x].a = p_expr(0); if (g_n[x].a < 0) return -1; }
        if (end_stmt() < 0) return -1;
        return x;
    case T_SEMI:
        lex_next(&g_L);
        return nnew(N_BLOCK);
    default:
        x = nnew(N_EXPR); if (x < 0) return -1;
        g_n[x].a = p_expr(0);
        if (g_n[x].a < 0 || end_stmt() < 0) return -1;
        return x;
    }
}

static int parse_program(const char *src) {
    g_nn = 0; g_pl = 0; g_nvar = 0; g_nrules = 0;
    arr_reset();
    g_nfn = 0; g_cur_fn = -1;
    g_L.p = src; g_L.err = 0; g_L.prev_value = 0;
    var_index("NR");
    var_index("NF");
    var_index("RSTART");     /* Lot 156: set by match() (index 2) */
    var_index("RLENGTH");    /* index 3 */
    var_index("CONVFMT");    /* index 4: number to string (%.6g) */
    var_index("OFMT");       /* index 5: print of a number (%.6g) */
    lex_next(&g_L);
    skip_nl();
    while (TK != T_EOF) {
        rule_t *r;
        if (g_nrules >= 32) { g_L.err = "plus de 32 regles"; return -1; }
        if (TK == T_FUNCTION) {
            /* Lot 156: function NAME(p1, p2) { body } */
            int f;
            lex_next(&g_L);
            if (TK != T_NAME) { g_L.err = "nom de fonction attendu"; return -1; }
            f = fn_index(g_L.tok.s);
            if (f < 0) { g_L.err = "plus de 16 fonctions"; return -1; }
            if (g_fn[f].defined) { g_L.err = "fonction definie deux fois"; return -1; }
            lex_next(&g_L);
            if (expect(T_LPAREN) < 0) return -1;
            g_fn[f].nparams = 0;
            while (TK == T_NAME) {
                if (g_fn[f].nparams >= FN_PARAMS) { g_L.err = "plus de 8 parametres"; return -1; }
                ak_copy(g_fn[f].params[g_fn[f].nparams++], g_L.tok.s, 32);
                lex_next(&g_L);
                if (!accept(T_COMMA)) break;
                skip_only_nl();
            }
            if (expect(T_RPAREN) < 0) return -1;
            skip_only_nl();
            if (TK != T_LBRACE) { g_L.err = "corps de fonction attendu"; return -1; }
            g_cur_fn = f;
            g_fn[f].lo = g_nn;
            g_fn[f].body = p_block();
            g_fn[f].hi = g_nn;
            g_cur_fn = -1;
            if (g_fn[f].body < 0) return -1;
            g_fn[f].defined = 1;
            skip_nl();
            continue;
        }
        r = &g_rules[g_nrules];
        r->kind = 0; r->pattern = -1; r->action = -1;
        if (TK == T_BEGIN || TK == T_END) {
            r->kind = TK == T_BEGIN ? 1 : 2;
            lex_next(&g_L);
            if (TK != T_LBRACE) { g_L.err = "BEGIN et END demandent une action"; return -1; }
        } else if (TK != T_LBRACE) {
            r->pattern = p_expr(0);
            if (r->pattern < 0) return -1;
        }
        if (TK == T_LBRACE) { r->action = p_block(); if (r->action < 0) return -1; }
        g_nrules++;
        skip_nl();
        if (g_L.err) return -1;
    }
    if (!g_L.err) {
        int f;
        for (f = 0; f < g_nfn; f++) if (!g_fn[f].defined) { g_L.err = "fonction non definie"; return -1; }
        {
            /* Lot 156: a parameter handed on to an array parameter is an
             * array parameter too (f(a) { g(a) }); repeat until stable */
            int changed = 1, guard = 0;
            while (changed && guard++ < FN_MAX + 1) {
                changed = 0;
                for (f = 0; f < g_nfn; f++) {
                    int x;
                    for (x = g_fn[f].lo; x < g_fn[f].hi; x++) {
                        int e, i;
                        if (g_n[x].k != N_UCALL) continue;
                        for (e = g_n[x].a, i = 0; e >= 0 && i < FN_PARAMS; e = g_n[e].next, i++) {
                            int callee = (int)g_n[x].num;
                            if (g_n[e].k == N_LOCAL && (g_fn[callee].parr & (1 << i)) &&
                                !(g_fn[f].parr & (1 << g_n[e].num))) {
                                g_fn[f].parr |= 1 << g_n[e].num;
                                changed = 1;
                            }
                        }
                    }
                }
            }
        }
    }
    return g_L.err ? -1 : 0;
}

/* ---- run time ---- */
#define FIELDS_MAX 64
static char g_rec[1024];
static int g_fs_at[FIELDS_MAX + 1], g_fs_len[FIELDS_MAX + 1];
static int g_nf;
static char g_fsep;
static long g_steps;
static int close_name(const char *name);
static int run_pipe(int i);
static int run_cmd(const char *cmd, char *buf, int cap);
static uint32_t g_rand, g_seed;     /* Lot 156: rand() state and the srand() seed */
static const char *conv_fmt(void) { return g_var[4].isnum ? "%.6g" : g_var[4].str; }
static const char *out_fmt(void) { return g_var[5].isnum ? "%.6g" : g_var[5].str; }
static int g_exit, g_exit_code, g_next;

typedef struct { char *p; int cap, len, over; } ob_t;
static ob_t g_ob;
/* Lot 156: output files of print > / >>, kept in memory during the run
 * and written by shawk_run through the shell's file operations at the
 * end (shawk_exec alone keeps them for shawk_out_file). */
typedef struct { int used, append, pipe; char name[SHAWK_FNAME_MAX]; int len; char buf[SHAWK_FILE_OUT]; } rfile_t;
static rfile_t g_rf[SHAWK_FILES_MAX];
static int g_redir = -1;

static void oput(const char *s) {
    if (g_redir >= 0) {
        rfile_t *f = &g_rf[g_redir];
        while (*s) {
            if (f->len >= SHAWK_FILE_OUT - 1) { g_rerr = "fichier de sortie trop long (borne 4096 octets)"; return; }
            f->buf[f->len++] = *s++;
        }
        f->buf[f->len] = 0;
        return;
    }
    while (*s) {
        if (g_ob.len >= g_ob.cap - 1) { g_ob.over = 1; return; }
        g_ob.p[g_ob.len++] = *s++;
    }
    g_ob.p[g_ob.len] = 0;
}

static void split_record(void) {
    int i = 0, n = 0, len = ak_strlen(g_rec);
    if (!g_fsep) {
        while (i < len) {
            while (i < len && (g_rec[i] == ' ' || g_rec[i] == '\t')) i++;
            if (i >= len) break;
            if (n >= FIELDS_MAX) break;
            g_fs_at[n + 1] = i;
            while (i < len && g_rec[i] != ' ' && g_rec[i] != '\t') i++;
            g_fs_len[n + 1] = i - g_fs_at[n + 1];
            n++;
        }
    } else if (len) {
        int st = 0;
        for (i = 0; i <= len && n < FIELDS_MAX; i++) {
            if (i == len || g_rec[i] == g_fsep) { g_fs_at[n + 1] = st; g_fs_len[n + 1] = i - st; n++; st = i + 1; }
        }
    }
    g_nf = n;
    set_num(&g_var[1], n);
}

static void get_field(long i, val_t *v) {
    char t[VSTR];
    jf64 dummy;
    if (i == 0) { ak_copy(t, g_rec, VSTR); }
    else if (i < 0 || i > g_nf) t[0] = 0;
    else {
        int n = g_fs_len[i] < VSTR - 1 ? g_fs_len[i] : VSTR - 1, k;
        for (k = 0; k < n; k++) t[k] = g_rec[g_fs_at[i] + k];
        t[n] = 0;
    }
    set_str(v, t);
    /* fields that look numeric compare as numbers (strnum) */
    v->strnum = looks_num(t, &dummy);
}

/* rebuild $0 after a field assignment, joined by the separator */
static void set_field(long i, const char *s) {
    char rebuilt[1024];
    int k = 0, f;
    if (i == 0) { ak_copy(g_rec, s, sizeof(g_rec)); split_record(); return; }
    if (i < 0 || i > FIELDS_MAX) { g_rerr = "numero de champ invalide"; return; }
    {
        static char saved[FIELDS_MAX + 1][VSTR]; /* static: small Ring 3 stack */
        int nf = g_nf > i ? g_nf : (int)i;
        for (f = 1; f <= nf; f++) {
            val_t v;
            if (f == i) ak_copy(saved[f], s, VSTR);
            else { get_field(f, &v); ak_copy(saved[f], v.str, VSTR); }
        }
        for (f = 1; f <= nf; f++) {
            int j = 0;
            if (f > 1 && k < 1023) rebuilt[k++] = g_fsep ? g_fsep : ' ';
            while (saved[f][j] && k < 1023) rebuilt[k++] = saved[f][j++];
        }
    }
    rebuilt[k] = 0;
    ak_copy(g_rec, rebuilt, sizeof(g_rec));
    {
        char keep = g_fsep;
        split_record();
        g_fsep = keep;
    }
}

static void eval(int x, val_t *out);
static void eval_getline(const node_t *n, val_t *out);
static void exec(int x);
static void exec_one(int x);

static int cmp_vals(const val_t *a, const val_t *b) {
    jf64 na, nb;
    int an = a->isnum || a->strnum, bn = b->isnum || b->strnum;
    if (an && bn) { na = vnumf(a); nb = vnumf(b); return jf_lt(na, nb) ? -1 : jf_lt(nb, na) ? 1 : 0; }
    {
        char sa[VSTR], sb[VSTR];
        int c;
        vstr(a, sa); vstr(b, sb);
        c = ak_strcmp(sa, sb);
        return c < 0 ? -1 : c > 0;
    }
}

/* Lot 156: the pattern of a regex argument: /re/ as written, or a
 * string's value (a dynamic regex) */
static void re_arg(int x, char *re) {
    if (g_n[x].k == N_RE) ak_copy(re, g_pool + g_n[x].str, VSTR);
    else { val_t v; eval(x, &v); vstr(&v, re); }
}

/* Lot 156: the array an array name of a node stands for (see arr_name);
 * -1 with g_rerr set when a parameter used as an array got a scalar */
static int arr_id(long aref) {
    int slot, id;
    if (aref >= 0) return (int)aref;
    slot = (int)(-aref - 1);
    if (g_depth <= 0 || slot >= FN_PARAMS) { g_rerr = "tableau hors d'une fonction"; return -1; }
    id = g_aref[g_depth - 1][slot];
    if (id < 0) { g_rerr = "tableau attendu en argument"; return -1; }
    return id;
}

static int re_find(const char *re, const char *s, int n, int from, shsed_match_t *m) {
    int rc = shsed_regex(re, s, n, from, 1, 1, m);
    if (rc == -1) { g_rerr = "expression reguliere invalide"; return 0; }
    if (rc == -2) { g_rerr = "expression reguliere trop couteuse"; return 0; }
    return rc == 1;
}

/* Lot 156: sub (once) / gsub (every match) of re in s by repl, in place.
 * In repl, & is the matched text and \& a literal &. Returns the count.
 * An empty match is replaced once at each position (mawk, gawk). */
static int do_sub(const char *re, char *s, const char *repl, int global) {
    char out[VSTR];
    int k = 0, pos = 0, n = ak_strlen(s), count = 0, i;
    shsed_match_t m;
    while (pos <= n && !g_rerr) {
        int so, eo;
        if (!re_find(re, s, n, pos, &m)) break;
        so = m.so[0]; eo = m.eo[0];
        for (i = pos; i < so && k < VSTR - 1; i++) out[k++] = s[i];
        for (i = 0; repl[i] && k < VSTR - 1; i++) {
            if (repl[i] == '\\' && repl[i + 1] == '&') { out[k++] = '&'; i++; }
            else if (repl[i] == '&') { int j; for (j = so; j < eo && k < VSTR - 1; j++) out[k++] = s[j]; }
            else out[k++] = repl[i];
        }
        count++;
        if (eo == so) {
            if (so < n && k < VSTR - 1) out[k++] = s[so];
            pos = so + 1;
        } else pos = eo;
        if (!global) break;
    }
    for (i = pos; i < n && k < VSTR - 1; i++) out[k++] = s[i];
    if (k >= VSTR - 1 && n) { /* cut at the value bound, as every string */ }
    out[k] = 0;
    if (count) ak_copy(s, out, VSTR);
    return count;
}

static int re_match(const char *re, const char *s) {
    shsed_match_t m;
    int rc = shsed_regex(re, s, ak_strlen(s), 0, 1, 1, &m);
    if (rc == -1) { g_rerr = "expression reguliere invalide"; return 0; }
    if (rc == -2) { g_rerr = "expression reguliere trop couteuse"; return 0; }
    return rc == 1;
}

/* Lot 156: elements key -> value of every array, in creation order */
static void key_of(int sub, char *key) {
    int k = 0, first = 1;
    key[0] = 0;
    for (; sub >= 0 && !g_rerr; sub = g_n[sub].next) {
        val_t v;
        char s[VSTR];
        int i;
        eval(sub, &v);
        vstr(&v, s);
        if (!first && k < SHAWK_KEY_MAX - 1) key[k++] = '\034';     /* SUBSEP */
        for (i = 0; s[i] && k < SHAWK_KEY_MAX - 1; i++) key[k++] = s[i];
        first = 0;
    }
    key[k] = 0;
}

static int el_find(int arr, const char *key) {
    int i;
    for (i = 0; i < g_nel; i++)
        if (g_el[i].used && g_el[i].arr == arr && !ak_strcmp(g_el[i].key, key)) return i;
    return -1;
}

static int el_get(int arr, const char *key) {
    int i = el_find(arr, key);
    if (i >= 0) return i;
    for (i = 0; i < g_nel; i++) if (!g_el[i].used) break;
    if (i == g_nel) {
        if (g_nel >= SHAWK_ELEMS_MAX) { g_rerr = "tableaux pleins (borne de 256 elements)"; return -1; }
        g_nel++;
    }
    g_el[i].used = 1;
    g_el[i].arr = arr;
    ak_copy(g_el[i].key, key, SHAWK_KEY_MAX);
    set_str(&g_el[i].v, "");
    return i;
}

static void el_clear(int arr) {
    int i;
    for (i = 0; i < g_nel; i++) if (g_el[i].arr == arr) g_el[i].used = 0;
}

/* split(s, a [, sep]): a[1..n]; sep one character, or blanks by default */
static long do_split(const char *s, int arr, const char *sep) {
    long n = 0;
    int i = 0;
    char piece[VSTR], key[16];
    int blanks = !sep || !sep[0] || (sep[0] == ' ' && !sep[1]);
    el_clear(arr);
    if (blanks) {
        for (;;) {
            int k = 0;
            while (s[i] == ' ' || s[i] == '\t' || s[i] == '\n') i++;
            if (!s[i]) break;
            while (s[i] && s[i] != ' ' && s[i] != '\t' && s[i] != '\n') { if (k < VSTR - 1) piece[k++] = s[i]; i++; }
            piece[k] = 0;
            fmt_long(++n, key);
            k = el_get(arr, key);
            if (k < 0) return n - 1;
            set_str(&g_el[k].v, piece);
            g_el[k].v.strnum = looks_num(piece, &g_el[k].v.num);
        }
        return n;
    }
    if (!s[0]) return 0;
    for (;;) {
        int k = 0, e;
        while (s[i] && s[i] != sep[0]) { if (k < VSTR - 1) piece[k++] = s[i]; i++; }
        piece[k] = 0;
        fmt_long(++n, key);
        e = el_get(arr, key);
        if (e < 0) return n - 1;
        set_str(&g_el[e].v, piece);
        g_el[e].v.strnum = looks_num(piece, &g_el[e].v.num);
        if (!s[i]) break;
        i++;
    }
    return n;
}

static void assign_to(int target, const val_t *v) {
    if (g_n[target].k == N_VAR) g_var[g_n[target].num] = *v;
    else if (g_n[target].k == N_LOCAL) { if (g_depth > 0) g_frame[g_depth - 1][g_n[target].num] = *v; }
    else if (g_n[target].k == N_ELEM) {
        char key[SHAWK_KEY_MAX];
        int e;
        int arr = arr_id(g_n[target].num);
        key_of(g_n[target].a, key);
        e = (g_rerr || arr < 0) ? -1 : el_get(arr, key);
        if (e >= 0) g_el[e].v = *v;
    }
    else {
        val_t idx;
        char s[VSTR];
        eval(g_n[target].a, &idx);
        vstr(v, s);
        set_field(vint(&idx), s);
    }
}

/* Lot 156: binary64 arithmetic (no 32-bit overflow any more; a result
 * too large is inf, as in mawk) */
static jf64 arith(int op, jf64 a, jf64 b) {
    switch (op) {
    case T_PLUS: case T_ADDA: return jf_add(a, b);
    case T_MINUS: case T_SUBA: return jf_sub(a, b);
    case T_MUL: case T_MULA: return jf_mul(a, b);
    case T_POW: case T_POWA: return jf_pow(a, b);
    case T_DIV: case T_DIVA:
        if (jf_iszero(b)) { g_rerr = "division par zero"; return JF_ZERO; }
        return jf_div(a, b);
    default:
        if (jf_iszero(b)) { g_rerr = "division par zero"; return JF_ZERO; }
        return jf_rem(a, b);
    }
}

static void eval(int x, val_t *out) {
    node_t *n = &g_n[x];
    val_t a, b;
    set_num(out, 0);
    if (g_rerr) return;
    if (++g_steps > SHAWK_STEPS_MAX) { g_rerr = "programme trop long a executer (borne de pas)"; return; }
    switch (n->k) {
    case N_NUM: set_numf(out, n->f); break;
    case N_STR: set_str(out, g_pool + n->str); break;
    case N_RE: set_num(out, re_match(g_pool + n->str, g_rec)); break;
    case N_VAR: *out = g_var[n->num]; break;
    case N_LOCAL: if (g_depth > 0) *out = g_frame[g_depth - 1][n->num]; break;
    case N_UCALL: {
        val_t args[FN_PARAMS];
        int refs[FN_PARAMS];
        int f = (int)n->num, i, e = n->a, pa = g_fn[f].parr;
        if (g_depth >= FN_DEPTH) { g_rerr = "appels de fonctions trop profonds (borne 32)"; break; }
        for (i = 0; i < FN_PARAMS; i++) { set_str(&args[i], ""); refs[i] = -1; }
        for (i = 0; e >= 0 && i < FN_PARAMS; i++, e = g_n[e].next) {
            if (pa & (1 << i)) {
                /* Lot 156: an array argument is passed by reference */
                if (g_n[e].k == N_VAR) refs[i] = (int)g_n[e].num;
                else if (g_n[e].k == N_LOCAL && g_depth > 0) {
                    int r = g_aref[g_depth - 1][g_n[e].num];
                    if (r < 0) {
                        /* the caller's own unused local: becomes its local array */
                        r = AK_LOCAL_ARR(g_depth - 1, (int)g_n[e].num);
                        g_aref[g_depth - 1][g_n[e].num] = r;
                    }
                    refs[i] = r;
                } else { g_rerr = "tableau attendu en argument"; break; }
            } else eval(e, &args[i]);
        }
        if (g_rerr) break;
        for (i = 0; i < FN_PARAMS; i++) {
            g_frame[g_depth][i] = args[i];
            if ((pa & (1 << i)) && refs[i] < 0) {
                /* no argument: a local array of this frame, empty */
                refs[i] = AK_LOCAL_ARR(g_depth, i);
                el_clear(refs[i]);
            }
            g_aref[g_depth][i] = refs[i];
        }
        g_depth++;
        g_ret = 0;
        set_str(&g_retval, "");
        exec(g_fn[f].body);
        g_depth--;
        /* Lot 156: the local arrays of the frame go away with it */
        for (i = 0; i < FN_PARAMS; i++)
            if (g_aref[g_depth][i] == AK_LOCAL_ARR(g_depth, i)) el_clear(g_aref[g_depth][i]);
        *out = g_retval;
        g_ret = 0;
        break;
    }
    case N_ELEM: {
        char key[SHAWK_KEY_MAX];
        int e;
        int arr = arr_id(n->num);
        key_of(n->a, key);
        e = (g_rerr || arr < 0) ? -1 : el_get(arr, key);
        if (e >= 0) *out = g_el[e].v;
        break;
    }
    case N_IN: {
        char key[SHAWK_KEY_MAX];
        int arr = arr_id(n->num);
        key_of(n->a, key);
        set_num(out, arr >= 0 && el_find(arr, key) >= 0);
        break;
    }
    case N_FIELD: eval(n->a, &a); get_field(vint(&a), out); break;
    case N_ASSIGN:
        eval(n->b, &b);
        if (n->op != T_ASSIGN) {
            eval(n->a, &a);
            set_numf(&b, arith(n->op, vnumf(&a), vnumf(&b)));
        }
        assign_to(n->a, &b);
        *out = b;
        break;
    case N_PREINC: case N_POSTINC:
        eval(n->a, &a);
        set_numf(&b, jf_add(vnumf(&a), jf_from_i32((int32_t)n->num)));
        assign_to(n->a, &b);
        if (n->k == N_PREINC) *out = b; else set_numf(out, vnumf(&a));
        break;
    case N_BIN:
        eval(n->a, &a);
        eval(n->b, &b);
        switch (n->op) {
        case T_LT: set_num(out, cmp_vals(&a, &b) < 0); break;
        case T_LE: set_num(out, cmp_vals(&a, &b) <= 0); break;
        case T_GT: set_num(out, cmp_vals(&a, &b) > 0); break;
        case T_GE: set_num(out, cmp_vals(&a, &b) >= 0); break;
        case T_EQ: set_num(out, cmp_vals(&a, &b) == 0); break;
        case T_NE: set_num(out, cmp_vals(&a, &b) != 0); break;
        default: set_numf(out, arith(n->op, vnumf(&a), vnumf(&b))); break;
        }
        break;
    case N_CONCAT: {
        char sa[VSTR], sb[VSTR], t[VSTR];
        int k = 0, j = 0;
        eval(n->a, &a); eval(n->b, &b);
        vstr(&a, sa); vstr(&b, sb);
        while (sa[j] && k < VSTR - 1) t[k++] = sa[j++];
        j = 0;
        while (sb[j] && k < VSTR - 1) t[k++] = sb[j++];
        t[k] = 0;
        set_str(out, t);
        break;
    }
    case N_MATCH: {
        char s[VSTR], re[VSTR];
        eval(n->a, &a);
        vstr(&a, s);
        if (g_n[n->b].k == N_RE) ak_copy(re, g_pool + g_n[n->b].str, VSTR);
        else { eval(n->b, &b); vstr(&b, re); }
        set_num(out, re_match(re, s) ^ (int)n->num);
        break;
    }
    case N_AND: eval(n->a, &a); if (!vtrue(&a)) break; eval(n->b, &b); set_num(out, vtrue(&b)); break;
    case N_OR: eval(n->a, &a); if (vtrue(&a)) { set_num(out, 1); break; } eval(n->b, &b); set_num(out, vtrue(&b)); break;
    case N_NOT: eval(n->a, &a); set_num(out, !vtrue(&a)); break;
    case N_NEG: eval(n->a, &a); set_numf(out, n->num ? vnumf(&a) : jf_neg(vnumf(&a))); break;
    case N_COND: eval(n->a, &a); eval(vtrue(&a) ? n->b : n->c, out); break;
    case N_GETLINE: eval_getline(n, out); break;
    case N_CALL: {
        char s[VSTR], t[VSTR];
        int f = (int)n->num, len, i;
        if (f == 5) {
            /* Lot 156: split(s, a [, sep]) */
            int an = g_n[n->a].next, sn = g_n[an].next;
            char sep[VSTR];
            eval(n->a, &a);
            vstr(&a, s);
            int arr;
            if (g_n[an].k != N_VAR && g_n[an].k != N_LOCAL) { g_rerr = "split: le deuxieme argument doit etre un tableau"; break; }
            arr = arr_id(g_n[an].k == N_VAR ? g_n[an].num : -(g_n[an].num + 1));
            if (arr < 0) break;
            if (sn >= 0) { eval(sn, &b); vstr(&b, sep); }
            else { sep[0] = g_fsep; sep[1] = 0; }
            set_num(out, do_split(s, arr, sep));
            break;
        }
        if (f == 0 && n->a >= 0 && (g_n[n->a].k == N_VAR || g_n[n->a].k == N_LOCAL)) {
            /* Lot 156: length(array) is its element count (mawk, gawk, POSIX 2024) */
            int arr = -1, q, cnt = 0;
            if (g_n[n->a].k == N_VAR) {
                for (q = 0; q < g_nel; q++) if (g_el[q].used && g_el[q].arr == (int)g_n[n->a].num) { arr = (int)g_n[n->a].num; break; }
            } else if (g_depth > 0 && g_aref[g_depth - 1][g_n[n->a].num] >= 0) arr = g_aref[g_depth - 1][g_n[n->a].num];
            if (arr >= 0) {
                for (q = 0; q < g_nel; q++) if (g_el[q].used && g_el[q].arr == arr) cnt++;
                set_num(out, cnt);
                break;
            }
        }
        if (f == 6) {
            /* Lot 156: sprintf(fmt, ...) with the printf conversions */
            char args[16][128], res[1024];
            const char *msg;
            int e, na = 0;
            eval(n->a, &a);
            vstr(&a, s);
            akn_arg_t av[16];
            for (e = g_n[n->a].next; e >= 0 && na < 16; e = g_n[e].next) {
                eval(e, &b); vstr(&b, args[na]);
                av[na].isnum = b.isnum; av[na].num = vnumf(&b); av[na].str = args[na];
                na++;
            }
            if (akn_printf(s, av, na, res, sizeof(res), &msg) < 0) { g_rerr = msg; break; }
            res[VSTR - 1] = 0;
            set_str(out, res);
            break;
        }
        if (f == 7 || f == 8) {
            /* Lot 156: sub(re, repl [, target]) / gsub: target defaults to $0 */
            int rn = g_n[n->a].next, tn = g_n[rn].next, cnt;
            char re[VSTR], repl[VSTR];
            val_t tv;
            re_arg(n->a, re);
            eval(rn, &b); vstr(&b, repl);
            if (tn >= 0) { eval(tn, &tv); vstr(&tv, s); } else ak_copy(s, g_rec, VSTR);
            if (g_rerr) break;
            cnt = do_sub(re, s, repl, f == 8);
            if (cnt && !g_rerr) {
                val_t nv;
                set_str(&nv, s);
                if (tn >= 0) assign_to(tn, &nv); else set_field(0, s);
            }
            set_num(out, cnt);
            break;
        }
        if (f == 9) {
            /* Lot 156: match(s, re): RSTART and RLENGTH (0 and -1 when none) */
            char re[VSTR];
            shsed_match_t m;
            eval(n->a, &a); vstr(&a, s);
            re_arg(g_n[n->a].next, re);
            if (!g_rerr && re_find(re, s, ak_strlen(s), 0, &m)) {
                set_num(&g_var[2], m.so[0] + 1);
                set_num(&g_var[3], m.eo[0] - m.so[0]);
            } else {
                set_num(&g_var[2], 0);
                set_num(&g_var[3], -1);
            }
            set_num(out, vint(&g_var[2]));
            break;
        }
        if (f == 10) { eval(n->a, &a); set_numf(out, jf_trunc(vnumf(&a))); break; }   /* int(x): toward zero */
        if (f >= 11 && f <= 16) {
            /* Lot 156: sin cos atan2 exp log sqrt */
            jf64 x;
            eval(n->a, &a);
            x = vnumf(&a);
            switch (f) {
            case 11: x = jf_sin(x); break;
            case 12: x = jf_cos(x); break;
            case 13: eval(g_n[n->a].next, &b); x = jf_atan2(x, vnumf(&b)); break;
            case 14: x = jf_exp(x); break;
            case 15: x = jf_log(x); break;
            default: x = jf_sqrt(x); break;
            }
            set_numf(out, x);
            break;
        }
        if (f == 20) {
            /* system(cmd): its output joins the awk output in order */
            static char sbuf[SHAWK_PIPE_MAX + 1];
            int rc;
            eval(n->a, &a);
            vstr(&a, s);
            if (g_rerr) break;
            rc = run_cmd(s, sbuf, (int)sizeof(sbuf));
            if (g_rerr) break;
            oput(sbuf);
            set_num(out, rc);
            break;
        }
        if (f == 19) {
            /* close(name): 0 when name was open, -1 otherwise */
            eval(n->a, &a);
            vstr(&a, s);
            set_num(out, close_name(s));
            break;
        }
        if (f == 17) {
            /* rand(): [0, 1) from a 31-bit LCG; deterministic for a seed */
            g_rand = (g_rand * 1103515245U + 12345U) & 0x7FFFFFFFU;
            set_numf(out, jf_div(jf_from_u32(g_rand), jf_from_u32(0x80000000U)));
            break;
        }
        if (f == 18) {
            /* srand([x]): the previous seed; without x the seed is the step count */
            uint32_t prev = g_seed;
            if (n->a >= 0) { eval(n->a, &a); g_seed = (uint32_t)vint(&a); }
            else g_seed = (uint32_t)g_steps;
            g_rand = g_seed;
            set_numf(out, jf_from_u32(prev));
            break;
        }
        if (n->a >= 0) { eval(n->a, &a); vstr(&a, s); }
        else ak_copy(s, g_rec, VSTR);
        len = ak_strlen(s);
        switch (f) {
        case 0: set_num(out, len); break;
        case 1: {
            long st, cnt = 2147483647L;
            int k = 0;
            eval(g_n[n->a].next, &b);
            /* Lot 156: fractional positions round to the nearest integer */
            { val_t r; set_numf(&r, jf_round(vnumf(&b))); st = vint(&r); }
            if (g_n[g_n[n->a].next].next >= 0) {
                val_t c, r;
                eval(g_n[g_n[n->a].next].next, &c);
                set_numf(&r, jf_round(vnumf(&c)));
                cnt = vint(&r);
            }
            /* POSIX: characters from st to st+cnt-1, clipped to 1..len */
            {
                long from = st < 1 ? 1 : st, to = cnt == 2147483647L ? len : st + cnt - 1;
                if (to > len) to = len;
                for (i = (int)from; i <= to && k < VSTR - 1; i++) t[k++] = s[i - 1];
            }
            t[k] = 0;
            set_str(out, t);
            break;
        }
        case 2: {
            char needle[VSTR];
            int j, pos = 0;
            eval(g_n[n->a].next, &b);
            vstr(&b, needle);
            for (i = 0; !pos && s[i]; i++) {
                for (j = 0; needle[j] && s[i + j] == needle[j]; j++) {}
                if (!needle[j] && needle[0]) pos = i + 1;
            }
            set_num(out, pos);
            break;
        }
        default:
            for (i = 0; s[i]; i++) {
                char c = s[i];
                if (f == 3 && c >= 'a' && c <= 'z') c = (char)(c - 32);
                if (f == 4 && c >= 'A' && c <= 'Z') c = (char)(c + 32);
                t[i] = c;
            }
            t[i] = 0;
            set_str(out, t);
            break;
        }
        break;
    }
    default: break;
    }
}


/* Lot 156: getline. The main input (the buffer of shawk_exec) and one
 * file read whole through the shell's file operations. */
static const char *g_inp;
static int g_inn, g_inpos;
static const fsops_io_t *g_io;
static char g_cwd[FSOPS_PATH_MAX];
static char g_gf_name[SHAWK_FNAME_MAX];
static char g_gf[SHAWK_GETLINE_MAX + 1];
static int g_gf_len = -1, g_gf_pos;

void shawk_set_io(const fsops_io_t *io, const char *cwd) {
    g_io = io;
    ak_copy(g_cwd, cwd ? cwd : "/", FSOPS_PATH_MAX);
}

/* the next line of buf[*pos..n) into line; 1, or 0 at the end */
static int next_line(const char *buf, int n, int *pos, char *line, int max) {
    int k = 0;
    if (*pos >= n) return 0;
    while (*pos < n && buf[*pos] != '\n') { if (k < max - 1) line[k++] = buf[*pos]; (*pos)++; }
    if (*pos < n) (*pos)++;
    line[k] = 0;
    return 1;
}

/* Lot 156: cmd | getline and system(cmd) run a shell command through
 * the runner the shell gives (shawk_set_cmd), output captured whole in
 * a bounded buffer. One command is read at a time, as one file is. */
static shawk_cmd_fn g_cmd;
static char g_pc_name[SHAWK_CMD_MAX];
static char g_pc[SHAWK_PIPE_MAX + 1];
static int g_pc_len = -1, g_pc_pos, g_pc_rc;

void shawk_set_cmd(shawk_cmd_fn fn) { g_cmd = fn; }

/* Lot 156: print | cmd. The text printed to cmd is kept in its slot and
 * given to cmd as standard input at close(cmd) or at the end of the run;
 * what cmd prints joins the awk output there. */
static shawk_pipe_fn g_pipefn;
void shawk_set_pipe(shawk_pipe_fn fn) { g_pipefn = fn; }

static int run_pipe(int i) {
    static char pout[SHAWK_PIPE_MAX + 1];
    int rc, save = g_redir;
    g_rf[i].used = 0;
    if (g_redir == i) g_redir = -1;
    if (!g_pipefn) { g_rerr = "print | commande non disponible ici"; return -1; }
    pout[0] = 0;
    g_rf[i].buf[g_rf[i].len] = 0;
    rc = g_pipefn(g_rf[i].name, g_rf[i].buf, g_rf[i].len, pout, (int)sizeof(pout));
    pout[sizeof(pout) - 1] = 0;
    g_redir = -1;
    oput(pout);
    g_redir = save == i ? -1 : save;
    return rc;
}

static void run_pipes_left(void) {
    int i;
    for (i = 0; i < SHAWK_FILES_MAX && !g_rerr; i++) if (g_rf[i].used && g_rf[i].pipe) (void)run_pipe(i);
}

/* runs cmd into buf (cap bytes); its exit status, or -1 with g_rerr */
static int run_cmd(const char *cmd, char *buf, int cap) {
    int rc;
    if (!g_cmd) { g_rerr = "commandes externes non disponibles ici"; return -1; }
    if (!cmd[0]) { g_rerr = "commande vide"; return -1; }
    if (ak_strlen(cmd) >= SHAWK_CMD_MAX) { g_rerr = "commande trop longue"; return -1; }
    buf[0] = 0;
    rc = g_cmd(cmd, buf, cap);
    buf[cap - 1] = 0;
    return rc;
}

static int getline_cmd(int cx, char *line, int max) {
    val_t v;
    char cmd[VSTR];
    eval(cx, &v);
    vstr(&v, cmd);
    if (g_rerr) return -1;
    if (ak_strcmp(cmd, g_pc_name) || g_pc_len < 0) {
        g_pc_rc = run_cmd(cmd, g_pc, (int)sizeof(g_pc));
        if (g_rerr) return -1;
        g_pc_len = ak_strlen(g_pc);
        g_pc_pos = 0;
        ak_copy(g_pc_name, cmd, SHAWK_CMD_MAX);
    }
    return next_line(g_pc, g_pc_len, &g_pc_pos, line, max);
}

static int getline_file(int fx, char *line, int max) {
    val_t v;
    char name[VSTR], path[FSOPS_PATH_MAX];
    eval(fx, &v);
    vstr(&v, name);
    if (g_rerr) return -1;
    if (ak_strcmp(name, g_gf_name) || g_gf_len < 0) {
        if (!g_io || !name[0] || ak_strlen(name) >= SHAWK_FNAME_MAX) return -1;
        fsops_resolve(g_cwd, name, path, FSOPS_PATH_MAX);
        g_gf_len = fsops_read(g_io, path, g_gf, SHAWK_GETLINE_MAX);
        g_gf_pos = 0;
        ak_copy(g_gf_name, name, SHAWK_FNAME_MAX);
        if (g_gf_len < 0) { g_gf_name[0] = 0; return -1; }
    }
    return next_line(g_gf, g_gf_len, &g_gf_pos, line, max);
}

static void eval_getline(const node_t *n, val_t *out) {
    char line[512];
    int r;
    if (n->c >= 0) r = getline_cmd(n->c, line, (int)sizeof(line));
    else if (n->b >= 0) r = getline_file(n->b, line, (int)sizeof(line));
    else r = next_line(g_inp, g_inn, &g_inpos, line, (int)sizeof(line));
    if (r == 1) {
        if (n->a >= 0) {
            val_t lv;
            set_str(&lv, line);
            lv.strnum = looks_num(line, &lv.num);
            lv.num = JF_ZERO;
            assign_to(n->a, &lv);
        } else {
            ak_copy(g_rec, line, (int)sizeof(g_rec));
            split_record();
        }
        if (n->b < 0 && n->c < 0) set_num(&g_var[0], vint(&g_var[0]) + 1);   /* NR counts the main input (mawk: not cmd | getline) */
    }
    set_num(out, r);
}

/* Lot 156: the slot of an output file (-1: stdout) */
static int redir_slot(int x, int mode) {
    val_t v;
    char name[VSTR];
    int i;
    eval(x, &v);
    vstr(&v, name);
    if (g_rerr) return -2;
    if (!ak_strcmp(name, "/dev/stdout") || !ak_strcmp(name, "-")) return -1;
    if (!name[0]) { g_rerr = "redirection vers un nom vide"; return -2; }
    if (ak_strlen(name) >= SHAWK_FNAME_MAX) { g_rerr = "nom de fichier de sortie trop long"; return -2; }
    for (i = 0; i < SHAWK_FILES_MAX; i++)
        if (g_rf[i].used && g_rf[i].pipe == (mode == 3) && !ak_strcmp(g_rf[i].name, name)) return i;
    if (mode == 3 && ak_strlen(name) >= SHAWK_CMD_MAX) { g_rerr = "commande trop longue"; return -2; }
    for (i = 0; i < SHAWK_FILES_MAX; i++) if (!g_rf[i].used) {
        g_rf[i].used = 1;
        g_rf[i].pipe = mode == 3;
        g_rf[i].append = mode == 2;
        g_rf[i].len = 0;
        g_rf[i].buf[0] = 0;
        ak_copy(g_rf[i].name, name, SHAWK_FNAME_MAX);
        return i;
    }
    g_rerr = "trop de fichiers de sortie (borne 4)";
    return -2;
}

static void exec(int x) {
    for (; x >= 0 && !g_rerr && !g_exit && !g_next && !g_ret; x = g_n[x].next) {
        node_t *n = &g_n[x];
        if (++g_steps > SHAWK_STEPS_MAX) { g_rerr = "programme trop long a executer (borne de pas)"; return; }
        switch (n->k) {
        case N_PRINT:
        case N_PRINTF:
            if (n->op) {
                /* Lot 156: print / printf > file: the statement runs once
                 * more with its output sent to the file's buffer */
                int slot = redir_slot(n->d, n->op), save = g_redir;
                if (slot < -1) return;
                n->op += 4;            /* marks the redirected pass */
                g_redir = slot;
                exec_one(x);
                g_redir = save;
                n->op -= 4;
                break;
            }
            exec_one(x);
            break;
        default:
            exec_one(x);
            break;
        }
    }
}

static void exec_one(int x) {
    node_t *n = &g_n[x];
    val_t v;
    {
        switch (n->k) {
        case N_PRINT:
            if (n->a < 0) oput(g_rec);
            else {
                int e;
                for (e = n->a; e >= 0; e = g_n[e].next) {
                    char s[VSTR];
                    eval(e, &v);
                    /* Lot 156: print writes numbers through OFMT */
                    if (v.isnum) akn_num_to_str(v.num, out_fmt(), s, VSTR);
                    else vstr(&v, s);
                    oput(s);
                    if (g_n[e].next >= 0) oput(" ");
                }
            }
            oput("\n");
            break;
        case N_PRINTF: {
            char fmt[VSTR], args[16][128], res[1024];
            int e, na = 0;
            const char *msg;
            eval(n->a, &v);
            vstr(&v, fmt);
            akn_arg_t av[16];
            for (e = g_n[n->a].next; e >= 0 && na < 16; e = g_n[e].next) {
                eval(e, &v);
                vstr(&v, args[na]);
                av[na].isnum = v.isnum; av[na].num = vnumf(&v); av[na].str = args[na];
                na++;
            }
            if (akn_printf(fmt, av, na, res, sizeof(res), &msg) < 0) { g_rerr = msg; return; }
            oput(res);
            break;
        }
        case N_IF:
            eval(n->a, &v);
            if (vtrue(&v)) exec(n->b);
            else if (n->c >= 0) exec(n->c);
            break;
        case N_WHILE:
            for (;;) {
                eval(n->a, &v);
                if (g_rerr || !vtrue(&v)) break;
                exec(n->b);
                if (g_rerr || g_exit || g_next || g_ret) break;
            }
            break;
        case N_FOR:
            if (n->a >= 0) eval(n->a, &v);
            for (;;) {
                if (n->b >= 0) { eval(n->b, &v); if (g_rerr || !vtrue(&v)) break; }
                exec(n->d);
                if (g_rerr || g_exit || g_next || g_ret) break;
                if (n->c >= 0) eval(n->c, &v);
            }
            break;
        case N_FORIN: {
            /* Lot 156: the keys present when the loop starts, in creation order */
            int idx[SHAWK_ELEMS_MAX], cnt = 0, q, arr = arr_id(n->c);
            if (arr < 0) break;
            for (q = 0; q < g_nel; q++) if (g_el[q].used && g_el[q].arr == arr) idx[cnt++] = q;
            for (q = 0; q < cnt; q++) {
                if (!g_el[idx[q]].used || g_el[idx[q]].arr != arr) continue;   /* deleted meanwhile */
                if (n->op) { if (g_depth > 0) set_str(&g_frame[g_depth - 1][n->num], g_el[idx[q]].key); }
                else set_str(&g_var[n->num], g_el[idx[q]].key);
                exec(n->d);
                if (g_rerr || g_exit || g_next || g_ret) break;
            }
            break;
        }
        case N_DELETE: {
            int arr = arr_id(n->num);
            if (arr < 0) break;
            if (n->a < 0) el_clear(arr);
            else {
                char key[SHAWK_KEY_MAX];
                int e;
                key_of(n->a, key);
                e = el_find(arr, key);
                if (e >= 0) g_el[e].used = 0;
            }
            break;
        }
        case N_BLOCK: exec(n->a); break;
        case N_NEXT: g_next = 1; break;
        case N_RETURN:
            if (n->a >= 0) { eval(n->a, &v); g_retval = v; }
            else set_str(&g_retval, "");
            g_ret = 1;
            break;
        case N_EXIT:
            if (n->a >= 0) { eval(n->a, &v); g_exit_code = (int)vint(&v); }
            g_exit = 1;
            break;
        case N_EXPR: eval(n->a, &v); break;
        default: break;
        }
    }
}

static void run_rules(int kind) {
    int i;
    for (i = 0; i < g_nrules && !g_rerr && !g_exit && !g_next; i++) {
        rule_t *r = &g_rules[i];
        if (r->kind != kind) continue;
        if (r->pattern >= 0) {
            val_t v;
            eval(r->pattern, &v);
            if (!vtrue(&v)) continue;
        }
        if (r->action >= 0) exec(r->action);
        else { oput(g_rec); oput("\n"); }
    }
}

int shawk_exec(const char *prog, char fs, const char *in, int n, char *out, int cap, const char **msg) {
    int nr = 0, has_main = 0, has_end = 0, i;
    *msg = 0;
    g_inp = in; g_inn = n; g_inpos = 0;
    g_gf_len = -1; g_gf_name[0] = 0;
    g_pc_len = -1; g_pc_name[0] = 0;
    g_redir = -1;
    for (i = 0; i < SHAWK_FILES_MAX; i++) { g_rf[i].used = 0; g_rf[i].pipe = 0; }
    g_ob.p = out; g_ob.cap = cap; g_ob.len = 0; g_ob.over = 0;
    if (cap > 0) out[0] = 0;
    if (parse_program(prog) < 0) { *msg = g_L.err ? g_L.err : E_SYN; return -1; }
    g_fsep = fs;
    g_steps = 0; g_rerr = 0; g_exit = 0; g_exit_code = 0; g_next = 0; g_depth = 0; g_ret = 0;
    g_rec[0] = 0;
    g_nf = 0;
    set_num(&g_var[0], 0);
    set_num(&g_var[1], 0);
    set_str(&g_var[4], "%.6g");
    set_str(&g_var[5], "%.6g");
    g_rand = 0; g_seed = 0;
    for (i = 0; i < g_nrules; i++) { if (g_rules[i].kind == 0) has_main = 1; if (g_rules[i].kind == 2) has_end = 1; }
    run_rules(1);
    if (has_main || has_end) {
        while (g_inpos < n && !g_rerr && !g_exit) {
            (void)next_line(in, n, &g_inpos, g_rec, (int)sizeof(g_rec));
            nr = (int)vint(&g_var[0]);
            set_num(&g_var[0], ++nr);
            split_record();
            g_next = 0;
            run_rules(0);
            g_next = 0;
        }
        if (!g_rerr) { g_exit = 0; run_rules(2); }
    }
    run_pipes_left();
    if (g_rerr) { *msg = g_rerr; return -1; }
    if (g_ob.over) { *msg = "sortie trop longue"; return -1; }
    return g_exit_code;
}

int shawk_out_file(int i, const char **name, const char **data, int *len, int *append) {
    if (i < 0 || i >= SHAWK_FILES_MAX || !g_rf[i].used || g_rf[i].pipe) return 0;
    *name = g_rf[i].name;
    *data = g_rf[i].buf;
    *len = g_rf[i].len;
    *append = g_rf[i].append;
    return 1;
}

static char g_in[FSOPS_FILE_MAX + 1];
static char g_app[FSOPS_FILE_MAX + 1];

/* Lot 156: writes output file i; 0, or -1 with m set */
static int flush_one(const fsops_io_t *io, const char *cwd, int i, char *m, int mmax) {
    char path[FSOPS_PATH_MAX];
    int rc;
    fsops_resolve(cwd, g_rf[i].name, path, FSOPS_PATH_MAX);
    if (g_rf[i].append) {
        int old = fsops_read(io, path, g_app, FSOPS_FILE_MAX);
        int k;
        if (old < 0) old = 0;
        if (old + g_rf[i].len > FSOPS_FILE_MAX) {
            ak_copy(m, "awk: fichier trop grand pour >> : ", mmax);
            ak_copy(m + ak_strlen(m), g_rf[i].name, mmax - ak_strlen(m));
            return -1;
        }
        for (k = 0; k < g_rf[i].len; k++) g_app[old + k] = g_rf[i].buf[k];
        rc = fsops_write(io, path, g_app, old + g_rf[i].len);
    } else rc = fsops_write(io, path, g_rf[i].buf, g_rf[i].len);
    if (rc < 0) {
        ak_copy(m, "awk: ecriture impossible: ", mmax);
        ak_copy(m + ak_strlen(m), g_rf[i].name, mmax - ak_strlen(m));
        return -1;
    }
    return 0;
}

/* Lot 156: writes the output files of the run; 0, or -1 with m set */
static int flush_files(const fsops_io_t *io, const char *cwd, char *m, int mmax) {
    int i;
    for (i = 0; i < SHAWK_FILES_MAX; i++)
        if (g_rf[i].used && !g_rf[i].pipe && flush_one(io, cwd, i, m, mmax) < 0) return -1;
    return 0;
}

/* Lot 156: close(name). An output file is written now (later output to
 * the same name with > starts it again, as in mawk) and its slot is
 * freed; the getline file is forgotten, so the next getline < name
 * reads it again from the start. Without file operations (shawk_exec
 * alone) an output file cannot be closed: -1, the slot stays. */
static char g_close_msg[192];
static int close_name(const char *name) {
    int i, r = -1;
    if (g_pc_name[0] && !ak_strcmp(name, g_pc_name)) {
        g_pc_name[0] = 0;
        g_pc_len = -1;
        r = g_pc_rc;                           /* the exit status of the command */
    }
    if (g_gf_name[0] && !ak_strcmp(name, g_gf_name)) {
        g_gf_name[0] = 0;
        g_gf_len = -1;
        r = 0;
    }
    for (i = 0; i < SHAWK_FILES_MAX; i++) {
        if (!g_rf[i].used || ak_strcmp(g_rf[i].name, name)) continue;
        if (g_rf[i].pipe) { r = run_pipe(i); continue; }
        if (!g_io) return -1;
        if (flush_one(g_io, g_cwd, i, g_close_msg, (int)sizeof(g_close_msg)) < 0) {
            g_rerr = g_close_msg + 5;          /* without the "awk: " prefix */
            return -1;
        }
        g_rf[i].used = 0;
        if (g_redir == i) g_redir = -1;
        r = 0;
    }
    return r;
}
static char g_out[SHAWK_OUT_MAX];

int shawk_run(const fsops_io_t *io, const char *cwd, char args[][128], int argc,
              shawk_out_fn out, shawk_out_fn err) {
    char fs = 0, path[FSOPS_PATH_MAX], m[192];
    int i, prog = -1, file = -1, n, rc;
    const char *msg;
    static int active;
    if (active) { err("awk: awk dans une commande d'awk non disponible"); return 2; }
    for (i = 0; i < argc; i++) {
        if (args[i][0] == '-' && args[i][1] == 'F') {
            if (args[i][2]) fs = args[i][2];
            else if (i + 1 < argc) fs = args[++i][0];
            else { err("awk: -F: separateur manquant"); return 2; }
            if (fs == 't') fs = '\t';
        } else if (prog < 0) prog = i;
        else if (file < 0) file = i;
        else { err("awk: un seul fichier"); return 2; }
    }
    if (prog < 0) { err("awk: programme manquant"); return 2; }
    if (file >= 0) {
        fsops_resolve(cwd, args[file], path, FSOPS_PATH_MAX);
        n = fsops_read(io, path, g_in, FSOPS_FILE_MAX);
        if (n < 0) {
            ak_copy(m, "awk: ", sizeof(m));
            ak_copy(m + 5, args[file], 150);
            ak_copy(m + ak_strlen(m), ": introuvable", 20);
            err(m);
            return 2;
        }
    } else n = 0;
    shawk_set_io(io, cwd);
    active = 1;
    rc = shawk_exec(args[prog], fs, g_in, n, g_out, sizeof(g_out), &msg);
    active = 0;
    shawk_set_io(0, "/");
    if (rc >= 0 && flush_files(io, cwd, m, (int)sizeof(m)) < 0) {
        out(g_out);
        err(m);
        return 2;
    }
    if (rc < 0) {
        ak_copy(m, "awk: ", sizeof(m));
        ak_copy(m + 5, msg, 180);
        out(g_out);
        err(m);
        return 2;
    }
    out(g_out);
    return rc;
}
