/* shell_text.c - Lot 155: text and file tools of the shell (see
 * shell_text.h). Freestanding: no libc, static buffers only. */
#include "shell_text.h"
#include "wf_deflate.h"
#include "../kernel/sha256.h"

static const char *const g_names[SHTX_COUNT] = {
    "uniq", "cut", "tr", "nl", "tac", "rev", "seq", "diff", "cmp", "sha256sum", "crc32",
    "base64", "xxd", "fold", "paste", "comm"
};

static int tx_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

int shtx_lookup(const char *name) {
    int i;
    if (!name) return -1;
    for (i = 0; i < SHTX_COUNT; i++) if (tx_eq(name, g_names[i])) return i;
    return -1;
}

const char *shtx_name(int prog) { return prog >= 0 && prog < SHTX_COUNT ? g_names[prog] : "?"; }

/* ------------------------------------------------------------ output */

static shtx_out_fn g_out, g_err;
static char g_line[1024];
static int g_ll;

static void flush_line(void) {
    if (g_ll > 0) { g_line[g_ll] = 0; g_out(g_line); g_ll = 0; }
}

static void put_c(char c) {
    if (g_ll >= (int)sizeof(g_line) - 1) flush_line();
    g_line[g_ll++] = c;
    if (c == '\n') flush_line();
}

static void put_n(const char *s, int n) { int i; for (i = 0; i < n; i++) put_c(s[i]); }
static void put_s(const char *s) { while (*s) put_c(*s++); }

static int fmt_u(char *o, unsigned long v) {
    char t[24];
    int n = 0, i;
    do { t[n++] = (char)('0' + v % 10UL); v /= 10UL; } while (v);
    for (i = 0; i < n; i++) o[i] = t[n - 1 - i];
    o[n] = 0;
    return n;
}

static void put_u(unsigned long v) { char b[24]; fmt_u(b, v); put_s(b); }

static void put_pad_u(unsigned long v, int width, char pad) {
    char b[24];
    int n = fmt_u(b, v);
    while (n < width--) put_c(pad);
    put_s(b);
}

static void put_hex(unsigned long v, int digits) {
    static const char hx[] = "0123456789abcdef";
    while (digits-- > 0) put_c(hx[(v >> (digits * 4)) & 15UL]);
}

/* one error line "cmd: a b c" */
static void err3(const char *cmd, const char *a, const char *b) {
    static char m[320];
    int n = 0;
    const char *p;
    flush_line();
    for (p = cmd; *p && n < 300; p++) m[n++] = *p;
    if (a) { m[n++] = ':'; m[n++] = ' '; for (p = a; *p && n < 300; p++) m[n++] = *p; }
    if (b) { m[n++] = ':'; m[n++] = ' '; for (p = b; *p && n < 316; p++) m[n++] = *p; }
    m[n] = 0;
    g_err(m);
}

/* ------------------------------------------------------------ files */

static char g_a[FSOPS_FILE_MAX + 1];
static char g_b[FSOPS_FILE_MAX + 1];
static char g_c[FSOPS_FILE_MAX + 1];

static int load(const fsops_io_t *io, const char *cwd, const char *cmd, const char *arg, char *buf, int *len) {
    char path[FSOPS_PATH_MAX];
    os_dirent_t st;
    int n;
    fsops_resolve(cwd, arg, path, FSOPS_PATH_MAX);
    if (!io->stat || io->stat(path, &st) != 0) { err3(cmd, arg, "fichier introuvable"); return -1; }
    if (st.flags & OS_DIRENT_DIR) { err3(cmd, arg, "est un dossier"); return -1; }
    n = fsops_read(io, path, buf, FSOPS_FILE_MAX);
    if (n < 0) { err3(cmd, arg, "lecture impossible"); return -1; }
    buf[n] = 0;
    *len = n;
    return 0;
}

static int exists(const fsops_io_t *io, const char *path) {
    os_dirent_t st;
    return io->stat && io->stat(path, &st) == 0;
}

/* line table over a loaded buffer; a last line without '\n' counts */
typedef struct {
    const char *p[SHTX_LINES_MAX];
    int len[SHTX_LINES_MAX];
    int n;
    int cut; /* 1 when the file had more lines than SHTX_LINES_MAX */
} lines_t;

static lines_t g_la, g_lb;

static void split(const char *buf, int n, lines_t *t) {
    int i = 0, s = 0;
    t->n = 0;
    t->cut = 0;
    while (i < n) {
        if (buf[i] == '\n') {
            if (t->n >= SHTX_LINES_MAX) { t->cut = 1; return; }
            t->p[t->n] = buf + s; t->len[t->n] = i - s; t->n++;
            s = i + 1;
        }
        i++;
    }
    if (s < n) {
        if (t->n >= SHTX_LINES_MAX) { t->cut = 1; return; }
        t->p[t->n] = buf + s; t->len[t->n] = n - s; t->n++;
    }
}

static int load_lines(const fsops_io_t *io, const char *cwd, const char *cmd, const char *arg,
                      char *buf, lines_t *t) {
    int n;
    if (load(io, cwd, cmd, arg, buf, &n) != 0) return -1;
    split(buf, n, t);
    if (t->cut) { err3(cmd, arg, "plus de 4096 lignes"); return -1; }
    return 0;
}

static char low(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static int line_eq(const char *a, int al, const char *b, int bl, int icase) {
    int i;
    if (al != bl) return 0;
    for (i = 0; i < al; i++) {
        if (icase ? low(a[i]) != low(b[i]) : a[i] != b[i]) return 0;
    }
    return 1;
}

static int line_cmp(const char *a, int al, const char *b, int bl) {
    int i, n = al < bl ? al : bl;
    for (i = 0; i < n; i++) {
        if ((unsigned char)a[i] != (unsigned char)b[i]) return (unsigned char)a[i] < (unsigned char)b[i] ? -1 : 1;
    }
    return al == bl ? 0 : (al < bl ? -1 : 1);
}

static int parse_int(const char *s, long *v) {
    long r = 0;
    int neg = 0, any = 0;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    while (*s >= '0' && *s <= '9') {
        if (r > 100000000L) return -1;
        r = r * 10 + (*s - '0');
        s++;
        any = 1;
    }
    if (!any || *s) return -1;
    *v = neg ? -r : r;
    return 0;
}

/* ------------------------------------------------------------ uniq */

static int run_uniq(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    int count = 0, dup = 0, uni = 0, icase = 0, i, j, file = -1;
    for (i = 0; i < argc; i++) {
        if (tx_eq(args[i], "-c")) count = 1;
        else if (tx_eq(args[i], "-d")) dup = 1;
        else if (tx_eq(args[i], "-u")) uni = 1;
        else if (tx_eq(args[i], "-i")) icase = 1;
        else if (args[i][0] == '-' && args[i][1]) { err3("uniq", args[i], "option inconnue"); return 1; }
        else if (file < 0) file = i;
        else { err3("uniq", "trop d'arguments", 0); return 1; }
    }
    if (file < 0) { err3("uniq", "fichier manquant", 0); return 1; }
    if (load_lines(io, cwd, "uniq", args[file], g_a, &g_la) != 0) return 1;
    for (i = 0; i < g_la.n; i = j) {
        int run;
        j = i + 1;
        while (j < g_la.n && line_eq(g_la.p[i], g_la.len[i], g_la.p[j], g_la.len[j], icase)) j++;
        run = j - i;
        if ((dup && run < 2) || (uni && run > 1)) continue;
        if (count) { put_pad_u((unsigned long)run, 7, ' '); put_c(' '); }
        put_n(g_la.p[i], g_la.len[i]);
        put_c('\n');
    }
    return 0;
}

/* ------------------------------------------------------------ cut */

int shtx_cut_list(const char *spec, unsigned char *sel, int max) {
    int i;
    for (i = 0; i <= max; i++) sel[i] = 0;
    if (!spec || !*spec) return -1;
    while (*spec) {
        long a = 0, b = 0;
        int have_a = 0, have_b = 0, range = 0;
        while (*spec >= '0' && *spec <= '9') { a = a * 10 + (*spec++ - '0'); have_a = 1; if (a > max) a = max + 1; }
        if (*spec == '-') {
            range = 1;
            spec++;
            while (*spec >= '0' && *spec <= '9') { b = b * 10 + (*spec++ - '0'); have_b = 1; if (b > max) b = max; }
        }
        if (*spec == ',') spec++;
        else if (*spec) return -1;
        if (!have_a && !have_b) return -1;
        if (!range) { if (a < 1) return -1; b = a; }
        else {
            if (!have_a) a = 1;
            if (!have_b) b = max;
            if (a < 1 || b < a) return -1;
        }
        for (i = (int)a; i <= (int)b && i <= max; i++) sel[i] = 1;
    }
    return 0;
}

#define CUT_MAX 1024
static unsigned char g_sel[CUT_MAX + 1];

static int run_cut(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    int mode = 0, i, file = -1, only = 0, l;
    char delim = '\t';
    const char *list = 0;
    for (i = 0; i < argc; i++) {
        if ((tx_eq(args[i], "-f") || tx_eq(args[i], "-c")) && i + 1 < argc) {
            mode = args[i][1];
            list = args[++i];
        } else if ((args[i][0] == '-' && (args[i][1] == 'f' || args[i][1] == 'c')) && args[i][2]) {
            mode = args[i][1];
            list = args[i] + 2;
        } else if (tx_eq(args[i], "-d") && i + 1 < argc) {
            delim = args[++i][0];
        } else if (args[i][0] == '-' && args[i][1] == 'd' && args[i][2]) {
            delim = args[i][2];
        } else if (tx_eq(args[i], "-s")) {
            only = 1;
        } else if (args[i][0] == '-' && args[i][1]) {
            err3("cut", args[i], "option inconnue");
            return 1;
        } else if (file < 0) file = i;
        else { err3("cut", "trop d'arguments", 0); return 1; }
    }
    if (!mode) { err3("cut", "-f LISTE ou -c LISTE requis", 0); return 1; }
    if (shtx_cut_list(list, g_sel, CUT_MAX) != 0) { err3("cut", list, "liste invalide"); return 1; }
    if (file < 0) { err3("cut", "fichier manquant", 0); return 1; }
    if (load_lines(io, cwd, "cut", args[file], g_a, &g_la) != 0) return 1;
    for (l = 0; l < g_la.n; l++) {
        const char *p = g_la.p[l];
        int n = g_la.len[l], k;
        if (mode == 'c') {
            for (k = 0; k < n; k++) if (k + 1 <= CUT_MAX && g_sel[k + 1]) put_c(p[k]);
            put_c('\n');
            continue;
        }
        {
            int field = 1, start = 0, first = 1, has = 0;
            for (k = 0; k < n; k++) if (p[k] == delim) { has = 1; break; }
            if (!has) {
                if (!only) { put_n(p, n); put_c('\n'); }
                continue;
            }
            for (k = 0; k <= n; k++) {
                if (k == n || p[k] == delim) {
                    if (field <= CUT_MAX && g_sel[field]) {
                        if (!first) put_c(delim);
                        put_n(p + start, k - start);
                        first = 0;
                    }
                    field++;
                    start = k + 1;
                }
            }
            put_c('\n');
        }
    }
    return 0;
}

/* ------------------------------------------------------------ tr */

static int class_set(const char *name, int nlen, unsigned char *out, int at) {
    int c;
    struct { const char *n; int lo, hi, lo2, hi2, lo3, hi3; } cls[] = {
        {"upper", 'A', 'Z', 1, 0, 1, 0}, {"lower", 'a', 'z', 1, 0, 1, 0}, {"digit", '0', '9', 1, 0, 1, 0},
        {"alpha", 'A', 'Z', 'a', 'z', 1, 0}, {"alnum", '0', '9', 'A', 'Z', 'a', 'z'}, {"space", 9, 13, ' ', ' ', 1, 0},
        {"blank", 9, 9, ' ', ' ', 1, 0}, {"punct", 33, 47, 58, 64, 91, 96}, {"xdigit", '0', '9', 'A', 'F', 'a', 'f'}
    };
    int i, k;
    for (i = 0; i < (int)(sizeof(cls) / sizeof(cls[0])); i++) {
        const char *n = cls[i].n;
        for (k = 0; k < nlen && n[k] && n[k] == name[k]; k++) { }
        if (k != nlen || n[k]) continue;
        for (c = cls[i].lo; c <= cls[i].hi; c++) { if (at >= 256) return -1; out[at++] = (unsigned char)c; }
        for (c = cls[i].lo2; c <= cls[i].hi2; c++) { if (at >= 256) return -1; out[at++] = (unsigned char)c; }
        for (c = cls[i].lo3; c <= cls[i].hi3; c++) { if (at >= 256) return -1; out[at++] = (unsigned char)c; }
        if (i == 7) for (c = 123; c <= 126; c++) { if (at >= 256) return -1; out[at++] = (unsigned char)c; }
        return at;
    }
    return -1;
}

static int tr_char(const char **ps) {
    const char *s = *ps;
    int c;
    if (*s == '\\' && s[1]) {
        s++;
        switch (*s) {
            case 'n': c = '\n'; break;
            case 't': c = '\t'; break;
            case 'r': c = '\r'; break;
            case '\\': c = '\\'; break;
            case 's': c = ' '; break; /* the shell splits words on blanks */
            default:
                if (*s >= '0' && *s <= '7') {
                    c = 0;
                    while (*s >= '0' && *s <= '7' && c < 32) { c = c * 8 + (*s - '0'); s++; }
                    *ps = s;
                    return c & 255;
                }
                c = (unsigned char)*s;
        }
        *ps = s + 1;
        return c;
    }
    *ps = s + 1;
    return (unsigned char)*s;
}

int shtx_tr_set(const char *spec, unsigned char *out) {
    int n = 0;
    const char *s = spec;
    while (*s) {
        int c, hi;
        if (s[0] == '[' && s[1] == ':') {
            const char *e = s + 2;
            while (*e && !(e[0] == ':' && e[1] == ']')) e++;
            if (!*e) return -1;
            n = class_set(s + 2, (int)(e - (s + 2)), out, n);
            if (n < 0) return -1;
            s = e + 2;
            continue;
        }
        c = tr_char(&s);
        if (*s == '-' && s[1]) {
            s++;
            hi = tr_char(&s);
            if (hi < c) return -1;
            for (; c <= hi; c++) { if (n >= 256) return -1; out[n++] = (unsigned char)c; }
            continue;
        }
        if (n >= 256) return -1;
        out[n++] = (unsigned char)c;
    }
    return n;
}

static int run_tr(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    static unsigned char s1[256], s2[256];
    unsigned char map[256], del[256], sq[256];
    int del_mode = 0, squeeze = 0, i, nset = 0, n1 = 0, n2 = 0, len, last = -1;
    const char *sets[2] = {0, 0};
    const char *file = 0;
    for (i = 0; i < argc; i++) {
        if (tx_eq(args[i], "-d")) del_mode = 1;
        else if (tx_eq(args[i], "-s")) squeeze = 1;
        else if (tx_eq(args[i], "-ds") || tx_eq(args[i], "-sd")) { del_mode = 1; squeeze = 1; }
        else if (i == argc - 1 && nset >= 1) file = args[i];
        else if (nset < 2) sets[nset++] = args[i];
        else { err3("tr", "trop d'arguments", 0); return 1; }
    }
    if (!file || nset < 1) { err3("tr", "usage: tr [-d] [-s] SET1 [SET2] FICHIER", 0); return 1; }
    n1 = shtx_tr_set(sets[0], s1);
    if (n1 < 0) { err3("tr", sets[0], "ensemble invalide"); return 1; }
    if (sets[1]) {
        n2 = shtx_tr_set(sets[1], s2);
        if (n2 < 0) { err3("tr", sets[1], "ensemble invalide"); return 1; }
    }
    if (!del_mode && !squeeze && !sets[1]) { err3("tr", "SET2 manquant", 0); return 1; }
    if (!del_mode && sets[1] && n2 == 0) { err3("tr", "SET2 vide", 0); return 1; }
    for (i = 0; i < 256; i++) { map[i] = (unsigned char)i; del[i] = 0; sq[i] = 0; }
    if (del_mode) {
        for (i = 0; i < n1; i++) del[s1[i]] = 1;
        if (squeeze && sets[1]) for (i = 0; i < n2; i++) sq[s2[i]] = 1;
    } else if (sets[1]) {
        for (i = 0; i < n1; i++) map[s1[i]] = s2[i < n2 ? i : n2 - 1];
        if (squeeze) for (i = 0; i < n2; i++) sq[s2[i]] = 1;
    } else {
        for (i = 0; i < n1; i++) sq[s1[i]] = 1;
    }
    if (load(io, cwd, "tr", file, g_a, &len) != 0) return 1;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)g_a[i];
        if (del[c]) continue;
        c = map[c];
        if (squeeze && sq[c] && last == c) continue;
        last = c;
        put_c((char)c);
    }
    flush_line();
    return 0;
}

/* ------------------------------------------------------------ nl tac rev */

static int one_file(const char *cmd, int argc, int *file) {
    if (argc < 1) { err3(cmd, "fichier manquant", 0); return -1; }
    *file = argc - 1;
    return 0;
}

static int run_nl(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    int all = 0, i, file = -1, no = 0;
    for (i = 0; i < argc; i++) {
        if (tx_eq(args[i], "-b") && i + 1 < argc) {
            i++;
            if (tx_eq(args[i], "a")) all = 1;
            else if (tx_eq(args[i], "t")) all = 0;
            else { err3("nl", args[i], "style inconnu (a ou t)"); return 1; }
        } else if (tx_eq(args[i], "-ba")) all = 1;
        else if (tx_eq(args[i], "-bt")) all = 0;
        else if (file < 0) file = i;
        else { err3("nl", "trop d'arguments", 0); return 1; }
    }
    if (file < 0) { err3("nl", "fichier manquant", 0); return 1; }
    if (load_lines(io, cwd, "nl", args[file], g_a, &g_la) != 0) return 1;
    for (i = 0; i < g_la.n; i++) {
        if (all || g_la.len[i] > 0) {
            put_pad_u((unsigned long)++no, 6, ' ');
            put_c('\t');
        } else {
            put_s("       ");
        }
        put_n(g_la.p[i], g_la.len[i]);
        put_c('\n');
    }
    return 0;
}

static int run_tac_rev(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc) {
    const char *cmd = shtx_name(prog);
    int file, i, k;
    if (one_file(cmd, argc, &file) != 0) return 1;
    if (argc != 1) { err3(cmd, "un seul fichier", 0); return 1; }
    if (load_lines(io, cwd, cmd, args[file], g_a, &g_la) != 0) return 1;
    if (prog == SHTX_TAC) {
        for (i = g_la.n - 1; i >= 0; i--) { put_n(g_la.p[i], g_la.len[i]); put_c('\n'); }
        return 0;
    }
    for (i = 0; i < g_la.n; i++) {
        for (k = g_la.len[i] - 1; k >= 0; k--) put_c(g_la.p[i][k]);
        put_c('\n');
    }
    return 0;
}

/* ------------------------------------------------------------ seq */

static int run_seq(char args[][128], int argc) {
    long v[3], first = 1, step = 1, last, x;
    int nv = 0, i, width = 0, eqw = 0, count = 0;
    const char *sep = "\n";
    for (i = 0; i < argc; i++) {
        if (tx_eq(args[i], "-s") && i + 1 < argc) { sep = args[++i]; continue; }
        if (tx_eq(args[i], "-w")) { eqw = 1; continue; }
        if (nv >= 3 || parse_int(args[i], &v[nv]) != 0) { err3("seq", args[i], "nombre entier attendu"); return 1; }
        nv++;
    }
    if (nv == 0) { err3("seq", "usage: seq [-s SEP] [-w] [PREMIER [PAS]] DERNIER", 0); return 1; }
    if (nv == 1) last = v[0];
    else if (nv == 2) { first = v[0]; last = v[1]; }
    else { first = v[0]; step = v[1]; last = v[2]; }
    if (step == 0) { err3("seq", "pas nul", 0); return 1; }
    if (eqw) {
        char b[24];
        long a1 = first < 0 ? -first : first, a2 = last < 0 ? -last : last;
        int w1 = fmt_u(b, (unsigned long)a1) + (first < 0), w2 = fmt_u(b, (unsigned long)a2) + (last < 0);
        width = w1 > w2 ? w1 : w2;
    }
    for (x = first; step > 0 ? x <= last : x >= last; x += step) {
        if (++count > SHTX_SEQ_MAX) { flush_line(); err3("seq", "plus de 10000 nombres", 0); return 1; }
        if (count > 1) put_s(sep);
        if (x < 0) {
            put_c('-');
            put_pad_u((unsigned long)(-x), width ? width - 1 : 0, '0');
        } else {
            put_pad_u((unsigned long)x, width, '0');
        }
    }
    if (count) put_c('\n');
    return 0;
}

/* ------------------------------------------------------------ diff */

static int g_trace[(SHTX_DIFF_MAX_EDITS + 1) * (SHTX_DIFF_MAX_EDITS + 1)];
static int g_v[2 * SHTX_DIFF_MAX_EDITS + 3];

int shtx_diff_ops(const char *const *a, const int *alen, int na,
                  const char *const *b, const int *blen, int nb,
                  int icase, int max_edits, char *ops, int ops_cap) {
    int d, k, x, y, found = -1, n = 0, i;
    const int off = SHTX_DIFF_MAX_EDITS + 1;
    if (max_edits > SHTX_DIFF_MAX_EDITS) max_edits = SHTX_DIFF_MAX_EDITS;
    if (na + nb > ops_cap) return -1;
    g_v[off + 1] = 0;
    for (d = 0; d <= max_edits && found < 0; d++) {
        for (k = -d; k <= d; k += 2) {
            if (k == -d || (k != d && g_v[off + k - 1] < g_v[off + k + 1])) x = g_v[off + k + 1];
            else x = g_v[off + k - 1] + 1;
            y = x - k;
            while (x < na && y < nb && line_eq(a[x], alen[x], b[y], blen[y], icase)) { x++; y++; }
            g_v[off + k] = x;
            if (x >= na && y >= nb) found = d;
        }
        for (k = -d; k <= d; k++) g_trace[d * d + k + d] = g_v[off + k];
    }
    if (found < 0) return -1;
    x = na; y = nb;
    for (d = found; d > 0; d--) {
        const int *pv = &g_trace[(d - 1) * (d - 1) + (d - 1)]; /* pv[k] for k in -(d-1)..d-1 */
        int pk, px, py;
        k = x - y;
        if (k == -d || (k != d && pv[k - 1] < pv[k + 1])) pk = k + 1;
        else pk = k - 1;
        px = pv[pk];
        py = px - pk;
        while (x > px && y > py) { ops[n++] = 'K'; x--; y--; }
        if (pk == k + 1) { ops[n++] = 'I'; y--; }
        else { ops[n++] = 'D'; x--; }
    }
    while (x > 0 && y > 0) { ops[n++] = 'K'; x--; y--; }
    for (i = 0; i < n / 2; i++) { char t = ops[i]; ops[i] = ops[n - 1 - i]; ops[n - 1 - i] = t; }
    return n;
}

static char g_ops[2 * SHTX_LINES_MAX];
static int g_apos[2 * SHTX_LINES_MAX + 1], g_bpos[2 * SHTX_LINES_MAX + 1];

static void hunk_range(int start, int count) {
    put_u((unsigned long)(count == 0 ? start : start + 1));
    if (count != 1) { put_c(','); put_u((unsigned long)count); }
}

static void diff_line(char tag, const char *p, int n) {
    put_c(tag);
    put_n(p, n);
    put_c('\n');
}

static int run_diff(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    int quiet = 0, icase = 0, i, nf = 0, files[2] = {0, 0}, nops, s, e, last;
    for (i = 0; i < argc; i++) {
        if (tx_eq(args[i], "-u")) continue; /* unified is the only format */
        if (tx_eq(args[i], "-q")) quiet = 1;
        else if (tx_eq(args[i], "-i")) icase = 1;
        else if (args[i][0] == '-' && args[i][1]) { err3("diff", args[i], "option inconnue"); return 2; }
        else if (nf < 2) files[nf++] = i;
        else { err3("diff", "trop d'arguments", 0); return 2; }
    }
    if (nf != 2) { err3("diff", "usage: diff [-u] [-q] [-i] A B", 0); return 2; }
    if (load_lines(io, cwd, "diff", args[files[0]], g_a, &g_la) != 0) return 2;
    if (load_lines(io, cwd, "diff", args[files[1]], g_b, &g_lb) != 0) return 2;
    nops = shtx_diff_ops(g_la.p, g_la.len, g_la.n, g_lb.p, g_lb.len, g_lb.n, icase,
                         SHTX_DIFF_MAX_EDITS, g_ops, (int)sizeof(g_ops));
    if (nops < 0) { err3("diff", "plus de 256 lignes changees, comparaison abandonnee", 0); return 2; }
    for (i = 0; i < nops && g_ops[i] == 'K'; i++) { }
    if (i == nops) return 0;
    if (quiet) {
        put_s("Les fichiers "); put_s(args[files[0]]); put_s(" et "); put_s(args[files[1]]);
        put_s(" sont differents\n");
        return 1;
    }
    g_apos[0] = 0; g_bpos[0] = 0;
    for (i = 0; i < nops; i++) {
        g_apos[i + 1] = g_apos[i] + (g_ops[i] != 'I');
        g_bpos[i + 1] = g_bpos[i] + (g_ops[i] != 'D');
    }
    put_s("--- "); put_s(args[files[0]]); put_c('\n');
    put_s("+++ "); put_s(args[files[1]]); put_c('\n');
    i = 0;
    while (i < nops) {
        int j;
        if (g_ops[i] == 'K') { i++; continue; }
        s = i >= 3 ? i - 3 : 0;
        last = i;
        j = i;
        while (j < nops) {
            if (g_ops[j] != 'K') last = j;
            else if (j - last > 6) break;
            j++;
        }
        e = last + 1 + 3;
        if (e > nops) e = nops;
        put_s("@@ -");
        hunk_range(g_apos[s], g_apos[e] - g_apos[s]);
        put_s(" +");
        hunk_range(g_bpos[s], g_bpos[e] - g_bpos[s]);
        put_s(" @@\n");
        for (j = s; j < e; j++) {
            if (g_ops[j] == 'K') diff_line(' ', g_la.p[g_apos[j]], g_la.len[g_apos[j]]);
            else if (g_ops[j] == 'D') diff_line('-', g_la.p[g_apos[j]], g_la.len[g_apos[j]]);
            else diff_line('+', g_lb.p[g_bpos[j]], g_lb.len[g_bpos[j]]);
        }
        i = e;
    }
    return 1;
}

/* ------------------------------------------------------------ cmp */

static int run_cmp(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    int na, nb, i, line = 1;
    if (argc != 2) { err3("cmp", "usage: cmp A B", 0); return 2; }
    if (load(io, cwd, "cmp", args[0], g_a, &na) != 0) return 2;
    if (load(io, cwd, "cmp", args[1], g_b, &nb) != 0) return 2;
    for (i = 0; i < na && i < nb; i++) {
        if (g_a[i] != g_b[i]) {
            put_s(args[0]); put_c(' '); put_s(args[1]); put_s(" differ: byte ");
            put_u((unsigned long)i + 1UL); put_s(", line "); put_u((unsigned long)line); put_c('\n');
            return 1;
        }
        if (g_a[i] == '\n') line++;
    }
    if (na != nb) {
        flush_line();
        err3("cmp", "EOF on", na < nb ? args[0] : args[1]);
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------ sums */

static void hex_digest(const unsigned char *d, int n, char *out) {
    static const char hx[] = "0123456789abcdef";
    int i;
    for (i = 0; i < n; i++) { out[2 * i] = hx[d[i] >> 4]; out[2 * i + 1] = hx[d[i] & 15]; }
    out[2 * n] = 0;
}

static void sha256_of(const char *buf, int n, char hex[65]) {
    sha256_ctx_t c;
    unsigned char d[32];
    sha256_init(&c);
    sha256_update(&c, (const uint8_t *)buf, (uint32_t)n);
    sha256_final(&c, d);
    hex_digest(d, 32, hex);
}

static int run_sha256(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    char hex[65];
    int i, n, rc = 0;
    if (argc < 1) { err3("sha256sum", "fichier manquant", 0); return 1; }
    if (tx_eq(args[0], "-c")) {
        int bad = 0, ok = 0, l;
        if (argc != 2) { err3("sha256sum", "usage: sha256sum -c LISTE", 0); return 1; }
        if (load_lines(io, cwd, "sha256sum", args[1], g_c, &g_la) != 0) return 1;
        for (l = 0; l < g_la.n; l++) {
            const char *p = g_la.p[l];
            int len = g_la.len[l], k;
            static char name[FSOPS_PATH_MAX];
            if (len == 0) continue;
            if (len < 67 || p[64] != ' ' || (p[65] != ' ' && p[65] != '*')) {
                flush_line();
                err3("sha256sum", args[1], "ligne mal formee");
                bad++;
                continue;
            }
            for (k = 0; k < len - 66 && k < FSOPS_PATH_MAX - 1; k++) name[k] = p[66 + k];
            name[k] = 0;
            put_s(name);
            if (load(io, cwd, "sha256sum", name, g_a, &n) != 0) { put_s(": ECHEC (illisible)\n"); bad++; continue; }
            sha256_of(g_a, n, hex);
            for (k = 0; k < 64; k++) if (low(p[k]) != hex[k]) break;
            if (k == 64) { put_s(": OK\n"); ok++; }
            else { put_s(": ECHEC\n"); bad++; }
        }
        if (bad) {
            put_s("sha256sum: "); put_u((unsigned long)bad); put_s(" sur "); put_u((unsigned long)(bad + ok));
            put_s(" en echec\n");
        }
        return bad ? 1 : 0;
    }
    for (i = 0; i < argc; i++) {
        if (load(io, cwd, "sha256sum", args[i], g_a, &n) != 0) { rc = 1; continue; }
        sha256_of(g_a, n, hex);
        put_s(hex); put_s("  "); put_s(args[i]); put_c('\n');
    }
    return rc;
}

static int run_crc32(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    int i, n, rc = 0;
    if (argc < 1) { err3("crc32", "fichier manquant", 0); return 1; }
    for (i = 0; i < argc; i++) {
        if (load(io, cwd, "crc32", args[i], g_a, &n) != 0) { rc = 1; continue; }
        put_hex((unsigned long)wf_crc32(0, (const uint8_t *)g_a, n), 8);
        put_c(' '); put_u((unsigned long)n); put_c(' '); put_s(args[i]); put_c('\n');
    }
    return rc;
}

/* ------------------------------------------------------------ base64 */

static const char g_b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int shtx_b64_encode(const unsigned char *in, int n, char *out, int cap) {
    int i, o = 0;
    if (((n + 2) / 3) * 4 > cap) return -1;
    for (i = 0; i + 2 < n; i += 3) {
        unsigned v = ((unsigned)in[i] << 16) | ((unsigned)in[i + 1] << 8) | in[i + 2];
        out[o++] = g_b64[(v >> 18) & 63]; out[o++] = g_b64[(v >> 12) & 63];
        out[o++] = g_b64[(v >> 6) & 63]; out[o++] = g_b64[v & 63];
    }
    if (n - i == 1) {
        unsigned v = (unsigned)in[i] << 16;
        out[o++] = g_b64[(v >> 18) & 63]; out[o++] = g_b64[(v >> 12) & 63]; out[o++] = '='; out[o++] = '=';
    } else if (n - i == 2) {
        unsigned v = ((unsigned)in[i] << 16) | ((unsigned)in[i + 1] << 8);
        out[o++] = g_b64[(v >> 18) & 63]; out[o++] = g_b64[(v >> 12) & 63];
        out[o++] = g_b64[(v >> 6) & 63]; out[o++] = '=';
    }
    return o;
}

static int b64_val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}

int shtx_b64_decode(const char *in, int n, unsigned char *out, int cap) {
    unsigned acc = 0;
    int bits = 0, o = 0, i, pad = 0;
    for (i = 0; i < n; i++) {
        char c = in[i];
        int v;
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        if (c == '=') { pad++; continue; }
        if (pad) return -1; /* data after padding */
        v = b64_val(c);
        if (v < 0) return -1;
        acc = (acc << 6) | (unsigned)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (o >= cap) return -1;
            out[o++] = (unsigned char)(acc >> bits);
        }
    }
    if (pad > 2 || bits >= 6) return -1;
    return o;
}

static int run_base64(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    int dec = 0, i, nf = 0, files[2] = {0, 0}, n, m;
    char dst[FSOPS_PATH_MAX];
    for (i = 0; i < argc; i++) {
        if (tx_eq(args[i], "-d")) dec = 1;
        else if (args[i][0] == '-' && args[i][1]) { err3("base64", args[i], "option inconnue"); return 1; }
        else if (nf < 2) files[nf++] = i;
        else { err3("base64", "trop d'arguments", 0); return 1; }
    }
    if (nf < 1) { err3("base64", "fichier manquant", 0); return 1; }
    if (load(io, cwd, "base64", args[files[0]], g_a, &n) != 0) return 1;
    if (nf == 2) {
        fsops_resolve(cwd, args[files[1]], dst, FSOPS_PATH_MAX);
        if (exists(io, dst)) { err3("base64", args[files[1]], "existe deja"); return 1; }
    }
    if (dec) {
        m = shtx_b64_decode(g_a, n, (unsigned char *)g_b, FSOPS_FILE_MAX);
        if (m < 0) { err3("base64", args[files[0]], "entree base64 invalide"); return 1; }
        if (nf == 2) {
            if (fsops_write(io, dst, g_b, m) < 0) { err3("base64", args[files[1]], "ecriture impossible"); return 1; }
            put_s("base64 ok "); put_s(args[files[1]]); put_c(' '); put_u((unsigned long)m); put_s(" octets\n");
            return 0;
        }
        put_n(g_b, m);
        flush_line();
        return 0;
    }
    if (n > (FSOPS_FILE_MAX / 4) * 3 - 3) {
        /* 4/3 growth plus line breaks must fit one VFS file */
        if (nf == 2) { err3("base64", args[files[0]], "trop grand pour un fichier encode (48 Kio max)"); return 1; }
    }
    m = shtx_b64_encode((const unsigned char *)g_a, n, g_c, FSOPS_FILE_MAX);
    if (m < 0) { err3("base64", args[files[0]], "trop grand"); return 1; }
    if (nf == 2) {
        int o = 0, k;
        for (k = 0; k < m; k++) {
            if (o >= FSOPS_FILE_MAX - 1) { err3("base64", args[files[0]], "trop grand"); return 1; }
            g_b[o++] = g_c[k];
            if ((k + 1) % 76 == 0 && o < FSOPS_FILE_MAX) g_b[o++] = '\n';
        }
        if (m % 76 && o < FSOPS_FILE_MAX) g_b[o++] = '\n';
        if (fsops_write(io, dst, g_b, o) < 0) { err3("base64", args[files[1]], "ecriture impossible"); return 1; }
        put_s("base64 ok "); put_s(args[files[1]]); put_c(' '); put_u((unsigned long)o); put_s(" octets\n");
        return 0;
    }
    for (i = 0; i < m; i++) {
        put_c(g_c[i]);
        if ((i + 1) % 76 == 0) put_c('\n');
    }
    if (m % 76) put_c('\n');
    return 0;
}

/* ------------------------------------------------------------ xxd */

static int run_xxd(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    long off = 0, len = -1;
    int i, file = -1, n, p, k;
    for (i = 0; i < argc; i++) {
        if (tx_eq(args[i], "-s") && i + 1 < argc) {
            if (parse_int(args[++i], &off) != 0 || off < 0) { err3("xxd", args[i], "decalage invalide"); return 1; }
        } else if (tx_eq(args[i], "-l") && i + 1 < argc) {
            if (parse_int(args[++i], &len) != 0 || len < 0) { err3("xxd", args[i], "longueur invalide"); return 1; }
        } else if (file < 0) file = i;
        else { err3("xxd", "trop d'arguments", 0); return 1; }
    }
    if (file < 0) { err3("xxd", "fichier manquant", 0); return 1; }
    if (load(io, cwd, "xxd", args[file], g_a, &n) != 0) return 1;
    if (off > n) off = n;
    if (len < 0 || off + len > n) len = n - off;
    for (p = (int)off; p < off + len; p += 16) {
        int row = (int)(off + len - p) < 16 ? (int)(off + len - p) : 16, col = 0;
        put_hex((unsigned long)p, 8);
        put_s(": ");
        for (k = 0; k < 16; k++) {
            if (k < row) { put_hex((unsigned char)g_a[p + k], 2); col += 2; }
            if (k & 1) {
                if (k < row) { put_c(' '); col++; }
            }
        }
        while (col < 40) { put_c(' '); col++; }
        put_c(' ');
        for (k = 0; k < row; k++) {
            unsigned char c = (unsigned char)g_a[p + k];
            put_c(c >= 32 && c < 127 ? (char)c : '.');
        }
        put_c('\n');
    }
    return 0;
}

/* ------------------------------------------------------------ fold */

static int run_fold(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    long width = 80;
    int spaces = 0, i, file = -1, l;
    for (i = 0; i < argc; i++) {
        if (tx_eq(args[i], "-w") && i + 1 < argc) {
            if (parse_int(args[++i], &width) != 0 || width < 1 || width > 1000) {
                err3("fold", args[i], "largeur invalide (1 a 1000)");
                return 1;
            }
        } else if (tx_eq(args[i], "-s")) spaces = 1;
        else if (file < 0) file = i;
        else { err3("fold", "trop d'arguments", 0); return 1; }
    }
    if (file < 0) { err3("fold", "fichier manquant", 0); return 1; }
    if (load_lines(io, cwd, "fold", args[file], g_a, &g_la) != 0) return 1;
    for (l = 0; l < g_la.n; l++) {
        const char *p = g_la.p[l];
        int n = g_la.len[l], s = 0;
        while (n - s > width) {
            int cut = s + (int)width, k;
            if (spaces) {
                for (k = cut - 1; k > s; k--) if (p[k] == ' ') break;
                if (k > s) cut = k + 1;
            }
            put_n(p + s, cut - s);
            put_c('\n');
            s = cut;
        }
        put_n(p + s, n - s);
        put_c('\n');
    }
    return 0;
}

/* ------------------------------------------------------------ paste comm */

static int run_paste(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    char delim = '\t';
    int i, nf = 0, files[2] = {0, 0}, n;
    for (i = 0; i < argc; i++) {
        if (tx_eq(args[i], "-d") && i + 1 < argc) delim = args[++i][0];
        else if (nf < 2) files[nf++] = i;
        else { err3("paste", "trop d'arguments", 0); return 1; }
    }
    if (nf != 2) { err3("paste", "usage: paste [-d C] A B", 0); return 1; }
    if (load_lines(io, cwd, "paste", args[files[0]], g_a, &g_la) != 0) return 1;
    if (load_lines(io, cwd, "paste", args[files[1]], g_b, &g_lb) != 0) return 1;
    n = g_la.n > g_lb.n ? g_la.n : g_lb.n;
    for (i = 0; i < n; i++) {
        if (i < g_la.n) put_n(g_la.p[i], g_la.len[i]);
        put_c(delim);
        if (i < g_lb.n) put_n(g_lb.p[i], g_lb.len[i]);
        put_c('\n');
    }
    return 0;
}

static int run_comm(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    int hide[4] = {0, 0, 0, 0}, i, nf = 0, files[2] = {0, 0}, x = 0, y = 0;
    for (i = 0; i < argc; i++) {
        if (args[i][0] == '-' && args[i][1] >= '1' && args[i][1] <= '3') {
            const char *p = args[i] + 1;
            while (*p >= '1' && *p <= '3') hide[*p++ - '0'] = 1;
            if (*p) { err3("comm", args[i], "option inconnue"); return 1; }
        } else if (nf < 2) files[nf++] = i;
        else { err3("comm", "trop d'arguments", 0); return 1; }
    }
    if (nf != 2) { err3("comm", "usage: comm [-1] [-2] [-3] A B", 0); return 1; }
    if (load_lines(io, cwd, "comm", args[files[0]], g_a, &g_la) != 0) return 1;
    if (load_lines(io, cwd, "comm", args[files[1]], g_b, &g_lb) != 0) return 1;
    while (x < g_la.n || y < g_lb.n) {
        int c, col, tabs = 0, k;
        if (x >= g_la.n) c = 1;
        else if (y >= g_lb.n) c = -1;
        else c = line_cmp(g_la.p[x], g_la.len[x], g_lb.p[y], g_lb.len[y]);
        col = c < 0 ? 1 : (c > 0 ? 2 : 3);
        if (!hide[col]) {
            for (k = 1; k < col; k++) if (!hide[k]) tabs++;
            while (tabs--) put_c('\t');
            if (col == 2) put_n(g_lb.p[y], g_lb.len[y]);
            else put_n(g_la.p[x], g_la.len[x]);
            put_c('\n');
        }
        if (c <= 0) x++;
        if (c >= 0) y++;
    }
    return 0;
}

/* ------------------------------------------------------------ entry */

int shtx_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             shtx_out_fn out, shtx_out_fn err) {
    int rc;
    g_out = out;
    g_err = err;
    g_ll = 0;
    switch (prog) {
        case SHTX_UNIQ: rc = run_uniq(io, cwd, args, argc); break;
        case SHTX_CUT: rc = run_cut(io, cwd, args, argc); break;
        case SHTX_TR: rc = run_tr(io, cwd, args, argc); break;
        case SHTX_NL: rc = run_nl(io, cwd, args, argc); break;
        case SHTX_TAC:
        case SHTX_REV: rc = run_tac_rev(io, cwd, prog, args, argc); break;
        case SHTX_SEQ: rc = run_seq(args, argc); break;
        case SHTX_DIFF: rc = run_diff(io, cwd, args, argc); break;
        case SHTX_CMP: rc = run_cmp(io, cwd, args, argc); break;
        case SHTX_SHA256: rc = run_sha256(io, cwd, args, argc); break;
        case SHTX_CRC32: rc = run_crc32(io, cwd, args, argc); break;
        case SHTX_BASE64: rc = run_base64(io, cwd, args, argc); break;
        case SHTX_XXD: rc = run_xxd(io, cwd, args, argc); break;
        case SHTX_FOLD: rc = run_fold(io, cwd, args, argc); break;
        case SHTX_PASTE: rc = run_paste(io, cwd, args, argc); break;
        case SHTX_COMM: rc = run_comm(io, cwd, args, argc); break;
        default: err3("shell_text", "commande inconnue", 0); rc = 1; break;
    }
    flush_line();
    return rc;
}
