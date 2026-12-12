/* shell_find.c - Lot 155: find, du, tree, basename, dirname and realpath
 * (see shell_find.h). Freestanding, static buffers, explicit bounds. */
#include "shell_find.h"

static const char *const g_names[SHFD_COUNT] = {"find", "du", "tree", "basename", "dirname", "realpath"};

static int fd_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

int shfd_lookup(const char *name) {
    int i;
    if (!name) return -1;
    for (i = 0; i < SHFD_COUNT; i++) if (fd_eq(name, g_names[i])) return i;
    return -1;
}

static shfd_out_fn g_out, g_err;

static void out2(const char *a, const char *b) { g_out(a); if (b) g_out(b); }

static void err3(const char *cmd, const char *a, const char *b) {
    static char m[300];
    int n = 0;
    const char *p;
    for (p = cmd; *p && n < 280; p++) m[n++] = *p;
    if (a) { m[n++] = ':'; m[n++] = ' '; for (p = a; *p && n < 280; p++) m[n++] = *p; }
    if (b) { m[n++] = ':'; m[n++] = ' '; for (p = b; *p && n < 296; p++) m[n++] = *p; }
    m[n] = 0;
    g_err(m);
}

static int fmt_u(char *o, unsigned long v) {
    char t[24];
    int n = 0, i;
    do { t[n++] = (char)('0' + v % 10UL); v /= 10UL; } while (v);
    for (i = 0; i < n; i++) o[i] = t[n - 1 - i];
    o[n] = 0;
    return n;
}

static int parse_ul(const char *s, unsigned long *v) {
    unsigned long r = 0;
    if (!*s) return -1;
    while (*s >= '0' && *s <= '9') { if (r > 400000000UL) return -1; r = r * 10UL + (unsigned long)(*s - '0'); s++; }
    if (*s) return -1;
    *v = r;
    return 0;
}

static char lowc(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

int shfd_glob(const char *pat, const char *name, int icase) {
    const char *star_p = 0, *star_n = 0;
    while (*name) {
        if (*pat == '*') {
            while (*pat == '*') pat++;
            if (!*pat) return 1;
            star_p = pat;
            star_n = name;
            continue;
        }
        if (*pat == '[') {
            const char *q = pat + 1;
            int neg = 0, hit = 0;
            char c = icase ? lowc(*name) : *name;
            if (*q == '!' || *q == '^') { neg = 1; q++; }
            if (*q == ']') { if (c == ']') hit = 1; q++; }
            while (*q && *q != ']') {
                char lo = icase ? lowc(*q) : *q, hi = lo;
                if (q[1] == '-' && q[2] && q[2] != ']') { hi = icase ? lowc(q[2]) : q[2]; q += 3; }
                else q++;
                if (c >= lo && c <= hi) hit = 1;
            }
            if (*q == ']' && hit != neg) { pat = q + 1; name++; continue; }
            if (!*q && *name == '[') { pat++; name++; continue; } /* unclosed: literal [ */
        } else if (*pat == '?' || (*pat == '\\' && pat[1] && pat[1] == *name) ||
                   (*pat && *pat != '\\' && (icase ? lowc(*pat) == lowc(*name) : *pat == *name))) {
            pat += (*pat == '\\') ? 2 : 1;
            name++;
            continue;
        }
        if (!star_p) return 0;
        pat = star_p;
        name = ++star_n;
    }
    while (*pat == '*') pat++;
    return *pat == 0;
}

void shfd_human(unsigned long b, char *out) {
    static const char units[] = "BKMG";
    unsigned long whole = b, rem = 0, div = 1;
    int u = 0, n;
    while (whole >= 1024UL && u < 3) { whole /= 1024UL; div *= 1024UL; u++; }
    if (u == 0) { n = fmt_u(out, b); out[n] = 0; return; }
    rem = b - whole * div;
    if (whole < 10UL) {
        /* one decimal, rounded up */
        unsigned long tenths = whole * 10UL + (rem * 10UL + div - 1UL) / div;
        if (tenths >= 100UL) { n = fmt_u(out, tenths / 10UL); }
        else {
            n = fmt_u(out, tenths / 10UL);
            out[n++] = '.';
            out[n++] = (char)('0' + tenths % 10UL);
        }
    } else {
        n = fmt_u(out, whole + (rem ? 1UL : 0UL));
    }
    out[n++] = units[u];
    out[n] = 0;
}

/* ------------------------------------------------------------ walking */

typedef struct {
    char path[FSOPS_PATH_MAX];
    int is_dir;
    unsigned long size;
    int depth;
} node_t;

static int g_visits, g_cut;

static int stat_path(const fsops_io_t *io, const char *path, node_t *n) {
    os_dirent_t st;
    int i;
    if (!io->stat || io->stat(path, &st) != 0) return -1;
    for (i = 0; path[i] && i < FSOPS_PATH_MAX - 1; i++) n->path[i] = path[i];
    n->path[i] = 0;
    n->is_dir = (st.flags & OS_DIRENT_DIR) != 0;
    n->size = st.size;
    n->depth = 0;
    return 0;
}

/* display path: the argument as typed, then "/name" for each level */
static void child_path(char *out, const char *dir, const char *name) {
    int n = 0, i;
    for (i = 0; dir[i] && n < FSOPS_PATH_MAX - 1; i++) out[n++] = dir[i];
    if (n > 0 && out[n - 1] != '/' && n < FSOPS_PATH_MAX - 1) out[n++] = '/';
    for (i = 0; name[i] && n < FSOPS_PATH_MAX - 1; i++) out[n++] = name[i];
    out[n] = 0;
}

/* ------------------------------------------------------------ find */

typedef struct {
    const char *name;
    int icase;
    int type; /* 0 any, 'f', 'd' */
    int size_cmp; /* 0 none, '+', '-', '=' */
    unsigned long size;
    int maxdepth, mindepth, empty;
} find_opt_t;

static os_dirent_t g_ents[SHFD_DEPTH_MAX + 1][SHFD_DIR_MAX];

static int find_match(const find_opt_t *o, const char *shown, const node_t *n, const fsops_io_t *io,
                      const char *real) {
    const char *base = fsops_basename(shown);
    if (n->depth < o->mindepth) return 0;
    if (o->name && !shfd_glob(o->name, base, o->icase)) return 0;
    if (o->type == 'f' && n->is_dir) return 0;
    if (o->type == 'd' && !n->is_dir) return 0;
    if (o->size_cmp) {
        if (n->is_dir) return 0;
        if (o->size_cmp == '+' && !(n->size > o->size)) return 0;
        if (o->size_cmp == '-' && !(n->size < o->size)) return 0;
        if (o->size_cmp == '=' && n->size != o->size) return 0;
    }
    if (o->empty) {
        if (n->is_dir) { if (fsops_list(io, real, g_ents[SHFD_DEPTH_MAX], 1) != 0) return 0; }
        else if (n->size != 0) return 0;
    }
    return 1;
}

static int find_walk(const fsops_io_t *io, const find_opt_t *o, const char *real, const char *shown, int depth,
                     int *hits) {
    node_t n;
    int cnt, i;
    if (++g_visits > SHFD_VISIT_MAX) { g_cut = 1; return -1; }
    if (stat_path(io, real, &n) != 0) return 0;
    n.depth = depth;
    if (find_match(o, shown, &n, io, real)) { out2(shown, "\n"); (*hits)++; }
    if (!n.is_dir || depth >= o->maxdepth) return 0;
    if (depth >= SHFD_DEPTH_MAX) { g_cut = 1; return 0; }
    cnt = fsops_list(io, real, g_ents[depth], SHFD_DIR_MAX);
    if (cnt < 0) return 0;
    if (cnt >= SHFD_DIR_MAX) g_cut = 1;
    for (i = 0; i < cnt; i++) {
        char r2[FSOPS_PATH_MAX], s2[FSOPS_PATH_MAX];
        fsops_join(r2, FSOPS_PATH_MAX, real, g_ents[depth][i].name);
        child_path(s2, shown, g_ents[depth][i].name);
        if (find_walk(io, o, r2, s2, depth + 1, hits) < 0) return -1;
    }
    return 0;
}

static int run_find(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    find_opt_t o;
    const char *start = ".";
    char real[FSOPS_PATH_MAX];
    int i = 0, hits = 0;
    unsigned long v;
    node_t n;
    o.name = 0; o.icase = 0; o.type = 0; o.size_cmp = 0; o.size = 0;
    o.maxdepth = SHFD_DEPTH_MAX; o.mindepth = 0; o.empty = 0;
    if (argc > 0 && args[0][0] != '-') { start = args[0]; i = 1; }
    for (; i < argc; i++) {
        const char *a = args[i];
        if (fd_eq(a, "-empty")) { o.empty = 1; continue; }
        if (a[0] != '-') { err3("find", a, "un seul point de depart"); return 1; }
        if (i + 1 >= argc) { err3("find", a, "argument manquant"); return 1; }
        if (fd_eq(a, "-name") || fd_eq(a, "-iname")) { o.name = args[++i]; o.icase = a[1] == 'i'; }
        else if (fd_eq(a, "-type")) {
            i++;
            if (!fd_eq(args[i], "f") && !fd_eq(args[i], "d")) { err3("find", args[i], "type inconnu (f ou d)"); return 1; }
            o.type = args[i][0];
        } else if (fd_eq(a, "-size")) {
            const char *s = args[++i];
            char num[32];
            int k = 0;
            unsigned long mul = 1UL;
            o.size_cmp = '=';
            if (*s == '+' || *s == '-') o.size_cmp = *s++;
            while (*s && k < 30) num[k++] = *s++;
            num[k] = 0;
            if (k > 0 && (num[k - 1] == 'k' || num[k - 1] == 'c')) { mul = num[k - 1] == 'k' ? 1024UL : 1UL; num[--k] = 0; }
            if (parse_ul(num, &v) != 0) { err3("find", args[i], "taille invalide"); return 1; }
            o.size = v * mul;
        } else if (fd_eq(a, "-maxdepth") || fd_eq(a, "-mindepth")) {
            if (parse_ul(args[++i], &v) != 0 || v > 64UL) { err3("find", args[i], "profondeur invalide"); return 1; }
            if (a[2] == 'a') o.maxdepth = (int)v; else o.mindepth = (int)v;
        } else { err3("find", a, "option inconnue"); return 1; }
    }
    fsops_resolve(cwd, start, real, FSOPS_PATH_MAX);
    if (stat_path(io, real, &n) != 0) { err3("find", start, "introuvable"); return 1; }
    g_visits = 0; g_cut = 0;
    (void)find_walk(io, &o, real, start, 0, &hits);
    if (g_cut) { err3("find", start, "parcours borne (12 niveaux, 64 entrees par dossier, 4000 au total)"); return 1; }
    return 0;
}

/* ------------------------------------------------------------ du */

static void du_line(unsigned long size, const char *shown, int human) {
    char b[32];
    if (human) shfd_human(size, b); else fmt_u(b, size);
    out2(b, "\t");
    out2(shown, "\n");
}

static unsigned long du_walk(const fsops_io_t *io, const char *real, const char *shown, int depth,
                             int all, int summary, int human) {
    node_t n;
    unsigned long total = 0;
    int cnt, i;
    if (++g_visits > SHFD_VISIT_MAX) { g_cut = 1; return 0; }
    if (stat_path(io, real, &n) != 0) return 0;
    if (!n.is_dir) {
        if (all && !summary && depth > 0) du_line(n.size, shown, human);
        return n.size;
    }
    if (depth >= SHFD_DEPTH_MAX) { g_cut = 1; return 0; }
    cnt = fsops_list(io, real, g_ents[depth], SHFD_DIR_MAX);
    if (cnt >= SHFD_DIR_MAX) g_cut = 1;
    for (i = 0; i < cnt; i++) {
        char r2[FSOPS_PATH_MAX], s2[FSOPS_PATH_MAX];
        fsops_join(r2, FSOPS_PATH_MAX, real, g_ents[depth][i].name);
        child_path(s2, shown, g_ents[depth][i].name);
        total += du_walk(io, r2, s2, depth + 1, all, summary, human);
    }
    if (!summary || depth == 0) du_line(total, shown, human);
    return total;
}

static int run_du(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    int summary = 0, all = 0, human = 0, i;
    const char *start = ".";
    char real[FSOPS_PATH_MAX];
    node_t n;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (a[0] == '-' && a[1]) {
            const char *p = a + 1;
            for (; *p; p++) {
                if (*p == 's') summary = 1;
                else if (*p == 'a') all = 1;
                else if (*p == 'h') human = 1;
                else { err3("du", a, "option inconnue"); return 1; }
            }
        } else start = a;
    }
    fsops_resolve(cwd, start, real, FSOPS_PATH_MAX);
    if (stat_path(io, real, &n) != 0) { err3("du", start, "introuvable"); return 1; }
    g_visits = 0; g_cut = 0;
    if (!n.is_dir) { du_line(n.size, start, human); return 0; }
    (void)du_walk(io, real, start, 0, all, summary, human);
    if (g_cut) { err3("du", start, "parcours borne, total partiel"); return 1; }
    return 0;
}

/* ------------------------------------------------------------ tree */

static int g_dirs, g_files;
static char g_prefix[SHFD_DEPTH_MAX * 4 + 8];

static void tree_walk(const fsops_io_t *io, const char *real, int depth, int maxl, int dirs_only) {
    int cnt, i, k = 0, shown = 0;
    if (depth >= SHFD_DEPTH_MAX || depth >= maxl) return;
    cnt = fsops_list(io, real, g_ents[depth], SHFD_DIR_MAX);
    if (cnt < 0) return;
    if (cnt >= SHFD_DIR_MAX) g_cut = 1;
    for (i = 0; i < cnt; i++) if (!dirs_only || (g_ents[depth][i].flags & OS_DIRENT_DIR)) shown++;
    for (i = 0; i < cnt; i++) {
        os_dirent_t *e = &g_ents[depth][i];
        int is_dir = (e->flags & OS_DIRENT_DIR) != 0, last;
        if (dirs_only && !is_dir) continue;
        if (++g_visits > SHFD_VISIT_MAX) { g_cut = 1; return; }
        last = (++k == shown);
        g_prefix[depth * 4] = 0;
        g_out(g_prefix);
        g_out(last ? "\x60-- " : "|-- ");
        g_out(e->name);
        g_out("\n");
        if (is_dir) {
            char r2[FSOPS_PATH_MAX];
            g_dirs++;
            fsops_join(r2, FSOPS_PATH_MAX, real, e->name);
            g_prefix[depth * 4] = last ? ' ' : '|';
            g_prefix[depth * 4 + 1] = ' '; g_prefix[depth * 4 + 2] = ' '; g_prefix[depth * 4 + 3] = ' ';
            g_prefix[depth * 4 + 4] = 0;
            tree_walk(io, r2, depth + 1, maxl, dirs_only);
        } else {
            g_files++;
        }
    }
}

static int run_tree(const fsops_io_t *io, const char *cwd, char args[][128], int argc) {
    int dirs_only = 0, maxl = SHFD_DEPTH_MAX, i;
    unsigned long v;
    const char *start = ".";
    char real[FSOPS_PATH_MAX], b[24];
    node_t n;
    for (i = 0; i < argc; i++) {
        if (fd_eq(args[i], "-d")) dirs_only = 1;
        else if (fd_eq(args[i], "-L") && i + 1 < argc) {
            if (parse_ul(args[++i], &v) != 0 || v < 1UL) { err3("tree", args[i], "niveau invalide"); return 1; }
            maxl = v > SHFD_DEPTH_MAX ? SHFD_DEPTH_MAX : (int)v;
        } else if (args[i][0] == '-') { err3("tree", args[i], "option inconnue"); return 1; }
        else start = args[i];
    }
    fsops_resolve(cwd, start, real, FSOPS_PATH_MAX);
    if (stat_path(io, real, &n) != 0 || !n.is_dir) { err3("tree", start, "dossier introuvable"); return 1; }
    g_dirs = 0; g_files = 0; g_visits = 0; g_cut = 0;
    g_prefix[0] = 0;
    out2(start, "\n");
    tree_walk(io, real, 0, maxl, dirs_only);
    g_out("\n");
    fmt_u(b, (unsigned long)g_dirs);
    g_out(b);
    g_out(g_dirs == 1 ? " dossier" : " dossiers");
    if (!dirs_only) {
        fmt_u(b, (unsigned long)g_files);
        g_out(", ");
        g_out(b);
        g_out(g_files == 1 ? " fichier" : " fichiers");
    }
    g_out("\n");
    if (g_cut) { err3("tree", start, "arbre borne (12 niveaux, 64 entrees par dossier)"); return 1; }
    return 0;
}

/* ------------------------------------------------------------ names */

static int run_names(const char *cwd, int prog, char args[][128], int argc) {
    static char buf[FSOPS_PATH_MAX];
    int n, i;
    if (argc < 1 || (prog != SHFD_BASENAME && argc > 1) || argc > 2) {
        err3(g_names[prog], "usage", prog == SHFD_BASENAME ? "basename CHEMIN [SUFFIXE]" : "un chemin");
        return 1;
    }
    for (n = 0; args[0][n] && n < FSOPS_PATH_MAX - 1; n++) buf[n] = args[0][n];
    buf[n] = 0;
    if (prog == SHFD_REALPATH) {
        fsops_resolve(cwd, args[0], buf, FSOPS_PATH_MAX);
        out2(buf, "\n");
        return 0;
    }
    while (n > 1 && buf[n - 1] == '/') buf[--n] = 0; /* trailing slashes */
    if (prog == SHFD_BASENAME) {
        const char *b = buf;
        int bl;
        for (i = 0; i < n; i++) if (buf[i] == '/' && i + 1 < n) b = buf + i + 1;
        bl = n - (int)(b - buf);
        if (argc == 2) {
            int sl = 0;
            while (args[1][sl]) sl++;
            if (sl > 0 && sl < bl) {
                for (i = 0; i < sl && b[bl - sl + i] == args[1][i]; i++) { }
                if (i == sl) buf[(b - buf) + bl - sl] = 0;
            }
        }
        out2(b, "\n");
        return 0;
    }
    /* dirname */
    for (i = n - 1; i >= 0 && buf[i] != '/'; i--) { }
    if (i < 0) { g_out(".\n"); return 0; }
    while (i > 0 && buf[i - 1] == '/') i--;
    if (i == 0) { g_out("/\n"); return 0; }
    buf[i] = 0;
    out2(buf, "\n");
    return 0;
}

int shfd_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             shfd_out_fn out, shfd_out_fn err) {
    g_out = out;
    g_err = err;
    switch (prog) {
        case SHFD_FIND: return run_find(io, cwd, args, argc);
        case SHFD_DU: return run_du(io, cwd, args, argc);
        case SHFD_TREE: return run_tree(io, cwd, args, argc);
        case SHFD_BASENAME:
        case SHFD_DIRNAME:
        case SHFD_REALPATH: return run_names(cwd, prog, args, argc);
        default: err3("shell_find", "commande inconnue", 0); return 1;
    }
}
