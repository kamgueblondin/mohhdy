/* shell_lines.c - Lot 157: grep, head, tail, sort and wc (see
 * shell_lines.h). */
#include "shell_lines.h"
#include "shell_sed.h"

static const char *const k_names[SHLN_COUNT] = { "grep", "head", "tail", "sort", "wc" };

static int ln_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int ln_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

int shln_lookup(const char *name) {
    int k;
    for (k = 0; k < SHLN_COUNT; k++) if (ln_eq(name, k_names[k])) return k;
    return -1;
}

/* ---- output ---- */
static char g_line[256];
static int g_ln;
static shln_out_fn g_out;
static void ln_flush(void) { if (g_ln) { g_line[g_ln] = 0; g_out(g_line); g_ln = 0; } }
static void ln_putc(char c) {
    if (g_ln >= (int)sizeof(g_line) - 1) ln_flush();
    g_line[g_ln++] = c;
    if (c == '\n') ln_flush();
}
static void ln_puts(const char *s) { while (*s) ln_putc(*s++); }
static void ln_putn(const char *s, int n) { int k; for (k = 0; k < n; k++) ln_putc(s[k]); }
static void ln_putu(unsigned long v, int width) {
    char t[24];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10U); v /= 10U; } while (v);
    while (width-- > n) ln_putc(' ');
    while (n) ln_putc(t[--n]);
}
static void ln_err(shln_out_fn err, const char *tool, const char *a, const char *b) {
    char t[200];
    int k = 0, j;
    for (j = 0; tool[j] && k < 190; j++) t[k++] = tool[j];
    t[k++] = ':'; t[k++] = ' ';
    for (j = 0; a[j] && k < 190; j++) t[k++] = a[j];
    for (j = 0; b && b[j] && k < 196; j++) t[k++] = b[j];
    t[k++] = '\n';
    t[k] = 0;
    err(t);
}

/* ---- input ---- */
static char g_buf[FSOPS_FILE_MAX + 1];
static char g_path[FSOPS_PATH_MAX];
static int g_ls[SHLN_LINES_MAX], g_ll[SHLN_LINES_MAX];
static int g_nl;

static int ln_is_stdin(const char *f) { return !f || ln_eq(f, "-") || ln_eq(f, "/dev/stdin"); }

static int ln_read(const fsops_io_t *io, const char *cwd, const char *file, const char *tool, shln_out_fn err) {
    int n;
    if (ln_is_stdin(file)) file = "/dev/stdin";
    if (file[0] == '/') {
        int k;
        for (k = 0; file[k] && k < FSOPS_PATH_MAX - 1; k++) g_path[k] = file[k];
        g_path[k] = 0;
    } else fsops_resolve(cwd, file, g_path, FSOPS_PATH_MAX);
    n = io->readfile(g_path, g_buf, FSOPS_FILE_MAX + 1);
    if (n < 0) {
        if (ln_eq(file, "/dev/stdin")) ln_err(err, tool, "entree standard absente", " (utiliser cmd | ...)");
        else ln_err(err, tool, file, ": fichier introuvable");
        return -1;
    }
    if (n > FSOPS_FILE_MAX) { ln_err(err, tool, file, ": fichier trop grand (64 Kio)"); return -1; }
    g_buf[n] = 0;
    return n;
}

/* cuts g_buf[0..n) into lines (a last line without newline counts) */
static int ln_split(int n, const char *tool, shln_out_fn err) {
    int k = 0;
    g_nl = 0;
    while (k < n) {
        int s = k;
        while (k < n && g_buf[k] != '\n') k++;
        if (g_nl >= SHLN_LINES_MAX) { ln_err(err, tool, "trop de lignes (4096)", 0); return -1; }
        g_ls[g_nl] = s;
        g_ll[g_nl] = k - s;
        g_nl++;
        if (k < n) k++;
    }
    return g_nl;
}

/* number of lines in g_buf[0..n) (a last line without newline counts) */
static long ln_count_lines(int n) {
    long c = 0;
    int k;
    for (k = 0; k < n; k++) if (g_buf[k] == '\n') c++;
    if (n > 0 && g_buf[n - 1] != '\n') c++;
    return c;
}

/* byte offset where line l (0-based) starts; n when l is past the end */
static int ln_line_off(int n, long l) {
    int k = 0;
    while (l > 0 && k < n) { if (g_buf[k] == '\n') l--; k++; }
    return k;
}

static int ln_num(const char *s, long *v) {
    long r = 0;
    int k = 0;
    if (!s[0]) return -1;
    for (; s[k]; k++) {
        if (s[k] < '0' || s[k] > '9') return -1;
        r = r * 10 + (s[k] - '0');
        if (r > 100000000L) return -1;
    }
    *v = r;
    return 0;
}

/* file operands after the options: returns the count, names in files */
static int ln_files(char args[][128], int argc, int from, const char **files, const char *tool, shln_out_fn err) {
    int i, n = 0;
    for (i = from; i < argc; i++) {
        if (n >= SHLN_FILES_MAX) { ln_err(err, tool, "trop de fichiers (8)", 0); return -1; }
        files[n++] = args[i];
    }
    return n;
}

/* ---- grep ---- */
typedef struct {
    int ext, fixed, icase, invert, number, count, only, list, quiet, word, line, names;
    const char *pat;
} gr_t;

static char ln_low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c; }
static int ln_wordc(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

/* one match in s[0..n) at or after from: 1 and *so *eo, 0, < 0 bad */
static int gr_find(const gr_t *g, const char *s, int n, int from, int *so, int *eo) {
    if (g->fixed) {
        int pl = ln_len(g->pat), k, j;
        for (k = from; k + pl <= n; k++) {
            for (j = 0; j < pl; j++) {
                char a = s[k + j], b = g->pat[j];
                if (g->icase) { a = ln_low(a); b = ln_low(b); }
                if (a != b) break;
            }
            if (j == pl) { *so = k; *eo = k + pl; return 1; }
        }
        return 0;
    } else {
        shsed_match_t m;
        int rc = shsed_regex(g->pat, s, n, from, from == 0, (g->ext ? 1 : 0) | (g->icase ? 2 : 0), &m);
        if (rc == 1) { *so = m.so[0]; *eo = m.eo[0]; }
        return rc;
    }
}

/* a match that satisfies -w / -x, searched from every start */
static int gr_match(const gr_t *g, const char *s, int n, int from, int *so, int *eo) {
    int at = from;
    while (at <= n) {
        int rc = gr_find(g, s, n, at, so, eo);
        if (rc <= 0) return rc;
        if (g->line) {
            if (*so == 0 && *eo == n) return 1;
            /* a regex may match the whole line from 0 with a longer run:
             * only leftmost-longest at 0 counts, as grep -x */
            if (*so > 0) return 0;
            at = *so + 1;
            if (!g->fixed) return 0;
            continue;
        }
        if (g->word) {
            int left = *so == 0 || !ln_wordc(s[*so - 1]);
            int right = *eo >= n || !ln_wordc(s[*eo]);
            if (left && right && *eo > *so) return 1;
            at = *so + 1;
            continue;
        }
        return 1;
    }
    return 0;
}

static int run_grep(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shln_out_fn err) {
    gr_t g;
    const char *files[SHLN_FILES_MAX];
    int i, nf, f, any = 0, bad = 0, force_names = -1;
    for (i = 0; i < (int)sizeof(g); i++) ((char*)&g)[i] = 0;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        int k;
        if (a[0] != '-' || !a[1]) break;
        if (ln_eq(a, "--")) { i++; break; }
        if (ln_eq(a, "-e")) {
            if (i + 1 >= argc) { ln_err(err, "grep", "motif manquant apres -e", 0); return 2; }
            g.pat = args[++i];
            continue;
        }
        for (k = 1; a[k]; k++) {
            switch (a[k]) {
            case 'E': g.ext = 1; g.fixed = 0; break;
            case 'F': g.fixed = 1; g.ext = 0; break;
            case 'G': g.fixed = 0; g.ext = 0; break;
            case 'i': g.icase = 1; break;
            case 'v': g.invert = 1; break;
            case 'n': g.number = 1; break;
            case 'c': g.count = 1; break;
            case 'o': g.only = 1; break;
            case 'l': g.list = 1; break;
            case 'q': g.quiet = 1; break;
            case 'w': g.word = 1; break;
            case 'x': g.line = 1; break;
            case 'h': force_names = 0; break;
            case 'H': force_names = 1; break;
            case 's': break;
            default: {
                char o[3] = { '-', a[k], 0 };
                ln_err(err, "grep", "option inconnue: ", o);
                return 2;
            }
            }
        }
    }
    if (!g.pat) {
        if (i >= argc) { ln_err(err, "grep", "motif manquant", 0); return 2; }
        g.pat = args[i++];
    }
    nf = ln_files(args, argc, i, files, "grep", err);
    if (nf < 0) return 2;
    g.names = force_names >= 0 ? force_names : nf > 1;
    {   /* a bad pattern is reported once, before any file */
        int so, eo;
        if (!g.fixed && gr_find(&g, "", 0, 0, &so, &eo) < 0) { ln_err(err, "grep", "motif invalide: ", g.pat); return 2; }
    }
    for (f = 0; f < nf || (nf == 0 && f == 0); f++) {
        const char *name = nf ? files[f] : "(standard input)";
        int n = ln_read(io, cwd, nf ? files[f] : 0, "grep", err), l, hits = 0;
        if (ln_is_stdin(nf ? files[f] : 0)) name = "(standard input)";
        if (n < 0) { bad = 1; continue; }
        if (ln_split(n, "grep", err) < 0) { bad = 1; continue; }
        for (l = 0; l < g_nl; l++) {
            const char *s = g_buf + g_ls[l];
            int len = g_ll[l], so = 0, eo = 0, rc;
            rc = gr_match(&g, s, len, 0, &so, &eo);
            if (rc == -2) { ln_err(err, "grep", "motif trop couteux", 0); return 2; }
            if ((rc == 1) == !g.invert) {
                hits++;
                any = 1;
                if (g.quiet) return 0;
                if (g.list) break;
                if (g.count) continue;
                if (g.only && !g.invert) {
                    int from = 0;
                    while (from <= len && gr_match(&g, s, len, from, &so, &eo) == 1) {
                        if (eo == so) { from = so + 1; continue; }
                        if (g.names) { ln_puts(name); ln_putc(':'); }
                        if (g.number) { ln_putu((unsigned long)(l + 1), 0); ln_putc(':'); }
                        ln_putn(s + so, eo - so);
                        ln_putc('\n');
                        from = eo;
                    }
                    continue;
                }
                if (g.names) { ln_puts(name); ln_putc(':'); }
                if (g.number) { ln_putu((unsigned long)(l + 1), 0); ln_putc(':'); }
                ln_putn(s, len);
                ln_putc('\n');
            }
        }
        if (g.list && hits) { ln_puts(name); ln_putc('\n'); }
        else if (g.count) {
            if (g.names) { ln_puts(name); ln_putc(':'); }
            ln_putu((unsigned long)hits, 0);
            ln_putc('\n');
        }
    }
    if (bad && !(any && g.quiet)) return 2;
    return any ? 0 : 1;
}

/* ---- head / tail ---- */
static void ln_header(const char *name, int first) {
    if (!first) ln_putc('\n');
    ln_puts("==> ");
    ln_puts(name);
    ln_puts(" <==\n");
}

static int run_headtail(const fsops_io_t *io, const char *cwd, int tail, char args[][128], int argc, shln_out_fn err) {
    const char *tool = tail ? "tail" : "head";
    const char *files[SHLN_FILES_MAX];
    long count = 10;
    int bytes = 0, from_start = 0, all_but = 0, i, nf = 0, f, rc = 0, hdr = -1, first = 1;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        const char *val = 0;
        if ((ln_eq(a, "-n") || ln_eq(a, "-c")) && i + 1 < argc) { val = args[++i]; bytes = a[1] == 'c'; }
        else if ((a[0] == '-' && (a[1] == 'n' || a[1] == 'c')) && a[2]) { val = a + 2; bytes = a[1] == 'c'; }
        else if (a[0] == '-' && a[1] >= '0' && a[1] <= '9') val = a + 1;
        else if (tail && a[0] == '+' && a[1] >= '0' && a[1] <= '9' && nf == 0) { val = a; }
        else if (ln_eq(a, "-q")) { hdr = 0; continue; }
        else if (ln_eq(a, "-v")) { hdr = 1; continue; }
        else if (a[0] == '-' && a[1]) { ln_err(err, tool, "option inconnue: ", a); return 1; }
        else {
            if (nf >= SHLN_FILES_MAX) { ln_err(err, tool, "trop de fichiers (8)", 0); return 1; }
            files[nf++] = a;
            continue;
        }
        from_start = all_but = 0;
        if (val[0] == '+') { if (tail) from_start = 1; val++; }
        else if (val[0] == '-') { if (!tail) all_but = 1; val++; }
        if (ln_num(val, &count) != 0) { ln_err(err, tool, "nombre invalide: ", val); return 1; }
    }
    if (hdr < 0) hdr = nf > 1;
    for (f = 0; f < nf || (nf == 0 && f == 0); f++) {
        const char *file = nf ? files[f] : 0;
        int n = ln_read(io, cwd, file, tool, err);
        long s = 0, e = 0;
        if (n < 0) { rc = 1; continue; }
        if (hdr) { ln_header(ln_is_stdin(file) ? "standard input" : file, first); first = 0; }
        if (bytes) {
            if (!tail) { s = 0; e = all_but ? (n > count ? n - count : 0) : (count < n ? count : n); }
            else if (from_start) { s = count > 0 ? count - 1 : 0; if (s > n) s = n; e = n; }
            else { s = n > count ? n - count : 0; e = n; }
            ln_putn(g_buf + s, (int)(e - s));
            continue;
        }
        {
            /* head and tail need no line table: the selected lines are
             * one byte range, so any number of lines fits (yes | head) */
            long a0, a1, nl = ln_count_lines(n);
            if (!tail) { a0 = 0; a1 = all_but ? (nl > count ? nl - count : 0) : (count < nl ? count : nl); }
            else if (from_start) { a0 = count > 0 ? count - 1 : 0; if (a0 > nl) a0 = nl; a1 = nl; }
            else { a0 = nl > count ? nl - count : 0; a1 = nl; }
            s = ln_line_off(n, a0);
            e = ln_line_off(n, a1);
            ln_putn(g_buf + s, (int)(e - s));
        }
    }
    ln_flush();
    return rc;
}

/* ---- sort ---- */
static int ln_blank(char c) { return c == ' ' || c == '\t'; }

/* field f (1-based) of s: [*fs, *fe) */
static void sort_field(const shln_sort_t *o, const char *s, int n, int f, int to_end, int *fs, int *fe) {
    int k = 0, cur = 1;
    if (o->sep >= 0) {
        while (cur < f && k < n) { if ((unsigned char)s[k] == (unsigned char)o->sep) cur++; k++; }
        *fs = cur == f ? k : n;
        if (to_end) { *fe = n; return; }
        while (k < n && (unsigned char)s[k] != (unsigned char)o->sep) k++;
        *fe = k;
        return;
    }
    /* blank separated: a field starts with its leading blanks, as sort */
    while (cur < f && k < n) {
        while (k < n && ln_blank(s[k])) k++;
        while (k < n && !ln_blank(s[k])) k++;
        cur++;
    }
    *fs = k;
    if (to_end) { *fe = n; return; }
    while (k < n && ln_blank(s[k])) k++;
    while (k < n && !ln_blank(s[k])) k++;
    *fe = k;
}

static long sort_numval(const char *s, int n, int *frac_digits, long *frac) {
    long v = 0, fr = 0;
    int k = 0, neg = 0, fd = 0;
    while (k < n && ln_blank(s[k])) k++;
    if (k < n && s[k] == '-') { neg = 1; k++; }
    while (k < n && s[k] >= '0' && s[k] <= '9') { if (v < 100000000000L) v = v * 10 + (s[k] - '0'); k++; }
    if (k < n && s[k] == '.') {
        k++;
        while (k < n && s[k] >= '0' && s[k] <= '9' && fd < 9) { fr = fr * 10 + (s[k] - '0'); fd++; k++; }
    }
    while (fd < 9) { fr *= 10; fd++; }
    *frac_digits = fd;
    *frac = neg ? -fr : fr;
    return neg ? -v : v;
}

int shln_sort_cmp(const shln_sort_t *o, const char *a, int al, const char *b, int bl) {
    int as = 0, ae = al, bs = 0, be = bl, r = 0;
    if (o->key1 > 0) {
        sort_field(o, a, al, o->key1, o->key2 == 0, &as, &ae);
        sort_field(o, b, bl, o->key1, o->key2 == 0, &bs, &be);
        if (o->key2 > o->key1) {
            int t;
            sort_field(o, a, al, o->key2, 0, &t, &ae);
            sort_field(o, b, bl, o->key2, 0, &t, &be);
        }
    }
    if (o->blanks || o->numeric) {
        while (as < ae && ln_blank(a[as])) as++;
        while (bs < be && ln_blank(b[bs])) bs++;
    }
    if (o->numeric) {
        int fd;
        long fa, fb, va = sort_numval(a + as, ae - as, &fd, &fa), vb = sort_numval(b + bs, be - bs, &fd, &fb);
        if (va != vb) r = va < vb ? -1 : 1;
        else if (fa != fb) r = fa < fb ? -1 : 1;
    } else {
        int k = 0;
        while (as + k < ae && bs + k < be) {
            unsigned char ca = (unsigned char)a[as + k], cb = (unsigned char)b[bs + k];
            if (o->fold) { ca = (unsigned char)ln_low((char)ca); cb = (unsigned char)ln_low((char)cb); }
            if (ca != cb) { r = ca < cb ? -1 : 1; break; }
            k++;
        }
        if (!r && (ae - as) != (be - bs)) r = (ae - as) < (be - bs) ? -1 : 1;
    }
    return o->reverse ? -r : r;
}

static int g_idx[SHLN_LINES_MAX], g_tmp[SHLN_LINES_MAX];
static shln_sort_t g_so;

/* the whole-line byte compare that breaks ties (sort's last resort);
 * -u and a key compare skip it */
static int sort_full(int x, int y) {
    int r = shln_sort_cmp(&g_so, g_buf + g_ls[x], g_ll[x], g_buf + g_ls[y], g_ll[y]);
    if (r || g_so.unique) return r;
    {
        shln_sort_t plain;
        int k;
        for (k = 0; k < (int)sizeof(plain); k++) ((char*)&plain)[k] = 0;
        plain.sep = -1;
        plain.reverse = g_so.reverse;
        return shln_sort_cmp(&plain, g_buf + g_ls[x], g_ll[x], g_buf + g_ls[y], g_ll[y]);
    }
}

static void sort_merge(int n) {
    int width, i;
    for (width = 1; width < n; width *= 2) {
        for (i = 0; i < n; i += 2 * width) {
            int l = i, m = i + width < n ? i + width : n, r = i + 2 * width < n ? i + 2 * width : n;
            int a = l, b = m, o = l;
            while (a < m && b < r) g_tmp[o++] = sort_full(g_idx[a], g_idx[b]) <= 0 ? g_idx[a++] : g_idx[b++];
            while (a < m) g_tmp[o++] = g_idx[a++];
            while (b < r) g_tmp[o++] = g_idx[b++];
        }
        for (i = 0; i < n; i++) g_idx[i] = g_tmp[i];
    }
}

static int run_sort(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shln_out_fn err) {
    const char *files[SHLN_FILES_MAX];
    int i, nf = 0, f, total = 0, l;
    static char all[FSOPS_FILE_MAX + 1];
    for (i = 0; i < (int)sizeof(g_so); i++) ((char*)&g_so)[i] = 0;
    g_so.sep = -1;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (ln_eq(a, "-t") && i + 1 < argc) {
            const char *v = args[++i];
            if (!v[0] || v[1]) { ln_err(err, "sort", "separateur invalide: ", v); return 2; }
            g_so.sep = (unsigned char)v[0];
            continue;
        }
        if ((ln_eq(a, "-k") && i + 1 < argc) || (a[0] == '-' && a[1] == 'k' && a[2])) {
            const char *v = a[2] ? a + 2 : args[++i];
            long k1 = 0, k2 = 0;
            char t[16], t2[16];
            int j = 0, m = 0, bad = 0;
            while (v[j] >= '0' && v[j] <= '9' && j < 15) { t[j] = v[j]; j++; }
            t[j] = 0;
            /* type letters after a field (2n, 2,2nr) apply to the key; as
             * this sort keeps one key, they set the global options */
            while (v[j] && v[j] != ',') {
                if (v[j] == 'n') g_so.numeric = 1;
                else if (v[j] == 'r') g_so.reverse = 1;
                else if (v[j] == 'f') g_so.fold = 1;
                else if (v[j] == 'b') g_so.blanks = 1;
                else bad = 1;
                j++;
            }
            if (v[j] == ',') {
                j++;
                while (v[j] >= '0' && v[j] <= '9' && m < 15) t2[m++] = v[j++];
                t2[m] = 0;
                while (v[j]) {
                    if (v[j] == 'n') g_so.numeric = 1;
                    else if (v[j] == 'r') g_so.reverse = 1;
                    else if (v[j] == 'f') g_so.fold = 1;
                    else if (v[j] == 'b') g_so.blanks = 1;
                    else bad = 1;
                    j++;
                }
                if (ln_num(t2, &k2) != 0) bad = 1;
            }
            if (bad || ln_num(t, &k1) != 0 || k1 < 1 || (k2 && k2 < k1)) {
                ln_err(err, "sort", "cle invalide: ", v);
                return 2;
            }
            g_so.key1 = (int)k1;
            g_so.key2 = (int)k2;
            continue;
        }
        if (a[0] == '-' && a[1]) {
            int k;
            for (k = 1; a[k]; k++) {
                if (a[k] == 'r') g_so.reverse = 1;
                else if (a[k] == 'n') g_so.numeric = 1;
                else if (a[k] == 'u') g_so.unique = 1;
                else if (a[k] == 'f') g_so.fold = 1;
                else if (a[k] == 'b') g_so.blanks = 1;
                else { ln_err(err, "sort", "option inconnue: ", a); return 2; }
            }
            continue;
        }
        if (nf >= SHLN_FILES_MAX) { ln_err(err, "sort", "trop de fichiers (8)", 0); return 2; }
        files[nf++] = a;
    }
    /* all inputs in one buffer, each ending with a newline */
    for (f = 0; f < nf || (nf == 0 && f == 0); f++) {
        int n = ln_read(io, cwd, nf ? files[f] : 0, "sort", err), k;
        if (n < 0) return 2;
        if (total + n + 1 > FSOPS_FILE_MAX) { ln_err(err, "sort", "entrees trop grandes (64 Kio)", 0); return 2; }
        for (k = 0; k < n; k++) all[total++] = g_buf[k];
        if (n > 0 && all[total - 1] != '\n') all[total++] = '\n';
    }
    for (l = 0; l < total; l++) g_buf[l] = all[l];
    if (ln_split(total, "sort", err) < 0) return 2;
    for (l = 0; l < g_nl; l++) g_idx[l] = l;
    sort_merge(g_nl);
    for (l = 0; l < g_nl; l++) {
        if (g_so.unique && l > 0 &&
            shln_sort_cmp(&g_so, g_buf + g_ls[g_idx[l]], g_ll[g_idx[l]], g_buf + g_ls[g_idx[l - 1]], g_ll[g_idx[l - 1]]) == 0)
            continue;
        ln_putn(g_buf + g_ls[g_idx[l]], g_ll[g_idx[l]]);
        ln_putc('\n');
    }
    ln_flush();
    return 0;
}

/* ---- wc ---- */
static int ln_digits(unsigned long v) { int d = 1; while (v >= 10) { v /= 10; d++; } return d; }

static int run_wc(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shln_out_fn err) {
    const char *files[SHLN_FILES_MAX];
    unsigned long cnt[SHLN_FILES_MAX][4], tot[4] = { 0, 0, 0, 0 };
    int ok[SHLN_FILES_MAX];
    int sel[4] = { 0, 0, 0, 0 };   /* lines words chars bytes */
    int i, nf = 0, f, rc = 0, cols = 0, width, any_stdin = 0, slots;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (a[0] == '-' && a[1]) {
            int k;
            for (k = 1; a[k]; k++) {
                if (a[k] == 'l') sel[0] = 1;
                else if (a[k] == 'w') sel[1] = 1;
                else if (a[k] == 'm') sel[2] = 1;
                else if (a[k] == 'c') sel[3] = 1;
                else { ln_err(err, "wc", "option inconnue: ", a); return 1; }
            }
            continue;
        }
        if (nf >= SHLN_FILES_MAX) { ln_err(err, "wc", "trop de fichiers (8)", 0); return 1; }
        files[nf++] = a;
    }
    if (!sel[0] && !sel[1] && !sel[2] && !sel[3]) sel[0] = sel[1] = sel[3] = 1;
    for (i = 0; i < 4; i++) cols += sel[i];
    slots = nf ? nf : 1;
    for (f = 0; f < slots; f++) {
        const char *file = nf ? files[f] : 0;
        int n = ln_read(io, cwd, file, "wc", err), k, inw = 0;
        ok[f] = n >= 0;
        if (ln_is_stdin(file)) any_stdin = 1;
        cnt[f][0] = cnt[f][1] = cnt[f][2] = cnt[f][3] = 0;
        if (n < 0) { rc = 1; continue; }
        for (k = 0; k < n; k++) {
            unsigned char c = (unsigned char)g_buf[k];
            if (c == '\n') cnt[f][0]++;
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f') inw = 0;
            else if (!inw) { inw = 1; cnt[f][1]++; }
            if ((c & 0xC0) != 0x80) cnt[f][2]++;     /* UTF-8 characters */
        }
        cnt[f][3] = (unsigned long)n;
        for (k = 0; k < 4; k++) tot[k] += cnt[f][k];
    }
    /* coreutils: one number for one file is not padded; otherwise the
     * width of the total byte count, or 7 when stdin is read */
    if (cols == 1 && slots == 1) width = 1;
    else if (any_stdin) width = 7;
    else width = ln_digits(tot[3]);
    for (f = 0; f < slots + (nf > 1 ? 1 : 0); f++) {
        unsigned long *c = f < slots ? cnt[f] : tot;
        int first = 1, k;
        if (f < slots && !ok[f]) continue;
        for (k = 0; k < 4; k++) {
            if (!sel[k]) continue;
            if (!first) ln_putc(' ');
            ln_putu(c[k], width);
            first = 0;
        }
        if (f >= slots) ln_puts(" total");
        else if (nf) { ln_putc(' '); ln_puts(files[f]); }
        ln_putc('\n');
    }
    return rc;
}

int shln_historical(int prog, char args[][128], int argc) {
    long v;
    switch (prog) {
    case SHLN_GREP: return argc == 2 && args[0][0] != '-';
    case SHLN_SORT:
    case SHLN_WC: return argc == 1 && args[0][0] != '-';
    case SHLN_HEAD:
    case SHLN_TAIL:
        if (argc == 1) return args[0][0] != '-' && args[0][0] != '+';
        if (argc == 2) return args[0][0] == '-' && ln_num(args[0] + 1, &v) == 0 && args[1][0] != '-';
        if (argc == 3) return ln_eq(args[0], "-n") && ln_num(args[1], &v) == 0 && args[2][0] != '-';
        return 0;
    default: return 0;
    }
}

int shln_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             shln_out_fn out, shln_out_fn err) {
    int rc;
    g_out = out;
    g_ln = 0;
    switch (prog) {
    case SHLN_GREP: rc = run_grep(io, cwd, args, argc, err); break;
    case SHLN_HEAD: rc = run_headtail(io, cwd, 0, args, argc, err); break;
    case SHLN_TAIL: rc = run_headtail(io, cwd, 1, args, argc, err); break;
    case SHLN_SORT: rc = run_sort(io, cwd, args, argc, err); break;
    case SHLN_WC: rc = run_wc(io, cwd, args, argc, err); break;
    default: rc = 2;
    }
    ln_flush();
    return rc;
}
