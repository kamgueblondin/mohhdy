/* shell_gzip.c - Lot 153: gzip, gunzip and zcat (see shell_gzip.h). */
#include "shell_gzip.h"
#include "shell_arcmeta.h"
#include "wf_deflate.h"

static uint8_t g_plain[FSOPS_FILE_MAX];
static uint8_t g_packed[FSOPS_FILE_MAX + 1024];

static int z_len(const char *s) { int n = 0; while (s && s[n]) n++; return n; }

static int z_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

/* a line builder: no printf in the guest */
typedef struct { char s[512]; int n; } line_t;

static void l_str(line_t *l, const char *s) {
    while (s && *s && l->n < (int)sizeof(l->s) - 1) l->s[l->n++] = *s++;
    l->s[l->n] = 0;
}

static void l_int(line_t *l, long v) {
    char d[24];
    int k = 0;
    unsigned long u;
    if (v < 0) { l_str(l, "-"); u = (unsigned long)(-v); } else u = (unsigned long)v;
    do { d[k++] = (char)('0' + u % 10u); u /= 10u; } while (u && k < 23);
    while (k > 0 && l->n < (int)sizeof(l->s) - 1) l->s[l->n++] = d[--k];
    l->s[l->n] = 0;
}

static void l_init(line_t *l, const char *s) { l->n = 0; l->s[0] = 0; l_str(l, s); }

/* the space saved, in percent of the original (gzip -l "ratio") */
static int ratio(int plain, int packed) {
    if (plain <= 0) return 0;
    return (int)(((long)(plain - packed) * 100L) / (long)plain);
}

static int fail(shz_out_fn err, const char *cmd, const char *what, const char *why) {
    line_t l;
    l_init(&l, cmd);
    l_str(&l, ": ");
    if (what && *what) { l_str(&l, what); l_str(&l, ": "); }
    l_str(&l, why);
    err(l.s);
    return 1;
}

int shz_gzip_member(const uint8_t *in, int n, const char *name, uint8_t *out, int cap) {
    int p = 0, k, nl = z_len(name), c;
    uint32_t crc, size = (uint32_t)n;
    static const uint8_t base[10] = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 3};
    if (n < 0 || cap < 18 + nl + 1) return -1;
    for (k = 0; k < 10; k++) out[p++] = base[k];
    {
        /* Lot 154: MTIME from the RTC (0 "no time" without a clock) */
        uint32_t t = (uint32_t)sham_now();
        for (k = 0; k < 4; k++) out[4 + k] = (uint8_t)(t >> (8 * k));
    }
    if (nl) {
        out[3] = 8;   /* FNAME */
        for (k = 0; k < nl; k++) out[p++] = (uint8_t)name[k];
        out[p++] = 0;
    }
    c = wf_z_compress(WF_Z_RAW, in, n, out + p, cap - p - 8);
    if (c < 0) return -1;
    p += c;
    crc = wf_crc32(0, in, n);
    for (k = 0; k < 4; k++) out[p++] = (uint8_t)(crc >> (8 * k));
    for (k = 0; k < 4; k++) out[p++] = (uint8_t)(size >> (8 * k));
    return p;
}

int shz_gzip_name(const uint8_t *g, int n, char *name, int max) {
    int p = 10, k = 0;
    if (max > 0) name[0] = 0;
    if (n < 18 || g[0] != 0x1f || g[1] != 0x8b || g[2] != 8) return -1;
    if (g[3] & 4) {
        if (p + 2 > n) return -1;
        p += 2 + (g[p] | (g[p + 1] << 8));
    }
    if (g[3] & 8) {
        while (p < n && g[p]) {
            if (k < max - 1) name[k++] = (char)g[p];
            p++;
        }
        if (max > 0) name[k] = 0;
    }
    return 0;
}

static int has_gz(const char *path) {
    int n = z_len(path);
    return n > 3 && path[n - 3] == '.' && path[n - 2] == 'g' && path[n - 1] == 'z';
}

static int read_file(const fsops_io_t *io, const char *cmd, const char *arg, const char *path,
                     uint8_t *buf, int max, shz_out_fn err) {
    int n = fsops_read(io, path, (char *)buf, max);
    if (n == FSOPS_ERR_TOOBIG) { fail(err, cmd, arg, "fichier trop grand (64 Kio max)"); return -1; }
    if (n == FSOPS_ERR_ISDIR) { fail(err, cmd, arg, "est un repertoire"); return -1; }
    if (n < 0) { fail(err, cmd, arg, "fichier introuvable"); return -1; }
    return n;
}

static int exists(const fsops_io_t *io, const char *path) {
    os_dirent_t st;
    return io->stat && io->stat(path, &st) == 0;
}

static int do_gzip(const fsops_io_t *io, const char *cwd, const char *arg, int keep, shz_out_fn out, shz_out_fn err) {
    char src[FSOPS_PATH_MAX], dst[FSOPS_PATH_MAX + 4];
    int n, c, rc, k;
    line_t l;
    fsops_resolve(cwd, arg, src, FSOPS_PATH_MAX);
    if (has_gz(src)) return fail(err, "gzip", arg, "a deja le suffixe .gz");
    n = read_file(io, "gzip", arg, src, g_plain, FSOPS_FILE_MAX, err);
    if (n < 0) return 1;
    for (k = 0; src[k]; k++) dst[k] = src[k];
    dst[k++] = '.'; dst[k++] = 'g'; dst[k++] = 'z'; dst[k] = 0;
    if (k >= FSOPS_PATH_MAX) return fail(err, "gzip", arg, "nom trop long");
    if (exists(io, dst)) return fail(err, "gzip", fsops_basename(dst), "existe deja");
    c = shz_gzip_member(g_plain, n, fsops_basename(src), g_packed, (int)sizeof(g_packed));
    if (c < 0) return fail(err, "gzip", arg, "compression impossible");
    if (c > FSOPS_FILE_MAX) return fail(err, "gzip", arg, "fichier compresse trop grand (64 Kio max)");
    rc = fsops_write(io, dst, (const char *)g_packed, c);
    if (rc != 0) return fail(err, "gzip", fsops_basename(dst), fsops_strerror(rc));
    if (!keep) {
        rc = fsops_rm(io, src);
        if (rc != 0) return fail(err, "gzip", arg, fsops_strerror(rc));
    }
    l_init(&l, "gzip ok ");
    l_str(&l, fsops_basename(dst));
    l_str(&l, " ");
    l_int(&l, n);
    l_str(&l, " -> ");
    l_int(&l, c);
    l_str(&l, " octets (");
    l_int(&l, ratio(n, c));
    l_str(&l, "%)\n");
    out(l.s);
    return 0;
}

/* reads and checks a .gz file; *plain the decompressed length */
static int load_gz(const fsops_io_t *io, const char *cmd, const char *arg, const char *path, int *packed, int *plain,
                   shz_out_fn err) {
    int n = read_file(io, cmd, arg, path, g_packed, (int)sizeof(g_packed), err), got = 0, rc;
    if (n < 0) return -1;
    rc = wf_z_decompress(WF_Z_GZIP, g_packed, n, g_plain, FSOPS_FILE_MAX, &got);
    if (rc == WF_Z_FULL) { fail(err, cmd, arg, "fichier decompresse trop grand (64 Kio max)"); return -1; }
    if (rc != WF_Z_OK) {
        fail(err, cmd, arg, n >= 2 && (g_packed[0] != 0x1f || g_packed[1] != 0x8b) ? "pas au format gzip" : wf_z_strerror(rc));
        return -1;
    }
    *packed = n;
    *plain = got;
    return 0;
}

static int do_list(const fsops_io_t *io, const char *cwd, const char *arg, shz_out_fn out, shz_out_fn err) {
    char path[FSOPS_PATH_MAX], name[FSOPS_PATH_MAX];
    int packed, plain;
    line_t l;
    fsops_resolve(cwd, arg, path, FSOPS_PATH_MAX);
    if (load_gz(io, "gzip", arg, path, &packed, &plain, err) < 0) return 1;
    (void)shz_gzip_name(g_packed, packed, name, (int)sizeof(name));
    l_init(&l, "gzip ok compresse ");
    l_int(&l, packed);
    l_str(&l, " original ");
    l_int(&l, plain);
    l_str(&l, " ratio ");
    l_int(&l, ratio(plain, packed));
    l_str(&l, "% nom ");
    l_str(&l, name[0] ? name : "-");
    {
        /* Lot 154: the MTIME of the header (RFC 1952), when it has one */
        long t = (long)((uint32_t)g_packed[4] | ((uint32_t)g_packed[5] << 8) | ((uint32_t)g_packed[6] << 16) |
                        ((uint32_t)g_packed[7] << 24));
        if (t > 0) {
            char when[17];
            sham_fmt_time(t, when);
            l_str(&l, " date ");
            l_str(&l, when);
        }
    }
    l_str(&l, "\n");
    out(l.s);
    return 0;
}

static int do_test(const fsops_io_t *io, const char *cwd, const char *arg, shz_out_fn out, shz_out_fn err) {
    char path[FSOPS_PATH_MAX];
    int packed, plain;
    line_t l;
    fsops_resolve(cwd, arg, path, FSOPS_PATH_MAX);
    if (load_gz(io, "gzip", arg, path, &packed, &plain, err) < 0) return 1;
    l_init(&l, "gzip ok ");
    l_str(&l, fsops_basename(path));
    l_str(&l, " intact (");
    l_int(&l, plain);
    l_str(&l, " octets)\n");
    out(l.s);
    return 0;
}

static int do_gunzip(const fsops_io_t *io, const char *cwd, const char *arg, const char *dest, int keep,
                     shz_out_fn out, shz_out_fn err) {
    char src[FSOPS_PATH_MAX], dst[FSOPS_PATH_MAX];
    int packed, plain, rc, k;
    line_t l;
    fsops_resolve(cwd, arg, src, FSOPS_PATH_MAX);
    if (dest) {
        os_dirent_t st;
        fsops_resolve(cwd, dest, dst, FSOPS_PATH_MAX);
        /* a directory: the name without .gz inside it */
        if (io->stat && io->stat(dst, &st) == 0 && st.flags == OS_DIRENT_DIR) {
            char base[FSOPS_PATH_MAX], dir[FSOPS_PATH_MAX];
            const char *b = fsops_basename(src);
            int bl = z_len(b);
            if (!has_gz(src)) return fail(err, "gunzip", arg, "suffixe .gz inconnu");
            for (k = 0; k < bl - 3 && k < FSOPS_PATH_MAX - 1; k++) base[k] = b[k];
            base[k] = 0;
            for (k = 0; dst[k] && k < FSOPS_PATH_MAX - 1; k++) dir[k] = dst[k];
            dir[k] = 0;
            fsops_join(dst, FSOPS_PATH_MAX, dir, base);
        }
    } else {
        if (!has_gz(src)) return fail(err, "gunzip", arg, "suffixe .gz inconnu");
        for (k = 0; src[k]; k++) dst[k] = src[k];
        dst[k - 3] = 0;
    }
    if (z_eq(src, dst)) return fail(err, "gunzip", arg, "source et destination identiques");
    if (exists(io, dst)) return fail(err, "gunzip", fsops_basename(dst), "existe deja");
    if (load_gz(io, "gunzip", arg, src, &packed, &plain, err) < 0) return 1;
    rc = fsops_write(io, dst, (const char *)g_plain, plain);
    if (rc != 0) return fail(err, "gunzip", fsops_basename(dst), fsops_strerror(rc));
    if (!keep) {
        rc = fsops_rm(io, src);
        if (rc != 0) return fail(err, "gunzip", arg, fsops_strerror(rc));
    }
    l_init(&l, "gunzip ok ");
    l_str(&l, fsops_basename(dst));
    l_str(&l, " ");
    l_int(&l, plain);
    l_str(&l, " octets\n");
    out(l.s);
    return 0;
}

/* the text in pieces; a NUL byte would end a piece early, so it shows as '.' */
static int do_zcat(const fsops_io_t *io, const char *cwd, const char *arg, shz_out_fn out, shz_out_fn err) {
    char path[FSOPS_PATH_MAX], piece[257];
    int packed, plain, i, k = 0;
    fsops_resolve(cwd, arg, path, FSOPS_PATH_MAX);
    if (load_gz(io, "zcat", arg, path, &packed, &plain, err) < 0) return 1;
    for (i = 0; i < plain; i++) {
        piece[k++] = g_plain[i] ? (char)g_plain[i] : '.';
        if (k == 256) { piece[k] = 0; out(piece); k = 0; }
    }
    if (plain > 0 && g_plain[plain - 1] != '\n') piece[k++] = '\n';
    piece[k] = 0;
    if (k) out(piece);
    return 0;
}

/* ---- Lot 154: gzip -r, -d, -c and several files ----
 * gzip -r DIR compresses every file under DIR (6 levels, 64 entries a
 * level, the shell's VFS bounds) that does not end in .gz; gzip -d -r
 * (or gunzip -r) restores every .gz. A file that fails is reported
 * and the walk goes on; the command fails when one did. */
#define SHZ_DEPTH 6
#define SHZ_FILES 16
#define SHZ_LIST 64

typedef struct {
    const fsops_io_t *io;
    int unzip, keep, done, skipped, failed;
    shz_out_fn out, err;
} zr_t;

static int recurse(zr_t *r, const char *dir, int depth) {
    static os_dirent_t levels[SHZ_DEPTH + 1][SHZ_LIST + 1];
    char path[FSOPS_PATH_MAX];
    os_dirent_t *ents;
    int n, i;
    if (depth > SHZ_DEPTH) { fail(r->err, r->unzip ? "gunzip" : "gzip", dir, "trop profond (6 niveaux max)"); r->failed++; return 0; }
    ents = levels[depth];
    n = fsops_list(r->io, dir, ents, SHZ_LIST + 1);
    if (n < 0) { fail(r->err, r->unzip ? "gunzip" : "gzip", dir, fsops_strerror(n)); r->failed++; return 0; }
    if (n > SHZ_LIST) { fail(r->err, r->unzip ? "gunzip" : "gzip", dir, "trop d'entrees (64 max)"); r->failed++; return 0; }
    for (i = 0; i < n; i++) {
        fsops_join(path, FSOPS_PATH_MAX, dir, ents[i].name);
        if (ents[i].flags == OS_DIRENT_DIR) { recurse(r, path, depth + 1); continue; }
        if (r->unzip ? !has_gz(path) : has_gz(path)) { r->skipped++; continue; }
        if ((r->unzip ? do_gunzip(r->io, "/", path, 0, r->keep, r->out, r->err)
                      : do_gzip(r->io, "/", path, r->keep, r->out, r->err)) != 0) r->failed++;
        else r->done++;
    }
    return 0;
}

static int do_recursive(const fsops_io_t *io, const char *cwd, const char *arg, int unzip, int keep,
                        shz_out_fn out, shz_out_fn err) {
    char dir[FSOPS_PATH_MAX];
    os_dirent_t st;
    zr_t r;
    line_t l;
    const char *cmd = unzip ? "gunzip" : "gzip";
    fsops_resolve(cwd, arg, dir, FSOPS_PATH_MAX);
    if (!io->stat || io->stat(dir, &st) != 0) return fail(err, cmd, arg, "fichier introuvable");
    if (st.flags != OS_DIRENT_DIR) {
        /* -r on a file: the file itself, as GNU gzip */
        return unzip ? do_gunzip(io, cwd, arg, 0, keep, out, err) : do_gzip(io, cwd, arg, keep, out, err);
    }
    r.io = io; r.unzip = unzip; r.keep = keep; r.done = 0; r.skipped = 0; r.failed = 0; r.out = out; r.err = err;
    recurse(&r, dir, 0);
    l_init(&l, unzip ? "gunzip " : "gzip ");
    l_str(&l, r.failed ? "fini " : "ok ");
    l_str(&l, dir);
    l_str(&l, ": ");
    l_int(&l, r.done);
    l_str(&l, r.done > 1 ? " fichiers" : " fichier");
    if (r.skipped) { l_str(&l, ", "); l_int(&l, r.skipped); l_str(&l, r.skipped > 1 ? " ignores" : " ignore"); }
    if (r.failed) { l_str(&l, ", "); l_int(&l, r.failed); l_str(&l, r.failed > 1 ? " erreurs" : " erreur"); }
    l_str(&l, "\n");
    out(l.s);
    return r.failed ? 1 : 0;
}

int shz_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
            shz_out_fn out, shz_out_fn err) {
    int i, keep = 0, list = 0, test = 0, nfiles = 0, rec = 0, dec = 0, tostd = 0, bad = 0;
    const char *files[SHZ_FILES];
    static const char *const usage[3] = {
        "usage gzip [-k] [-l] [-t] <fichier>",
        "usage gunzip [-k] <fichier.gz> [destination]",
        "usage zcat <fichier.gz>"
    };
    static const char *const names[3] = {"gzip", "gunzip", "zcat"};
    if (!io || prog < SHZ_GZIP || prog > SHZ_ZCAT) return 1;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (a[0] == '-' && a[1]) {
            int j;
            for (j = 1; a[j]; j++) {
                if (a[j] == 'k' && prog != SHZ_ZCAT) keep = 1;
                else if (a[j] == 'l' && prog == SHZ_GZIP) list = 1;
                else if (a[j] == 't' && prog == SHZ_GZIP) test = 1;
                /* Lot 154: -r (directories), -d (gzip -d is gunzip), -c (to the console) */
                else if (a[j] == 'r' && prog != SHZ_ZCAT) rec = 1;
                else if (a[j] == 'd' && prog == SHZ_GZIP) dec = 1;
                else if (a[j] == 'c' && prog != SHZ_ZCAT) tostd = 1;
                else return fail(err, names[prog], 0, usage[prog]);
            }
            continue;
        }
        if (nfiles >= SHZ_FILES) return fail(err, names[prog], 0, usage[prog]);
        files[nfiles++] = a;
    }
    if (dec) prog = SHZ_GUNZIP;   /* the messages say gunzip, as the work is gunzip's */
    if (nfiles == 0 || (list && test) || ((list || test) && (rec || dec || tostd || nfiles > 1)))
        return fail(err, names[prog], 0, usage[prog]);
    if (tostd) {
        /* -c: the decompressed bytes to the console (zcat); gzip -c alone
         * would print binary data, so it needs -d */
        if (prog != SHZ_GUNZIP || rec || keep) return fail(err, names[prog], 0, usage[prog]);
        for (i = 0; i < nfiles; i++) if (do_zcat(io, cwd, files[i], out, err) != 0) bad = 1;
        return bad;
    }
    if (prog == SHZ_ZCAT) {
        if (nfiles > 1) return fail(err, names[prog], 0, usage[prog]);
        return do_zcat(io, cwd, files[0], out, err);
    }
    if (rec) {
        for (i = 0; i < nfiles; i++) if (do_recursive(io, cwd, files[i], prog == SHZ_GUNZIP, keep, out, err) != 0) bad = 1;
        return bad;
    }
    if (prog == SHZ_GUNZIP) {
        /* the Lot 153 form "gunzip a.gz [destination]"; gzip -d takes several files */
        if (!dec) {
            if (nfiles > 2) return fail(err, names[prog], 0, usage[prog]);
            return do_gunzip(io, cwd, files[0], nfiles == 2 ? files[1] : 0, keep, out, err);
        }
        for (i = 0; i < nfiles; i++) if (do_gunzip(io, cwd, files[i], 0, keep, out, err) != 0) bad = 1;
        return bad;
    }
    if (list) return do_list(io, cwd, files[0], out, err);
    if (test) return do_test(io, cwd, files[0], out, err);
    for (i = 0; i < nfiles; i++) if (do_gzip(io, cwd, files[i], keep, out, err) != 0) bad = 1;
    return bad;
}
