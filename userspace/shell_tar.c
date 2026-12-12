/* shell_tar.c - Lot 153: tar (see shell_tar.h). */
#include "shell_tar.h"
#include "wf_deflate.h"
#include "shell_arcmeta.h"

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

/* Lot 154: 1 when every part of name fits a VFS directory entry
 * (OS_NAME_MAX with its NUL) */
int sht_fits_vfs(const char *name) {
    int i = 0, start;
    while (name[i]) {
        start = i;
        while (name[i] && name[i] != '/') i++;
        if (i - start >= OS_NAME_MAX) return 0;
        if (name[i] == '/') i++;
    }
    return 1;
}

/* Lot 154: every part of name fits a VFS entry name (OS_NAME_MAX - 1) */
int sht_name_fits(const char *name) {
    int run = 0;
    for (; *name; name++) {
        if (*name == '/') run = 0;
        else if (++run >= OS_NAME_MAX) return 0;
    }
    return 1;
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
    put_octal(h + 136, 12, (unsigned long)sham_now());   /* Lot 154: the RTC time (0 without a clock) */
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

/* Lot 154: member selection, GNU tar style. Names after the archive in
 * -t and -x select members (the name itself, or everything under it
 * when it names a directory, or a shell glob with * ? and [set]);
 * --exclude=PATTERN drops members in -c, -t and -x when the pattern
 * matches the whole name, its last component or a leading directory.
 * -O (--to-stdout) prints the selected files instead of writing them. */
#define SHT_MAX_PATTERNS 16
#define TE_NAME_MAX 260
static const char *g_excl[SHT_MAX_PATTERNS];
static int g_nexcl;
static const char *g_sel[SHT_MAX_ENTRIES];
static int g_nsel;
static unsigned char g_hit[SHT_MAX_ENTRIES];

/* one [set] at p (p[0] == '['): 1 when c is in it, *next past the ']';
 * -1 when the set is not closed (then '[' is an ordinary character) */
static int glob_set(const char *p, char c, const char **next) {
    int i = 1, neg = 0, in = 0;
    if (p[i] == '!' || p[i] == '^') { neg = 1; i++; }
    if (p[i] == ']') { if (c == ']') in = 1; i++; }
    while (p[i] && p[i] != ']') {
        if (p[i + 1] == '-' && p[i + 2] && p[i + 2] != ']') {
            if (c >= p[i] && c <= p[i + 2]) in = 1;
            i += 3;
        } else {
            if (c == p[i]) in = 1;
            i++;
        }
    }
    if (p[i] != ']') return -1;
    *next = p + i + 1;
    return neg ? !in : in;
}

/* shell glob over a whole member name: * and ? cross '/' as in GNU
 * tar's default (--wildcards-match-slash); iterative with one
 * backtrack point, so the cost is bounded by len(p) * len(s) */
int sht_glob(const char *p, const char *s) {
    const char *star = 0, *resume = 0, *next;
    int r;
    while (*s) {
        if (*p == '*') { while (*p == '*') p++; if (!*p) return 1; star = p; resume = s; continue; }
        if (*p == '?') { p++; s++; continue; }
        if (*p == '[' && (r = glob_set(p, *s, &next)) >= 0) {
            if (r) { p = next; s++; continue; }
        } else if (*p == '\\' && p[1]) {
            if (p[1] == *s) { p += 2; s++; continue; }
        } else if (*p && *p == *s) { p++; s++; continue; }
        if (!star) return 0;
        p = star;
        s = ++resume;
    }
    while (*p == '*') p++;
    return *p == 0;
}

static int has_glob(const char *p) {
    for (; *p; p++) if (*p == '*' || *p == '?' || *p == '[') return 1;
    return 0;
}

/* the name without a trailing '/' (directory entries end with one) */
static void strip_slash(const char *name, char *out, int max) {
    int k = 0;
    while (name[k] && k < max - 1) { out[k] = name[k]; k++; }
    out[k] = 0;
    while (k > 1 && out[k - 1] == '/') out[--k] = 0;
}

/* --exclude: the whole name, its last component or any leading
 * directory of it matches the pattern */
int sht_excluded(const char *name) {
    char n[TE_NAME_MAX], pre[TE_NAME_MAX];
    const char *base;
    int i, k;
    if (!g_nexcl) return 0;
    strip_slash(name, n, (int)sizeof(n));
    base = n;
    for (k = 0; n[k]; k++) if (n[k] == '/' && n[k + 1]) base = n + k + 1;
    for (i = 0; i < g_nexcl; i++) {
        if (sht_glob(g_excl[i], n) || sht_glob(g_excl[i], base)) return 1;
        for (k = 0; n[k]; k++) {
            if (n[k] != '/') continue;
            for (int j = 0; j < k; j++) pre[j] = n[j];
            pre[k] = 0;
            if (sht_glob(g_excl[i], pre)) return 1;
        }
    }
    return 0;
}

/* -t / -x with names: is the member selected (and which name chose it) */
static int selected(const char *name) {
    char n[TE_NAME_MAX], w[TE_NAME_MAX];
    int i, k, hit = 0;
    if (sht_excluded(name)) return 0;
    if (!g_nsel) return 1;
    strip_slash(name, n, (int)sizeof(n));
    for (i = 0; i < g_nsel; i++) {
        strip_slash(g_sel[i], w, (int)sizeof(w));
        for (k = 0; w[k] && w[k] == n[k]; k++) {}
        if ((!w[k] && (!n[k] || n[k] == '/')) || (has_glob(w) && sht_glob(w, n))) { g_hit[i] = 1; hit = 1; }
    }
    return hit;
}

/* a name given on the command line that matched no member is an error
 * (GNU: "Not found in archive"); 0 when every name was used */
static int report_unused(shz_out_fn err) {
    int i, bad = 0;
    for (i = 0; i < g_nsel; i++)
        if (!g_hit[i]) { t_fail(err, g_sel[i], "introuvable dans l'archive"); bad = 1; }
    return bad;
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
    if (depth > 1 && sht_excluded(name)) return 0;   /* --exclude (the named roots stay) */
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

/* Lot 154: names as long as ustar (155 + 1 + 100) and pax records allow,
 * so a listing shows them whole; extraction refuses what the VFS cannot
 * hold (FSOPS_PATH_MAX) instead of cutting it */
typedef struct {
    char name[TE_NAME_MAX];
    char link[TE_NAME_MAX];      /* Lot 154: the target of a link (types '1' and '2') */
    char uname[33], gname[33];
    char type;
    long size;
    long mtime;                  /* seconds since 1970, from the header or a pax record */
    unsigned mode;
    long uid, gid;
    int data;     /* offset of the data in g_tar */
} te_t;

static int all_zero(const uint8_t *p) {
    int i;
    for (i = 0; i < 512; i++) if (p[i]) return 0;
    return 1;
}

/* Lot 154: a numeric field: octal, or GNU base-256 (the first byte has
 * its high bit set: a big-endian binary number in the rest). -1 when
 * malformed or over 2^31. */
long sht_num(const uint8_t *f, int n) {
    long v = 0;
    int i;
    if (n <= 0) return -1;
    if (!(f[0] & 0x80)) return sht_octal(f, n);
    if (f[0] & 0x40) return -1;                  /* negative */
    if ((f[0] & 0x3f) != 0) return -1;
    for (i = 1; i < n; i++) {
        if (v > 0x007fffffL) return -1;
        v = (v << 8) | f[i];
    }
    return v;
}

/* pax extended header records (POSIX.1-2001): "LEN key=value\n". The
 * keys the guest uses: path, linkpath, size, mtime, uid, gid, uname,
 * gname. A global header ('g') sets defaults for every later entry, a
 * local one ('x') for the next entry only. */
typedef struct {
    char path[TE_NAME_MAX], link[TE_NAME_MAX], uname[33], gname[33];
    long size, mtime, uid, gid;
    unsigned has;                /* PX_* bits */
} pax_t;
#define PX_PATH 1u
#define PX_LINK 2u
#define PX_SIZE 4u
#define PX_MTIME 8u
#define PX_UID 16u
#define PX_GID 32u
#define PX_UNAME 64u
#define PX_GNAME 128u

static int key_is(const uint8_t *k, int n, const char *want) {
    int i;
    for (i = 0; i < n && want[i]; i++) if (k[i] != (uint8_t)want[i]) return 0;
    return i == n && want[i] == 0;
}

static void copy_val(char *dst, int cap, const uint8_t *v, int n) {
    int i;
    for (i = 0; i < n && i < cap - 1; i++) dst[i] = (char)v[i];
    dst[i] = 0;
}

/* a decimal value; a fraction (mtime=1700000000.25) is cut; -1 when bad */
static long dec_val(const uint8_t *v, int n) {
    long r = 0;
    int i, digits = 0;
    for (i = 0; i < n && v[i] != '.'; i++) {
        if (v[i] < '0' || v[i] > '9' || r > 0x0ccccccbL) return -1;
        r = r * 10 + (v[i] - '0');
        digits++;
    }
    return digits ? r : -1;
}

/* parses the records of d[0..n) into px; 0 ok, -1 malformed */
static int pax_parse(const uint8_t *d, long n, pax_t *px) {
    long pos = 0;
    while (pos < n) {
        long len = 0, i = pos, ks, ke, ve;
        while (i < n && d[i] >= '0' && d[i] <= '9') {
            if (len > 100000) return -1;
            len = len * 10 + (d[i] - '0');
            i++;
        }
        if (i >= n || d[i] != ' ' || len <= 0 || pos + len > n || d[pos + len - 1] != '\n') {
            if (d[pos] == 0) return 0;               /* NUL padding after the records */
            return -1;
        }
        ks = i + 1;
        for (ke = ks; ke < pos + len - 1 && d[ke] != '='; ke++) {}
        if (ke >= pos + len - 1) return -1;
        ve = pos + len - 1;
        {
            const uint8_t *k = d + ks, *v = d + ke + 1;
            int kn = (int)(ke - ks), vn = (int)(ve - ke - 1);
            long x;
            if (key_is(k, kn, "path")) { copy_val(px->path, (int)sizeof(px->path), v, vn); px->has |= PX_PATH; }
            else if (key_is(k, kn, "linkpath")) { copy_val(px->link, (int)sizeof(px->link), v, vn); px->has |= PX_LINK; }
            else if (key_is(k, kn, "uname")) { copy_val(px->uname, (int)sizeof(px->uname), v, vn); px->has |= PX_UNAME; }
            else if (key_is(k, kn, "gname")) { copy_val(px->gname, (int)sizeof(px->gname), v, vn); px->has |= PX_GNAME; }
            else if (key_is(k, kn, "size")) { if ((x = dec_val(v, vn)) < 0) return -1; px->size = x; px->has |= PX_SIZE; }
            else if (key_is(k, kn, "mtime")) { if ((x = dec_val(v, vn)) < 0) return -1; px->mtime = x; px->has |= PX_MTIME; }
            else if (key_is(k, kn, "uid")) { if ((x = dec_val(v, vn)) < 0) return -1; px->uid = x; px->has |= PX_UID; }
            else if (key_is(k, kn, "gid")) { if ((x = dec_val(v, vn)) < 0) return -1; px->gid = x; px->has |= PX_GID; }
        }
        pos += len;
    }
    return 0;
}

static void pax_apply(const pax_t *px, te_t *e) {
    if (px->has & PX_PATH) copy_val(e->name, (int)sizeof(e->name), (const uint8_t *)px->path, t_len(px->path));
    if (px->has & PX_LINK) copy_val(e->link, (int)sizeof(e->link), (const uint8_t *)px->link, t_len(px->link));
    if (px->has & PX_UNAME) copy_val(e->uname, (int)sizeof(e->uname), (const uint8_t *)px->uname, t_len(px->uname));
    if (px->has & PX_GNAME) copy_val(e->gname, (int)sizeof(e->gname), (const uint8_t *)px->gname, t_len(px->gname));
    if (px->has & PX_MTIME) e->mtime = px->mtime;
    if (px->has & PX_UID) e->uid = px->uid;
    if (px->has & PX_GID) e->gid = px->gid;
}

/* the walk state: pax records and GNU long names wait for the entry
 * they describe */
typedef struct {
    pax_t local, global;
    char longname[TE_NAME_MAX], longlink[TE_NAME_MAX];
    int has_long, has_longlink;
} tw_meta_t;
static tw_meta_t g_meta;

static void meta_reset(void) {
    uint8_t *p = (uint8_t *)&g_meta;
    int i;
    for (i = 0; i < (int)sizeof(g_meta); i++) p[i] = 0;
}

/* the next entry at *pos: 1 found, 0 end of archive, -1 error (reported).
 * Call meta_reset() before the first entry of a walk. */
static int next_entry(int len, int *pos, te_t *e, const char *arch, shz_out_fn err) {
    for (;;) {
        const uint8_t *h;
        unsigned want;
        long sum, size;
        int k = 0, i;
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
        size = sht_num(h + 124, 12);
        if (g_meta.local.has & PX_SIZE) size = g_meta.local.size;
        else if (g_meta.global.has & PX_SIZE) size = g_meta.global.size;
        if (size < 0 || size > SHT_TAR_MAX) { t_fail(err, arch, "taille d'entree invalide"); return -1; }
        e->type = (char)(h[156] ? h[156] : '0');
        if (h[345] && h[257] == 'u' && h[258] == 's' && h[259] == 't' && h[260] == 'a' && h[261] == 'r') {
            for (i = 0; i < 155 && h[345 + i] && k < TE_NAME_MAX - 2; i++) e->name[k++] = (char)h[345 + i];
            e->name[k++] = '/';
        }
        for (i = 0; i < 100 && h[i] && k < TE_NAME_MAX - 1; i++) e->name[k++] = (char)h[i];
        e->name[k] = 0;
        for (i = 0; i < 100 && h[157 + i] && i < TE_NAME_MAX - 1; i++) e->link[i] = (char)h[157 + i];
        e->link[i] = 0;
        copy_val(e->uname, (int)sizeof(e->uname), h + 265, 32);
        copy_val(e->gname, (int)sizeof(e->gname), h + 297, 32);
        e->mode = (unsigned)(sht_num(h + 100, 8) & 07777);
        e->uid = sht_num(h + 108, 8);
        e->gid = sht_num(h + 116, 8);
        e->mtime = sht_num(h + 136, 12);
        if (e->mtime < 0) e->mtime = 0;
        e->size = size;
        e->data = *pos + 512;
        if ((long)e->data + size > len) { t_fail(err, arch, "archive tronquee"); return -1; }
        *pos = e->data + (int)((size + 511) & ~511L);
        if (e->type == 'x' || e->type == 'g') {
            pax_t *px = e->type == 'x' ? &g_meta.local : &g_meta.global;
            if (e->type == 'x') { uint8_t *p = (uint8_t *)px; int j; for (j = 0; j < (int)sizeof(*px); j++) p[j] = 0; }
            if (pax_parse(g_tar + e->data, size, px) != 0) { t_fail(err, arch, "en-tete pax invalide"); return -1; }
            continue;
        }
        if (e->type == 'L' || e->type == 'K') {      /* GNU long name / long link name */
            char *dst = e->type == 'L' ? g_meta.longname : g_meta.longlink;
            copy_val(dst, TE_NAME_MAX, g_tar + e->data, (int)size);
            if (e->type == 'L') g_meta.has_long = 1;
            else g_meta.has_longlink = 1;
            continue;
        }
        pax_apply(&g_meta.global, e);
        pax_apply(&g_meta.local, e);
        if (g_meta.has_long) copy_val(e->name, (int)sizeof(e->name), (const uint8_t *)g_meta.longname, t_len(g_meta.longname));
        if (g_meta.has_longlink) copy_val(e->link, (int)sizeof(e->link), (const uint8_t *)g_meta.longlink, t_len(g_meta.longlink));
        { uint8_t *p = (uint8_t *)&g_meta.local; int j; for (j = 0; j < (int)sizeof(g_meta.local); j++) p[j] = 0; }
        g_meta.has_long = g_meta.has_longlink = 0;
        k = t_len(e->name);
        if (e->type == '5' || (k > 0 && e->name[k - 1] == '/')) {
            e->type = '5';
            while (k > 0 && e->name[k - 1] == '/') e->name[--k] = 0;
        }
        if (e->type == '1' || e->type == '2') e->size = 0;   /* a link has no data of its own */
        return 1;
    }
}

/* Lot 154: one line of tar -tvf, as GNU tar prints it:
 * "-rw-r--r-- root/root        12 2026-12-06 09:30 z153/dd/b.txt" */
static void long_line(tl_t *l, const te_t *e) {
    char m[11], when[17];
    int i, w;
    sham_mode_str(e->type == '7' ? '0' : e->type, e->mode, m);
    sham_fmt_time(e->mtime, when);
    t_init(l, m);
    t_str(l, " ");
    if (e->uname[0]) t_str(l, e->uname); else t_int(l, e->uid < 0 ? 0 : e->uid);
    t_str(l, "/");
    if (e->gname[0]) t_str(l, e->gname); else t_int(l, e->gid < 0 ? 0 : e->gid);
    {
        long v = e->size;
        w = 1;
        while (v >= 10) { v /= 10; w++; }
    }
    t_str(l, " ");
    for (i = w; i < 9; i++) t_str(l, " ");
    t_int(l, e->size);
    t_str(l, " ");
    t_str(l, when);
    t_str(l, " ");
    t_str(l, e->name);
    if (e->type == '5') t_str(l, "/");
    if (e->type == '2') { t_str(l, " -> "); t_str(l, e->link); }
    if (e->type == '1') { t_str(l, " link to "); t_str(l, e->link); }
    t_str(l, "\n");
}

static int do_list(const fsops_io_t *io, const char *cwd, const char *arch, int verbose, shz_out_fn out,
                   shz_out_fn err) {
    int gz, len = load(io, cwd, arch, &gz, err), pos = 0, r, n = 0;
    te_t e;
    tl_t l;
    if (len < 0) return 1;
    meta_reset();
    while ((r = next_entry(len, &pos, &e, arch, err)) == 1) {
        if (!selected(e.name)) continue;
        if (verbose) long_line(&l, &e);
        else {
            t_init(&l, e.name);
            if (e.type == '5') t_str(&l, "/");
            else if (e.type == '0' || e.type == '7') { t_str(&l, " "); t_int(&l, e.size); }
            else { t_str(&l, " (type "); l.s[l.n++] = e.type; l.s[l.n] = 0; t_str(&l, " ignore)"); }
            t_str(&l, "\n");
        }
        out(l.s);
        n++;
    }
    if (r < 0 || report_unused(err)) return 1;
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

static int str_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static void quiet(const char *s) { (void)s; }

/* Lot 154: the regular member named `name` before position `before`
 * (the target of a hard link, as GNU tar resolves it); 1 found, 0 not.
 * The walk state of the caller is kept. */
static int find_member(int len, int before, const char *name, te_t *out) {
    static tw_meta_t saved;
    static te_t m;
    int pos = 0, found = 0, r;
    saved = g_meta;
    meta_reset();
    while (pos < before && (r = next_entry(len, &pos, &m, "", quiet)) == 1) {
        if ((m.type == '0' || m.type == '7') && str_eq(m.name, name)) { *out = m; found = 1; }
    }
    g_meta = saved;
    return found;
}

/* -O: the bytes of a member to out, in pieces of at most 255 bytes
 * (out takes C strings; a NUL byte ends a piece early, as on a text
 * console) */
static void print_bytes(shz_out_fn out, const uint8_t *d, long n) {
    char piece[256];
    long i = 0;
    int k = 0;
    while (i < n) {
        piece[k++] = d[i] ? (char)d[i] : ' ';
        i++;
        if (k == 255) { piece[k] = 0; out(piece); k = 0; }
    }
    if (k) { piece[k] = 0; out(piece); }
}

static int do_extract(const fsops_io_t *io, const char *cwd, const char *arch, const char *dir, int verbose,
                      int to_out, shz_out_fn out, shz_out_fn err) {
    static te_t target;
    char base[FSOPS_PATH_MAX], path[FSOPS_PATH_MAX];
    int gz, len = load(io, cwd, arch, &gz, err), pos, r, n = 0, skipped = 0, rc, at;
    os_dirent_t st;
    te_t e;
    tl_t l;
    if (len < 0) return 1;
    fsops_resolve(cwd, dir ? dir : ".", base, FSOPS_PATH_MAX);
    if (!io->stat || io->stat(base, &st) != 0 || st.flags != OS_DIRENT_DIR)
        return t_fail(err, dir ? dir : base, "dossier de destination introuvable");
    /* first pass: every name is checked and no file exists yet, so a bad
     * archive writes nothing; a hard link needs its target earlier in
     * the archive (Lot 154) */
    pos = 0;
    meta_reset();
    for (;;) {
        at = pos;
        r = next_entry(len, &pos, &e, arch, err);
        if (r != 1) break;
        if (e.type != '0' && e.type != '7' && e.type != '5' && e.type != '1') continue;
        if (!selected(e.name)) continue;
        if (!sht_safe_name(e.name)) return t_fail(err, e.name, "chemin refuse (absolu ou ..)");
        if (t_len(base) + 1 + t_len(e.name) >= FSOPS_PATH_MAX || !sht_fits_vfs(e.name))
            return t_fail(err, e.name, "nom trop long pour le VFS");
        if (e.size > FSOPS_FILE_MAX) return t_fail(err, e.name, "fichier trop grand (64 Kio max)");
        if (e.type == '1') {
            if (!sht_safe_name(e.link)) return t_fail(err, e.name, "lien refuse (cible absolue ou ..)");
            if (!find_member(len, at, e.link, &target)) return t_fail(err, e.name, "lien sans cible dans l'archive");
        }
        if (to_out) continue;   /* -O writes nothing to the VFS */
        fsops_join(path, FSOPS_PATH_MAX, base, e.name);
        if (e.type != '5' && io->stat && io->stat(path, &st) == 0) return t_fail(err, e.name, "existe deja");
    }
    if (r < 0 || report_unused(err)) return 1;
    pos = 0;
    meta_reset();
    for (;;) {
        const uint8_t *data;
        long size;
        at = pos;
        r = next_entry(len, &pos, &e, arch, err);
        if (r != 1) break;
        if (!selected(e.name)) continue;
        if (e.type != '0' && e.type != '7' && e.type != '5' && e.type != '1') {
            skipped++;
            if (verbose && e.type == '2') {
                /* the VFS has no symbolic links */
                t_init(&l, "s ");
                t_str(&l, e.name);
                t_str(&l, " -> ");
                t_str(&l, e.link);
                t_str(&l, " (lien symbolique ignore)\n");
                out(l.s);
            }
            continue;
        }
        data = g_tar + e.data;
        size = e.size;
        if (e.type == '1') {
            /* a hard link: the VFS has no links, the target's bytes are copied */
            if (!find_member(len, at, e.link, &target)) return t_fail(err, e.name, "lien sans cible dans l'archive");
            data = g_tar + target.data;
            size = target.size;
        }
        if (to_out) {
            if (e.type != '5') print_bytes(out, data, size);
            n++;
            continue;
        }
        if (make_dirs(io, base, e.name, e.type == '5', err)) return 1;
        if (e.type != '5') {
            fsops_join(path, FSOPS_PATH_MAX, base, e.name);
            rc = fsops_write(io, path, (const char *)data, (int)size);
            if (rc != 0) return t_fail(err, e.name, fsops_strerror(rc));
        }
        if (verbose) {
            t_init(&l, "x ");
            t_str(&l, e.name);
            if (e.type == '5') t_str(&l, "/");
            if (e.type == '1') { t_str(&l, " (copie de "); t_str(&l, e.link); t_str(&l, ")"); }
            t_str(&l, "\n");
            out(l.s);
        }
        n++;
    }
    if (r < 0) return 1;
    if (to_out) return 0;   /* only the bytes, as GNU tar -O */
    t_init(&l, "tar ok ");
    t_int(&l, n);
    t_str(&l, n > 1 ? " entrees extraites dans " : " entree extraite dans ");
    t_str(&l, base);
    if (skipped) { t_str(&l, " ("); t_int(&l, skipped); t_str(&l, " ignorees)"); }
    t_str(&l, "\n");
    out(l.s);
    return 0;
}

/* ---- Lot 154: append (-r) and compare (-d) ---- */

/* the offset of the end-of-archive blocks: every header is skipped with
 * its data (pax and GNU long-name records too); -1 when a header runs
 * past the end. *count gets the members (record headers not counted). */
static int tar_end(int len, int *count) {
    int pos = 0;
    *count = 0;
    while (pos + 512 <= len && !all_zero(g_tar + pos)) {
        const uint8_t *h = g_tar + pos;
        long size = sht_num(h + 124, 12);
        char t = (char)h[156];
        if (size < 0 || size > len) return -1;
        if (t != 'x' && t != 'g' && t != 'L' && t != 'K') (*count)++;
        pos += 512 + (int)((size + 511) & ~511L);
        if (pos > len) return -1;
    }
    return pos;
}

/* tar -rf ARCHIVE PATHS...: the paths are added after the last member.
 * The whole archive is in memory, so a gzip archive is decompressed,
 * extended and compressed again (GNU tar refuses compressed archives;
 * the bounds are those of -c). */
static int do_append(const fsops_io_t *io, const char *cwd, const char *arch, const char *const *paths, int np,
                     int verbose, shz_out_fn out, shz_out_fn err) {
    char apath[FSOPS_PATH_MAX], path[FSOPS_PATH_MAX], name[FSOPS_PATH_MAX];
    tw_t w;
    int i, size, rc, gz, len, end, had;
    const uint8_t *data;
    tl_t l;
    fsops_resolve(cwd, arch, apath, FSOPS_PATH_MAX);
    len = load(io, cwd, arch, &gz, err);
    if (len < 0) return 1;
    end = tar_end(len, &had);
    if (end < 0) return t_fail(err, arch, "archive tronquee");
    if (end == 0 && len > 0 && !all_zero(g_tar)) return t_fail(err, arch, "pas une archive tar");
    w.io = io; w.len = end; w.entries = had; w.verbose = verbose; w.out = out; w.err = err;
    for (i = 0; i < np; i++) {
        fsops_resolve(cwd, paths[i], path, FSOPS_PATH_MAX);
        if (path[0] == '/' && path[1] == 0) return t_fail(err, paths[i], "la racine ne s'archive pas");
        if (path[0] && !t_ends(path, "/") && t_len(path) == t_len(apath)) {
            int same = 1, k;
            for (k = 0; path[k]; k++) if (path[k] != apath[k]) { same = 0; break; }
            if (same) return t_fail(err, paths[i], "l'archive ne s'ajoute pas a elle-meme");
        }
        entry_name(cwd, path, name, FSOPS_PATH_MAX);
        if (!name[0] || !sht_safe_name(name)) return t_fail(err, paths[i], "chemin refuse");
        if (add_path(&w, path, name, 1)) return 1;
    }
    t_zero(g_tar + w.len, 1024);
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
    t_str(&l, " +");
    t_int(&l, w.entries - had);
    t_str(&l, w.entries - had > 1 ? " entrees, " : " entree, ");
    t_int(&l, w.entries);
    t_str(&l, " au total ");
    t_int(&l, size);
    t_str(&l, " octets\n");
    out(l.s);
    return 0;
}

/* tar -df ARCHIVE [-C DIR] [NAMES...]: every selected member against the
 * file of the same name (GNU --compare). A difference is one line; the
 * command fails when there is one. */
static int do_compare(const fsops_io_t *io, const char *cwd, const char *arch, const char *dir, int verbose,
                      shz_out_fn out, shz_out_fn err) {
    char base[FSOPS_PATH_MAX], path[FSOPS_PATH_MAX];
    int gz, len = load(io, cwd, arch, &gz, err), pos = 0, r, same = 0, diff = 0, n, k;
    os_dirent_t st;
    te_t e;
    tl_t l;
    if (len < 0) return 1;
    fsops_resolve(cwd, dir ? dir : ".", base, FSOPS_PATH_MAX);
    meta_reset();
    while ((r = next_entry(len, &pos, &e, arch, err)) == 1) {
        const char *why = 0;
        if (!selected(e.name)) continue;
        if (e.type != '0' && e.type != '7' && e.type != '5') continue;
        if (t_len(base) + 1 + t_len(e.name) >= FSOPS_PATH_MAX) why = "nom trop long pour le VFS";
        else {
            fsops_join(path, FSOPS_PATH_MAX, base, e.name);
            if (!io->stat || io->stat(path, &st) != 0) why = "absent du disque";
            else if (e.type == '5') { if (st.flags != OS_DIRENT_DIR) why = "n'est pas un dossier sur le disque"; }
            else if (st.flags == OS_DIRENT_DIR) why = "est un dossier sur le disque";
            else if ((long)st.size != e.size) why = "taille differente";
            else {
                n = fsops_read(io, path, (char *)g_file, FSOPS_FILE_MAX);
                if (n < 0) why = fsops_strerror(n);
                else if ((long)n != e.size) why = "taille differente";
                else {
                    for (k = 0; k < n; k++) if (g_file[k] != g_tar[e.data + k]) break;
                    if (k < n) why = "contenu different";
                }
            }
        }
        if (why) {
            t_init(&l, e.name);
            t_str(&l, ": ");
            t_str(&l, why);
            t_str(&l, "\n");
            out(l.s);
            diff++;
        } else {
            same++;
            if (verbose) { t_init(&l, "= "); t_str(&l, e.name); t_str(&l, "\n"); out(l.s); }
        }
    }
    if (r < 0 || report_unused(err)) return 1;
    if (diff) {
        t_init(&l, "tar: ");
        t_int(&l, diff);
        t_str(&l, diff > 1 ? " differences, " : " difference, ");
        t_int(&l, same);
        t_str(&l, same > 1 ? " identiques" : " identique");
        err(l.s);
        return 1;
    }
    t_init(&l, "tar ok ");
    t_int(&l, same);
    t_str(&l, same > 1 ? " entrees identiques" : " entree identique");
    t_str(&l, " dans ");
    t_str(&l, base);
    t_str(&l, "\n");
    out(l.s);
    return 0;
}

/* tar --delete -f ARCHIVE NAMES...: the selected members are removed
 * with the pax / GNU records that precede them; the other bytes are
 * moved down in place (a member is only ever copied to a lower
 * offset), then the archive is compressed again when it was. A name
 * that matches nothing is an error and nothing is written; an archive
 * left empty is refused. */
static int do_delete(const fsops_io_t *io, const char *cwd, const char *arch, int verbose,
                     shz_out_fn out, shz_out_fn err) {
    char apath[FSOPS_PATH_MAX];
    int gz, len = load(io, cwd, arch, &gz, err), pos = 0, start, r, w = 0, kept = 0, gone = 0, size, rc, k;
    const uint8_t *data;
    te_t e;
    tl_t l;
    if (len < 0) return 1;
    fsops_resolve(cwd, arch, apath, FSOPS_PATH_MAX);
    meta_reset();
    for (;;) {
        start = pos;
        r = next_entry(len, &pos, &e, arch, err);
        if (r != 1) break;
        if (selected(e.name)) {
            gone++;
            if (verbose) { t_init(&l, "d "); t_str(&l, e.name); if (e.type == '5') t_str(&l, "/"); t_str(&l, "\n"); out(l.s); }
            continue;
        }
        for (k = 0; k < pos - start; k++) g_tar[w + k] = g_tar[start + k];
        w += pos - start;
        kept++;
    }
    if (r < 0 || report_unused(err)) return 1;
    if (!kept) return t_fail(err, arch, "l'archive serait vide (supprimer le fichier)");
    t_zero(g_tar + w, 1024);
    w += 1024;
    data = g_tar;
    size = w;
    if (gz) {
        size = shz_gzip_member(g_tar, w, 0, g_gz, (int)sizeof(g_gz));
        if (size < 0) return t_fail(err, arch, "archive compressee trop grande (64 Kio max)");
        data = g_gz;
    }
    if (size > FSOPS_FILE_MAX) return t_fail(err, arch, "archive trop grande (64 Kio max)");
    rc = fsops_write(io, apath, (const char *)data, size);
    if (rc != 0) return t_fail(err, arch, fsops_strerror(rc));
    t_init(&l, "tar ok ");
    t_str(&l, fsops_basename(apath));
    t_str(&l, " -");
    t_int(&l, gone);
    t_str(&l, gone > 1 ? " entrees, " : " entree, ");
    t_int(&l, kept);
    t_str(&l, kept > 1 ? " restantes " : " restante ");
    t_int(&l, size);
    t_str(&l, " octets\n");
    out(l.s);
    return 0;
}

int sht_run(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shz_out_fn out, shz_out_fn err) {
    static const char *const usage = "usage tar -c[z]f|-tf|-xf <archive> [chemins...] [-C dossier] [-v]";
    static const char *paths[SHT_MAX_ENTRIES];
    const char *arch = 0, *dir = 0;
    int i, j, mode = 0, gz = 0, verbose = 0, np = 0, want_f = 0, want_c = 0, want_x = 0, to_out = 0;
    if (!io) return 1;
    g_nexcl = 0;
    g_nsel = 0;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (want_f) { arch = a; want_f = 0; continue; }
        if (want_c) { dir = a; want_c = 0; continue; }
        if (want_x) {
            if (g_nexcl >= SHT_MAX_PATTERNS) return t_fail(err, 0, "trop de motifs --exclude (16 max)");
            g_excl[g_nexcl++] = a;
            want_x = 0;
            continue;
        }
        if (a[0] == '-' && a[1] == '-') {
            /* GNU long forms: --directory[=]DIR, --exclude[=]PATTERN, --to-stdout */
            static const char kw[] = "--directory", kx[] = "--exclude", ko[] = "--to-stdout";
            static const char *const longmode[] = {"--append", "--compare", "--diff", "--list", "--extract", "--create",
                                                   "--delete"};
            static const char modechar[] = {'r', 'd', 'd', 't', 'x', 'c', 'D'};
            int jx, lm, hit = 0;
            for (lm = 0; lm < 7; lm++) {
                const char *m = longmode[lm];
                for (jx = 0; m[jx] && a[jx] == m[jx]; jx++) {}
                if (!m[jx] && !a[jx]) {
                    if (mode && mode != modechar[lm]) return t_fail(err, 0, usage);
                    mode = modechar[lm];
                    hit = 1;
                    break;
                }
            }
            if (hit) continue;
            for (jx = 0; kx[jx] && a[jx] == kx[jx]; jx++) {}
            if (!kx[jx]) {
                if (a[jx] == '=' && a[jx + 1]) {
                    if (g_nexcl >= SHT_MAX_PATTERNS) return t_fail(err, 0, "trop de motifs --exclude (16 max)");
                    g_excl[g_nexcl++] = a + jx + 1;
                } else if (a[jx] == 0) want_x = 1;
                else return t_fail(err, 0, usage);
                continue;
            }
            for (jx = 0; ko[jx] && a[jx] == ko[jx]; jx++) {}
            if (!ko[jx] && !a[jx]) { to_out = 1; continue; }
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
                if (c == 'c' || c == 't' || c == 'x' || c == 'r' || c == 'd') {
                    if (mode && mode != c) return t_fail(err, 0, usage);
                    mode = c;
                } else if (c == 'z') gz = 1;
                else if (c == 'v') verbose = 1;
                else if (c == 'f') want_f = 1;
                else if (c == 'C') want_c = 1;
                else if (c == 'O') to_out = 1;
                else return t_fail(err, 0, usage);
            }
            continue;
        }
        if (np >= SHT_MAX_ENTRIES) return t_fail(err, 0, "trop de chemins");
        paths[np++] = a;
    }
    if (!mode || !arch || want_f || want_c || want_x) return t_fail(err, 0, usage);
    if (mode == 'c' || mode == 'r') {
        if (np == 0 || dir || to_out) return t_fail(err, 0, usage);
        if (mode == 'r') return do_append(io, cwd, arch, paths, np, verbose, out, err);
        return do_create(io, cwd, arch, paths, np, gz, verbose, out, err);
    }
    /* -t / -x: the names after the archive select members */
    for (i = 0; i < np; i++) { g_sel[i] = paths[i]; g_hit[i] = 0; }
    g_nsel = np;
    if (mode == 't') return (dir || to_out) ? t_fail(err, 0, usage) : do_list(io, cwd, arch, verbose, out, err);
    if (mode == 'D') return (!np || dir || to_out) ? t_fail(err, 0, usage) : do_delete(io, cwd, arch, verbose, out, err);
    if (mode == 'd') return to_out ? t_fail(err, 0, usage) : do_compare(io, cwd, arch, dir, verbose, out, err);
    if (to_out && dir) return t_fail(err, 0, usage);
    return do_extract(io, cwd, arch, dir, verbose, to_out, out, err);
}
