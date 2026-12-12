/* shell_more.c - Lot 155: printf, od, strings, cal, column, join, numfmt
 * (see shell_more.h). */
#include "shell_more.h"
#include "shell_awknum.h"
#include <stddef.h>

static const char *const g_names[SHMR_COUNT] = { "printf", "od", "strings", "cal", "column", "join", "numfmt" };

static int mr_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static int mr_strncmp(const char *a, const char *b, int n) {
    while (n > 0 && *a && *a == *b) { a++; b++; n--; }
    return n == 0 ? 0 : (unsigned char)*a - (unsigned char)*b;
}
static int mr_strlen(const char *s) { int n = 0; while (s[n]) n++; return n; }

int shmr_lookup(const char *name) {
    int i;
    if (!name) return -1;
    for (i = 0; i < SHMR_COUNT; i++) if (!mr_strcmp(name, g_names[i])) return i;
    return -1;
}

/* ---- output buffer ---- */
typedef struct { char *p; int cap, len, over; } mr_buf_t;
static void bput(mr_buf_t *b, char c) {
    if (b->len >= b->cap - 1) { b->over = 1; return; }
    b->p[b->len++] = c;
    b->p[b->len] = 0;
}
static void bputs(mr_buf_t *b, const char *s) { while (*s) bput(b, *s++); }
static void bpad(mr_buf_t *b, char c, int n) { while (n-- > 0) bput(b, c); }

static void utoa_base(unsigned long v, int base, int upper, char *out) {
    char t[40];
    int n = 0, k = 0;
    const char *dig = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    do { t[n++] = dig[v % (unsigned long)base]; v /= (unsigned long)base; } while (v);
    while (n) out[k++] = t[--n];
    out[k] = 0;
}

/* strict number for printf: decimal, 0x hex, 0 octal, 'c char constant */
static int num_arg(const char *s, long *v) {
    unsigned long r = 0;
    int neg = 0, base = 10, any = 0;
    if (s[0] == '\'' || s[0] == '"') { *v = (unsigned char)s[1]; return 0; }
    if (*s == '-' || *s == '+') { neg = *s == '-'; s++; }
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
    else if (s[0] == '0' && s[1]) { base = 8; s++; }
    while (*s) {
        int d;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (*s >= 'a' && *s <= 'f') d = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'F') d = *s - 'A' + 10;
        else return -1;
        if (d >= base) return -1;
        if (r > (4294967295UL - (unsigned long)d) / (unsigned long)base) return -1;
        r = r * (unsigned long)base + (unsigned long)d;
        any = 1;
        s++;
    }
    if (!any) { *v = 0; return base == 8 ? 0 : -1; }
    if (neg) { if (r > 2147483648UL) return -1; *v = -(long)r; }
    else *v = (long)r;
    return 0;
}

/* Escapes after a backslash. In a format, \NNN is 1 to 3 octal digits;
 * in a %b argument (bflag), \0NNN is 0 followed by up to 3 digits (POSIX). */
static const char *esc_b(const char *f, mr_buf_t *b, int bflag) {
    if (*f >= '0' && *f <= '7') {
        int v = 0, k = 0;
        if (bflag && *f == '0') f++;
        while (k < 3 && *f >= '0' && *f <= '7') { v = v * 8 + (*f++ - '0'); k++; }
        bput(b, (char)v);
        return f;
    }
    switch (*f) {
    case 'n': bput(b, '\n'); return f + 1;
    case 't': bput(b, '\t'); return f + 1;
    case 'r': bput(b, '\r'); return f + 1;
    case 'a': bput(b, '\a'); return f + 1;
    case 'b': bput(b, '\b'); return f + 1;
    case '\\': bput(b, '\\'); return f + 1;
    case '"': bput(b, '"'); return f + 1;
    case 0: bput(b, '\\'); return f;
    default: bput(b, '\\'); bput(b, *f); return f + 1;
    }
}

/* decimal of v >= 0 into o, returns its length (0 for 0: no width) */
static int mr_itoa(int v, char *o) {
    char t[12];
    int n = 0, k = 0;
    if (v <= 0) return 0;
    while (v) { t[n++] = (char)('0' + v % 10); v /= 10; }
    while (n) o[k++] = t[--n];
    return k;
}

int shmr_printf(const char *fmt, char args[][128], int argc, char *out, int cap, const char **msg) {
    mr_buf_t b;
    int ai = 0, rounds = 0;
    b.p = out; b.cap = cap; b.len = 0; b.over = 0;
    if (cap > 0) out[0] = 0;
    *msg = 0;
    do {
        const char *f = fmt;
        int used = 0;
        while (*f) {
            int left = 0, zero = 0, plus = 0, space = 0, hash = 0, width = 0, prec = -1;
            char conv;
            if (*f == '\\') { f = esc_b(f + 1, &b, 0); continue; }
            if (*f != '%') { bput(&b, *f++); continue; }
            f++;
            if (*f == '%') { bput(&b, '%'); f++; continue; }
            for (;; f++) {
                if (*f == '-') left = 1;
                else if (*f == '0') zero = 1;
                else if (*f == '+') plus = 1;
                else if (*f == ' ') space = 1;
                else if (*f == '#') hash = 1;
                else break;
            }
            while (*f >= '0' && *f <= '9') { width = width * 10 + (*f++ - '0'); if (width > 1000) { *msg = "largeur trop grande"; return -1; } }
            if (*f == '.') {
                f++;
                prec = 0;
                while (*f >= '0' && *f <= '9') { prec = prec * 10 + (*f++ - '0'); if (prec > 1000) { *msg = "precision trop grande"; return -1; } }
            }
            conv = *f;
            if (!conv) { *msg = "format incomplet"; return -1; }
            f++;
            if (conv == 's' || conv == 'c') {
                const char *s = ai < argc ? args[ai] : "";
                char one[2];
                int len;
                if (ai < argc) { ai++; used = 1; }
                if (conv == 'c') { one[0] = s[0]; one[1] = 0; s = one; }
                len = mr_strlen(s);
                if (conv == 's' && prec >= 0 && prec < len) len = prec;
                if (!left) bpad(&b, ' ', width - len);
                { int k; for (k = 0; k < len; k++) bput(&b, s[k]); }
                if (left) bpad(&b, ' ', width - len);
            } else if (conv == 'd' || conv == 'i' || conv == 'u' || conv == 'x' || conv == 'X' || conv == 'o') {
                long v = 0;
                char digits[40], sign = 0;
                int nd, pad;
                unsigned long u;
                if (ai < argc) {
                    if (num_arg(args[ai], &v) < 0) { *msg = "argument numerique invalide"; return -1; }
                    ai++;
                    used = 1;
                }
                if (conv == 'd' || conv == 'i') {
                    if (v < 0) { sign = '-'; u = (unsigned long)(-(v + 1)) + 1UL; }
                    else { u = (unsigned long)v; sign = plus ? '+' : space ? ' ' : 0; }
                    utoa_base(u, 10, 0, digits);
                } else {
                    u = (unsigned long)v;
                    utoa_base(u, conv == 'o' ? 8 : conv == 'u' ? 10 : 16, conv == 'X', digits);
                }
                nd = mr_strlen(digits);
                if (prec == 0 && u == 0) { digits[0] = 0; nd = 0; }
                pad = (prec > nd ? prec : nd) + (sign ? 1 : 0);
                if (!left && !(zero && prec < 0)) bpad(&b, ' ', width - pad);
                if (sign) bput(&b, sign);
                if (!left && zero && prec < 0) bpad(&b, '0', width - pad);
                bpad(&b, '0', prec - nd);
                bputs(&b, digits);
                if (left) bpad(&b, ' ', width - pad);
            } else if (conv == 'f' || conv == 'F' || conv == 'e' || conv == 'E' || conv == 'g' || conv == 'G') {
                /* Lot 156: floating conversions, exact C rounding (shell_awknum.c) */
                char spec[48], res[1100];
                int k = 0, used_n = 0, n;
                jf64 v = JF_ZERO;
                if (ai < argc) {
                    const char *a = args[ai];
                    int j;
                    v = akn_parse_prefix(a, &used_n);
                    for (j = used_n; a[j] == ' ' || a[j] == '	'; j++) {}
                    if (!used_n || a[j]) { *msg = "argument numerique invalide"; return -1; }
                    ai++;
                    used = 1;
                }
                spec[k++] = '%';
                if (left) spec[k++] = '-';
                if (zero) spec[k++] = '0';
                if (plus) spec[k++] = '+';
                if (space) spec[k++] = ' ';
                if (hash) spec[k++] = '#';
                k += mr_itoa(width, spec + k);
                if (prec >= 0) { spec[k++] = '.'; k += mr_itoa(prec > AKN_PREC_MAX ? AKN_PREC_MAX : prec, spec + k); }
                spec[k++] = conv;
                spec[k] = 0;
                n = akn_format_num(spec, v, res, (int)sizeof(res));
                if (n < 0) { *msg = "conversion invalide"; return -1; }
                bputs(&b, res);
            } else if (conv == 'b') {
                const char *s = ai < argc ? args[ai] : "";
                if (ai < argc) { ai++; used = 1; }
                while (*s) { if (*s == '\\') s = esc_b(s + 1, &b, 1); else bput(&b, *s++); }
            } else {
                *msg = "conversion inconnue";
                return -1;
            }
        }
        if (!used) break;
        if (++rounds > 4096) break;
    } while (ai < argc);
    if (b.over) { *msg = "sortie trop longue"; return -1; }
    return b.len;
}

/* ---- calendar ---- */
int shmr_month_days(int y, int m) {
    static const int d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return d[(m - 1) % 12];
}
int shmr_weekday(int y, int m, int d) {
    /* Sakamoto */
    static const int t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (m < 3) y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

static const char *const g_month[12] = { "Janvier", "Fevrier", "Mars", "Avril", "Mai", "Juin", "Juillet",
                                         "Aout", "Septembre", "Octobre", "Novembre", "Decembre" };

static void cal_month(mr_buf_t *b, int y, int m) {
    char head[40], num[12];
    int k = 0, j = 0, len, first, day, col;
    while (g_month[m - 1][j]) head[k++] = g_month[m - 1][j++];
    head[k++] = ' ';
    utoa_base((unsigned long)y, 10, 0, num);
    j = 0;
    while (num[j]) head[k++] = num[j++];
    head[k] = 0;
    len = k;
    bpad(b, ' ', (20 - len) / 2);
    bputs(b, head);
    bputs(b, "\nLu Ma Me Je Ve Sa Di\n");
    first = (shmr_weekday(y, m, 1) + 6) % 7; /* Monday = 0 */
    bpad(b, ' ', first * 3);
    col = first;
    for (day = 1; day <= shmr_month_days(y, m); day++) {
        if (day < 10) bput(b, ' ');
        utoa_base((unsigned long)day, 10, 0, num);
        bputs(b, num);
        col++;
        if (col == 7) { bput(b, '\n'); col = 0; }
        else if (day < shmr_month_days(y, m)) bput(b, ' ');
    }
    if (col) bput(b, '\n');
}

/* ---- numfmt ---- */
void shmr_to_iec(unsigned long v, char *out) {
    static const char units[] = "KMGT";
    unsigned long div = 1;
    int u = -1;
    if (v < 1024) { utoa_base(v, 10, 0, out); return; }
    while (u < 3 && v / div >= 1024) { div *= 1024; u++; }
    {
        /* tenths, rounded up */
        unsigned long whole = v / div, rem = v % div;
        unsigned long tenths = (rem * 10 + div - 1) / div;
        char t[24];
        int k;
        if (whole < 10) {
            if (tenths >= 10) { whole++; tenths = 0; }
            if (whole >= 10) { utoa_base(whole, 10, 0, t); }
            else { t[0] = (char)('0' + (int)whole); t[1] = '.'; t[2] = (char)('0' + (int)tenths); t[3] = 0; }
        } else {
            if (rem) whole++;
            if (whole >= 1024 && u < 3) { whole = 1; u++; t[0] = '1'; t[1] = '.'; t[2] = '0'; t[3] = 0; }
            else utoa_base(whole, 10, 0, t);
        }
        k = mr_strlen(t);
        t[k] = units[u];
        t[k + 1] = 0;
        for (k = 0; t[k]; k++) out[k] = t[k];
        out[k] = 0;
    }
}

long shmr_from_iec(const char *s) {
    unsigned long whole = 0, frac = 0, fdiv = 1, mul = 1, r;
    int any = 0;
    while (*s >= '0' && *s <= '9') { whole = whole * 10 + (unsigned long)(*s++ - '0'); any = 1; if (whole > 2147483647UL) return -1; }
    if (*s == '.') {
        s++;
        while (*s >= '0' && *s <= '9') {
            if (fdiv >= 1000UL) return -1; /* at most 3 decimals */
            frac = frac * 10 + (unsigned long)(*s - '0');
            fdiv *= 10;
            s++;
            any = 1;
        }
    }
    if (!any) return -1;
    switch (*s) {
    case 0: break;
    case 'K': case 'k': mul = 1024UL; s++; break;
    case 'M': mul = 1048576UL; s++; break;
    case 'G': mul = 1073741824UL; s++; break;
    default: return -1;
    }
    if (*s) return -1;
    if (whole && mul > 2147483647UL / whole) return -1;
    r = whole * mul;
    /* fraction, rounded up like numfmt --from=iec: frac/fdiv * mul,
     * split so every product fits 32 bits (mul = 1024 * m2, fdiv <= 1000) */
    if (frac) {
        unsigned long add;
        if (mul == 1) add = 1;
        else {
            unsigned long m2 = mul / 1024UL, t = frac * 1024UL;
            unsigned long q = t / fdiv, rem = t % fdiv;
            add = q * m2 + (rem * m2 + fdiv - 1) / fdiv;
        }
        if (r > 2147483647UL - add) return -1;
        r += add;
    }
    return (long)r;
}

/* ---- file helpers ---- */
static char g_file[FSOPS_FILE_MAX + 1];
static char g_file2[FSOPS_FILE_MAX + 1];
static char g_out[SHMR_OUT_MAX];

static void err3(shmr_out_fn err, const char *cmd, const char *a, const char *m) {
    char t[224];
    int k = 0, j = 0;
    while (cmd[j] && k < 20) t[k++] = cmd[j++];
    t[k++] = ':'; t[k++] = ' ';
    j = 0;
    while (a[j] && k < 150) t[k++] = a[j++];
    if (m) {
        t[k++] = ':'; t[k++] = ' ';
        j = 0;
        while (m[j] && k < 222) t[k++] = m[j++];
    }
    t[k] = 0;
    err(t);
}

static int load(const fsops_io_t *io, const char *cwd, const char *cmd, const char *arg, char *buf, shmr_out_fn err) {
    char path[FSOPS_PATH_MAX];
    int n;
    fsops_resolve(cwd, arg, path, FSOPS_PATH_MAX);
    n = fsops_read(io, path, buf, FSOPS_FILE_MAX);
    if (n < 0) { err3(err, cmd, arg, "introuvable"); return -1; }
    buf[n] = 0;
    return n;
}

static int flush(mr_buf_t *b, shmr_out_fn out, shmr_out_fn err, const char *cmd) {
    if (b->over) { err3(err, cmd, "sortie trop longue", 0); return 1; }
    out(b->p);
    return 0;
}

/* ---- od ---- */
static int run_od(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shmr_out_fn out, shmr_out_fn err) {
    int mode = 0, file = -1, i, n, off;
    mr_buf_t b;
    char num[16];
    for (i = 0; i < argc; i++) {
        if (!mr_strcmp(args[i], "-b")) mode = 1;
        else if (!mr_strcmp(args[i], "-c")) mode = 2;
        else if (!mr_strcmp(args[i], "-x")) mode = 3;
        else if (args[i][0] == '-' && args[i][1]) { err3(err, "od", args[i], "option inconnue"); return 1; }
        else file = i;
    }
    if (file < 0) { err3(err, "od", "fichier manquant", 0); return 1; }
    n = load(io, cwd, "od", args[file], g_file, err);
    if (n < 0) return 1;
    b.p = g_out; b.cap = sizeof(g_out); b.len = 0; b.over = 0;
    g_out[0] = 0;
    for (off = 0; off < n; off += 16) {
        int end = off + 16 < n ? off + 16 : n, k, w;
        utoa_base((unsigned long)off, 8, 0, num);
        bpad(&b, '0', 7 - mr_strlen(num));
        bputs(&b, num);
        if (mode == 1 || mode == 2) {
            for (k = off; k < end; k++) {
                unsigned char c = (unsigned char)g_file[k];
                if (mode == 1) {
                    utoa_base(c, 8, 0, num);
                    bput(&b, ' ');
                    bpad(&b, '0', 3 - mr_strlen(num));
                    bputs(&b, num);
                } else {
                    const char *e = 0;
                    if (c == '\n') e = "\\n"; else if (c == '\t') e = "\\t"; else if (c == '\r') e = "\\r";
                    else if (c == 0) e = "\\0"; else if (c == '\\') e = "\\\\";
                    if (e) { bputs(&b, "  "); bputs(&b, e); }
                    else if (c >= 32 && c < 127) { bputs(&b, "   "); bput(&b, (char)c); }
                    else {
                        utoa_base(c, 8, 0, num);
                        bput(&b, ' ');
                        bpad(&b, '0', 3 - mr_strlen(num));
                        bputs(&b, num);
                    }
                }
            }
        } else {
            for (k = off; k < end; k += 2) {
                unsigned long word = (unsigned char)g_file[k];
                if (k + 1 < end) word |= (unsigned long)(unsigned char)g_file[k + 1] << 8;
                utoa_base(word, mode == 3 ? 16 : 8, 0, num);
                bput(&b, ' ');
                bpad(&b, '0', (mode == 3 ? 4 : 6) - mr_strlen(num));
                bputs(&b, num);
            }
        }
        bput(&b, '\n');
        w = 0;
        (void)w;
    }
    utoa_base((unsigned long)n, 8, 0, num);
    bpad(&b, '0', 7 - mr_strlen(num));
    bputs(&b, num);
    bput(&b, '\n');
    return flush(&b, out, err, "od");
}

/* ---- strings ---- */
static int run_strings(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shmr_out_fn out, shmr_out_fn err) {
    int min = 4, file = -1, i, n, start = -1;
    mr_buf_t b;
    for (i = 0; i < argc; i++) {
        if (!mr_strcmp(args[i], "-n")) {
            long v;
            if (i + 1 >= argc || num_arg(args[i + 1], &v) < 0 || v < 1 || v > 1024) {
                err3(err, "strings", "-n", "nombre de 1 a 1024 attendu"); return 1;
            }
            min = (int)v;
            i++;
        } else if (args[i][0] == '-' && args[i][1]) { err3(err, "strings", args[i], "option inconnue"); return 1; }
        else file = i;
    }
    if (file < 0) { err3(err, "strings", "fichier manquant", 0); return 1; }
    n = load(io, cwd, "strings", args[file], g_file, err);
    if (n < 0) return 1;
    b.p = g_out; b.cap = sizeof(g_out); b.len = 0; b.over = 0;
    g_out[0] = 0;
    for (i = 0; i <= n; i++) {
        unsigned char c = i < n ? (unsigned char)g_file[i] : 0;
        int pr = (c >= 32 && c < 127) || c == '\t';
        if (pr && start < 0) start = i;
        if (!pr && start >= 0) {
            if (i - start >= min) { int k; for (k = start; k < i; k++) bput(&b, g_file[k]); bput(&b, '\n'); }
            start = -1;
        }
    }
    return flush(&b, out, err, "strings");
}

/* ---- column -t ---- */
static int split_fields(char *line, char sep, char **f, int max) {
    int n = 0;
    if (!sep) {
        while (*line) {
            while (*line == ' ' || *line == '\t') line++;
            if (!*line) break;
            if (n >= max) return -1;
            f[n++] = line;
            while (*line && *line != ' ' && *line != '\t') line++;
            if (*line) *line++ = 0;
        }
    } else {
        f[n++] = line;
        while (*line) {
            if (*line == sep) {
                *line = 0;
                if (n >= max) return -1;
                f[n++] = line + 1;
            }
            line++;
        }
    }
    return n;
}

static char *g_rows[SHMR_JOIN_LINES];
static char *g_f[SHMR_COLS_MAX];

static int run_column(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shmr_out_fn out, shmr_out_fn err) {
    int table = 0, file = -1, i, n, nl = 0, width[SHMR_COLS_MAX], ncols = 0, pass;
    char sep = 0;
    mr_buf_t b;
    for (i = 0; i < argc; i++) {
        if (!mr_strcmp(args[i], "-t")) table = 1;
        else if (!mr_strcmp(args[i], "-s")) {
            if (i + 1 >= argc || !args[i + 1][0]) { err3(err, "column", "-s", "separateur manquant"); return 1; }
            sep = args[++i][0];
        } else if (args[i][0] == '-' && args[i][1]) { err3(err, "column", args[i], "option inconnue"); return 1; }
        else file = i;
    }
    if (!table) { err3(err, "column", "seul le mode -t est disponible", 0); return 1; }
    if (file < 0) { err3(err, "column", "fichier manquant", 0); return 1; }
    n = load(io, cwd, "column", args[file], g_file, err);
    if (n < 0) return 1;
    for (i = 0; i < SHMR_COLS_MAX; i++) width[i] = 0;
    /* split into lines */
    {
        char *p = g_file;
        while (*p) {
            if (nl >= SHMR_JOIN_LINES) { err3(err, "column", args[file], "plus de 1024 lignes"); return 1; }
            g_rows[nl++] = p;
            while (*p && *p != '\n') p++;
            if (*p) *p++ = 0;
        }
    }
    b.p = g_out; b.cap = sizeof(g_out); b.len = 0; b.over = 0;
    g_out[0] = 0;
    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < nl; i++) {
            char line[1024];
            int k = 0, nf, c;
            while (g_rows[i][k] && k < 1023) { line[k] = g_rows[i][k]; k++; }
            line[k] = 0;
            nf = split_fields(line, sep, g_f, SHMR_COLS_MAX);
            if (nf < 0) { err3(err, "column", args[file], "plus de 64 colonnes"); return 1; }
            if (nf == 0) continue; /* blank lines are dropped, as column -t */
            for (c = 0; c < nf; c++) {
                int L = mr_strlen(g_f[c]);
                if (pass == 0) { if (L > width[c]) width[c] = L; if (c + 1 > ncols) ncols = c + 1; }
                else {
                    bputs(&b, g_f[c]);
                    if (c + 1 < nf) bpad(&b, ' ', width[c] - L + 2);
                }
            }
            if (pass) bput(&b, '\n');
        }
    }
    return flush(&b, out, err, "column");
}

/* ---- join ---- */
typedef struct { char *line; char *key; int keylen; } jrow_t;
static jrow_t g_ja[SHMR_JOIN_LINES], g_jb[SHMR_JOIN_LINES];

static int field_of(const char *line, char sep, int fno, const char **start) {
    int f = 1;
    const char *p = line;
    if (!sep) {
        while (*p == ' ' || *p == '\t') p++;
        while (f < fno) {
            while (*p && *p != ' ' && *p != '\t') p++;
            while (*p == ' ' || *p == '\t') p++;
            f++;
        }
        *start = p;
        { int n = 0; while (p[n] && p[n] != ' ' && p[n] != '\t') n++; return n; }
    }
    while (f < fno && *p) { if (*p == sep) f++; p++; }
    if (f < fno) { *start = p; return 0; }
    *start = p;
    { int n = 0; while (p[n] && p[n] != sep) n++; return n; }
}

static int split_rows(char *buf, jrow_t *rows, char sep, int fno) {
    int n = 0;
    char *p = buf;
    while (*p) {
        const char *k;
        if (n >= SHMR_JOIN_LINES) return -1;
        rows[n].line = p;
        while (*p && *p != '\n') p++;
        if (*p) *p++ = 0;
        rows[n].keylen = field_of(rows[n].line, sep, fno, &k);
        rows[n].key = (char *)k;
        n++;
    }
    return n;
}

static int keycmp(const jrow_t *a, const jrow_t *b) {
    int n = a->keylen < b->keylen ? a->keylen : b->keylen;
    int c = mr_strncmp(a->key, b->key, n);
    if (c) return c;
    return a->keylen - b->keylen;
}

static void put_rest(mr_buf_t *b, const jrow_t *r, char sep, int fno) {
    /* every field except the join field, separated by sep or a blank */
    int f = 1;
    const char *s;
    for (;;) {
        int n = field_of(r->line, sep, f, &s), k;
        if (!n && !*s) break;
        if (f != fno) {
            bput(b, sep ? sep : ' ');
            for (k = 0; k < n; k++) bput(b, s[k]);
        }
        f++;
        if (f > SHMR_COLS_MAX) break;
        if (!sep && !s[n]) break;
        if (sep && !s[n]) break;
    }
}

static int run_join(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shmr_out_fn out, shmr_out_fn err) {
    int f1 = 1, f2 = 1, files[2], nf = 0, i, na, nb, ia = 0, ib = 0;
    char sep = 0;
    mr_buf_t b;
    for (i = 0; i < argc; i++) {
        if (!mr_strcmp(args[i], "-t")) {
            if (i + 1 >= argc || !args[i + 1][0]) { err3(err, "join", "-t", "separateur manquant"); return 1; }
            sep = args[++i][0];
        } else if (!mr_strcmp(args[i], "-1") || !mr_strcmp(args[i], "-2")) {
            long v;
            if (i + 1 >= argc || num_arg(args[i + 1], &v) < 0 || v < 1 || v > SHMR_COLS_MAX) {
                err3(err, "join", args[i], "numero de champ invalide"); return 1;
            }
            if (args[i][1] == '1') f1 = (int)v; else f2 = (int)v;
            i++;
        } else if (args[i][0] == '-' && args[i][1]) { err3(err, "join", args[i], "option inconnue"); return 1; }
        else if (nf < 2) files[nf++] = i;
        else { err3(err, "join", args[i], "deux fichiers seulement"); return 1; }
    }
    if (nf < 2) { err3(err, "join", "deux fichiers attendus", 0); return 1; }
    if (load(io, cwd, "join", args[files[0]], g_file, err) < 0) return 1;
    if (load(io, cwd, "join", args[files[1]], g_file2, err) < 0) return 1;
    na = split_rows(g_file, g_ja, sep, f1);
    nb = split_rows(g_file2, g_jb, sep, f2);
    if (na < 0 || nb < 0) { err3(err, "join", "plus de 1024 lignes", 0); return 1; }
    for (i = 1; i < na; i++) if (keycmp(&g_ja[i - 1], &g_ja[i]) > 0) { err3(err, "join", args[files[0]], "non trie"); return 1; }
    for (i = 1; i < nb; i++) if (keycmp(&g_jb[i - 1], &g_jb[i]) > 0) { err3(err, "join", args[files[1]], "non trie"); return 1; }
    b.p = g_out; b.cap = sizeof(g_out); b.len = 0; b.over = 0;
    g_out[0] = 0;
    while (ia < na && ib < nb) {
        int c = keycmp(&g_ja[ia], &g_jb[ib]);
        if (c < 0) ia++;
        else if (c > 0) ib++;
        else {
            int ea = ia, eb = ib, x, y;
            while (ea < na && !keycmp(&g_ja[ea], &g_ja[ia])) ea++;
            while (eb < nb && !keycmp(&g_jb[eb], &g_jb[ib])) eb++;
            for (x = ia; x < ea; x++)
                for (y = ib; y < eb; y++) {
                    int k;
                    for (k = 0; k < g_ja[x].keylen; k++) bput(&b, g_ja[x].key[k]);
                    put_rest(&b, &g_ja[x], sep, f1);
                    put_rest(&b, &g_jb[y], sep, f2);
                    bput(&b, '\n');
                }
            ia = ea;
            ib = eb;
        }
    }
    return flush(&b, out, err, "join");
}

static int run_numfmt(char args[][128], int argc, shmr_out_fn out, shmr_out_fn err) {
    int mode = 0, i, rc = 0, any = 0;
    for (i = 0; i < argc; i++) {
        char t[32];
        if (!mr_strcmp(args[i], "--to=iec")) { mode = 1; continue; }
        if (!mr_strcmp(args[i], "--from=iec")) { mode = 2; continue; }
        if (args[i][0] == '-' && args[i][1] == '-') { err3(err, "numfmt", args[i], "option inconnue"); return 1; }
        any = 1;
        if (!mode) { err3(err, "numfmt", "--to=iec ou --from=iec attendu", 0); return 1; }
        if (mode == 1) {
            long v;
            if (num_arg(args[i], &v) < 0 || v < 0) { err3(err, "numfmt", args[i], "nombre invalide"); rc = 2; continue; }
            shmr_to_iec((unsigned long)v, t);
        } else {
            long v = shmr_from_iec(args[i]);
            if (v < 0) { err3(err, "numfmt", args[i], "nombre invalide"); rc = 2; continue; }
            utoa_base((unsigned long)v, 10, 0, t);
        }
        out(t);
        out("\n");
    }
    if (!any) { err3(err, "numfmt", "nombre manquant", 0); return 1; }
    return rc;
}

int shmr_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             shmr_out_fn out, shmr_out_fn err) {
    switch (prog) {
    case SHMR_PRINTF: {
        const char *msg;
        if (argc < 1) { err3(err, "printf", "format manquant", 0); return 1; }
        if (shmr_printf(args[0], args + 1, argc - 1, g_out, sizeof(g_out), &msg) < 0) {
            err3(err, "printf", msg, 0);
            return 1;
        }
        out(g_out);
        return 0;
    }
    case SHMR_OD: return run_od(io, cwd, args, argc, out, err);
    case SHMR_STRINGS: return run_strings(io, cwd, args, argc, out, err);
    case SHMR_CAL: {
        mr_buf_t b;
        long m = 1, y = 1;
        if (argc == 0) { err3(err, "cal", "annee attendue (cal [MOIS] ANNEE)", 0); return 1; }
        if (argc == 1) {
            if (num_arg(args[0], &y) < 0 || y < 1 || y > 9999) { err3(err, "cal", args[0], "annee 1..9999 attendue"); return 1; }
        } else if (argc == 2) {
            if (num_arg(args[0], &m) < 0 || m < 1 || m > 12) { err3(err, "cal", args[0], "mois 1..12 attendu"); return 1; }
            if (num_arg(args[1], &y) < 0 || y < 1 || y > 9999) { err3(err, "cal", args[1], "annee 1..9999 attendue"); return 1; }
        } else if (argc > 2) { err3(err, "cal", "trop d'arguments", 0); return 1; }
        b.p = g_out; b.cap = sizeof(g_out); b.len = 0; b.over = 0;
        g_out[0] = 0;
        if (argc == 1) {
            int k;
            for (k = 1; k <= 12; k++) { cal_month(&b, (int)y, k); if (k < 12) bput(&b, '\n'); }
        } else cal_month(&b, (int)y, (int)m);
        return flush(&b, out, err, "cal");
    }
    case SHMR_COLUMN: return run_column(io, cwd, args, argc, out, err);
    case SHMR_JOIN: return run_join(io, cwd, args, argc, out, err);
    case SHMR_NUMFMT: return run_numfmt(args, argc, out, err);
    default: return 1;
    }
}
