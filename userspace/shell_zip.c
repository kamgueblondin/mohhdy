/* shell_zip.c - Lot 153: zip and unzip (see shell_zip.h). */
#include "shell_zip.h"
#include "shell_tar.h"      /* sht_safe_name: the one name check of extraction */
#include "wf_deflate.h"

#define ZIP_DOS_DATE 0x0021u   /* 1980-01-01 */
#define ZIP_DOS_TIME 0u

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

static int add_path(zw_t *w, const char *path, const char *name, int depth) {
    static os_dirent_t levels[SHZIP_DEPTH + 1][SHZIP_MAX_ENTRIES + 1];
    char cpath[FSOPS_PATH_MAX], cname[FSOPS_PATH_MAX + 2];
    os_dirent_t st, *ents;
    int n, i, k;
    if (!w->io->stat || w->io->stat(path, &st) != 0) return z_fail(w->err, "zip", name, "fichier introuvable");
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
} ze_t;

typedef struct { int n, cd, count; } zcat_t;

/* finds the end record and the central directory of g_zip[0..n) */
static int open_zip(int n, zcat_t *z, const char *arch, shz_out_fn err) {
    int p;
    uint32_t cd_size, cd_off;
    if (n < 22) return z_fail(err, "unzip", arch, "pas une archive zip");
    for (p = n - 22; p >= 0 && p >= n - 22 - 65535; p--)
        if (get32(g_zip + p) == 0x06054b50u && p + 22 + (int)get16(g_zip + p + 20) == n) break;
    if (p < 0 || p < n - 22 - 65535) return z_fail(err, "unzip", arch, "pas une archive zip");
    if (get16(g_zip + p + 4) != 0 || get16(g_zip + p + 6) != 0) return z_fail(err, "unzip", arch, "archive multi-volume non geree");
    z->count = (int)get16(g_zip + p + 10);
    cd_size = get32(g_zip + p + 12);
    cd_off = get32(g_zip + p + 16);
    if (z->count == 0xffff || cd_off == 0xffffffffu) return z_fail(err, "unzip", arch, "zip64 non gere");
    if (z->count > SHZIP_MAX_ENTRIES) return z_fail(err, "unzip", arch, "trop d'entrees (64 max)");
    if ((long)cd_off + (long)cd_size > (long)p) return z_fail(err, "unzip", arch, "archive tronquee");
    z->cd = (int)cd_off;
    z->n = n;
    return 0;
}

/* reads entry i (central directory walk at *pos); 0 ok, 1 error reported */
static int read_entry(zcat_t *z, int *pos, ze_t *e, const char *arch, shz_out_fn err) {
    const uint8_t *c = g_zip + *pos, *h;
    unsigned nl, xl, cl, lnl, lxl, k;
    if (*pos + 46 > z->n || get32(c) != 0x02014b50u) return z_fail(err, "unzip", arch, "repertoire central corrompu");
    e->flags = get16(c + 8);
    e->method = get16(c + 10);
    e->crc = get32(c + 16);
    e->csize = get32(c + 20);
    e->usize = get32(c + 24);
    nl = get16(c + 28);
    xl = get16(c + 30);
    cl = get16(c + 32);
    if (*pos + 46 + (int)(nl + xl + cl) > z->n) return z_fail(err, "unzip", arch, "repertoire central corrompu");
    for (k = 0; k < nl && k < FSOPS_PATH_MAX - 1; k++) e->name[k] = (char)c[46 + k];
    e->name[k] = 0;
    if (nl >= FSOPS_PATH_MAX) return z_fail(err, "unzip", e->name, "nom trop long");
    e->dir = nl > 0 && e->name[nl - 1] == '/';
    if (e->csize == 0xffffffffu || e->usize == 0xffffffffu) return z_fail(err, "unzip", e->name, "zip64 non gere");
    {
        uint32_t off = get32(c + 42);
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
    int i, pos, rc, k;
    zl_t l;
    if (load_zip(io, cwd, arch, &z, err)) return 1;
    if (mode == 'l') {
        pos = z.cd;
        for (i = 0; i < z.count; i++) {
            if (read_entry(&z, &pos, &e, arch, err)) return 1;
            z_init(&l, e.name);
            if (e.dir) z_str(&l, "/");
            else { z_str(&l, " "); z_int(&l, (long)e.usize); }
            z_str(&l, "\n");
            out(l.s);
        }
        z_init(&l, "unzip ok ");
        z_int(&l, z.count);
        z_str(&l, z.count > 1 ? " entrees\n" : " entree\n");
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
        if (mode == 'x' && (!sht_safe_name(e.name) || has_backslash(e.name)))
            return z_fail(err, "unzip", e.name, "chemin refuse (absolu ou ..)");
        if (!e.dir && inflate_entry(&e, err, "unzip")) return 1;
        if (mode == 'x') {
            fsops_join(path, FSOPS_PATH_MAX, base, e.name);
            if (io->stat && io->stat(path, &st) == 0) {
                if (!e.dir) return z_fail(err, "unzip", e.name, "existe deja");
                if (st.flags != OS_DIRENT_DIR) return z_fail(err, "unzip", e.name, "existe et n'est pas un dossier");
            }
        }
    }
    if (mode == 't') {
        z_init(&l, "unzip ok ");
        z_str(&l, fsops_basename(arch));
        z_str(&l, " intact (");
        z_int(&l, z.count);
        z_str(&l, z.count > 1 ? " entrees)\n" : " entree)\n");
        out(l.s);
        return 0;
    }
    pos = z.cd;
    for (i = 0; i < z.count; i++) {
        if (read_entry(&z, &pos, &e, arch, err)) return 1;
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
    z_init(&l, "unzip ok ");
    z_int(&l, z.count);
    z_str(&l, z.count > 1 ? " entrees extraites dans " : " entree extraite dans ");
    z_str(&l, base);
    z_str(&l, "\n");
    out(l.s);
    return 0;
}

int shzip_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
              shz_out_fn out, shz_out_fn err) {
    static const char *const usage_zip = "usage zip [-r] [-v] <archive.zip> <chemins...>";
    static const char *const usage_unzip = "usage unzip [-l|-t] [-v] <archive.zip> [-d dossier]";
    const char *paths[SHZIP_MAX_ENTRIES];
    const char *dir = 0;
    int i, j, np = 0, verbose = 0, mode = 'x', want_d = 0;
    if (!io || (prog != SHZIP_ZIP && prog != SHZIP_UNZIP)) return 1;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (want_d) { dir = a; want_d = 0; continue; }
        if (a[0] == '-' && a[1]) {
            for (j = 1; a[j]; j++) {
                char c = a[j];
                if (c == 'v') verbose = 1;
                else if (prog == SHZIP_ZIP && c == 'r') {}
                else if (prog == SHZIP_UNZIP && (c == 'l' || c == 't') && mode == 'x') mode = c;
                else if (prog == SHZIP_UNZIP && c == 'd' && !a[j + 1]) want_d = 1;
                else return z_fail(err, prog ? "unzip" : "zip", 0, prog ? usage_unzip : usage_zip);
            }
            continue;
        }
        if (np >= SHZIP_MAX_ENTRIES) return z_fail(err, prog ? "unzip" : "zip", 0, "trop de chemins");
        paths[np++] = a;
    }
    if (prog == SHZIP_ZIP) {
        if (np < 2) return z_fail(err, "zip", 0, usage_zip);
        return do_zip(io, cwd, paths[0], paths + 1, np - 1, verbose, out, err);
    }
    if (np != 1 || want_d || (dir && mode != 'x')) return z_fail(err, "unzip", 0, usage_unzip);
    return do_unzip(io, cwd, paths[0], dir, mode, verbose, out, err);
}
