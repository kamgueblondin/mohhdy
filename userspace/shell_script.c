/* shell_script.c - Lot 157: command lists, parameter expansion and
 * assignments (see shell_script.h). */
#include "shell_script.h"

static int ss_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int ss_blank(char c) { return c == ' ' || c == '\t'; }
static int ss_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static int ss_alnum(char c) { return ss_alpha(c) || (c >= '0' && c <= '9'); }

int shs_valid_name(const char *s) {
    int k;
    if (!s || !ss_alpha(s[0])) return 0;
    for (k = 1; s[k]; k++) if (!ss_alnum(s[k])) return 0;
    return k < SHS_NAME_MAX;
}

const char *shs_strerror(int e) {
    switch (e) {
    case SHS_E_EMPTY: return "commande vide dans la liste";
    case SHS_E_MANY: return "liste trop longue (16 commandes au plus)";
    case SHS_E_LONG: return "commande trop longue";
    case SHS_E_QUOTE: return "guillemet non ferme";
    case SHS_E_UNSET: return "parametre non defini";
    case SHS_E_BAD: return "substitution invalide";
    default: return "erreur de liste";
    }
}

/* walks the line and reports each unquoted list operator through cb;
 * returns SHS_E_QUOTE on an open quote */
typedef int (*ss_op_fn)(int at, int len, int op, void *ctx);
static int ss_scan_ops(const char *line, ss_op_fn cb, void *ctx) {
    int k = 0, q = 0, rc;
    while (line[k]) {
        char c = line[k];
        if (q) {
            if (c == '\\' && q == '"' && line[k + 1]) { k += 2; continue; }
            if (c == q) q = 0;
            k++;
            continue;
        }
        if (c == '\\' && line[k + 1]) { k += 2; continue; }
        if (c == '\'' || c == '"') { q = c; k++; continue; }
        if (c == ';') {
            rc = cb(k, 1, SHS_OP_SEQ, ctx);
            if (rc) return rc;
            k++;
            continue;
        }
        if (c == '&' && line[k + 1] == '&') {
            rc = cb(k, 2, SHS_OP_AND, ctx);
            if (rc) return rc;
            k += 2;
            continue;
        }
        if (c == '|' && line[k + 1] == '|') {
            rc = cb(k, 2, SHS_OP_OR, ctx);
            if (rc) return rc;
            k += 2;
            continue;
        }
        k++;
    }
    return q ? SHS_E_QUOTE : 0;
}

static int ss_found(int at, int len, int op, void *ctx) { (void)at; (void)len; (void)op; *(int*)ctx = 1; return 1; }

int shs_has_list(const char *line) {
    int found = 0;
    if (!line) return 0;
    (void)ss_scan_ops(line, ss_found, &found);
    return found;
}

typedef struct {
    const char *line;
    char (*items)[SHS_LINE_MAX];
    int *ops;
    int max, n, from, err;
} ss_split_t;

static int ss_put(ss_split_t *st, int to, int op) {
    int a = st->from, b = to, j = 0;
    while (a < b && ss_blank(st->line[a])) a++;
    while (b > a && ss_blank(st->line[b - 1])) b--;
    if (a == b) return SHS_E_EMPTY;
    if (st->n >= st->max) return SHS_E_MANY;
    if (b - a >= SHS_LINE_MAX) return SHS_E_LONG;
    for (; a < b; a++) st->items[st->n][j++] = st->line[a];
    st->items[st->n][j] = 0;
    st->ops[st->n] = op;
    st->n++;
    return 0;
}

static int ss_split_cb(int at, int len, int op, void *ctx) {
    ss_split_t *st = (ss_split_t*)ctx;
    int rc = ss_put(st, at, op);
    if (rc) { st->err = rc; return rc; }
    st->from = at + len;
    return 0;
}

int shs_split_list(const char *line, char items[][SHS_LINE_MAX], int *ops, int max, int *n) {
    ss_split_t st;
    int rc, k, tail_blank = 1;
    st.line = line; st.items = items; st.ops = ops; st.max = max; st.n = 0; st.from = 0; st.err = 0;
    rc = ss_scan_ops(line, ss_split_cb, &st);
    if (rc) return st.err ? st.err : rc;
    for (k = st.from; line[k]; k++) if (!ss_blank(line[k])) tail_blank = 0;
    if (tail_blank) {
        /* "a ; b ;": a trailing ; ends the list; "a &&" does not */
        if (st.n == 0) return SHS_E_EMPTY;
        if (ops[st.n - 1] != SHS_OP_SEQ) return SHS_E_EMPTY;
        ops[st.n - 1] = SHS_OP_END;
    } else {
        rc = ss_put(&st, ss_len(line), SHS_OP_END);
        if (rc) return rc;
    }
    *n = st.n;
    return 0;
}

int shs_should_run(int op_before, int prev_rc) {
    if (op_before == SHS_OP_AND) return prev_rc == 0;
    if (op_before == SHS_OP_OR) return prev_rc != 0;
    return 1;
}

int shs_has_expansion(const char *line) {
    int k, q = 0;
    if (!line) return 0;
    for (k = 0; line[k]; k++) {
        char c = line[k];
        if (q == '\'') { if (c == '\'') q = 0; continue; }
        if (c == '\\' && line[k + 1]) { k++; continue; }
        if (c == '"') { q = q ? 0 : '"'; continue; }
        if (c == '\'' && !q) { q = '\''; continue; }
        if (c == '$') {
            char d = line[k + 1];
            if (ss_alpha(d) || d == '{' || d == '?' || d == '$' || d == '#') return 1;
        }
    }
    return 0;
}

typedef struct { char *out; int max, n, over; } ss_buf_t;
static void ss_add(ss_buf_t *b, char c) {
    if (b->n < b->max - 1) b->out[b->n++] = c;
    else b->over = 1;
}
static void ss_adds(ss_buf_t *b, const char *s) { while (*s) ss_add(b, *s++); }
static void ss_addu(ss_buf_t *b, unsigned v) {
    char t[12];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10U); v /= 10U; } while (v);
    while (n) ss_add(b, t[--n]);
}
static void ss_addi(ss_buf_t *b, int v) {
    if (v < 0) { ss_add(b, '-'); ss_addu(b, (unsigned)(-(v + 1)) + 1U); }
    else ss_addu(b, (unsigned)v);
}

/* a value outside double quotes: quoted when the parser would cut or
 * change it (blanks, quote marks, list or pipe signs) or expand it
 * again (a $ for a nested run: pipeline stages, xargs) */
static void ss_add_value(ss_buf_t *b, const char *v, int in_dq) {
    int k, plain = 1;
    if (in_dq) {
        for (k = 0; v[k]; k++) {
            if (v[k] == '"' || v[k] == '\\' || v[k] == '$') ss_add(b, '\\');
            ss_add(b, v[k]);
        }
        return;
    }
    for (k = 0; v[k]; k++) {
        char c = v[k];
        if (c == ' ' || c == '\t' || c == '\'' || c == '"' || c == ';' || c == '|' || c == '&' || c == '\\' || c == '$') plain = 0;
    }
    if (plain) { ss_adds(b, v); return; }
    ss_add(b, '\'');
    for (k = 0; v[k]; k++) {
        if (v[k] == '\'') { ss_adds(b, "'\\''"); continue; }
        ss_add(b, v[k]);
    }
    ss_add(b, '\'');
}

static void ss_msg(char *err, int errmax, const char *a, const char *b) {
    int k = 0, j;
    if (!err || errmax <= 0) return;
    for (j = 0; a[j] && k < errmax - 1; j++) err[k++] = a[j];
    for (j = 0; b && b[j] && k < errmax - 1; j++) err[k++] = b[j];
    err[k] = 0;
}

/* the word of ${NAME op word}: its own $NAME expanded (one level),
 * quotes removed */
static int ss_word(const char *w, int len, char *out, int max, const shs_env_t *env) {
    int k = 0, o = 0, q = 0;
    while (k < len) {
        char c = w[k];
        if (q == '\'') { if (c == '\'') q = 0; else if (o < max - 1) out[o++] = c; k++; continue; }
        if (c == '\'' && !q) { q = '\''; k++; continue; }
        if (c == '"') { q = q ? 0 : '"'; k++; continue; }
        if (c == '\\' && k + 1 < len) { if (o < max - 1) out[o++] = w[k + 1]; k += 2; continue; }
        if (c == '$' && k + 1 < len && ss_alpha(w[k + 1])) {
            char name[SHS_NAME_MAX];
            const char *v;
            int n = 0;
            k++;
            while (k < len && ss_alnum(w[k]) && n < SHS_NAME_MAX - 1) name[n++] = w[k++];
            name[n] = 0;
            v = env->get ? env->get(env->ctx, name) : 0;
            while (v && *v && o < max - 1) out[o++] = *v++;
            continue;
        }
        if (o < max - 1) out[o++] = c;
        k++;
    }
    out[o] = 0;
    return o;
}

/* ${...} with line + k on the {; returns the index after } or < 0 */
static int ss_brace(const char *line, int k, ss_buf_t *b, int in_dq, const shs_env_t *env, char *err, int errmax) {
    char name[SHS_NAME_MAX], word[SHS_VALUE_MAX];
    const char *v;
    int n = 0, end, depth = 0, colon = 0, count = 0;
    char op = 0;
    k++;
    if (line[k] == '#' && line[k + 1] != '}') { count = 1; k++; }
    if (line[k] == '?' && line[k + 1] == '}') {
        ss_addi(b, env->last_rc);
        return k + 2;
    }
    if (!ss_alpha(line[k])) { ss_msg(err, errmax, "substitution invalide", 0); return SHS_E_BAD; }
    while (ss_alnum(line[k])) {
        if (n >= SHS_NAME_MAX - 1) { ss_msg(err, errmax, "nom trop long", 0); return SHS_E_BAD; }
        name[n++] = line[k++];
    }
    name[n] = 0;
    if (count) {
        if (line[k] != '}') { ss_msg(err, errmax, "substitution invalide", 0); return SHS_E_BAD; }
        v = env->get ? env->get(env->ctx, name) : 0;
        ss_addu(b, (unsigned)(v ? ss_len(v) : 0));
        return k + 1;
    }
    if (line[k] == '}') {
        v = env->get ? env->get(env->ctx, name) : 0;
        if (v) ss_add_value(b, v, in_dq);
        return k + 1;
    }
    if (line[k] == ':') { colon = 1; k++; }
    op = line[k];
    if (op != '-' && op != '=' && op != '+' && op != '?') { ss_msg(err, errmax, "substitution invalide", 0); return SHS_E_BAD; }
    k++;
    end = k;
    while (line[end] && !(line[end] == '}' && depth == 0)) {
        if (line[end] == '{') depth++;
        else if (line[end] == '}') depth--;
        end++;
    }
    if (!line[end]) { ss_msg(err, errmax, "} manquant", 0); return SHS_E_BAD; }
    (void)ss_word(line + k, end - k, word, (int)sizeof(word), env);
    v = env->get ? env->get(env->ctx, name) : 0;
    {
        int unset = !v || (colon && !v[0]);
        switch (op) {
        case '-':
            ss_add_value(b, unset ? word : v, in_dq);
            break;
        case '=':
            if (unset) {
                if (env->set) (void)env->set(env->ctx, name, word);
                ss_add_value(b, word, in_dq);
            } else ss_add_value(b, v, in_dq);
            break;
        case '+':
            if (!unset) ss_add_value(b, word, in_dq);
            break;
        default: /* ? */
            if (unset) {
                ss_msg(err, errmax, name, word[0] ? ": " : ": parametre non defini");
                if (word[0] && err) {
                    int e = ss_len(err), j;
                    for (j = 0; word[j] && e < errmax - 1; j++) err[e++] = word[j];
                    err[e] = 0;
                }
                return SHS_E_UNSET;
            }
            ss_add_value(b, v, in_dq);
        }
    }
    return end + 1;
}

int shs_expand(const char *line, char *out, int max, const shs_env_t *env, char *err, int errmax) {
    ss_buf_t b;
    int k = 0, q = 0, rc;
    b.out = out; b.max = max; b.n = 0; b.over = 0;
    if (err && errmax > 0) err[0] = 0;
    while (line[k]) {
        char c = line[k];
        if (q == '\'') { ss_add(&b, c); if (c == '\'') q = 0; k++; continue; }
        if (c == '\\' && line[k + 1]) {
            if (line[k + 1] == '$') { ss_add(&b, '\\'); ss_add(&b, '$'); k += 2; continue; }
            ss_add(&b, c); ss_add(&b, line[k + 1]); k += 2; continue;
        }
        if (c == '\'' && !q) { q = '\''; ss_add(&b, c); k++; continue; }
        if (c == '"') { q = q ? 0 : '"'; ss_add(&b, c); k++; continue; }
        if (c == '$') {
            char d = line[k + 1];
            if (d == '?') { ss_addi(&b, env->last_rc); k += 2; continue; }
            if (d == '$') { ss_addi(&b, env->pid); k += 2; continue; }
            if (d == '#') { ss_addi(&b, env->argc); k += 2; continue; }
            if (d == '{') {
                rc = ss_brace(line, k + 1, &b, q == '"', env, err, errmax);
                if (rc < 0) return rc;
                k = rc;
                continue;
            }
            if (ss_alpha(d)) {
                char name[SHS_NAME_MAX];
                const char *v;
                int n = 0;
                k++;
                while (ss_alnum(line[k])) {
                    if (n < SHS_NAME_MAX - 1) name[n++] = line[k];
                    k++;
                }
                name[n] = 0;
                v = env->get ? env->get(env->ctx, name) : 0;
                if (v) ss_add_value(&b, v, q == '"');
                continue;
            }
        }
        ss_add(&b, c);
        k++;
    }
    out[b.n] = 0;
    if (q) { ss_msg(err, errmax, "guillemet non ferme", 0); return SHS_E_QUOTE; }
    if (b.over) { ss_msg(err, errmax, "ligne trop longue apres substitution", 0); return SHS_E_LONG; }
    return 0;
}

int shs_assignments(const char *line, char names[][SHS_NAME_MAX], char values[][SHS_VALUE_MAX], int max, int *n) {
    int k = 0, cnt = 0;
    *n = 0;
    while (ss_blank(line[k])) k++;
    if (!line[k]) return 0;
    while (line[k]) {
        int nl = 0, vl = 0, q = 0;
        if (!ss_alpha(line[k])) return 0;
        if (cnt >= max) return 0;
        while (ss_alnum(line[k])) {
            if (nl >= SHS_NAME_MAX - 1) return 0;
            names[cnt][nl++] = line[k++];
        }
        names[cnt][nl] = 0;
        if (line[k] != '=') return 0;
        k++;
        while (line[k] && (q || !ss_blank(line[k]))) {
            char c = line[k];
            if (q == '\'') { if (c == '\'') q = 0; else if (vl < SHS_VALUE_MAX - 1) values[cnt][vl++] = c; k++; continue; }
            if (c == '\'' && !q) { q = '\''; k++; continue; }
            if (c == '"') { q = q ? 0 : '"'; k++; continue; }
            if (c == '\\' && line[k + 1]) { if (vl < SHS_VALUE_MAX - 1) values[cnt][vl++] = line[k + 1]; k += 2; continue; }
            if (!q && (c == '|' || c == ';' || c == '&' || c == '<' || c == '>')) return 0;
            if (vl < SHS_VALUE_MAX - 1) values[cnt][vl++] = c;
            k++;
        }
        if (q) return 0;
        values[cnt][vl] = 0;
        cnt++;
        while (ss_blank(line[k])) k++;
    }
    *n = cnt;
    return cnt > 0;
}
