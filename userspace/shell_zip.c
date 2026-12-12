/* shell_zip.c - Lot 153: zip and unzip (see shell_zip.h). */
#include "shell_zip.h"
#include "shell_tar.h"      /* sht_safe_name: the one name check of extraction */
#include "wf_deflate.h"
#include "shell_arcmeta.h"

/* Lot 154: the RTC time of the archive (1980-01-01 00:00 without a clock) */
#define ZIP_DOS_DATE sham_dos_date(sham_now())
#define ZIP_DOS_TIME sham_dos_time(sham_now())

static uint8_t g_zip[FSOPS_FILE_MAX + 4096];
static uint8_t g_cd[SHZIP_MAX_ENTRIES * (46 + FSOPS_PATH_MAX)];
static uint8_t g_data[FSOPS_FILE_MAX];
static uint8_t g_pack[FSOPS_FILE_MAX + 1024];

typedef struct { char s[512]; int n; } zl_t;

static int z_len(const char *s) { int n = 0; while (s && s[n]) n++; return n; }

static void z_str(zl_t *l, const char *s) {
    while (s && *s && l->n < (int)sizeof(l->s) - 1) l->s[l->n++] = *s++;
    l->s[l->n] = 0;
}

static void z_int(zl_t *l, long v) {
    char d[24];
    int k = 0;
    unsigned long u = v < 0 ? (unsigned long)(-v) : (unsigned long)v;
    if (v < 0) z_str(l, "-");
    do { d[k++] = (char)('0' + u % 10u); u /= 10u; } while (u && k < 23);
    while (k > 0 && l->n < (int)sizeof(l->s) - 1) l->s[l->n++] = d[--k];
    l->s[l->n] = 0;
}

static void z_init(zl_t *l, const char *s) { l->n = 0; l->s[0] = 0; z_str(l, s); }

static int z_fail(shz_out_fn err, const char *cmd, const char *what, const char *why) {
    zl_t l;
    z_init(&l, cmd);
    z_str(&l, ": ");
    if (what && *what) { z_str(&l, what); z_str(&l, ": "); }
    z_str(&l, why);
    err(l.s);
    return 1;
}

static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v & 0xffffu); put16(p + 2, v >> 16); }
static unsigned get16(const uint8_t *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)get16(p) | ((uint32_t)get16(p + 2) << 16); }

/* ---- zip ---- */

typedef struct {
    const fsops_io_t *io;
    int len, cd_len, entries, verbose;
    shz_out_fn out, err;
} zw_t;

static int add_entry(zw_t *w, const char *name, int dir, const uint8_t *data, int n) {
    int nl = z_len(name), method = 0, csize = n, k;
    uint32_t crc = dir ? 0 : wf_crc32(0, data, n);
    const uint8_t *body = data;
    uint8_t *h, *c;
    zl_t l;
    if (w->entries >= SHZIP_MAX_ENTRIES) return z_fail(w->err, "zip", name, "trop d'entrees (64 max)");
    if (!dir && n > 0) {
        int p = wf_z_compress(WF_Z_RAW, data, n, g_pack, (int)sizeof(g_pack));
        if (p >= 0 && p < n) { method = 8; csize = p; body = g_pack; }
    }
    if (w->len + 30 + nl + csize + 22 > FSOPS_FILE_MAX || w->cd_len + 46 + nl > (int)sizeof(g_cd))
        return z_fail(w->err, "zip", name, "archive trop grande (64 Kio max)");
    h = g_zip + w->len;
    put32(h, 0x04034b50u);
    put16(h + 4, 20);
    put16(h + 6, 0);
    put16(h + 8, (unsigned)method);
    put16(h + 10, ZIP_DOS_TIME);
    put16(h + 12, ZIP_DOS_DATE);
    put32(h + 14, crc);
    put32(h + 18, (uint32_t)csize);
    put32(h + 22, (uint32_t)n);
    put16(h + 26, (unsigned)nl);
    put16(h + 28, 0);
    for (k = 0; k < nl; k++) h[30 + k] = (uint8_t)name[k];
    for (k = 0; k < csize; k++) h[30 + nl + k] = body[k];
    c = g_cd + w->cd_len;
    put32(c, 0x02014b50u);
    put16(c + 4, 0x031e);          /* made by: unix, 3.0 */
    put16(c + 6, 20);
    put16(c + 8, 0);
    put16(c + 10, (unsigned)method);
    put16(c + 12, ZIP_DOS_TIME);
    put16(c + 14, ZIP_DOS_DATE);
    put32(c + 16, crc);
    put32(c + 20, (uint32_t)csize);
    put32(c + 24, (uint32_t)n);
    put16(c + 28, (unsigned)nl);
    put16(c + 30, 0);
    put16(c + 32, 0);
    put16(c + 34, 0);
    put16(c + 36, 0);
    put32(c + 38, dir ? ((0040755u << 16) | 0x10u) : (0100644u << 16));
    put32(c + 42, (uint32_t)w->len);
    for (k = 0; k < nl; k++) c[46 + k] = (uint8_t)name[k];
    w->len += 30 + nl + csize;
    w->cd_len += 46 + nl;
    w->entries++;
    if (w->verbose) {
        z_init(&l, "a ");
        z_str(&l, name);
        if (!dir) {
            if (method == 8) { z_str(&l, " (deflate "); z_int(&l, n ? (long)(n - csize) * 100 / n : 0); z_str(&l, "%)"); }
            else z_str(&l, " (stocke)");
        }
        z_str(&l, "\n");
        w->out(l.s);
    }
    return 0;
}

/* Lot 154: Info-ZIP style member selection. unzip takes member
 * names or wildcards after the archive (a whole-name match with the
 * shell glob of shell_tar.c, a directory entry compared without its
 * trailing '/'), -x PATTERN... excludes members, and zip -x PATTERN...
 * leaves matching paths out of a new archive. A member name that
 * matches nothing is an error ("introuvable dans l'archive"). */
#define SHZIP_MAX_PATTERNS 16
static const char *g_zsel[SHZIP_MAX_PATTERNS];
static int g_nzsel;
static unsigned char g_zhit[SHZIP_MAX_PATTERNS];
static const char *g_zexcl[SHZIP_MAX_PATTERNS];
static int g_nzexcl;

static void z_strip(const char *name, char *out, int max) {
    int k = 0;
    while (name[k] && k < max - 1) { out[k] = name[k]; k++; }
    out[k] = 0;
    while (k > 1 && out[k - 1] == '/') out[--k] = 0;
}

static int z_excluded(const char *name) {
    char n[FSOPS_PATH_MAX + 8];
    int i;
    z_strip(name, n, (int)sizeof(n));
    for (i = 0; i < g_nzexcl; i++) if (sht_glob(g_zexcl[i], n) || sht_glob(g_zexcl[i], name)) return 1;
    return 0;
}

static int z_selected(const char *name) {
    char n[FSOPS_PATH_MAX + 8], w[FSOPS_PATH_MAX + 8];
    int i, hit = 0;
    if (z_excluded(name)) return 0;
    if (!g_nzsel) return 1;
    z_strip(name, n, (int)sizeof(n));
    for (i = 0; i < g_nzsel; i++) {
        z_strip(g_zsel[i], w, (int)sizeof(w));
        if (sht_glob(w, n)) { g_zhit[i] = 1; hit = 1; }
    }
    return hit;
}

static int z_unused(shz_out_fn err) {
    int i, bad = 0;
    for (i = 0; i < g_nzsel; i++)
        if (!g_zhit[i]) { z_fail(err, "unzip", g_zsel[i], "introuvable dans l'archive"); bad = 1; }
    return bad;
}

/* -p: the bytes of a member to out, in C-string pieces (a NUL byte
 * prints as a space, as on a text console) */
static void z_print(shz_out_fn out, const uint8_t *d, long n) {
    char piece[256];
    long i;
    int k = 0;
    for (i = 0; i < n; i++) {
        piece[k++] = d[i] ? (char)d[i] : ' ';
        if (k == 255) { piece[k] = 0; out(piece); k = 0; }
    }
    if (k) { piece[k] = 0; out(piece); }
}

static int add_path(zw_t *w, const char *path, const char *name, int depth) {
    static os_dirent_t levels[SHZIP_DEPTH + 1][SHZIP_MAX_ENTRIES + 1];
    char cpath[FSOPS_PATH_MAX], cname[FSOPS_PATH_MAX + 2];
    os_dirent_t st, *ents;
    int n, i, k;
    if (!w->io->stat || w->io->stat(path, &st) != 0) return z_fail(w->err, "zip", name, "fichier introuvable");
    if (depth > 1 && z_excluded(name)) return 0;   /* zip -x (the named roots stay) */
    if (st.flags != OS_DIRENT_DIR) {
        n = fsops_read(w->io, path, (char *)g_data, FSOPS_FILE_MAX);
        if (n == FSOPS_ERR_TOOBIG) return z_fail(w->err, "zip", name, "fichier trop grand (64 Kio max)");
        if (n < 0) return z_fail(w->err, "zip", name, fsops_strerror(n));
        return add_entry(w, name, 0, g_data, n);
    }
    if (depth > SHZIP_DEPTH) return z_fail(w->err, "zip", name, "trop profond (6 niveaux max)");
    for (k = 0; name[k] && k < FSOPS_PATH_MAX; k++) cname[k] = name[k];
    cname[k++] = '/';
    cname[k] = 0;
    if (add_entry(w, cname, 1, 0, 0)) return 1;
    ents = levels[depth];
    n = fsops_list(w->io, path, ents, SHZIP_MAX_ENTRIES + 1);
    if (n < 0) return z_fail(w->err, "zip", name, fsops_strerror(n));
    if (n > SHZIP_MAX_ENTRIES || w->entries + n > SHZIP_MAX_ENTRIES)
        return z_fail(w->err, "zip", name, "trop d'entrees (64 max)");
    for (i = 0; i < n; i++) {
        fsops_join(cpath, FSOPS_PATH_MAX, path, ents[i].name);
        fsops_join(cname, FSOPS_PATH_MAX, name, ents[i].name);
        if (add_path(w, cpath, cname, depth + 1)) return 1;
    }
    return 0;
}

/* the stored name: relative to cwd when under it, else without the '/' */
static void entry_name(const char *cwd, const char *path, char *out, int max) {
    int c = z_len(cwd), k = 0, i = 0;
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

static int do_zip(const fsops_io_t *io, const char *cwd, const char *arch, const char *const *paths, int np,
                  int verbose, shz_out_fn out, shz_out_fn err) {
    char apath[FSOPS_PATH_MAX], path[FSOPS_PATH_MAX], name[FSOPS_PATH_MAX];
    zw_t w;
    os_dirent_t st;
    uint8_t *e;
    int i, k, rc;
    zl_t l;
    w.io = io; w.len = 0; w.cd_len = 0; w.entries = 0; w.verbose = verbose; w.out = out; w.err = err;
    fsops_resolve(cwd, arch, apath, FSOPS_PATH_MAX);
    if (io->stat && io->stat(apath, &st) == 0) return z_fail(err, "zip", arch, "existe deja");
    for (i = 0; i < np; i++) {
        fsops_resolve(cwd, paths[i], path, FSOPS_PATH_MAX);
        if (path[0] == '/' && path[1] == 0) return z_fail(err, "zip", paths[i], "la racine ne s'archive pas");
        entry_name(cwd, path, name, FSOPS_PATH_MAX);
        if (!name[0] || !sht_safe_name(name)) return z_fail(err, "zip", paths[i], "chemin refuse");
        if (add_path(&w, path, name, 1)) return 1;
    }
    if (w.len + w.cd_len + 22 > FSOPS_FILE_MAX) return z_fail(err, "zip", arch, "archive trop grande (64 Kio max)");
    for (k = 0; k < w.cd_len; k++) g_zip[w.len + k] = g_cd[k];
    e = g_zip + w.len + w.cd_len;
    put32(e, 0x06054b50u);
    put16(e + 4, 0);
    put16(e + 6, 0);
    put16(e + 8, (unsigned)w.entries);
    put16(e + 10, (unsigned)w.entries);
    put32(e + 12, (uint32_t)w.cd_len);
    put32(e + 16, (uint32_t)w.len);
    put16(e + 20, 0);
    k = w.len + w.cd_len + 22;
    rc = fsops_write(io, apath, (const char *)g_zip, k);
    if (rc != 0) return z_fail(err, "zip", arch, fsops_strerror(rc));
    z_init(&l, "zip ok ");
    z_str(&l, fsops_basename(apath));
    z_str(&l, " ");
    z_int(&l, w.entries);
    z_str(&l, w.entries > 1 ? " entrees " : " entree ");
    z_int(&l, k);
    z_str(&l, " octets\n");
    out(l.s);
    return 0;
}

/* ---- unzip ---- */

typedef struct {
    char name[FSOPS_PATH_MAX];
    unsigned method, flags;
    uint32_t crc, csize, usize;
    int data;      /* offset of the member data in g_zip */
    int dir;
    /* Lot 154: metadata */
    unsigned dos_date, dos_time;
    unsigned mode;             /* unix st_mode when made by unix (0 otherwise) */
    int link;                  /* a symbolic link (unix S_IFLNK): its data is the target */
    int zip64;                 /* sizes or offset came from a ZIP64 extra field */
} ze_t;

typedef struct { int n, cd, count, zip64; } zcat_t;

static uint32_t get64lo(const uint8_t *p, int *over) {
    if (get32(p + 4) != 0) *over = 1;          /* past 4 GiB: far over the 64 KiB bound */
    return get32(p);
}

/* Lot 154: the ZIP64 end of central directory (APPNOTE 4.3.14 and
 * 4.3.15): the locator just before the classic end record points to
 * it. 0 none, 1 read into z, -1 error reported. */
static int open_zip64(int n, int p, zcat_t *z, const char *arch, shz_out_fn err) {
    int over = 0;
    uint32_t off, cd_size, cd_off, count;
    const uint8_t *r;
    if (p < 20 || get32(g_zip + p - 20) != 0x07064b50u) return 0;
    if (get32(g_zip + p - 16) != 0 || get32(g_zip + p - 4) > 1) { z_fail(err, "unzip", arch, "archive multi-volume non geree"); return -1; }
    off = get64lo(g_zip + p - 12, &over);
    if (over || (long)off + 56 > (long)(p - 20)) { z_fail(err, "unzip", arch, "zip64: fin de repertoire invalide"); return -1; }
    r = g_zip + off;
    if (get32(r) != 0x06064b50u) { z_fail(err, "unzip", arch, "zip64: fin de repertoire invalide"); return -1; }
    if (get32(r + 16) != 0 || get32(r + 20) != 0) { z_fail(err, "unzip", arch, "archive multi-volume non geree"); return -1; }
    count = get64lo(r + 32, &over);
    cd_size = get64lo(r + 40, &over);
    cd_off = get64lo(r + 48, &over);
    if (over) { z_fail(err, "unzip", arch, "zip64: archive trop grande"); return -1; }
    if (count > SHZIP_MAX_ENTRIES) { z_fail(err, "unzip", arch, "trop d'entrees (64 max)"); return -1; }
    if ((long)cd_off + (long)cd_size > (long)off) { z_fail(err, "unzip", arch, "archive tronquee"); return -1; }
    z->count = (int)count;
    z->cd = (int)cd_off;
    z->n = n;
    z->zip64 = 1;
    return 1;
}

/* finds the end record and the central directory of g_zip[0..n) */
static int open_zip(int n, zcat_t *z, const char *arch, shz_out_fn err) {
    int p;
    uint32_t cd_size, cd_off;
    if (n < 22) return z_fail(err, "unzip", arch, "pas une archive zip");
    for (p = n - 22; p >= 0 && p >= n - 22 - 65535; p--)
        if (get32(g_zip + p) == 0x06054b50u && p + 22 + (int)get16(g_zip + p + 20) == n) break;
    if (p < 0 || p < n - 22 - 65535) return z_fail(err, "unzip", arch, "pas une archive zip");
    z->zip64 = 0;
    {
        int r64 = open_zip64(n, p, z, arch, err);
        if (r64 < 0) return 1;
        if (r64 == 1) return 0;
    }
    if (get16(g_zip + p + 4) != 0 || get16(g_zip + p + 6) != 0) return z_fail(err, "unzip", arch, "archive multi-volume non geree");
    z->count = (int)get16(g_zip + p + 10);
    cd_size = get32(g_zip + p + 12);
    cd_off = get32(g_zip + p + 16);
    if (z->count == 0xffff || cd_off == 0xffffffffu) return z_fail(err, "unzip", arch, "zip64: localisateur absent");
    if (z->count > SHZIP_MAX_ENTRIES) return z_fail(err, "unzip", arch, "trop d'entrees (64 max)");
    if ((long)cd_off + (long)cd_size > (long)p) return z_fail(err, "unzip", arch, "archive tronquee");
    z->cd = (int)cd_off;
    z->n = n;
    return 0;
}

/* Lot 154: the ZIP64 extended information extra field (header 0x0001,
 * APPNOTE 4.5.3): the 8-byte values for the fields set to 0xffffffff,
 * in the order usize, csize, offset. 0 ok, -1 malformed or too big. */
static int zip64_extra(const uint8_t *x, unsigned xl, ze_t *e, uint32_t *off) {
    unsigned p = 0;
    while (p + 4 <= xl) {
        unsigned id = get16(x + p), sz = get16(x + p + 2), q = p + 4;
        int over = 0;
        if (p + 4 + sz > xl) return -1;
        if (id == 0x0001u) {
            if (e->usize == 0xffffffffu) { if (q + 8 > p + 4 + sz) return -1; e->usize = get64lo(x + q, &over); q += 8; }
            if (e->csize == 0xffffffffu) { if (q + 8 > p + 4 + sz) return -1; e->csize = get64lo(x + q, &over); q += 8; }
            if (*off == 0xffffffffu) { if (q + 8 > p + 4 + sz) return -1; *off = get64lo(x + q, &over); q += 8; }
            if (over) return -1;
            e->zip64 = 1;
            return 0;
        }
        p += 4 + sz;
    }
    return 0;
}

/* reads entry i (central directory walk at *pos); 0 ok, 1 error reported */
static int read_entry(zcat_t *z, int *pos, ze_t *e, const char *arch, shz_out_fn err) {
    const uint8_t *c = g_zip + *pos, *h;
    unsigned nl, xl, cl, lnl, lxl, k;
    uint32_t off;
    if (*pos + 46 > z->n || get32(c) != 0x02014b50u) return z_fail(err, "unzip", arch, "repertoire central corrompu");
    e->flags = get16(c + 8);
    e->method = get16(c + 10);
    e->dos_time = get16(c + 12);
    e->dos_date = get16(c + 14);
    e->crc = get32(c + 16);
    e->csize = get32(c + 20);
    e->usize = get32(c + 24);
    nl = get16(c + 28);
    xl = get16(c + 30);
    cl = get16(c + 32);
    e->mode = c[5] == 3 ? (unsigned)(get32(c + 38) >> 16) : 0;    /* made by unix: st_mode in the high half */
    e->zip64 = 0;
    off = get32(c + 42);
    if (*pos + 46 + (int)(nl + xl + cl) > z->n) return z_fail(err, "unzip", arch, "repertoire central corrompu");
    for (k = 0; k < nl && k < FSOPS_PATH_MAX - 1; k++) e->name[k] = (char)c[46 + k];
    e->name[k] = 0;
    if (nl >= FSOPS_PATH_MAX) return z_fail(err, "unzip", e->name, "nom trop long");
    e->dir = (nl > 0 && e->name[nl - 1] == '/') || (e->mode & 0170000u) == 0040000u;
    e->link = (e->mode & 0170000u) == 0120000u;
    if ((e->csize == 0xffffffffu || e->usize == 0xffffffffu || off == 0xffffffffu) &&
        (zip64_extra(c + 46 + nl, xl, e, &off) != 0 || e->csize == 0xffffffffu || e->usize == 0xffffffffu ||
         off == 0xffffffffu))
        return z_fail(err, "unzip", e->name, "zip64: champ etendu invalide ou trop grand");
    {
        if ((long)off + 30 > (long)z->n) return z_fail(err, "unzip", arch, "archive tronquee");
        h = g_zip + off;
        if (get32(h) != 0x04034b50u) return z_fail(err, "unzip", e->name, "en-tete local corrompu");
        lnl = get16(h + 26);
        lxl = get16(h + 28);
        e->data = (int)off + 30 + (int)lnl + (int)lxl;
        if ((long)e->data + (long)e->csize > (long)z->n) return z_fail(err, "unzip", arch, "archive tronquee");
    }
    *pos += 46 + (int)(nl + xl + cl);
    while (e->dir && nl > 0 && e->name[nl - 1] == '/') e->name[--nl] = 0;
    return 0;
}

/* Lot 154: one line of unzip -lv, close to Info-ZIP's columns:
 * " Length Method    Size Cmpr       Date  Time   CRC-32 Mode       Name" */
static void z_pad(zl_t *l, long v, int w) {
    long t = v < 0 ? -v : v;
    int d = 1;
    while (t >= 10) { t /= 10; d++; }
    while (d++ < w) z_str(l, " ");
    z_int(l, v);
}

static void long_line(zl_t *l, const ze_t *e, const char *target) {
    static const char hx[] = "0123456789abcdef";
    char m[11], when[17], crc[9];
    long t = sham_from_dos(e->dos_date, e->dos_time);
    int i;
    unsigned mode = e->mode ? e->mode : (e->dir ? 0040755u : 0100644u);
    sham_mode_str(sham_type_of_mode(mode), mode & 07777u, m);
    if (t < 0) t = 315532800L;
    sham_fmt_time(t, when);
    for (i = 0; i < 8; i++) crc[i] = hx[(e->crc >> (28 - 4 * i)) & 15u];
    crc[8] = 0;
    z_init(l, "");
    z_pad(l, (long)e->usize, 8);
    z_str(l, e->method == 8 ? "  Defl:N" : e->method == 0 ? "  Stored" : "  Other ");
    z_pad(l, (long)e->csize, 8);
    z_pad(l, e->usize ? (long)(e->usize > e->csize ? (e->usize - e->csize) * 100u / e->usize : 0) : 0, 4);
    z_str(l, "% ");
    z_str(l, when);
    z_str(l, " ");
    z_str(l, crc);
    z_str(l, " ");
    z_str(l, m);
    z_str(l, " ");
    z_str(l, e->name);
    if (e->dir) z_str(l, "/");
    if (e->link && target) { z_str(l, " -> "); z_str(l, target); }
    if (e->zip64) z_str(l, " (zip64)");
    z_str(l, "\n");
}

/* decodes member e into g_data; 0 ok, 1 error reported */
static int inflate_entry(const ze_t *e, shz_out_fn err, const char *cmd) {
    int got = 0, rc;
    uint32_t k;
    if (e->flags & 1u) return z_fail(err, cmd, e->name, "membre chiffre non gere");
    if (e->usize > FSOPS_FILE_MAX) return z_fail(err, cmd, e->name, "fichier trop grand (64 Kio max)");
    if (e->method == 0) {
        if (e->csize != e->usize) return z_fail(err, cmd, e->name, "tailles incoherentes");
        for (k = 0; k < e->csize; k++) g_data[k] = g_zip[e->data + (int)k];
        got = (int)e->csize;
    } else if (e->method == 8) {
        rc = wf_z_decompress(WF_Z_RAW, g_zip + e->data, (int)e->csize, g_data, FSOPS_FILE_MAX, &got);
        if (rc != WF_Z_OK) return z_fail(err, cmd, e->name, wf_z_strerror(rc));
    } else {
        zl_t l;
        z_init(&l, "methode ");
        z_int(&l, (long)e->method);
        z_str(&l, " non geree");
        return z_fail(err, cmd, e->name, l.s);
    }
    if ((uint32_t)got != e->usize) return z_fail(err, cmd, e->name, "taille incorrecte");
    if (wf_crc32(0, g_data, got) != e->crc) return z_fail(err, cmd, e->name, "crc incorrect");
    return 0;
}

static int load_zip(const fsops_io_t *io, const char *cwd, const char *arch, zcat_t *z, shz_out_fn err) {
    char apath[FSOPS_PATH_MAX];
    int n;
    fsops_resolve(cwd, arch, apath, FSOPS_PATH_MAX);
    n = fsops_read(io, apath, (char *)g_zip, FSOPS_FILE_MAX);
    if (n == FSOPS_ERR_TOOBIG) return z_fail(err, "unzip", arch, "archive trop grande (64 Kio max)");
    if (n == FSOPS_ERR_ISDIR) return z_fail(err, "unzip", arch, "est un repertoire");
    if (n < 0) return z_fail(err, "unzip", arch, "fichier introuvable");
    return open_zip(n, z, arch, err);
}

static int has_backslash(const char *s) { while (*s) if (*s++ == '\\') return 1; return 0; }

static int do_unzip(const fsops_io_t *io, const char *cwd, const char *arch, const char *dir, int mode,
                    int verbose, shz_out_fn out, shz_out_fn err) {
    char base[FSOPS_PATH_MAX], path[FSOPS_PATH_MAX], sub[FSOPS_PATH_MAX];
    zcat_t z;
    ze_t e;
    os_dirent_t st;
    int i, pos, rc, k, skipped = 0, chosen = 0;
    zl_t l;
    if (load_zip(io, cwd, arch, &z, err)) return 1;
    if (mode == 'l') {
        static char target[FSOPS_PATH_MAX];
        pos = z.cd;
        if (verbose) out("  Length   Method    Size Cmpr  Date       Time  CRC-32   Mode       Name\n");
        int shown = 0;
        for (i = 0; i < z.count; i++) {
            if (read_entry(&z, &pos, &e, arch, err)) return 1;
            if (!z_selected(e.name)) continue;
            shown++;
            target[0] = 0;
            if (e.link) {
                /* Lot 154: the target of a symbolic link is its data */
                if (inflate_entry(&e, err, "unzip")) return 1;
                for (k = 0; k < (int)e.usize && k < FSOPS_PATH_MAX - 1; k++) target[k] = (char)g_data[k];
                target[k] = 0;
            }
            if (verbose) long_line(&l, &e, target);
            else {
                z_init(&l, e.name);
                if (e.dir) z_str(&l, "/");
                else if (e.link) { z_str(&l, " -> "); z_str(&l, target); }
                else { z_str(&l, " "); z_int(&l, (long)e.usize); }
                z_str(&l, "\n");
            }
            out(l.s);
        }
        if (z_unused(err)) return 1;
        z_init(&l, "unzip ok ");
        z_int(&l, shown);
        z_str(&l, shown > 1 ? " entrees\n" : " entree\n");
        out(l.s);
        return 0;
    }
    if (mode == 'x') {
        fsops_resolve(cwd, dir ? dir : ".", base, FSOPS_PATH_MAX);
        if (!io->stat || io->stat(base, &st) != 0 || st.flags != OS_DIRENT_DIR)
            return z_fail(err, "unzip", dir ? dir : base, "dossier de destination introuvable");
    }
    /* first pass: names, methods, CRCs and destinations, nothing written */
    pos = z.cd;
    for (i = 0; i < z.count; i++) {
        if (read_entry(&z, &pos, &e, arch, err)) return 1;
        if (!z_selected(e.name)) continue;
        chosen++;
        if (mode == 'x' && (!sht_safe_name(e.name) || has_backslash(e.name)))
            return z_fail(err, "unzip", e.name, "chemin refuse (absolu ou ..)");
        if (mode == 'x' && !e.link && !sht_name_fits(e.name))
            return z_fail(err, "unzip", e.name, "nom trop long pour le VFS");
        if (mode == 'x' && !sht_fits_vfs(e.name)) return z_fail(err, "unzip", e.name, "nom trop long pour le VFS");
        if (!e.dir && inflate_entry(&e, err, "unzip")) return 1;
        if (mode == 'x' && !e.link) {
            fsops_join(path, FSOPS_PATH_MAX, base, e.name);
            if (io->stat && io->stat(path, &st) == 0) {
                if (!e.dir) return z_fail(err, "unzip", e.name, "existe deja");
                if (st.flags != OS_DIRENT_DIR) return z_fail(err, "unzip", e.name, "existe et n'est pas un dossier");
            }
        }
    }
    if (z_unused(err)) return 1;
    if (mode == 't') {
        z_init(&l, "unzip ok ");
        z_str(&l, fsops_basename(arch));
        z_str(&l, " intact (");
        z_int(&l, chosen);
        z_str(&l, chosen > 1 ? " entrees)\n" : " entree)\n");
        out(l.s);
        return 0;
    }
    pos = z.cd;
    for (i = 0; i < z.count; i++) {
        if (read_entry(&z, &pos, &e, arch, err)) return 1;
        if (!z_selected(e.name)) continue;
        if (mode == 'p') {
            /* -p: file bytes only (directories and links print nothing) */
            if (e.dir || e.link) continue;
            if (inflate_entry(&e, err, "unzip")) return 1;
            z_print(out, g_data, (long)e.usize);
            continue;
        }
        if (e.link) {
            /* Lot 154: the VFS has no symbolic links: listed, not written */
            skipped++;
            if (inflate_entry(&e, err, "unzip")) return 1;
            if (verbose) {
                z_init(&l, "s ");
                z_str(&l, e.name);
                z_str(&l, " -> ");
                for (k = 0; k < (int)e.usize && k < 200; k++) { char c2[2]; c2[0] = (char)g_data[k]; c2[1] = 0; z_str(&l, c2); }
                z_str(&l, " (lien symbolique ignore)\n");
                out(l.s);
            }
            continue;
        }
        /* every parent directory, then the entry */
        for (k = 0; e.name[k]; k++) {
            sub[k] = e.name[k];
            if (e.name[k + 1] == '/' || (e.dir && e.name[k + 1] == 0)) {
                sub[k + 1] = 0;
                fsops_join(path, FSOPS_PATH_MAX, base, sub);
                if (io->stat && io->stat(path, &st) == 0) {
                    if (st.flags != OS_DIRENT_DIR) return z_fail(err, "unzip", sub, "existe et n'est pas un dossier");
                } else if ((rc = fsops_mkdir(io, path)) != 0) return z_fail(err, "unzip", sub, fsops_strerror(rc));
            }
        }
        if (!e.dir) {
            if (inflate_entry(&e, err, "unzip")) return 1;
            fsops_join(path, FSOPS_PATH_MAX, base, e.name);
            rc = fsops_write(io, path, (const char *)g_data, (int)e.usize);
            if (rc != 0) return z_fail(err, "unzip", e.name, fsops_strerror(rc));
        }
        if (verbose) {
            z_init(&l, "x ");
            z_str(&l, e.name);
            if (e.dir) z_str(&l, "/");
            z_str(&l, "\n");
            out(l.s);
        }
    }
    if (mode == 'p') return 0;
    z_init(&l, "unzip ok ");
    z_int(&l, chosen - skipped);
    z_str(&l, chosen - skipped > 1 ? " entrees extraites dans " : " entree extraite dans ");
    z_str(&l, base);
    if (skipped) { z_str(&l, " ("); z_int(&l, skipped); z_str(&l, skipped > 1 ? " ignorees)" : " ignoree)"); }
    z_str(&l, "\n");
    out(l.s);
    return 0;
}

/* ---- Lot 154: zip -d (delete members) ----
 * zip -d ARCHIVE NAMES...: the members whose name matches one of the
 * names or wildcards (whole-name glob, a directory with or without its
 * trailing '/') are removed; the other local records are copied as
 * they are (data descriptors included) and the central directory is
 * rewritten with the new offsets. A name that matches nothing is an
 * error and nothing is written; an archive left empty is refused; a
 * ZIP64 archive is refused (its 8-byte offsets would need rewriting). */
static int do_delete(const fsops_io_t *io, const char *cwd, const char *arch, const char *const *names, int nn,
                     int verbose, shz_out_fn out, shz_out_fn err) {
    char apath[FSOPS_PATH_MAX], nm[FSOPS_PATH_MAX];
    zcat_t z;
    zl_t l;
    int i, k, pos, len = 0, cd_len = 0, kept = 0, gone = 0, rc;
    uint8_t *e;
    if (nn > SHZIP_MAX_PATTERNS) return z_fail(err, "zip", 0, "trop de noms (16 max)");
    for (i = 0; i < nn; i++) { g_zsel[i] = names[i]; g_zhit[i] = 0; }
    g_nzsel = nn;
    if (load_zip(io, cwd, arch, &z, err)) return 1;
    if (z.zip64) return z_fail(err, "zip", arch, "zip64: suppression non geree");
    fsops_resolve(cwd, arch, apath, FSOPS_PATH_MAX);
    pos = z.cd;
    for (i = 0; i < z.count; i++) {
        const uint8_t *c = g_zip + pos, *h;
        unsigned nl, xl, cl, flags, lnl, lxl;
        uint32_t csize, off;
        int rec, ce;
        if (pos + 46 > z.n || get32(c) != 0x02014b50u) return z_fail(err, "zip", arch, "repertoire central corrompu");
        flags = get16(c + 8);
        csize = get32(c + 20);
        nl = get16(c + 28);
        xl = get16(c + 30);
        cl = get16(c + 32);
        off = get32(c + 42);
        ce = 46 + (int)(nl + xl + cl);
        if (pos + ce > z.n || nl >= FSOPS_PATH_MAX) return z_fail(err, "zip", arch, "repertoire central corrompu");
        for (k = 0; k < (int)nl; k++) nm[k] = (char)c[46 + k];
        nm[k] = 0;
        if (z_selected(nm)) {
            gone++;
            if (verbose) { z_init(&l, "d "); z_str(&l, nm); z_str(&l, "\n"); out(l.s); }
            pos += ce;
            continue;
        }
        if ((long)off + 30 > (long)z.n) return z_fail(err, "zip", arch, "archive tronquee");
        h = g_zip + off;
        if (get32(h) != 0x04034b50u) return z_fail(err, "zip", nm, "en-tete local corrompu");
        lnl = get16(h + 26);
        lxl = get16(h + 28);
        rec = 30 + (int)(lnl + lxl) + (int)csize;
        if (flags & 8u) {
            /* a data descriptor follows the data, with or without its signature */
            int d = (int)off + rec;
            rec += (d + 4 <= z.n && get32(g_zip + d) == 0x08074b50u) ? 16 : 12;
        }
        if ((long)off + rec > (long)z.n) return z_fail(err, "zip", arch, "archive tronquee");
        if (len + rec > (int)sizeof(g_pack) || cd_len + ce > (int)sizeof(g_cd))
            return z_fail(err, "zip", arch, "archive trop grande (64 Kio max)");
        for (k = 0; k < rec; k++) g_pack[len + k] = h[k];
        for (k = 0; k < ce; k++) g_cd[cd_len + k] = c[k];
        put32(g_cd + cd_len + 42, (uint32_t)len);
        len += rec;
        cd_len += ce;
        kept++;
        pos += ce;
    }
    if (z_unused(err)) return 1;
    if (kept == 0) return z_fail(err, "zip", arch, "l'archive serait vide (supprimer le fichier)");
    if (len + cd_len + 22 > FSOPS_FILE_MAX) return z_fail(err, "zip", arch, "archive trop grande (64 Kio max)");
    for (k = 0; k < len; k++) g_zip[k] = g_pack[k];
    for (k = 0; k < cd_len; k++) g_zip[len + k] = g_cd[k];
    e = g_zip + len + cd_len;
    put32(e, 0x06054b50u);
    put16(e + 4, 0);
    put16(e + 6, 0);
    put16(e + 8, (unsigned)kept);
    put16(e + 10, (unsigned)kept);
    put32(e + 12, (uint32_t)cd_len);
    put32(e + 16, (uint32_t)len);
    put16(e + 20, 0);
    k = len + cd_len + 22;
    rc = fsops_write(io, apath, (const char *)g_zip, k);
    if (rc != 0) return z_fail(err, "zip", arch, fsops_strerror(rc));
    z_init(&l, "zip ok ");
    z_str(&l, fsops_basename(apath));
    z_str(&l, " -");
    z_int(&l, gone);
    z_str(&l, gone > 1 ? " entrees, " : " entree, ");
    z_int(&l, kept);
    z_str(&l, kept > 1 ? " restantes " : " restante ");
    z_int(&l, k);
    z_str(&l, " octets\n");
    out(l.s);
    return 0;
}

int shzip_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
              shz_out_fn out, shz_out_fn err) {
    static const char *const usage_zip = "usage zip [-r] [-v] <archive.zip> <chemins...>";
    static const char *const usage_unzip = "usage unzip [-l|-t] [-v] <archive.zip> [-d dossier]";
    static const char *paths[SHZIP_MAX_ENTRIES];
    const char *dir = 0;
    const char *cmd = prog ? "unzip" : "zip";
    int i, j, np = 0, verbose = 0, mode = 'x', want_d = 0, in_x = 0, del = 0;
    if (!io || (prog != SHZIP_ZIP && prog != SHZIP_UNZIP)) return 1;
    g_nzsel = 0;
    g_nzexcl = 0;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (want_d) { dir = a; want_d = 0; continue; }
        if (a[0] == '-' && a[1] == 'x' && !a[2]) { in_x = 1; continue; }   /* -x PATTERN... */
        if (a[0] == '-' && a[1]) {
            in_x = 0;
            for (j = 1; a[j]; j++) {
                char c = a[j];
                if (c == 'v') verbose = 1;
                else if (prog == SHZIP_ZIP && c == 'r') {}
                else if (prog == SHZIP_ZIP && c == 'd') del = 1;
                else if (prog == SHZIP_UNZIP && (c == 'l' || c == 't' || c == 'p') && mode == 'x') mode = c;
                else if (prog == SHZIP_UNZIP && c == 'd' && !a[j + 1]) want_d = 1;
                else return z_fail(err, cmd, 0, prog ? usage_unzip : usage_zip);
            }
            continue;
        }
        if (in_x) {
            if (g_nzexcl >= SHZIP_MAX_PATTERNS) return z_fail(err, cmd, 0, "trop de motifs -x (16 max)");
            g_zexcl[g_nzexcl++] = a;
            continue;
        }
        if (np >= SHZIP_MAX_ENTRIES) return z_fail(err, cmd, 0, "trop de chemins");
        paths[np++] = a;
    }
    if (in_x && !g_nzexcl) return z_fail(err, cmd, 0, prog ? usage_unzip : usage_zip);
    if (prog == SHZIP_ZIP) {
        if (np < 2) return z_fail(err, "zip", 0, usage_zip);
        if (del) return g_nzexcl ? z_fail(err, "zip", 0, usage_zip)
                                 : do_delete(io, cwd, paths[0], paths + 1, np - 1, verbose, out, err);
        return do_zip(io, cwd, paths[0], paths + 1, np - 1, verbose, out, err);
    }
    if (np < 1 || want_d || (dir && mode != 'x')) return z_fail(err, "unzip", 0, usage_unzip);
    if (np - 1 > SHZIP_MAX_PATTERNS) return z_fail(err, "unzip", 0, "trop de noms (16 max)");
    for (i = 1; i < np; i++) { g_zsel[i - 1] = paths[i]; g_zhit[i - 1] = 0; }
    g_nzsel = np - 1;
    return do_unzip(io, cwd, paths[0], dir, mode, verbose, out, err);
}
