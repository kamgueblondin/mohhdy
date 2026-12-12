/* shell_xargs.c - Lot 157: xargs (see shell_xargs.h) */
#include "shell_xargs.h"

static int sx_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int sx_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
static void sx_cpy(char *d, int max, const char *s) {
    int k = 0;
    while (s[k] && k < max - 1) { d[k] = s[k]; k++; }
    d[k] = 0;
}
static void sx_cat(char *d, int max, const char *s) {
    int k = sx_len(d), j = 0;
    while (s[j] && k < max - 1) d[k++] = s[j++];
    d[k] = 0;
}
static int sx_num(const char *s, int *v) {
    int r = 0, k = 0;
    if (!s[0]) return -1;
    for (; s[k]; k++) {
        if (s[k] < '0' || s[k] > '9') return -1;
        r = r * 10 + (s[k] - '0');
        if (r > 100000) return -1;
    }
    *v = r;
    return 0;
}
static void sx_err(char *err, int errmax, const char *a, const char *b) {
    if (!err || errmax <= 0) return;
    err[0] = 0;
    sx_cpy(err, errmax, "xargs: ");
    sx_cat(err, errmax, a);
    if (b) sx_cat(err, errmax, b);
}

/* -d argument: a char or an escape (\n \t \\ \0 \xHH) */
static int sx_delim(const char *s) {
    if (s[0] != '\\') return s[1] ? -2 : (unsigned char)s[0];
    if (s[1] == 'n' && !s[2]) return '\n';
    if (s[1] == 't' && !s[2]) return '\t';
    if (s[1] == '\\' && !s[2]) return '\\';
    if (s[1] == '0' && !s[2]) return 0;
    if (s[1] == 'x' && s[2] && s[3] && !s[4]) {
        int v = 0, k;
        for (k = 2; k < 4; k++) {
            char c = s[k];
            v *= 16;
            if (c >= '0' && c <= '9') v += c - '0';
            else if (c >= 'a' && c <= 'f') v += c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') v += c - 'A' + 10;
            else return -2;
        }
        return v;
    }
    return -2;
}

int shx_parse(char args[][128], int argc, shx_opts_t *o, int *cmd_at, char *err, int errmax) {
    int i = 0, v;
    o->max_args = 0; o->max_lines = 0; o->repl = 0; o->delim = -1;
    o->trace = 0; o->no_empty = 0; o->size = SHX_LINE_MAX; o->exact = 0;
    while (i < argc && args[i][0] == '-' && args[i][1]) {
        const char *a = args[i];
        if (sx_eq(a, "--")) { i++; break; }
        if (sx_eq(a, "-t") || sx_eq(a, "--verbose")) { o->trace = 1; i++; continue; }
        if (sx_eq(a, "-r") || sx_eq(a, "--no-run-if-empty")) { o->no_empty = 1; i++; continue; }
        if (sx_eq(a, "-x") || sx_eq(a, "--exit")) { o->exact = 1; i++; continue; }
        if (sx_eq(a, "-0") || sx_eq(a, "--null")) { o->delim = 0; i++; continue; }
        if (a[1] == 'n' || a[1] == 'L' || a[1] == 's' || a[1] == 'I' || a[1] == 'd') {
            const char *val = a[2] ? a + 2 : (i + 1 < argc ? args[i + 1] : 0);
            int used = a[2] ? 1 : 2;
            if (!val) { sx_err(err, errmax, "option sans valeur: ", a); return 1; }
            if (a[1] == 'I') { o->repl = val; o->max_lines = 1; o->max_args = 0; }
            else if (a[1] == 'd') {
                v = sx_delim(val);
                if (v < 0) { sx_err(err, errmax, "delimiteur invalide: ", val); return 1; }
                o->delim = v;
            } else {
                if (sx_num(val, &v) != 0 || v <= 0) { sx_err(err, errmax, "nombre invalide: ", val); return 1; }
                if (a[1] == 'n') { o->max_args = v; o->max_lines = 0; }
                else if (a[1] == 'L') { o->max_lines = v; o->max_args = 0; }
                else {
                    if (v > SHX_LINE_MAX) v = SHX_LINE_MAX;
                    if (v < 16) { sx_err(err, errmax, "-s trop petit: ", val); return 1; }
                    o->size = v;
                }
            }
            i += used;
            continue;
        }
        sx_err(err, errmax, "option inconnue: ", a);
        return 1;
    }
    *cmd_at = i;
    return 0;
}

static int sx_blank(char c) { return c == ' ' || c == '\t' || c == '\n'; }

int shx_split(const shx_opts_t *o, const char *in, int n, shx_item_fn item, void *ctx, char *err, int errmax) {
    char buf[SHX_ITEM_MAX + 1];
    int k = 0, len = 0, rc;
    if (o->delim >= 0) {
        /* exact items: every delimiter ends one, a last one without its
         * delimiter counts, an empty one between two delimiters counts */
        int start = 0;
        for (k = 0; k <= n; k++) {
            if (k == n || (unsigned char)in[k] == (unsigned char)o->delim) {
                int l = k - start;
                if (k == n && l == 0) break;
                if (l > SHX_ITEM_MAX) { sx_err(err, errmax, "argument trop long", 0); return 1; }
                rc = item(in + start, l, 1, ctx);
                if (rc) return rc < 0 ? 0 : rc;
                start = k + 1;
            }
        }
        return 0;
    }
    if (o->repl) {
        /* -I: one line is one item, leading blanks cut, quotes kept as typed
         * except that they still group (POSIX: the line is the argument) */
        int start = 0;
        for (k = 0; k <= n; k++) {
            if (k == n || in[k] == '\n') {
                int s = start, l;
                while (s < k && (in[s] == ' ' || in[s] == '\t')) s++;
                l = k - s;
                if (l > 0) {
                    if (l > SHX_ITEM_MAX) { sx_err(err, errmax, "argument trop long", 0); return 1; }
                    rc = item(in + s, l, 1, ctx);
                    if (rc) return rc < 0 ? 0 : rc;
                }
                start = k + 1;
            }
        }
        return 0;
    }
    /* default: blanks separate, quote marks group, backslash escapes */
    {
        int q = 0, have = 0;
        for (k = 0; k < n; k++) {
            char c = in[k];
            if (q) {
                if (c == q) { q = 0; continue; }
                if (c == '\n') { sx_err(err, errmax, "guillemet non ferme", 0); return 1; }
                if (len >= SHX_ITEM_MAX) { sx_err(err, errmax, "argument trop long", 0); return 1; }
                buf[len++] = c;
                continue;
            }
            if (c == '\'' || c == '"') { q = c; have = 1; continue; }
            if (c == '\\' && k + 1 < n) {
                if (len >= SHX_ITEM_MAX) { sx_err(err, errmax, "argument trop long", 0); return 1; }
                buf[len++] = in[++k];
                have = 1;
                continue;
            }
            if (sx_blank(c)) {
                if (have) {
                    int eol = c == '\n';
                    buf[len] = 0;
                    rc = item(buf, len, eol, ctx);
                    if (rc) return rc < 0 ? 0 : rc;
                    len = 0;
                    have = 0;
                } else if (c == '\n') {
                    rc = item(0, 0, 1, ctx);        /* line end with no item */
                    if (rc) return rc < 0 ? 0 : rc;
                }
                continue;
            }
            if (len >= SHX_ITEM_MAX) { sx_err(err, errmax, "argument trop long", 0); return 1; }
            buf[len++] = c;
            have = 1;
        }
        if (q) { sx_err(err, errmax, "guillemet non ferme", 0); return 1; }
        if (have) {
            buf[len] = 0;
            rc = item(buf, len, 1, ctx);
            if (rc) return rc < 0 ? 0 : rc;
        }
    }
    return 0;
}

static int sx_plain(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '/' || c == '.' || c == '_' || c == '-' || c == '+' || c == ',' || c == ':' || c == '=' || c == '@' || c == '%';
}

int shx_append_word(char *line, int max, const char *s, int len) {
    int at = sx_len(line), k, need = len, plain = len > 0;
    for (k = 0; k < len; k++) {
        if (!sx_plain(s[k])) plain = 0;
        if (s[k] == '\'') need += 3;
    }
    if (!plain) need += 2;
    if (at > 0) need++;
    if (at + need > max - 1) return -1;
    if (at > 0) line[at++] = ' ';
    if (!plain) line[at++] = '\'';
    for (k = 0; k < len; k++) {
        if (s[k] == '\'' && !plain) {
            line[at++] = '\''; line[at++] = '\\'; line[at++] = '\''; line[at++] = '\'';
        } else line[at++] = s[k];
    }
    if (!plain) line[at++] = '\'';
    line[at] = 0;
    return 0;
}

typedef struct {
    const shx_opts_t *o;
    char (*args)[128];
    int argc, cmd_at;
    char base[SHX_LINE_MAX];
    char line[SHX_LINE_MAX];
    int items, lines, runs, ran, status, stop;
    shx_run_fn run;
    void *ctx;
    shx_out_fn out, err;
} sx_state_t;

static void sx_start(sx_state_t *st) {
    sx_cpy(st->line, (int)sizeof(st->line), st->base);
    st->items = 0;
    st->lines = 0;
}

static int sx_flush(sx_state_t *st) {
    int rc;
    if (st->stop) return 1;
    if (st->runs >= SHX_RUNS_MAX) {
        if (st->err) st->err("xargs: trop de commandes (512)\n");
        st->status = 1;
        st->stop = 1;
        return 1;
    }
    if (st->o->trace && st->err) { st->err(st->line); st->err("\n"); }
    rc = st->run(st->line, st->ctx);
    st->runs++;
    st->ran = 1;
    if (rc == 255) { st->status = 124; st->stop = 1; return 1; }
    if (rc != 0) st->status = 123;
    sx_start(st);
    return 0;
}

/* -I: the initial arguments with every STR replaced by the item */
static int sx_replace_run(sx_state_t *st, const char *s, int len) {
    char word[SHX_LINE_MAX];
    int i, rl = sx_len(st->o->repl);
    st->line[0] = 0;
    for (i = st->cmd_at; i < st->argc || i == st->cmd_at; i++) {
        const char *a = i < st->argc ? st->args[i] : "echo";
        int w = 0, k = 0;
        while (a[k]) {
            if (rl > 0 && a[k] == st->o->repl[0]) {
                int j = 0;
                while (j < rl && a[k + j] == st->o->repl[j]) j++;
                if (j == rl) {
                    int m;
                    for (m = 0; m < len && w < (int)sizeof(word) - 1; m++) word[w++] = s[m];
                    k += rl;
                    continue;
                }
            }
            if (w < (int)sizeof(word) - 1) word[w++] = a[k];
            k++;
        }
        word[w] = 0;
        if (i == st->cmd_at) {
            sx_cpy(st->line, (int)sizeof(st->line), word);
        } else if (shx_append_word(st->line, st->o->size, word, w) != 0) {
            if (st->err) st->err("xargs: ligne de commande trop longue\n");
            st->status = 1;
            st->stop = 1;
            return 1;
        }
        if (i >= st->argc) break;
    }
    return sx_flush(st);
}

static int sx_item(const char *s, int len, int eol, void *vctx) {
    sx_state_t *st = (sx_state_t*)vctx;
    if (st->stop) return -1;
    if (st->o->repl) return s ? (sx_replace_run(st, s, len) ? -1 : 0) : 0;
    if (s) {
        char save[SHX_LINE_MAX];
        sx_cpy(save, (int)sizeof(save), st->line);
        if (shx_append_word(st->line, st->o->size, s, len) != 0) {
            if (st->items == 0 || st->o->exact) {
                if (st->err) st->err("xargs: ligne de commande trop longue\n");
                st->status = 1;
                st->stop = 1;
                return -1;
            }
            sx_cpy(st->line, (int)sizeof(st->line), save);
            if (sx_flush(st)) return -1;
            if (shx_append_word(st->line, st->o->size, s, len) != 0) {
                if (st->err) st->err("xargs: ligne de commande trop longue\n");
                st->status = 1;
                st->stop = 1;
                return -1;
            }
        }
        st->items++;
        if (st->o->max_args && st->items >= st->o->max_args) return sx_flush(st) ? -1 : 0;
    }
    if (eol && st->o->max_lines && (s || st->items)) {
        st->lines++;
        if (st->lines >= st->o->max_lines && st->items) return sx_flush(st) ? -1 : 0;
    }
    return 0;
}

int shx_run(const shx_opts_t *o, char args[][128], int argc, int cmd_at, const char *in, int n,
            shx_run_fn run, void *ctx, shx_out_fn out, shx_out_fn err) {
    static sx_state_t st;
    char msg[96];
    int i, rc;
    st.o = o; st.args = args; st.argc = argc; st.cmd_at = cmd_at;
    st.run = run; st.ctx = ctx; st.out = out; st.err = err;
    st.runs = 0; st.ran = 0; st.status = 0; st.stop = 0;
    st.base[0] = 0;
    if (cmd_at >= argc) sx_cpy(st.base, (int)sizeof(st.base), "echo");
    for (i = cmd_at; i < argc; i++) {
        if (i == cmd_at) sx_cpy(st.base, (int)sizeof(st.base), args[i]);
        else if (shx_append_word(st.base, o->size, args[i], sx_len(args[i])) != 0) {
            if (err) err("xargs: ligne de commande trop longue\n");
            return 1;
        }
    }
    sx_start(&st);
    msg[0] = 0;
    rc = shx_split(o, in ? in : "", in ? n : 0, sx_item, &st, msg, (int)sizeof(msg));
    if (rc) {
        if (err) { err(msg); err("\n"); }
        return 1;
    }
    if (st.stop) return st.status;
    if (o->repl) return st.status;
    if (st.items > 0 || (!st.ran && !o->no_empty)) (void)sx_flush(&st);
    return st.status;
}
