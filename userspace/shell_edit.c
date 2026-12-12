/* Lot 157: ed, patch, pr and csplit (see shell_edit.h) */
#include "shell_edit.h"
#include "shell_sed.h"

static const char *const k_names[SHED_COUNT] = { "ed", "patch", "pr", "csplit" };

static int se_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int se_eq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static int se_pre(const char *s, const char *p) { while (*p) if (*s++ != *p++) return 0; return 1; }
static void se_cpy(char *d, const char *s, int max) { int k = 0; while (s[k] && k < max - 1) { d[k] = s[k]; k++; } d[k] = 0; }

int shed_lookup(const char *name) {
    int k;
    for (k = 0; k < SHED_COUNT; k++) if (se_eq(name, k_names[k])) return k;
    return -1;
}
const char *shed_name(int prog) { return prog >= 0 && prog < SHED_COUNT ? k_names[prog] : ""; }

/* ---- output ---- */
static shed_out_fn g_out_fn;
static char g_ob[1024];
static int g_on;
static void se_flush(void) { if (g_on) { g_ob[g_on] = 0; if (g_out_fn) g_out_fn(g_ob); g_on = 0; } }
static void se_putc(char c) { if (g_on >= (int)sizeof(g_ob) - 1) se_flush(); g_ob[g_on++] = c; }
static void se_putn(const char *s, int n) { int k; for (k = 0; k < n; k++) se_putc(s[k]); }
static void se_puts(const char *s) { while (*s) se_putc(*s++); }
static void se_putl(long v) {
    char t[24];
    int k = 0;
    unsigned long u = v < 0 ? (unsigned long)(-v) : (unsigned long)v;
    if (v < 0) se_putc('-');
    do { t[k++] = (char)('0' + u % 10); u /= 10; } while (u && k < 23);
    while (k) se_putc(t[--k]);
}
static void se_err3(shed_out_fn err, const char *a, const char *b, const char *c) {
    char t[256];
    int k = 0, j;
    const char *p[3];
    p[0] = a; p[1] = b; p[2] = c;
    for (j = 0; j < 3; j++) { const char *s = p[j]; while (s && *s && k < 250) t[k++] = *s++; }
    t[k++] = '\n';
    t[k] = 0;
    se_flush();
    if (err) err(t);
}
static int se_num(const char *s, long *v) {
    long r = 0;
    int k = 0;
    if (!s[0]) return -1;
    while (s[k]) { if (s[k] < '0' || s[k] > '9' || r > 100000000L) return -1; r = r * 10 + (s[k++] - '0'); }
    *v = r;
    return 0;
}

/* ---- files ---- */
static const fsops_io_t *g_io;
static const char *g_cwd;
static char g_path[FSOPS_PATH_MAX];
static void se_resolve(const char *file) {
    if (file[0] == '/') se_cpy(g_path, file, FSOPS_PATH_MAX);
    else fsops_resolve(g_cwd ? g_cwd : "/", file, g_path, FSOPS_PATH_MAX);
}
/* -1 missing, -2 too big */
static int se_read(const char *file, char *buf, int cap) {
    int n;
    if (!g_io || !g_io->readfile) return -1;
    se_resolve(se_eq(file, "-") ? "/dev/stdin" : file);
    n = g_io->readfile(g_path, buf, cap);
    if (n < 0) return -1;
    if (n >= cap) return -2;
    buf[n] = 0;
    return n;
}
static int se_write(const char *file, const char *buf, int n) {
    if (!g_io || !g_io->writefile) return -1;
    se_resolve(file);
    return g_io->writefile(g_path, buf, n) < 0 ? -1 : 0;
}

/* ================= ed ================= */
static char g_ed[FSOPS_FILE_MAX + 1], g_edu[FSOPS_FILE_MAX + 1], g_tmp[FSOPS_FILE_MAX + 1];
static int g_dirtyu, g_edn, g_edun, g_cur, g_curu, g_dirty, g_warned, g_silent, g_has_undo, g_quit;
static int g_mark[26];
static char g_lre[128], g_lrep[128], g_fname[128];
static shed_out_fn g_print;

static void ed_print(const char *s) { (void)s; }

static int ed_nlines(void) { int k, c = 0; for (k = 0; k < g_edn; k++) if (g_ed[k] == '\n') c++; return c; }
/* offset of line l (1-based); l = nlines + 1 gives g_edn */
static int ed_off(int l) {
    int k = 0;
    while (l > 1 && k < g_edn) { if (g_ed[k] == '\n') l--; k++; }
    return k;
}
static int ed_llen(int off) { int k = off; while (k < g_edn && g_ed[k] != '\n') k++; return k - off; }
static void ed_snap(void) {
    int k;
    for (k = 0; k < g_edn; k++) g_edu[k] = g_ed[k];
    g_edun = g_edn;
    g_curu = g_cur;
    g_dirtyu = g_dirty;
    g_has_undo = 1;
}
static void ed_del(int a, int b) {
    int s = ed_off(a), e = ed_off(b + 1), k;
    for (k = e; k < g_edn; k++) g_ed[s + k - e] = g_ed[k];
    g_edn -= e - s;
    g_dirty = 1;
}
/* inserts text (ending with a newline) after line l; -1 when full */
static int ed_ins(int l, const char *t, int n) {
    int at = ed_off(l + 1), k;
    if (g_edn + n > FSOPS_FILE_MAX) return -1;
    for (k = g_edn - 1; k >= at; k--) g_ed[k + n] = g_ed[k];
    for (k = 0; k < n; k++) g_ed[at + k] = t[k];
    g_edn += n;
    g_dirty = 1;
    return 0;
}
static void ed_load(const char *t, int n) {
    int k;
    for (k = 0; k < n && k < FSOPS_FILE_MAX - 1; k++) g_ed[k] = t[k];
    g_edn = k;
    if (g_edn > 0 && g_ed[g_edn - 1] != '\n') g_ed[g_edn++] = '\n';
}

static int ed_match(const char *re, int l) {
    shsed_match_t m;
    int off = ed_off(l);
    return shsed_regex(re, g_ed + off, ed_llen(off), 0, 1, 0, &m) == 1;
}

/* reads a delimited part into out; *p after the closing delimiter (or
 * at the end); 0, or -1 when out is short */
static int ed_part(const char **p, char d, char *out, int max) {
    const char *s = *p;
    int k = 0;
    while (*s && *s != d) {
        if (*s == '\\' && s[1] == d) { s++; }
        else if (*s == '\\' && s[1]) { if (k >= max - 2) return -1; out[k++] = *s++; }
        if (k >= max - 1) return -1;
        out[k++] = *s++;
    }
    out[k] = 0;
    if (*s == d) s++;
    *p = s;
    return 0;
}

/* one address; 1 found, 0 none, -1 error */
static int ed_addr(const char **pp, int *v) {
    const char *p = *pp;
    int have = 0, val = g_cur, nl = ed_nlines();
    while (*p == ' ') p++;
    if (*p >= '0' && *p <= '9') { val = 0; while (*p >= '0' && *p <= '9') val = val * 10 + (*p++ - '0'); have = 1; }
    else if (*p == '.') { val = g_cur; p++; have = 1; }
    else if (*p == '$') { val = nl; p++; have = 1; }
    else if (*p == '\'' && p[1] >= 'a' && p[1] <= 'z') { val = g_mark[p[1] - 'a']; p += 2; have = 1; if (val < 1 || val > nl) return -1; }
    else if (*p == '/' || *p == '?') {
        char d = *p++, re[128];
        int k, l;
        if (ed_part(&p, d, re, (int)sizeof(re)) < 0) return -1;
        if (re[0]) se_cpy(g_lre, re, (int)sizeof(g_lre));
        if (!g_lre[0] || nl == 0) return -1;
        for (k = 1, l = -1; k <= nl; k++) {
            int c = d == '/' ? (g_cur + k - 1) % nl + 1 : ((g_cur - k - 1) % nl + nl) % nl + 1;
            if (ed_match(g_lre, c)) { l = c; break; }
        }
        if (l < 0) return -1;
        val = l;
        have = 1;
    }
    for (;;) {
        while (*p == ' ') p++;
        if (*p == '+' || *p == '-') {
            int sign = *p == '-' ? -1 : 1, n = 0, dig = 0;
            p++;
            while (*p >= '0' && *p <= '9') { n = n * 10 + (*p++ - '0'); dig = 1; }
            val += sign * (dig ? n : 1);
            have = 1;
        } else break;
    }
    *pp = p;
    *v = val;
    return have;
}

static void ed_putline(int l, int num, int list) {
    int off = ed_off(l), n = ed_llen(off), k;
    if (num) { se_putl(l); se_putc('\t'); }
    if (!list) se_putn(g_ed + off, n);
    else {
        for (k = 0; k < n; k++) {
            unsigned char c = (unsigned char)g_ed[off + k];
            if (c == '\\') se_puts("\\\\");
            else if (c == '\t') se_puts("\\t");
            else if (c == '\b') se_puts("\\b");
            else if (c < 32 || c >= 127) { se_putc('\\'); se_putc((char)('0' + (c >> 6))); se_putc((char)('0' + ((c >> 3) & 7))); se_putc((char)('0' + (c & 7))); }
            else if (c == '$') se_puts("\\$");
            else se_putc((char)c);
        }
        se_putc('$');
    }
    se_putc('\n');
}

/* s on line l: 1 changed, 0 not, -1 error */
static int ed_subst_line(int l, const char *re, const char *rep, int global, int nth) {
    int off = ed_off(l), n = ed_llen(off), pos = 0, k = 0, count = 0, done = 0, from = 0;
    shsed_match_t m;
    static char line[FSOPS_FILE_MAX];
    while (from <= n) {
        int rc = shsed_regex(re, g_ed + off, n, from, 1, 0, &m), j;
        if (rc < 0) return -1;
        if (rc == 0) break;
        count++;
        if ((nth && count != nth) || (!global && !nth && count > 1) || (done && !global)) {
            int e = m.eo[0] > m.so[0] ? m.eo[0] : m.so[0] + 1;
            for (j = pos; j < e && j < n; j++) { if (k >= (int)sizeof(line) - 1) return -1; line[k++] = g_ed[off + j]; }
            pos = e > n ? n : e;
            from = e;
            continue;
        }
        for (j = pos; j < m.so[0]; j++) { if (k >= (int)sizeof(line) - 1) return -1; line[k++] = g_ed[off + j]; }
        for (j = 0; rep[j]; j++) {
            const char *src = 0;
            int sl = 0, q;
            if (rep[j] == '&') { src = g_ed + off + m.so[0]; sl = m.eo[0] - m.so[0]; }
            else if (rep[j] == '\\' && rep[j + 1] >= '1' && rep[j + 1] <= '9') {
                int gi = rep[++j] - '0';
                if (m.so[gi] >= 0 && m.eo[gi] >= m.so[gi]) { src = g_ed + off + m.so[gi]; sl = m.eo[gi] - m.so[gi]; }
            } else if (rep[j] == '\\' && rep[j + 1]) { j++; src = rep + j; sl = 1; }
            else { src = rep + j; sl = 1; }
            for (q = 0; q < sl; q++) { if (k >= (int)sizeof(line) - 1) return -1; line[k++] = src[q]; }
        }
        done = 1;
        pos = m.eo[0];
        if (m.eo[0] == m.so[0]) {
            if (m.so[0] < n) { if (k >= (int)sizeof(line) - 1) return -1; line[k++] = g_ed[off + m.so[0]]; }
            pos = m.so[0] + 1;
        }
        from = pos;
        if (!global) {
            if (nth && count == nth) break;
            if (!nth) break;
        }
    }
    if (!done) return 0;
    {
        int j;
        for (j = pos; j < n; j++) { if (k >= (int)sizeof(line) - 1) return -1; line[k++] = g_ed[off + j]; }
        line[k++] = '\n';
        if (g_edn - n - 1 + k > FSOPS_FILE_MAX) return -1;
        ed_del(l, l);
        if (ed_ins(l - 1, line, k) < 0) return -1;
    }
    return 1;
}

static const char *g_scr;
static int g_scrn, g_scrp;
/* next script line into buf (no newline); 0, or -1 at the end */
static int ed_next(char *buf, int max) {
    int k = 0;
    if (g_scrp >= g_scrn) return -1;
    while (g_scrp < g_scrn && g_scr[g_scrp] != '\n') { if (k < max - 1) buf[k++] = g_scr[g_scrp]; g_scrp++; }
    if (g_scrp < g_scrn) g_scrp++;
    buf[k] = 0;
    return 0;
}

/* reads input mode text up to "." into g_tmp; its length */
static int ed_text(void) {
    char line[512];
    int n = 0, k;
    while (ed_next(line, (int)sizeof(line)) == 0) {
        if (line[0] == '.' && !line[1]) break;
        for (k = 0; line[k] && n < FSOPS_FILE_MAX - 1; k++) g_tmp[n++] = line[k];
        if (n < FSOPS_FILE_MAX) g_tmp[n++] = '\n';
    }
    return n;
}

static int ed_bytes(void) { return g_edn; }

/* writes lines a..b to file (append when app); bytes or -1 */
static int ed_wfile(const char *file, int a, int b, int app) {
    static char wb[FSOPS_FILE_MAX + 1];
    int s = ed_off(a), e = ed_off(b + 1), n = 0, k;
    if (app) { n = se_read(file, wb, FSOPS_FILE_MAX + 1); if (n < 0) n = 0; }
    if (n + e - s > FSOPS_FILE_MAX) return -1;
    for (k = s; k < e; k++) wb[n++] = g_ed[k];
    if (se_write(file, wb, n) < 0) return -1;
    return e - s;
}

#define ED_QUIT 2
/* one command; 0 ok, -1 error, ED_QUIT */
static int ed_cmd(const char *line, int in_global);

static int ed_global(const char *p, int a, int b, int invert) {
    char re[128], cmd[256];
    static int marks[SHED_LINES_MAX];
    int nm = 0, l, i;
    char d = *p++;
    if (!d || d == ' ' || d == '\n') return -1;
    if (ed_part(&p, d, re, (int)sizeof(re)) < 0) return -1;
    if (re[0]) se_cpy(g_lre, re, (int)sizeof(g_lre));
    if (!g_lre[0]) return -1;
    se_cpy(cmd, *p ? p : "p", (int)sizeof(cmd));
    for (l = a; l <= b && nm < SHED_LINES_MAX; l++) if (ed_match(g_lre, l) != invert) marks[nm++] = l;
    ed_snap();
    for (i = 0; i < nm; i++) {
        int before = ed_nlines(), delta, j, rc;
        g_cur = marks[i];
        rc = ed_cmd(cmd, 1);
        if (rc < 0) return -1;
        delta = ed_nlines() - before;
        for (j = i + 1; j < nm; j++) marks[j] += delta;
    }
    return 0;
}

static int ed_cmd(const char *line, int in_global) {
    const char *p = line;
    int a = g_cur, b = g_cur, na = 0, r, v, nl = ed_nlines();
    char c;
    r = ed_addr(&p, &v);
    if (r < 0) return -1;
    if (r) { a = b = v; na = 1; }
    while (*p == ',' || *p == ';') {
        char sep = *p++;
        if (!na) { a = sep == ',' ? 1 : g_cur; b = nl; na = 2; }
        if (sep == ';') g_cur = b;
        r = ed_addr(&p, &v);
        if (r < 0) return -1;
        if (r) { if (na) a = b; b = v; na = 2; } else if (na == 1) { a = b; b = nl; na = 2; }
        else na = 2;
        if (na == 2 && r) {}
    }
    while (*p == ' ') p++;
    c = *p ? *p++ : 0;
    if (na == 1) a = b;
    if (c != 'a' && c != 'i' && c != 'r' && c != '=' && c != 'e' && c != 'f' && c != 'q' && c != 'Q' && c != 'u' &&
        c != 'w' && c != 'W' && c != 0) {
        if (a < 1 || b > nl || a > b) return -1;
    }
    switch (c) {
    case 0:
        if (!na) b = g_cur + 1;
        if (b < 1 || b > nl) return -1;
        g_cur = b;
        ed_putline(b, 0, 0);
        return 0;
    case 'p': case 'n': case 'l': {
        int l;
        for (l = a; l <= b; l++) ed_putline(l, c == 'n', c == 'l');
        g_cur = b;
        return 0;
    }
    case 'd':
        if (!in_global) ed_snap();
        ed_del(a, b);
        nl = ed_nlines();
        g_cur = a <= nl ? a : nl;
        return 0;
    case 'a': case 'i': case 'c': {
        int n, at;
        if (c == 'i' && b > 0) b--;
        if (b < 0 || b > nl) return -1;
        if (!in_global) ed_snap();
        n = ed_text();
        if (c == 'c') { ed_del(a, b); at = a - 1; } else at = b;
        if (n && ed_ins(at, g_tmp, n) < 0) return -1;
        {
            int added = 0, k;
            for (k = 0; k < n; k++) if (g_tmp[k] == '\n') added++;
            g_cur = added ? at + added : (at > 0 ? at : (ed_nlines() ? 1 : 0));
        }
        return 0;
    }
    case '=':
        se_putl(na ? b : nl);
        se_putc('\n');
        return 0;
    case 'j': {
        int s, e, k, w = 0;
        if (na < 2) { b = a + 1; if (b > nl) return na ? 0 : -1; }
        if (a == b) return 0;
        if (!in_global) ed_snap();
        s = ed_off(a);
        e = ed_off(b + 1);
        for (k = s; k < e - 1; k++) if (g_ed[k] != '\n') g_ed[s + w++] = g_ed[k];
        g_ed[s + w++] = '\n';
        for (k = e; k < g_edn; k++) g_ed[s + w + k - e] = g_ed[k];
        g_edn -= (e - s) - w;
        g_dirty = 1;
        g_cur = a;
        return 0;
    }
    case 'm': case 't': {
        int d, s, e, n, k;
        const char *q = p;
        if (ed_addr(&q, &d) <= 0) return -1;
        if (d < 0 || d > nl) return -1;
        if (c == 'm' && d >= a && d < b) return -1;
        if (!in_global) ed_snap();
        s = ed_off(a);
        e = ed_off(b + 1);
        n = e - s;
        for (k = 0; k < n; k++) g_tmp[k] = g_ed[s + k];
        if (c == 'm') {
            ed_del(a, b);
            if (d > b) d -= b - a + 1;
        }
        if (ed_ins(d, g_tmp, n) < 0) return -1;
        g_cur = d + (b - a + 1);
        return 0;
    }
    case 's': {
        char re[128], rep[128];
        int global = 0, nth = 0, pr = 0, l, any = 0;
        char d = *p;
        if (!d || d == ' ') {
            if (!g_lre[0]) return -1;
            se_cpy(re, g_lre, (int)sizeof(re));
            se_cpy(rep, g_lrep, (int)sizeof(rep));
        } else {
            p++;
            if (ed_part(&p, d, re, (int)sizeof(re)) < 0 || ed_part(&p, d, rep, (int)sizeof(rep)) < 0) return -1;
            if (re[0]) se_cpy(g_lre, re, (int)sizeof(g_lre)); else se_cpy(re, g_lre, (int)sizeof(re));
            if (!re[0]) return -1;
            if (rep[0] == '%' && !rep[1]) se_cpy(rep, g_lrep, (int)sizeof(rep));
            se_cpy(g_lrep, rep, (int)sizeof(g_lrep));
        }
        while (*p) {
            if (*p == 'g') global = 1;
            else if (*p == 'p') pr = 1;
            else if (*p >= '1' && *p <= '9') { nth = 0; while (*p >= '0' && *p <= '9') nth = nth * 10 + (*p++ - '0'); continue; }
            else return -1;
            p++;
        }
        if (!in_global) ed_snap();
        for (l = a; l <= b; l++) {
            int rc = ed_subst_line(l, re, rep, global, nth);
            if (rc < 0) return -1;
            if (rc) { any = 1; g_cur = l; }
        }
        if (!any) return in_global ? 0 : -1;
        if (pr) ed_putline(g_cur, 0, 0);
        return 0;
    }
    case 'g': case 'v':
        if (in_global) return -1;
        if (na == 0) { a = 1; b = nl; }
        return ed_global(p, a, b, c == 'v');
    case 'k':
        if (*p < 'a' || *p > 'z') return -1;
        g_mark[*p - 'a'] = b;
        return 0;
    case 'u': {
        int k, n = g_edn, cu = g_cur;
        if (!g_has_undo) return -1;
        for (k = 0; k < n; k++) g_tmp[k] = g_ed[k];
        for (k = 0; k < g_edun; k++) g_ed[k] = g_edu[k];
        g_edn = g_edun;
        for (k = 0; k < n; k++) g_edu[k] = g_tmp[k];
        g_edun = n;
        g_cur = g_curu;
        g_curu = cu;
        /* u gives back the modified flag of the snapshot, as GNU ed */
        k = g_dirty;
        g_dirty = g_dirtyu;
        g_dirtyu = k;
        return 0;
    }
    case 'f':
        while (*p == ' ') p++;
        if (*p) se_cpy(g_fname, p, (int)sizeof(g_fname));
        if (!g_fname[0]) return -1;
        se_puts(g_fname);
        se_putc('\n');
        return 0;
    case 'r': case 'e': {
        int n;
        while (*p == ' ') p++;
        if (*p && c == 'e') se_cpy(g_fname, p, (int)sizeof(g_fname));
        if (c == 'e' && g_dirty && !g_warned) { g_warned = 1; return -1; }
        n = se_read(*p ? p : g_fname, g_tmp, FSOPS_FILE_MAX + 1);
        if (n < 0) return -1;
        if (!g_fname[0] && *p) se_cpy(g_fname, p, (int)sizeof(g_fname));
        if (c == 'e') {
            ed_load(g_tmp, n);
            g_cur = ed_nlines();
            g_dirty = 0;
            g_has_undo = 0;
        } else {
            if (!na) b = nl;
            ed_snap();
            if (n && g_tmp[n - 1] != '\n') g_tmp[n++] = '\n';
            if (n && ed_ins(b, g_tmp, n) < 0) return -1;
            {
                int k, added = 0;
                for (k = 0; k < n; k++) if (g_tmp[k] == '\n') added++;
                if (added) g_cur = b + added;
            }
        }
        if (!g_silent) { se_putl(n); se_putc('\n'); }
        return 0;
    }
    case 'w': case 'W': {
        int quit = 0, n;
        if (*p == 'q') { quit = 1; p++; }
        while (*p == ' ') p++;
        if (*p) { if (!g_fname[0]) se_cpy(g_fname, p, (int)sizeof(g_fname)); }
        if (!*p && !g_fname[0]) return -1;
        if (na == 0) { a = 1; b = nl; }
        if (nl == 0) { a = 1; b = 0; }
        n = ed_wfile(*p ? p : g_fname, a, b, c == 'W');
        if (n < 0) return -1;
        if (a == 1 && b == nl) g_dirty = 0;
        if (!g_silent) { se_putl(n); se_putc('\n'); }
        return quit ? ED_QUIT : 0;
    }
    case 'q':
        if (g_dirty && !g_warned) { g_warned = 1; return -1; }
        return ED_QUIT;
    case 'Q':
        return ED_QUIT;
    default:
        return -1;
    }
}

static int ed_session(const char *script, int sn) {
    char line[512];
    int rc = 0;
    g_scr = script;
    g_scrn = sn;
    g_scrp = 0;
    while (ed_next(line, (int)sizeof(line)) == 0) {
        int r = ed_cmd(line, 0);
        if (r == ED_QUIT) { g_quit = 1; break; }
        if (r < 0) { se_puts("?\n"); rc = 1; }
        else if (!(line[0] == 'q' || line[0] == 'e')) g_warned = 0;
        if (r == ED_QUIT) break;
    }
    /* the script ended without q on a changed buffer: GNU ed warns with
     * "?" and exits with status 2 */
    if (g_scrp >= g_scrn && g_dirty && !g_quit) { se_puts("?\n"); rc = 2; }
    se_flush();
    return rc;
}

static void ed_reset(void) {
    int k;
    g_edn = g_edun = g_cur = g_curu = g_dirty = g_warned = g_has_undo = g_quit = 0;
    for (k = 0; k < 26; k++) g_mark[k] = 0;
    g_lre[0] = g_lrep[0] = g_fname[0] = 0;
}

int shed_ed_exec(const char *text, int n, const char *script, int sn, char *out, int cap, int *outn, shed_out_fn print) {
    int rc, k;
    g_out_fn = print ? print : ed_print;
    g_print = g_out_fn;
    g_on = 0;
    g_io = 0;
    ed_reset();
    g_silent = 1;
    ed_load(text, n);
    g_cur = ed_nlines();
    rc = ed_session(script, sn);
    for (k = 0; k < g_edn && k < cap - 1; k++) out[k] = g_ed[k];
    if (cap > 0) out[k] = 0;
    if (outn) *outn = k;
    return rc;
}

static int run_ed(char args[][128], int argc, shed_out_fn err) {
    static char script[FSOPS_FILE_MAX + 1];
    const char *file = 0;
    int i, sn, rc;
    ed_reset();
    g_silent = 0;
    for (i = 0; i < argc; i++) {
        if (se_eq(args[i], "-s") || se_eq(args[i], "-")) g_silent = 1;
        else if (args[i][0] == '-' && args[i][1]) { se_err3(err, "ed: option inconnue: ", args[i], 0); return 1; }
        else file = args[i];
    }
    if (file) {
        int n = se_read(file, g_tmp, FSOPS_FILE_MAX + 1);
        se_cpy(g_fname, file, (int)sizeof(g_fname));
        if (n == -2) { se_err3(err, file, ": fichier trop grand (64 Kio)", 0); return 1; }
        if (n < 0) se_err3(err, file, ": No such file or directory", 0);
        else {
            ed_load(g_tmp, n);
            if (!g_silent) { se_putl(n); se_putc('\n'); }
        }
        g_cur = ed_nlines();
    }
    sn = se_read("/dev/stdin", script, FSOPS_FILE_MAX + 1);
    if (sn < 0) { se_flush(); se_err3(err, "ed: commandes attendues sur l'entree standard (printf '...' | ed FICHIER)", 0, 0); return 1; }
    rc = ed_session(script, sn);
    return rc;
}

/* ================= patch ================= */
static char g_pt[FSOPS_FILE_MAX + 1];   /* the patch */
static char g_fb[FSOPS_FILE_MAX + 1];   /* the file */
static char g_nb[FSOPS_FILE_MAX + 1];   /* the result */
static char g_rj[FSOPS_FILE_MAX + 1];   /* rejects */
static int g_fls[SHED_LINES_MAX], g_fll[SHED_LINES_MAX], g_fnl;

typedef struct { int a, b, c, d, start, end; } se_hunk_t;   /* lines [start,end) of the patch text */
static se_hunk_t g_h[SHED_HUNKS_MAX];

static int pt_line_end(int k, int n) { while (k < n && g_pt[k] != '\n') k++; return k; }

/* name of a ---/+++ line (up to a tab, or the end) */
static void pt_name(int s, int e, char *out, int max) {
    int k = 0;
    while (s < e && (g_pt[s] == ' ')) s++;
    while (s < e && g_pt[s] != '\t' && k < max - 1) out[k++] = g_pt[s++];
    while (k > 0 && out[k - 1] == ' ') k--;
    out[k] = 0;
}
static const char *pt_strip(const char *name, long p) {
    const char *s = name;
    if (p < 0) return fsops_basename(name);
    while (p > 0) {
        while (*s && *s != '/') s++;
        if (!*s) return 0;
        while (*s == '/') s++;
        p--;
    }
    return s;
}
static int pt_num(int *k, int e, int *v) {
    int r = 0, d = 0;
    while (*k < e && g_pt[*k] >= '0' && g_pt[*k] <= '9') { r = r * 10 + (g_pt[(*k)++] - '0'); d = 1; }
    *v = r;
    return d ? 0 : -1;
}
/* "@@ -a[,b] +c[,d] @@" */
static int pt_hunk_head(int s, int e, se_hunk_t *h) {
    int k = s + 3;
    h->b = h->d = 1;
    if (k >= e || g_pt[k] != '-') return -1;
    k++;
    if (pt_num(&k, e, &h->a) < 0) return -1;
    if (k < e && g_pt[k] == ',') { k++; if (pt_num(&k, e, &h->b) < 0) return -1; }
    if (k >= e || g_pt[k] != ' ') return -1;
    k++;
    if (k >= e || g_pt[k] != '+') return -1;
    k++;
    if (pt_num(&k, e, &h->c) < 0) return -1;
    if (k < e && g_pt[k] == ',') { k++; if (pt_num(&k, e, &h->d) < 0) return -1; }
    return 0;
}

static void pt_split_file(int n) {
    int k = 0;
    g_fnl = 0;
    while (k < n && g_fnl < SHED_LINES_MAX) {
        int s = k;
        while (k < n && g_fb[k] != '\n') k++;
        g_fls[g_fnl] = s;
        g_fll[g_fnl] = k - s + (k < n ? 1 : 0);   /* with its newline */
        g_fnl++;
        if (k < n) k++;
    }
}

/* the old (want_old) or new side lines of a hunk, one at a time */
typedef struct { int pos, end, rev; } pt_it_t;
/* next line of the side: start and length (with the newline it should
 * have); 0 at the end */
static int pt_next(pt_it_t *it, int old_side, int *s, int *len) {
    while (it->pos < it->end) {
        int ls = it->pos, le = pt_line_end(ls, it->end), take;
        char t = g_pt[ls];
        it->pos = le < it->end ? le + 1 : le;
        if (t == '\\') continue;
        if (it->rev) t = t == '+' ? '-' : t == '-' ? '+' : t;
        take = t == ' ' || (old_side ? t == '-' : t == '+');
        if (t != ' ' && t != '-' && t != '+') take = 0;
        if (!take) continue;
        *s = ls + 1;
        *len = le - ls - 1;
        /* "\ No newline at end of file" after this line */
        {
            int nx = it->pos;
            if (!(nx < it->end && g_pt[nx] == '\\')) (*len)++;
        }
        return 1;
    }
    return 0;
}

static int pt_matches(const se_hunk_t *h, int rev, int at) {
    pt_it_t it;
    int s, len, l = at;
    it.pos = h->start; it.end = h->end; it.rev = rev;
    while (pt_next(&it, 1, &s, &len)) {
        int k, fl;
        if (l >= g_fnl) return 0;
        fl = g_fll[l];
        /* compare the text; a missing final newline on either side is fine */
        {
            int a = len, b = fl;
            if (a > 0 && g_pt[s + a - 1] == '\n' && (s + a - 1 >= h->end || 1)) {}
            if (b > 0 && g_fb[g_fls[l] + b - 1] == '\n') b--;
            if (a > 0 && s + a - 1 < FSOPS_FILE_MAX && g_pt[s + a - 1] == '\n') a--;
            if (a != b) return 0;
            for (k = 0; k < a; k++) if (g_pt[s + k] != g_fb[g_fls[l] + k]) return 0;
        }
        l++;
    }
    return 1;
}

static int pt_count(const se_hunk_t *h, int rev, int old_side) {
    pt_it_t it;
    int s, len, c = 0;
    it.pos = h->start; it.end = h->end; it.rev = rev;
    while (pt_next(&it, old_side, &s, &len)) c++;
    return c;
}

static int pt_apply(const char *target, int nh, int rev, int dry, int silent, int create, int remove,
                    int hdr_s, int hdr_e, shed_out_fn err) {
    int n = 0, i, nn = 0, last = 0, failed = 0, rj = 0, k, fuzzless = 0, moved = 0;
    long delta = 0, shift = 0;
    (void)fuzzless;
    if (!create) {
        n = se_read(target, g_fb, FSOPS_FILE_MAX + 1);
        if (n == -2) { se_err3(err, "patch: ", target, ": fichier trop grand (64 Kio)"); return 1; }
        if (n < 0) {
            if (!silent) { se_puts("can't find file to patch: "); se_puts(target); se_putc('\n'); }
            se_puts(nh == 1 ? "1 out of 1 hunk ignored\n" : "");
            if (nh > 1) { se_putl(nh); se_puts(" out of "); se_putl(nh); se_puts(" hunks ignored\n"); }
            return 1;
        }
    }
    pt_split_file(n);
    if (!silent) { se_puts(dry ? "checking file " : "patching file "); se_puts(target); se_putc('\n'); }
    for (i = 0; i < nh; i++) {
        se_hunk_t *h = &g_h[i];
        int oldc = pt_count(h, rev, 1), want = (rev ? h->c : h->a), found = -1, off;
        int base;
        if (oldc == 0) base = want; else base = want - 1;
        base += (int)delta;
        if (base < last) base = last;
        for (off = 0; off <= g_fnl + 1 && found < 0; off++) {
            if (base + off <= g_fnl - oldc && base + off >= last && pt_matches(h, rev, base + off)) found = base + off;
            else if (off && base - off >= last && base - off >= 0 && base - off <= g_fnl - oldc && pt_matches(h, rev, base - off)) found = base - off;
        }
        if (found < 0) {
            failed++;
            if (!silent) { se_puts("Hunk #"); se_putl(i + 1); se_puts(" FAILED at "); se_putl(want + shift); se_puts(".\n"); }
            /* the reject: a header with the target name once, then the hunk */
            if (rj == 0) {
                const char *hp[2];
                int q;
                hp[0] = "--- "; hp[1] = "+++ ";
                for (q = 0; q < 2; q++) {
                    const char *x = hp[q];
                    while (*x && rj < FSOPS_FILE_MAX) g_rj[rj++] = *x++;
                    x = target;
                    while (*x && rj < FSOPS_FILE_MAX) g_rj[rj++] = *x++;
                    if (rj < FSOPS_FILE_MAX) g_rj[rj++] = '\n';
                }
            }
            (void)hdr_s; (void)hdr_e;
            /* the hunk header, moved by the lines the applied hunks added
             * (",1" counts left out), as GNU writes it */
            {
                long v[4];
                int q;
                char t[64];
                int tk = 0;
                v[0] = (rev ? h->c : h->a) + shift; v[1] = rev ? h->d : h->b;
                v[2] = (rev ? h->a : h->c) + shift; v[3] = rev ? h->b : h->d;
                t[tk++] = '@'; t[tk++] = '@'; t[tk++] = ' ';
                for (q = 0; q < 2; q++) {
                    long a0 = v[q * 2], c0 = v[q * 2 + 1];
                    char d[12];
                    int dk = 0;
                    t[tk++] = q ? '+' : '-';
                    do { d[dk++] = (char)('0' + a0 % 10); a0 /= 10; } while (a0 && dk < 11);
                    while (dk) t[tk++] = d[--dk];
                    if (c0 != 1) {
                        t[tk++] = ',';
                        do { d[dk++] = (char)('0' + c0 % 10); c0 /= 10; } while (c0 && dk < 11);
                        while (dk) t[tk++] = d[--dk];
                    }
                    t[tk++] = ' ';
                }
                t[tk++] = '@'; t[tk++] = '@'; t[tk++] = '\n';
                for (q = 0; q < tk && rj < FSOPS_FILE_MAX; q++) g_rj[rj++] = t[q];
            }
            for (k = h->start - 0; k < h->end && rj < FSOPS_FILE_MAX; k++) g_rj[rj++] = g_pt[k];
            if (rj < FSOPS_FILE_MAX && rj > 0 && g_rj[rj - 1] != '\n') g_rj[rj++] = '\n';
            continue;
        }
        if (found != (oldc == 0 ? want : want - 1) && !silent) {
            long o = (long)found - (oldc == 0 ? want : want - 1);
            se_puts("Hunk #"); se_putl(i + 1); se_puts(" succeeded at "); se_putl(found + (oldc == 0 ? 0 : 1) + shift);
            se_puts(" (offset "); se_putl(o); se_puts(o == 1 || o == -1 ? " line).\n" : " lines).\n");
        }
        delta = (long)found - (oldc == 0 ? want : want - 1);
        if (delta) moved = 1;
        shift += pt_count(h, rev, 0) - oldc;
        for (k = last; k < found; k++) {
            int j;
            if (nn + g_fll[k] > FSOPS_FILE_MAX) { se_err3(err, "patch: resultat trop grand (64 Kio)", 0, 0); return 1; }
            for (j = 0; j < g_fll[k]; j++) g_nb[nn++] = g_fb[g_fls[k] + j];
        }
        {
            pt_it_t it;
            int s, len, j;
            it.pos = h->start; it.end = h->end; it.rev = rev;
            while (pt_next(&it, 0, &s, &len)) {
                if (nn + len > FSOPS_FILE_MAX) { se_err3(err, "patch: resultat trop grand (64 Kio)", 0, 0); return 1; }
                for (j = 0; j < len; j++) g_nb[nn++] = g_pt[s + j] == '\n' && j < len - 1 ? '\n' : g_pt[s + j];
                if (len > 0 && s + len - 1 < FSOPS_FILE_MAX && g_pt[s + len - 1] != '\n') {
                    /* the line had its newline cut by the end of the patch text */
                    if (j == len && nn > 0 && g_nb[nn - 1] != '\n' && it.pos < it.end) {}
                }
            }
        }
        last = found + oldc;
    }
    for (k = last; k < g_fnl; k++) {
        int j;
        if (nn + g_fll[k] > FSOPS_FILE_MAX) { se_err3(err, "patch: resultat trop grand (64 Kio)", 0, 0); return 1; }
        for (j = 0; j < g_fll[k]; j++) g_nb[nn++] = g_fb[g_fls[k] + j];
    }
    if (!dry && !create && (moved || failed)) {
        /* GNU keeps the original as NAME.orig when a hunk moved or failed */
        static char on[160];
        int l;
        se_cpy(on, target, (int)sizeof(on) - 6);
        l = se_len(on);
        on[l] = '.'; on[l + 1] = 'o'; on[l + 2] = 'r'; on[l + 3] = 'i'; on[l + 4] = 'g'; on[l + 5] = 0;
        (void)se_write(on, g_fb, n);
    }
    if (!dry) {
        if (remove && nn == 0 && failed == 0 && g_io && g_io->unlink) { se_resolve(target); (void)g_io->unlink(g_path); }
        else if (se_write(target, g_nb, nn) < 0) { se_err3(err, "patch: ", target, ": ecriture impossible"); return 1; }
    }
    if (failed) {
        static char rn[160];
        se_putl(failed); se_puts(" out of "); se_putl(nh); se_puts(nh == 1 ? " hunk FAILED" : " hunks FAILED");
        if (!dry) {
            se_cpy(rn, target, (int)sizeof(rn) - 5);
            {
                int l = se_len(rn);
                rn[l] = '.'; rn[l + 1] = 'r'; rn[l + 2] = 'e'; rn[l + 3] = 'j'; rn[l + 4] = 0;
            }
            (void)se_write(rn, g_rj, rj);
            se_puts(" -- saving rejects to file "); se_puts(rn);
        }
        se_putc('\n');
        return 1;
    }
    return 0;
}

static int run_patch(char args[][128], int argc, shed_out_fn err) {
    const char *pfile = "/dev/stdin", *forced = 0;
    long strip = -1;
    int rev = 0, dry = 0, silent = 0, i, n, k, rc = 0;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (se_eq(a, "-p") && i + 1 < argc) { if (se_num(args[++i], &strip) < 0) { se_err3(err, "patch: -p invalide: ", args[i], 0); return 2; } }
        else if (a[0] == '-' && a[1] == 'p' && a[2]) { if (se_num(a + 2, &strip) < 0) { se_err3(err, "patch: -p invalide: ", a, 0); return 2; } }
        else if (se_pre(a, "--strip=")) { if (se_num(a + 8, &strip) < 0) { se_err3(err, "patch: -p invalide: ", a, 0); return 2; } }
        else if (se_eq(a, "-R") || se_eq(a, "--reverse")) rev = 1;
        else if (se_eq(a, "--dry-run")) dry = 1;
        else if (se_eq(a, "-s") || se_eq(a, "--silent") || se_eq(a, "--quiet")) silent = 1;
        else if (se_eq(a, "-i") && i + 1 < argc) pfile = args[++i];
        else if (se_pre(a, "--input=")) pfile = a + 8;
        else if (a[0] == '-' && a[1]) { se_err3(err, "patch: option inconnue: ", a, 0); return 2; }
        else if (!forced) forced = a;
        else { se_err3(err, "patch: trop d'arguments: ", a, 0); return 2; }
    }
    n = se_read(pfile, g_pt, FSOPS_FILE_MAX + 1);
    if (n == -2) { se_err3(err, "patch: ", pfile, ": trop grand (64 Kio)"); return 2; }
    if (n < 0) {
        se_err3(err, "patch: ", se_eq(pfile, "/dev/stdin") ? "pas de patch (patch -i FICHIER, ou cat X.diff | patch)" : pfile,
                se_eq(pfile, "/dev/stdin") ? 0 : ": fichier introuvable");
        return 2;
    }
    k = 0;
    {
        int files = 0;
        while (k < n) {
            int e = pt_line_end(k, n), nxt = e < n ? e + 1 : e;
            if (se_pre(g_pt + k, "--- ") && nxt < n && se_pre(g_pt + nxt, "+++ ")) {
                char oldn[128], newn[128];
                const char *target;
                int e2 = pt_line_end(nxt, n), hs = k, nh = 0, create, remove;
                pt_name(k + 4, e, oldn, (int)sizeof(oldn));
                pt_name(nxt + 4, e2, newn, (int)sizeof(newn));
                k = e2 < n ? e2 + 1 : e2;
                {
                    int he = k;
                    /* hunks */
                    while (k < n && se_pre(g_pt + k, "@@ ")) {
                        se_hunk_t *h;
                        int le = pt_line_end(k, n), oldl, newl;
                        if (nh >= SHED_HUNKS_MAX) { se_err3(err, "patch: trop de hunks (64)", 0, 0); return 2; }
                        h = &g_h[nh];
                        if (pt_hunk_head(k, le, h) < 0) { se_err3(err, "patch: en-tete de hunk invalide", 0, 0); return 2; }
                        k = le < n ? le + 1 : le;
                        h->start = k;
                        oldl = h->b; newl = h->d;
                        while (k < n && (oldl > 0 || newl > 0 || g_pt[k] == '\\')) {
                            char t = g_pt[k];
                            int l2 = pt_line_end(k, n);
                            if (t == ' ') { oldl--; newl--; }
                            else if (t == '-') oldl--;
                            else if (t == '+') newl--;
                            else if (t == '\n' || k == l2) { oldl--; newl--; }   /* an empty context line */
                            else if (t != '\\') break;
                            k = l2 < n ? l2 + 1 : l2;
                        }
                        if (k < n && g_pt[k] == '\\') { int l2 = pt_line_end(k, n); k = l2 < n ? l2 + 1 : l2; }
                        h->end = k;
                        nh++;
                    }
                    create = se_eq(rev ? newn : oldn, "/dev/null");
                    remove = se_eq(rev ? oldn : newn, "/dev/null");
                    if (forced) target = forced;
                    else {
                        target = pt_strip(se_eq(newn, "/dev/null") ? oldn : newn, strip);
                        if (!target || !target[0]) { se_err3(err, "patch: nom de fichier vide apres -p", 0, 0); return 2; }
                    }
                    files++;
                    if (pt_apply(target, nh, rev, dry, silent, create, remove, hs, he, err)) rc = 1;
                }
                continue;
            }
            k = nxt;
        }
        if (!files) { se_flush(); se_err3(err, "patch: aucun diff unifie trouve (lignes --- et +++)", 0, 0); return 2; }
    }
    se_flush();
    return rc;
}

/* ================= pr ================= */
static char g_prb[FSOPS_FILE_MAX + 1];
static int g_pls[SHED_LINES_MAX], g_pll[SHED_LINES_MAX], g_pnl;
static int g_col;

static void pr_pad_to(int target) {
    while (g_col < target) {
        int nt = (g_col / 8 + 1) * 8;
        if (nt <= target && target - g_col > 1) { se_putc('\t'); g_col = nt; }
        else { se_putc(' '); g_col++; }
    }
}
static void pr_text(const char *s, int n) { se_putn(s, n); g_col += n; }
static void pr_nl(void) { se_putc('\n'); g_col = 0; }

static int run_pr(char args[][128], int argc, const char *date, shed_out_fn err) {
    const char *file = 0, *hdr = 0;
    long len = 66, width = 72, off = 0, cols = 1;
    int notitle = 0, number = 0, dbl = 0, i, n, k, page = 1, body, line;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        long v;
        if (se_eq(a, "-t")) notitle = 1;
        else if (se_eq(a, "-n")) number = 1;
        else if (se_eq(a, "-d")) dbl = 1;
        else if (se_eq(a, "-h") && i + 1 < argc) hdr = args[++i];
        else if (se_eq(a, "-D") && i + 1 < argc) i++;   /* the shell gives the date */
        else if ((se_eq(a, "-l") || se_eq(a, "-w") || se_eq(a, "-o")) && i + 1 < argc) {
            if (se_num(args[i + 1], &v) < 0) { se_err3(err, "pr: nombre invalide: ", args[i + 1], 0); return 1; }
            if (a[1] == 'l') len = v; else if (a[1] == 'w') width = v; else off = v;
            i++;
        } else if (a[0] == '-' && (a[1] == 'l' || a[1] == 'w' || a[1] == 'o') && a[2]) {
            if (se_num(a + 2, &v) < 0) { se_err3(err, "pr: nombre invalide: ", a, 0); return 1; }
            if (a[1] == 'l') len = v; else if (a[1] == 'w') width = v; else off = v;
        } else if (a[0] == '-' && a[1] >= '1' && a[1] <= '9') {
            if (se_num(a + 1, &cols) < 0 || cols > 16) { se_err3(err, "pr: colonnes invalides: ", a, 0); return 1; }
        } else if (a[0] == '-' && a[1]) { se_err3(err, "pr: option inconnue: ", a, 0); return 1; }
        else file = a;
    }
    if (width < 8 || width > 512) { se_err3(err, "pr: largeur hors bornes (8..512)", 0, 0); return 1; }
    n = se_read(file ? file : "/dev/stdin", g_prb, FSOPS_FILE_MAX + 1);
    if (n < 0) { se_err3(err, "pr: ", file ? file : "entree standard", n == -2 ? ": trop grand (64 Kio)" : ": fichier introuvable"); return 1; }
    g_pnl = 0;
    for (k = 0; k < n && g_pnl < SHED_LINES_MAX;) {
        int s = k;
        while (k < n && g_prb[k] != '\n') k++;
        g_pls[g_pnl] = s; g_pll[g_pnl] = k - s; g_pnl++;
        if (k < n) k++;
    }
    if (len <= 10) notitle = 1;
    body = notitle ? (int)len : (int)len - 10;
    if (dbl) body = (body + 1) / 2;
    if (body < 1) body = 1;
    if (!hdr) hdr = file && !se_eq(file, "-") ? file : "";
    if (!date) date = "1970-01-01 00:00";
    line = 0;
    g_col = 0;
    while (line < g_pnl || (line == 0 && page == 1 && g_pnl == 0 && !notitle)) {
        int rows = body, r, cpl = (int)((width - (cols - 1)) / cols), extra = (int)cols, cstart[17], cc;
        if (cols > 1 && g_pnl - line < rows * cols) {
            rows = (g_pnl - line + (int)cols - 1) / (int)cols;
            extra = (g_pnl - line) % (int)cols;
            if (extra == 0) extra = (int)cols;
        }
        /* first line of each column: the first extra columns hold rows
         * lines, the others rows - 1, as GNU pr balances the last page */
        cstart[0] = line;
        for (cc = 1; cc <= cols; cc++) cstart[cc] = cstart[cc - 1] + (cc - 1 < extra ? rows : rows - 1);
        if (!notitle) {
            int dl = se_len(date), tl = se_len(hdr), pl, rem, lsp;
            char pg[24];
            int q = 0;
            long pv = page;
            char t[16];
            int tk = 0;
            pg[q++] = 'P'; pg[q++] = 'a'; pg[q++] = 'g'; pg[q++] = 'e'; pg[q++] = ' ';
            do { t[tk++] = (char)('0' + pv % 10); pv /= 10; } while (pv);
            while (tk) pg[q++] = t[--tk];
            pg[q] = 0;
            pl = q;
            rem = (int)width - dl - tl - pl;
            if (rem < 2) rem = 2;
            lsp = rem / 2;
            pr_nl(); pr_nl();
            for (k = 0; k < off; k++) se_putc(' ');
            se_puts(date);
            for (k = 0; k < lsp; k++) se_putc(' ');
            se_puts(hdr);
            for (k = 0; k < rem - lsp; k++) se_putc(' ');
            se_puts(pg);
            pr_nl(); pr_nl(); pr_nl();
        }
        for (r = 0; r < rows; r++) {
            int c, printed = 0;
            for (c = 0; c < cols; c++) {
                int l = cols > 1 ? cstart[c] + r : line + r;
                int ln, base;
                if (l >= g_pnl || (cols > 1 && l >= cstart[c + 1])) break;
                if (cols == 1 && r >= g_pnl - line) break;
                base = (int)off + c * (cpl + 1);
                if (c == 0) { for (k = 0; k < off; k++) se_putc(' '); g_col = (int)off; }
                else pr_pad_to(base);
                ln = g_pll[l];
                if (number) {
                    char t[16];
                    int tk = 0, v = l + 1;
                    do { t[tk++] = (char)('0' + v % 10); v /= 10; } while (v);
                    while (tk < 5) t[tk++] = ' ';
                    while (tk) { se_putc(t[--tk]); g_col++; }
                    se_putc('\t');
                    g_col = (g_col / 8 + 1) * 8;
                }
                if (cols > 1 && ln > cpl - (number ? 8 : 0)) ln = cpl - (number ? 8 : 0);
                if (ln < 0) ln = 0;
                pr_text(g_prb + g_pls[l], ln);
                printed = 1;
            }
            if (!printed && cols == 1) break;
            pr_nl();
            if (dbl) pr_nl();
        }
        line += cols > 1 ? cstart[cols] - line : rows;
        if (!notitle) {
            int used = rows * (dbl ? 2 : 1), pad = (int)len - 10 - used;
            if (cols == 1 && line > g_pnl) { used = (g_pnl - (line - rows)) * (dbl ? 2 : 1); pad = (int)len - 10 - used; }
            for (k = 0; k < pad; k++) pr_nl();
            for (k = 0; k < 5; k++) pr_nl();
        }
        page++;
        if (g_pnl == 0) break;
    }
    se_flush();
    return 0;
}

/* ================= csplit ================= */
static char g_cb[FSOPS_FILE_MAX + 1], g_piece[FSOPS_FILE_MAX + 1];
static int g_cls[SHED_LINES_MAX + 1], g_cnl;

static void cs_name(char *out, int max, const char *pfx, int digits, int num) {
    int k = 0, d;
    char t[12];
    int tk = 0;
    while (pfx[k] && k < max - 12) { out[k] = pfx[k]; k++; }
    do { t[tk++] = (char)('0' + num % 10); num /= 10; } while (num && tk < 10);
    for (d = tk; d < digits && k < max - 2; d++) out[k++] = '0';
    while (tk) out[k++] = t[--tk];
    out[k] = 0;
}

static int run_csplit(char args[][128], int argc, shed_out_fn err) {
    const char *pfx = "xx", *file = 0;
    long digits = 2;
    int silent = 0, keep = 0, elide = 0, i, n, k, npat = 0, pat0 = -1, w = 0, s = 0, num = 0, rc = 0, p;
    static char made[SHED_PIECES_MAX][64];
    int nmade = 0;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (file) break;
        if (se_eq(a, "-f") && i + 1 < argc) pfx = args[++i];
        else if (se_eq(a, "-n") && i + 1 < argc) { if (se_num(args[++i], &digits) < 0 || digits > 9) { se_err3(err, "csplit: -n invalide", 0, 0); return 1; } }
        else if (se_eq(a, "-s") || se_eq(a, "-q")) silent = 1;
        else if (se_eq(a, "-k")) keep = 1;
        else if (se_eq(a, "-z")) elide = 1;
        else if (a[0] == '-' && a[1]) { se_err3(err, "csplit: option inconnue: ", a, 0); return 1; }
        else file = a;
    }
    if (!file || i >= argc) { se_err3(err, "csplit: usage: csplit [-f PFX] [-n N] [-s] [-k] [-z] FICHIER MOTIF...", 0, 0); return 1; }
    pat0 = i;
    npat = argc - i;
    n = se_read(file, g_cb, FSOPS_FILE_MAX + 1);
    if (n < 0) { se_err3(err, "csplit: ", file, n == -2 ? ": trop grand (64 Kio)" : ": fichier introuvable"); return 1; }
    g_cnl = 0;
    for (k = 0; k < n && g_cnl < SHED_LINES_MAX;) {
        g_cls[g_cnl++] = k;
        while (k < n && g_cb[k] != '\n') k++;
        if (k < n) k++;
    }
    g_cls[g_cnl] = n;
    /* w: next line to write (0-based), s: lines searched up to (a match
     * line is not matched again) */
    for (p = 0; p < npat; p++) {
        const char *a = args[pat0 + p];
        long rep = 0, r;
        int forever = 0;
        if (p + 1 < npat && args[pat0 + p + 1][0] == '{') {
            const char *b = args[pat0 + p + 1] + 1;
            if (b[0] == '*' && b[1] == '}') forever = 1;
            else {
                char t[16];
                int q = 0;
                while (b[q] && b[q] != '}' && q < 15) { t[q] = b[q]; q++; }
                t[q] = 0;
                if (b[q] != '}' || se_num(t, &rep) < 0) { se_err3(err, "csplit: repetition invalide: ", args[pat0 + p + 1], 0); return 1; }
            }
        }
        for (r = 0; r <= rep || forever; r++) {
            int cut = -1, skip = a[0] == '%';
            if (a[0] == '/' || a[0] == '%') {
                char re[128], d = a[0];
                const char *q = a + 1;
                long offv = 0;
                int sign = 1, l;
                if (ed_part(&q, d, re, (int)sizeof(re)) < 0) { se_err3(err, "csplit: motif trop long", 0, 0); return 1; }
                if (*q == '+' || *q == '-') { sign = *q == '-' ? -1 : 1; q++; if (se_num(q, &offv) < 0) { se_err3(err, "csplit: decalage invalide: ", a, 0); return 1; } }
                else if (*q) { se_err3(err, "csplit: motif invalide: ", a, 0); return 1; }
                for (l = s; l < g_cnl; l++) {
                    shsed_match_t m;
                    int ll = g_cls[l + 1] - g_cls[l];
                    if (ll > 0 && g_cb[g_cls[l] + ll - 1] == '\n') ll--;
                    if (l == w && s > 0 && l == s - 0 && r + p > 0 && l < s) continue;
                    if (shsed_regex(re, g_cb + g_cls[l], ll, 0, 1, 0, &m) == 1 && !(l == s && s > 0 && s == w && (p > 0 || r > 0) && 0)) {
                        if (l == w && (p > 0 || r > 0) && s == w && w > 0 && 0) continue;
                        cut = l + (int)(sign * offv);
                        break;
                    }
                }
                if (cut < 0 || cut > g_cnl) {
                    if (forever) break;
                    rc = 1;
                    se_flush();
                    {
                        char m2[160];
                        int q2 = 0;
                        const char *x = "csplit: '";
                        while (*x) m2[q2++] = *x++;
                        x = a;
                        while (*x && q2 < 140) m2[q2++] = *x++;
                        x = cut < 0 ? "': match not found" : "': line number out of range";
                        while (*x) m2[q2++] = *x++;
                        m2[q2] = 0;
                        cut = g_cnl;
                        /* GNU writes the rest before it stops */
                        skip = 0;
                        if (cut >= w) {
                            int bytes = g_cls[cut] - g_cls[w];
                            if (!(elide && bytes == 0)) {
                                if (nmade < SHED_PIECES_MAX) {
                                    cs_name(made[nmade], 64, pfx, (int)digits, num++);
                                    for (k = 0; k < bytes; k++) g_piece[k] = g_cb[g_cls[w] + k];
                                    (void)se_write(made[nmade], g_piece, bytes);
                                    nmade++;
                                }
                                if (!silent) { se_putl(bytes); se_putc('\n'); }
                            }
                        }
                        se_err3(err, m2, 0, 0);
                    }
                    goto done;
                }
                s = l + 1;
                if (cut < w) cut = w;
            } else {
                long ln;
                if (se_num(a, &ln) < 0 || ln < 1) { se_err3(err, "csplit: motif invalide: ", a, 0); return 1; }
                ln += r * ln - r * 0;
                if (r > 0) { long base; se_num(a, &base); ln = base * (r + 1); }
                if (ln - 1 < w || ln - 1 > g_cnl) {
                    if (forever) break;
                    se_flush();
                    {
                        int bytes = g_cls[g_cnl] - g_cls[w];
                        if (nmade < SHED_PIECES_MAX && !(elide && bytes == 0)) {
                            cs_name(made[nmade], 64, pfx, (int)digits, num++);
                            for (k = 0; k < bytes; k++) g_piece[k] = g_cb[g_cls[w] + k];
                            (void)se_write(made[nmade], g_piece, bytes);
                            nmade++;
                            if (!silent) { se_putl(bytes); se_putc('\n'); }
                        }
                    }
                    se_err3(err, "csplit: '", a, "': line number out of range");
                    rc = 1;
                    goto done;
                }
                cut = (int)ln - 1;
                s = cut;
            }
            {
                int bytes = g_cls[cut] - g_cls[w];
                if (!skip && !(elide && bytes == 0)) {
                    if (nmade >= SHED_PIECES_MAX) { se_err3(err, "csplit: trop de fichiers (100)", 0, 0); rc = 1; goto done; }
                    cs_name(made[nmade], 64, pfx, (int)digits, num++);
                    for (k = 0; k < bytes; k++) g_piece[k] = g_cb[g_cls[w] + k];
                    if (se_write(made[nmade], g_piece, bytes) < 0) { se_err3(err, "csplit: ecriture impossible: ", made[nmade], 0); rc = 1; goto done; }
                    nmade++;
                    if (!silent) { se_putl(bytes); se_putc('\n'); }
                }
                w = cut;
                if (s < w) s = w;
            }
            if (!forever && r >= rep) break;
        }
        if (p + 1 < npat && args[pat0 + p + 1][0] == '{') p++;
    }
    {
        int bytes = g_cls[g_cnl] - g_cls[w];
        if (!(elide && bytes == 0)) {
            if (nmade < SHED_PIECES_MAX) {
                cs_name(made[nmade], 64, pfx, (int)digits, num++);
                for (k = 0; k < bytes; k++) g_piece[k] = g_cb[g_cls[w] + k];
                (void)se_write(made[nmade], g_piece, bytes);
                nmade++;
            }
            if (!silent) { se_putl(bytes); se_putc('\n'); }
        }
    }
done:
    se_flush();
    if (rc && !keep && g_io && g_io->unlink) {
        for (k = 0; k < nmade; k++) { se_resolve(made[k]); (void)g_io->unlink(g_path); }
    }
    return rc;
}

int shed_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             const char *date, shed_out_fn out, shed_out_fn err) {
    int rc;
    g_io = io;
    g_cwd = cwd;
    g_out_fn = out;
    g_on = 0;
    switch (prog) {
    case SHED_ED: rc = run_ed(args, argc, err); break;
    case SHED_PATCH: rc = run_patch(args, argc, err); break;
    case SHED_PR: rc = run_pr(args, argc, date, err); break;
    case SHED_CSPLIT: rc = run_csplit(args, argc, err); break;
    default: rc = 1; break;
    }
    se_flush();
    (void)ed_bytes;
    return rc;
}
