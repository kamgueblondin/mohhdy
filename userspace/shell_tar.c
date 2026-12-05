/* shell_tar.c - Lot 153: tar (see shell_tar.h). */
#include "shell_tar.h"
#include "wf_deflate.h"

static uint8_t g_tar[SHT_TAR_MAX];
static uint8_t g_file[FSOPS_FILE_MAX];
static uint8_t g_gz[FSOPS_FILE_MAX + 1024];

typedef struct { char s[512]; int n; } tl_t;

static int t_len(const char *s) { int n = 0; while (s && s[n]) n++; return n; }

static void t_str(tl_t *l, const char *s) {
    while (s && *s && l->n < (int)sizeof(l->s) - 1) l->s[l->n++] = *s++;
    l->s[l->n] = 0;
}

static void t_int(tl_t *l, long v) {
    char d[24];
    int k = 0;
    unsigned long u = v < 0 ? (unsigned long)(-v) : (unsigned long)v;
    if (v < 0) t_str(l, "-");
    do { d[k++] = (char)('0' + u % 10u); u /= 10u; } while (u && k < 23);
    while (k > 0 && l->n < (int)sizeof(l->s) - 1) l->s[l->n++] = d[--k];
    l->s[l->n] = 0;
}

static void t_init(tl_t *l, const char *s) { l->n = 0; l->s[0] = 0; t_str(l, s); }

static int t_fail(shz_out_fn err, const char *what, const char *why) {
    tl_t l;
    t_init(&l, "tar: ");
    if (what && *what) { t_str(&l, what); t_str(&l, ": "); }
    t_str(&l, why);
    err(l.s);
    return 1;
}

static void t_zero(uint8_t *p, int n) { while (n-- > 0) *p++ = 0; }

static int t_ends(const char *s, const char *suf) {
    int a = t_len(s), b = t_len(suf), i;
    if (a < b) return 0;
    for (i = 0; i < b; i++) if (s[a - b + i] != suf[i]) return 0;
    return 1;
}

long sht_octal(const uint8_t *f, int n) {
    long v = 0;
    int i = 0, digits = 0;
    while (i < n && f[i] == ' ') i++;
    for (; i < n && f[i] >= '0' && f[i] <= '7'; i++) {
        if (v > 0x0fffffffL) return -1;
        v = v * 8 + (f[i] - '0');
        digits++;
    }
    if (i < n && f[i] != 0 && f[i] != ' ') return -1;
    return digits ? v : (i < n ? 0 : -1);
}

unsigned sht_checksum(const uint8_t *h) {
    unsigned s = 0;
    int i;
    for (i = 0; i < 512; i++) s += (i >= 148 && i < 156) ? 32u : h[i];
    return s;
}

int sht_safe_name(const char *name) {
    int i = 0, start;
    if (!name || !name[0] || name[0] == '/') return 0;
    while (name[i]) {
        start = i;
        while (name[i] && name[i] != '/') i++;
        if (i - start == 2 && name[start] == '.' && name[start + 1] == '.') return 0;
        if (i == start && name[i]) return 0;     /* "a//b" */
        if (name[i] == '/') i++;
    }
    return 1;
}

/* writes v in octal into f[0..n-1) with a NUL at f[n-1] */
static void put_octal(uint8_t *f, int n, unsigned long v) {
    int i;
    f[n - 1] = 0;
    for (i = n - 2; i >= 0; i--) { f[i] = (uint8_t)('0' + (v & 7u)); v >>= 3; }
}

static void put_str(uint8_t *f, int n, const char *s) {
    int i;
    for (i = 0; i < n && s[i]; i++) f[i] = (uint8_t)s[i];
}

/* ---- create ---- */

typedef struct {
    const fsops_io_t *io;
    int len;          /* bytes of g_tar used */
    int entries;
    int verbose;
    shz_out_fn out, err;
} tw_t;

/* one ustar header; names longer than 100 go to the prefix at a '/' */
static int add_header(tw_t *w, const char *name, int dir, unsigned long size) {
    uint8_t *h;
    int n = t_len(name), cut = -1, i;
    if (w->entries >= SHT_MAX_ENTRIES) return t_fail(w->err, name, "trop d'entrees (64 max)");
    if (w->len + 512 > SHT_TAR_MAX - 1024) return t_fail(w->err, name, "archive trop grande (192 Kio max)");
    if (n > 100) {
        for (i = n - 1; i > 0; i--) if (name[i] == '/' && i <= 155 && n - i - 1 <= 100 && n - i - 1 > 0) { cut = i; break; }
        if (cut < 0) return t_fail(w->err, name, "nom trop long pour ustar");
    }
    h = g_tar + w->len;
    t_zero(h, 512);
    if (cut < 0) put_str(h, 100, name);
    else {
        put_str(h, 100, name + cut + 1);
        for (i = 0; i < cut; i++) h[345 + i] = (uint8_t)name[i];
    }
    put_octal(h + 100, 8, dir ? 0755u : 0644u);
    put_octal(h + 108, 8, 0);
    put_octal(h + 116, 8, 0);
    put_octal(h + 124, 12, size);
    put_octal(h + 136, 12, 0);
    h[156] = (uint8_t)(dir ? '5' : '0');
    put_str(h + 257, 6, "ustar");
    h[263] = '0';
    h[264] = '0';
    put_str(h + 265, 32, "root");
    put_str(h + 297, 32, "root");
    put_octal(h + 148, 7, sht_checksum(h));
    h[155] = ' ';
    w->len += 512;
    w->entries++;
    return 0;
}

static void say_entry(tw_t *w, const char *verb, const char *name, int dir) {
    tl_t l;
    if (!w->verbose) return;
    t_init(&l, verb);
    t_str(&l, name);
    if (dir) t_str(&l, "/");
    t_str(&l, "\n");
    w->out(l.s);
}

static int add_path(tw_t *w, const char *path, const char *name, int depth);

static int add_dir(tw_t *w, const char *path, const char *name, int depth) {
    /* one listing per level, static: the walk stays off the small user stack */
    static os_dirent_t levels[SHT_DEPTH + 1][SHT_MAX_ENTRIES + 1];
    os_dirent_t *ents;
    char dname[FSOPS_PATH_MAX + 2], cpath[FSOPS_PATH_MAX], cname[FSOPS_PATH_MAX + 2];
    int k, n, i;
    if (depth > SHT_DEPTH) return t_fail(w->err, name, "trop profond (6 niveaux max)");
    ents = levels[depth];
    for (k = 0; name[k] && k < FSOPS_PATH_MAX; k++) dname[k] = name[k];
    dname[k++] = '/';
    dname[k] = 0;
    if (add_header(w, dname, 1, 0)) return 1;
    say_entry(w, "a ", name, 1);
    n = fsops_list(w->io, path, ents, SHT_MAX_ENTRIES + 1);
    if (n < 0) return t_fail(w->err, name, fsops_strerror(n));
    if (n > SHT_MAX_ENTRIES || w->entries + n > SHT_MAX_ENTRIES)
        return t_fail(w->err, name, "trop d'entrees (64 max)");
    for (i = 0; i < n; i++) {
        fsops_join(cpath, FSOPS_PATH_MAX, path, ents[i].name);
        fsops_join(cname, FSOPS_PATH_MAX, name, ents[i].name);
        if (add_path(w, cpath, cname, depth + 1)) return 1;
    }
    return 0;
}

static int add_path(tw_t *w, const char *path, const char *name, int depth) {
    os_dirent_t st;
    int n;
    if (!w->io->stat || w->io->stat(path, &st) != 0) return t_fail(w->err, name, "fichier introuvable");
    if (st.flags == OS_DIRENT_DIR) return add_dir(w, path, name, depth);
    n = fsops_read(w->io, path, (char *)g_file, FSOPS_FILE_MAX);
    if (n == FSOPS_ERR_TOOBIG) return t_fail(w->err, name, "fichier trop grand (64 Kio max)");
    if (n < 0) return t_fail(w->err, name, fsops_strerror(n));
    if (w->len + 512 + n + 511 > SHT_TAR_MAX - 1024) return t_fail(w->err, name, "archive trop grande (192 Kio max)");
    if (add_header(w, name, 0, (unsigned long)n)) return 1;
    for (int i = 0; i < n; i++) g_tar[w->len + i] = g_file[i];
    w->len += n;
    while (w->len & 511) g_tar[w->len++] = 0;
    say_entry(w, "a ", name, 0);
    return 0;
}

/* the entry name of an argument: its path without the leading '/',
 * relative to cwd when it lies under it ("docs/a.txt" for /home/docs/a.txt
 * from /home) */
static void entry_name(const char *cwd, const char *path, char *out, int max) {
    int c = t_len(cwd), k = 0, i = 0;
    if (c > 1 && cwd[c - 1] == '/') c--;
    if (c > 1) {
        for (i = 0; i < c && path[i] == cwd[i]; i++) {}
        if (i == c && path[i] == '/') i++;
        else i = 0;
    }
    while (path[i] == '/') i++;
    while (path[i] && k < max - 1) out[k++] = path[i++];
    out[k] = 0;
}

static int do_create(const fsops_io_t *io, const char *cwd, const char *arch, const char *const *paths, int np,
                     int gz, int verbose, shz_out_fn out, shz_out_fn err) {
    char apath[FSOPS_PATH_MAX], path[FSOPS_PATH_MAX], name[FSOPS_PATH_MAX];
    tw_t w;
    os_dirent_t st;
    int i, size, rc;
    const uint8_t *data;
    tl_t l;
    w.io = io; w.len = 0; w.entries = 0; w.verbose = verbose; w.out = out; w.err = err;
    fsops_resolve(cwd, arch, apath, FSOPS_PATH_MAX);
    if (t_ends(apath, ".tgz") || t_ends(apath, ".tar.gz")) gz = 1;
    if (io->stat && io->stat(apath, &st) == 0) return t_fail(err, arch, "existe deja");
    for (i = 0; i < np; i++) {
        fsops_resolve(cwd, paths[i], path, FSOPS_PATH_MAX);
        if (path[0] == '/' && path[1] == 0) return t_fail(err, paths[i], "la racine ne s'archive pas");
        entry_name(cwd, path, name, FSOPS_PATH_MAX);
        if (!name[0] || !sht_safe_name(name)) return t_fail(err, paths[i], "chemin refuse");
        if (add_path(&w, path, name, 1)) return 1;
    }
    t_zero(g_tar + w.len, 1024);   /* two zero blocks end the archive */
    w.len += 1024;
    data = g_tar;
    size = w.len;
    if (gz) {
        size = shz_gzip_member(g_tar, w.len, 0, g_gz, (int)sizeof(g_gz));
        if (size < 0) return t_fail(err, arch, "archive compressee trop grande (64 Kio max)");
        data = g_gz;
    }
    if (size > FSOPS_FILE_MAX) return t_fail(err, arch, gz ? "archive compressee trop grande (64 Kio max)"
                                                       : "archive trop grande (64 Kio max, essayer -z)");
    rc = fsops_write(io, apath, (const char *)data, size);
    if (rc != 0) return t_fail(err, arch, fsops_strerror(rc));
    t_init(&l, "tar ok ");
    t_str(&l, fsops_basename(apath));
    t_str(&l, " ");
    t_int(&l, w.entries);
    t_str(&l, w.entries > 1 ? " entrees " : " entree ");
    t_int(&l, size);
    t_str(&l, " octets");
    if (gz) { t_str(&l, " (tar "); t_int(&l, w.len); t_str(&l, ")"); }
    t_str(&l, "\n");
    out(l.s);
    return 0;
}

/* ---- read ---- */

/* loads an archive into g_tar (decompressed when it starts with 1f 8b);
 * returns its length or -1 */
static int load(const fsops_io_t *io, const char *cwd, const char *arch, int *was_gz, shz_out_fn err) {
    char apath[FSOPS_PATH_MAX];
    int n, got = 0, rc, i;
    fsops_resolve(cwd, arch, apath, FSOPS_PATH_MAX);
    n = fsops_read(io, apath, (char *)g_gz, FSOPS_FILE_MAX);
    if (n == FSOPS_ERR_TOOBIG) { t_fail(err, arch, "archive trop grande (64 Kio max)"); return -1; }
    if (n == FSOPS_ERR_ISDIR) { t_fail(err, arch, "est un repertoire"); return -1; }
    if (n < 0) { t_fail(err, arch, "fichier introuvable"); return -1; }
    *was_gz = n >= 2 && g_gz[0] == 0x1f && g_gz[1] == 0x8b;
    if (*was_gz) {
        rc = wf_z_decompress(WF_Z_GZIP, g_gz, n, g_tar, SHT_TAR_MAX, &got);
        if (rc == WF_Z_FULL) { t_fail(err, arch, "archive decompressee trop grande (192 Kio max)"); return -1; }
        if (rc != WF_Z_OK) { t_fail(err, arch, wf_z_strerror(rc)); return -1; }
        return got;
    }
    for (i = 0; i < n; i++) g_tar[i] = g_gz[i];
    return n;
}

typedef struct {
    char name[FSOPS_PATH_MAX];
    char type;
    long size;
    int data;     /* offset of the data in g_tar */
} te_t;

static int all_zero(const uint8_t *p) {
    int i;
    for (i = 0; i < 512; i++) if (p[i]) return 0;
    return 1;
}

/* the next entry at *pos: 1 found, 0 end of archive, -1 error (reported) */
static int next_entry(int len, int *pos, te_t *e, const char *arch, shz_out_fn err) {
    for (;;) {
        const uint8_t *h;
        unsigned want;
        long sum, size;
        int k = 0, i, skip_meta;
        if (*pos + 512 > len) {
            if (*pos == len) return 0;    /* no end blocks: accepted, as GNU tar does */
            t_fail(err, arch, "archive tronquee");
            return -1;
        }
        h = g_tar + *pos;
        if (all_zero(h)) return 0;
        sum = sht_octal(h + 148, 8);
        want = sht_checksum(h);
        if (sum < 0 || (unsigned)sum != want) {
            t_fail(err, arch, *pos == 0 ? "pas une archive tar" : "archive corrompue (somme de controle)");
            return -1;
        }
        size = sht_octal(h + 124, 12);
        if (size < 0 || size > SHT_TAR_MAX) { t_fail(err, arch, "taille d'entree invalide"); return -1; }
        e->type = (char)(h[156] ? h[156] : '0');
        skip_meta = e->type == 'x' || e->type == 'g' || e->type == 'L' || e->type == 'K';
        if (h[345] && h[257] == 'u' && h[258] == 's' && h[259] == 't' && h[260] == 'a' && h[261] == 'r') {
            for (i = 0; i < 155 && h[345 + i] && k < FSOPS_PATH_MAX - 2; i++) e->name[k++] = (char)h[345 + i];
            e->name[k++] = '/';
        }
        for (i = 0; i < 100 && h[i] && k < FSOPS_PATH_MAX - 1; i++) e->name[k++] = (char)h[i];
        e->name[k] = 0;
        e->size = size;
        e->data = *pos + 512;
        if ((long)e->data + size > len) { t_fail(err, arch, "archive tronquee"); return -1; }
        *pos = e->data + (int)((size + 511) & ~511L);
        if (skip_meta) continue;
        if (e->type == '5' || (k > 0 && e->name[k - 1] == '/')) {
            e->type = '5';
            while (k > 0 && e->name[k - 1] == '/') e->name[--k] = 0;
        }
        return 1;
    }
}

static int do_list(const fsops_io_t *io, const char *cwd, const char *arch, shz_out_fn out, shz_out_fn err) {
    int gz, len = load(io, cwd, arch, &gz, err), pos = 0, r, n = 0;
    te_t e;
    tl_t l;
    if (len < 0) return 1;
    while ((r = next_entry(len, &pos, &e, arch, err)) == 1) {
        t_init(&l, e.name);
        if (e.type == '5') t_str(&l, "/");
        else if (e.type == '0' || e.type == '7') { t_str(&l, " "); t_int(&l, e.size); }
        else { t_str(&l, " (type "); l.s[l.n++] = e.type; l.s[l.n] = 0; t_str(&l, " ignore)"); }
        t_str(&l, "\n");
        out(l.s);
        n++;
    }
    if (r < 0) return 1;
    t_init(&l, "tar ok ");
    t_int(&l, n);
    t_str(&l, n > 1 ? " entrees" : " entree");
    if (gz) t_str(&l, " (gzip)");
    t_str(&l, "\n");
    out(l.s);
    return 0;
}

/* makes every directory of rel under base (mkdir; existing ones kept) */
static int make_dirs(const fsops_io_t *io, const char *base, const char *rel, int last_too, shz_out_fn err) {
    char sub[FSOPS_PATH_MAX], path[FSOPS_PATH_MAX];
    int i, rc;
    os_dirent_t st;
    for (i = 0; rel[i] && i < FSOPS_PATH_MAX - 1; i++) {
        sub[i] = rel[i];
        if (rel[i + 1] == '/' || (last_too && rel[i + 1] == 0)) {
            sub[i + 1] = 0;
            fsops_join(path, FSOPS_PATH_MAX, base, sub);
            if (io->stat && io->stat(path, &st) == 0) {
                if (st.flags != OS_DIRENT_DIR) return t_fail(err, sub, "existe et n'est pas un dossier");
                continue;
            }
            rc = fsops_mkdir(io, path);
            if (rc != 0) return t_fail(err, sub, fsops_strerror(rc));
        }
    }
    return 0;
}

static int do_extract(const fsops_io_t *io, const char *cwd, const char *arch, const char *dir, int verbose,
                      shz_out_fn out, shz_out_fn err) {
    char base[FSOPS_PATH_MAX], path[FSOPS_PATH_MAX];
    int gz, len = load(io, cwd, arch, &gz, err), pos, r, n = 0, skipped = 0, rc;
    os_dirent_t st;
    te_t e;
    tl_t l;
    if (len < 0) return 1;
    fsops_resolve(cwd, dir ? dir : ".", base, FSOPS_PATH_MAX);
    if (!io->stat || io->stat(base, &st) != 0 || st.flags != OS_DIRENT_DIR)
        return t_fail(err, dir ? dir : base, "dossier de destination introuvable");
    /* first pass: every name is checked and no file exists yet, so a bad
     * archive writes nothing */
    pos = 0;
    while ((r = next_entry(len, &pos, &e, arch, err)) == 1) {
        if (e.type != '0' && e.type != '7' && e.type != '5') continue;
        if (!sht_safe_name(e.name)) return t_fail(err, e.name, "chemin refuse (absolu ou ..)");
        if (e.size > FSOPS_FILE_MAX) return t_fail(err, e.name, "fichier trop grand (64 Kio max)");
        fsops_join(path, FSOPS_PATH_MAX, base, e.name);
        if (e.type != '5' && io->stat && io->stat(path, &st) == 0) return t_fail(err, e.name, "existe deja");
    }
    if (r < 0) return 1;
    pos = 0;
    while ((r = next_entry(len, &pos, &e, arch, err)) == 1) {
        if (e.type != '0' && e.type != '7' && e.type != '5') {
            skipped++;
            continue;
        }
        if (make_dirs(io, base, e.name, e.type == '5', err)) return 1;
        if (e.type != '5') {
            fsops_join(path, FSOPS_PATH_MAX, base, e.name);
            rc = fsops_write(io, path, (const char *)g_tar + e.data, (int)e.size);
            if (rc != 0) return t_fail(err, e.name, fsops_strerror(rc));
        }
        if (verbose) {
            t_init(&l, "x ");
            t_str(&l, e.name);
            if (e.type == '5') t_str(&l, "/");
            t_str(&l, "\n");
            out(l.s);
        }
        n++;
    }
    if (r < 0) return 1;
    t_init(&l, "tar ok ");
    t_int(&l, n);
    t_str(&l, n > 1 ? " entrees extraites dans " : " entree extraite dans ");
    t_str(&l, base);
    if (skipped) { t_str(&l, " ("); t_int(&l, skipped); t_str(&l, " ignorees)"); }
    t_str(&l, "\n");
    out(l.s);
    return 0;
}

int sht_run(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shz_out_fn out, shz_out_fn err) {
    static const char *const usage = "usage tar -c[z]f|-tf|-xf <archive> [chemins...] [-C dossier] [-v]";
    const char *paths[SHT_MAX_ENTRIES];
    const char *arch = 0, *dir = 0;
    int i, j, mode = 0, gz = 0, verbose = 0, np = 0, want_f = 0, want_c = 0;
    if (!io) return 1;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (want_f) { arch = a; want_f = 0; continue; }
        if (want_c) { dir = a; want_c = 0; continue; }
        if (a[0] == '-' && a[1] == '-') {
            /* GNU long form of -C: --directory=DIR or --directory DIR */
            static const char kw[] = "--directory";
            for (j = 0; kw[j] && a[j] == kw[j]; j++) {}
            if (kw[j]) return t_fail(err, 0, usage);
            if (a[j] == '=' && a[j + 1]) dir = a + j + 1;
            else if (a[j] == 0) want_c = 1;
            else return t_fail(err, 0, usage);
            continue;
        }
        if (a[0] == '-' && a[1]) {
            for (j = 1; a[j]; j++) {
                char c = a[j];
                if (c == 'c' || c == 't' || c == 'x') {
                    if (mode && mode != c) return t_fail(err, 0, usage);
                    mode = c;
                } else if (c == 'z') gz = 1;
                else if (c == 'v') verbose = 1;
                else if (c == 'f') want_f = 1;
                else if (c == 'C') want_c = 1;
                else return t_fail(err, 0, usage);
            }
            continue;
        }
        if (np >= SHT_MAX_ENTRIES) return t_fail(err, 0, "trop de chemins");
        paths[np++] = a;
    }
    if (!mode || !arch || want_f || want_c) return t_fail(err, 0, usage);
    if (mode == 'c') {
        if (np == 0 || dir) return t_fail(err, 0, usage);
        return do_create(io, cwd, arch, paths, np, gz, verbose, out, err);
    }
    if (np) return t_fail(err, 0, usage);
    if (mode == 't') return dir ? t_fail(err, 0, usage) : do_list(io, cwd, arch, out, err);
    return do_extract(io, cwd, arch, dir, verbose, out, err);
}
