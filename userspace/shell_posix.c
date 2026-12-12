/* shell_posix.c - Lot 157: fmt, shuf, sum, hexdump, basenc, look,
 * truncate, dd and yes (see shell_posix.h). */
#include "shell_posix.h"

static const char *const k_names[SHPX_COUNT] = {
    "fmt", "shuf", "sum", "hexdump", "basenc", "look", "truncate", "dd", "yes"
};

static int px_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int px_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
static int px_prefix(const char *s, const char *p) {
    while (*p && *s == *p) { s++; p++; }
    return !*p;
}

int shpx_lookup(const char *name) {
    int k;
    for (k = 0; k < SHPX_COUNT; k++) if (px_eq(name, k_names[k])) return k;
    return -1;
}

const char *shpx_name(int prog) { return prog >= 0 && prog < SHPX_COUNT ? k_names[prog] : ""; }

/* ---- output helpers ---- */
static char g_line[256];
static int g_ln;
static shpx_out_fn g_out;
static void px_flush(void) {
    if (g_ln) { g_line[g_ln] = 0; g_out(g_line); g_ln = 0; }
}
static void px_putc(char c) {
    if (g_ln >= (int)sizeof(g_line) - 1) px_flush();
    g_line[g_ln++] = c;
    if (c == '\n') px_flush();
}
static void px_puts(const char *s) { while (*s) px_putc(*s++); }
static void px_putn(const char *s, int n) { int k; for (k = 0; k < n; k++) px_putc(s[k]); }
static void px_putu(unsigned long v, int width, char pad) {
    char t[24];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10U); v /= 10U; } while (v);
    while (width-- > n) px_putc(pad);
    while (n) px_putc(t[--n]);
}
static void px_hex(unsigned v, int digits) {
    static const char hx[] = "0123456789abcdef";
    while (digits--) px_putc(hx[(v >> (digits * 4)) & 15U]);
}
static void px_err(shpx_out_fn err, const char *tool, const char *a, const char *b) {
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
static char g_aux[FSOPS_FILE_MAX + 1];
static char g_path[FSOPS_PATH_MAX];
static int px_read(const fsops_io_t *io, const char *cwd, const char *file, char *buf, int max,
                   const char *tool, shpx_out_fn err) {
    int n;
    if (!file || px_eq(file, "-")) file = "/dev/stdin";
    if (file[0] == '/' ) {
        int k;
        for (k = 0; file[k] && k < FSOPS_PATH_MAX - 1; k++) g_path[k] = file[k];
        g_path[k] = 0;
    } else fsops_resolve(cwd, file, g_path, FSOPS_PATH_MAX);
    n = io->readfile(g_path, buf, max);
    if (n < 0) {
        if (px_eq(file, "/dev/stdin")) px_err(err, tool, "entree standard absente", " (utiliser cmd | ...)");
        else px_err(err, tool, file, ": fichier introuvable");
        return -1;
    }
    if (n >= max) { px_err(err, tool, file, ": fichier trop grand (64 Kio)"); return -1; }
    buf[n] = 0;
    return n;
}

static int px_num(const char *s, long *v) {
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

long shpx_size(const char *s) {
    long v = 0, mul = 1;
    int k = 0, digits = 0;
    while (s[k] >= '0' && s[k] <= '9') {
        v = v * 10 + (s[k] - '0');
        if (v > 100000000L) return -1;
        k++;
        digits++;
    }
    if (!digits) return -1;
    if (s[k]) {
        char u = s[k];
        if (u == 'K' || u == 'k') mul = 1024;
        else if (u == 'M') mul = 1024L * 1024L;
        else if (u == 'G') mul = 1024L * 1024L * 1024L;
        else if (u == 'b' && !s[k + 1]) mul = 512;
        else if (u == 'c' && !s[k + 1]) mul = 1;
        else return -1;
        if (s[k + 1] == 'B' && !s[k + 2]) mul = mul == 1024 ? 1000 : mul == 1024L * 1024L ? 1000000L : 1000000000L;
        else if (s[k + 1] && !(u == 'b' || u == 'c')) return -1;
    }
    if (mul > 1 && v > 100000000L / mul) return -1;
    return v * mul;
}

/* ---- sum ---- */
unsigned shpx_bsd_sum(const unsigned char *p, int n) {
    unsigned ck = 0;
    int k;
    for (k = 0; k < n; k++) {
        ck = (ck >> 1) + ((ck & 1U) << 15);
        ck = (ck + p[k]) & 0xFFFFU;
    }
    return ck;
}

unsigned shpx_sysv_sum(const unsigned char *p, int n) {
    unsigned long s = 0, r;
    int k;
    for (k = 0; k < n; k++) s += p[k];
    r = (s & 0xFFFFUL) + ((s & 0xFFFFFFFFUL) >> 16);
    return (unsigned)((r & 0xFFFFUL) + (r >> 16));
}

static int run_sum(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shpx_out_fn err) {
    int sysv = 0, i, nfiles = 0, rc = 0;
    for (i = 0; i < argc; i++) {
        if (px_eq(args[i], "-r")) sysv = 0;
        else if (px_eq(args[i], "-s") || px_eq(args[i], "--sysv")) sysv = 1;
        else if (args[i][0] == '-' && args[i][1]) { px_err(err, "sum", "option inconnue: ", args[i]); return 1; }
        else nfiles++;
    }
    for (i = 0; i < argc || (nfiles == 0 && i == argc); i++) {
        const char *f = 0;
        int n;
        if (i < argc) {
            if (args[i][0] == '-' && args[i][1]) continue;
            f = args[i];
        }
        n = px_read(io, cwd, f, g_buf, FSOPS_FILE_MAX + 1, "sum", err);
        if (n < 0) { rc = 1; if (i >= argc) break; continue; }
        if (sysv) {
            px_putu(shpx_sysv_sum((const unsigned char*)g_buf, n), 0, ' ');
            px_putc(' ');
            px_putu((unsigned long)((n + 511) / 512), 0, ' ');
        } else {
            px_putu(shpx_bsd_sum((const unsigned char*)g_buf, n), 5, '0');
            px_putc(' ');
            px_putu((unsigned long)((n + 1023) / 1024), 5, ' ');
        }
        /* coreutils prints the name when a file is named */
        if (f) { px_putc(' '); px_puts(f); }
        px_putc('\n');
        if (i >= argc) break;
    }
    return rc;
}

/* ---- basenc ---- */
static const char k_b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static const char k_b64u[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static const char k_b32[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
static const char k_b32h[] = "0123456789ABCDEFGHIJKLMNOPQRSTUV";

static int enc_bits(const unsigned char *in, int n, char *out, int cap, const char *alpha, int bits, int group) {
    int o = 0, k = 0;
    unsigned long acc = 0;
    int nb = 0;
    for (k = 0; k < n; k++) {
        acc = (acc << 8) | in[k];
        nb += 8;
        while (nb >= bits) {
            if (o >= cap) return -1;
            out[o++] = alpha[(acc >> (nb - bits)) & ((1UL << bits) - 1UL)];
            nb -= bits;
        }
        acc &= (1UL << nb) - 1UL;
    }
    if (nb > 0) {
        if (o >= cap) return -1;
        out[o++] = alpha[(acc << (bits - nb)) & ((1UL << bits) - 1UL)];
    }
    while (group && o % group) {
        if (o >= cap) return -1;
        out[o++] = '=';
    }
    return o;
}

static int alpha_val(const char *alpha, int size, char c) {
    int k;
    for (k = 0; k < size; k++) if (alpha[k] == c) return k;
    return -1;
}

static int dec_bits(const char *in, int n, unsigned char *out, int cap, const char *alpha, int size, int bits) {
    unsigned long acc = 0;
    int nb = 0, o = 0, k, pad = 0;
    for (k = 0; k < n; k++) {
        char c = in[k];
        int v;
        if (c == '\n' || c == '\r') continue;
        if (c == '=') { pad = 1; continue; }
        if (pad) return -1;
        v = alpha_val(alpha, size, c);
        if (v < 0) return -1;
        acc = (acc << bits) | (unsigned long)v;
        nb += bits;
        if (nb >= 8) {
            if (o >= cap) return -1;
            out[o++] = (unsigned char)((acc >> (nb - 8)) & 0xFFU);
            nb -= 8;
            acc &= (1UL << nb) - 1UL;
        }
    }
    if (nb >= bits) return -1;          /* a dangling symbol */
    return o;
}

int shpx_enc(const char *kind, const unsigned char *in, int n, char *out, int cap) {
    int k, o = 0;
    if (px_eq(kind, "base64")) return enc_bits(in, n, out, cap, k_b64, 6, 4);
    if (px_eq(kind, "base64url")) return enc_bits(in, n, out, cap, k_b64u, 6, 4);
    if (px_eq(kind, "base32")) return enc_bits(in, n, out, cap, k_b32, 5, 8);
    if (px_eq(kind, "base32hex")) return enc_bits(in, n, out, cap, k_b32h, 5, 8);
    if (px_eq(kind, "base16")) return enc_bits(in, n, out, cap, "0123456789ABCDEF", 4, 0);
    if (px_eq(kind, "base2msbf") || px_eq(kind, "base2lsbf")) {
        int lsb = kind[5] == 'l';
        for (k = 0; k < n; k++) {
            int b;
            if (o + 8 > cap) return -1;
            for (b = 0; b < 8; b++) {
                int bit = lsb ? (in[k] >> b) & 1 : (in[k] >> (7 - b)) & 1;
                out[o++] = (char)('0' + bit);
            }
        }
        return o;
    }
    return -1;
}

int shpx_dec(const char *kind, const char *in, int n, unsigned char *out, int cap) {
    int k, o = 0, nb = 0;
    unsigned v = 0;
    if (px_eq(kind, "base64")) return dec_bits(in, n, out, cap, k_b64, 64, 6);
    if (px_eq(kind, "base64url")) return dec_bits(in, n, out, cap, k_b64u, 64, 6);
    if (px_eq(kind, "base32")) return dec_bits(in, n, out, cap, k_b32, 32, 5);
    if (px_eq(kind, "base32hex")) return dec_bits(in, n, out, cap, k_b32h, 32, 5);
    if (px_eq(kind, "base16")) {
        for (k = 0; k < n; k++) {
            char c = in[k];
            int d;
            if (c == '\n' || c == '\r') continue;
            if (c >= 'a' && c <= 'f') c = (char)(c - 'a' + 'A');
            d = alpha_val("0123456789ABCDEF", 16, c);
            if (d < 0) return -1;
            v = (v << 4) | (unsigned)d;
            if (++nb == 2) {
                if (o >= cap) return -1;
                out[o++] = (unsigned char)v;
                v = 0;
                nb = 0;
            }
        }
        return nb ? -1 : o;
    }
    if (px_eq(kind, "base2msbf") || px_eq(kind, "base2lsbf")) {
        int lsb = kind[5] == 'l';
        for (k = 0; k < n; k++) {
            char c = in[k];
            if (c == '\n' || c == '\r') continue;
            if (c != '0' && c != '1') return -1;
            if (lsb) v |= (unsigned)(c - '0') << nb;
            else v = (v << 1) | (unsigned)(c - '0');
            if (++nb == 8) {
                if (o >= cap) return -1;
                out[o++] = (unsigned char)v;
                v = 0;
                nb = 0;
            }
        }
        return nb ? -1 : o;
    }
    return -1;
}

static int run_basenc(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shpx_out_fn err) {
    const char *kind = 0, *file = 0;
    int decode = 0, i, n, len;
    long wrap = 76;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (a[0] == '-' && a[1] == '-' && a[2] && shpx_enc(a + 2, (const unsigned char*)"", 0, g_aux, 1) >= 0) kind = a + 2;
        else if (px_eq(a, "-d") || px_eq(a, "--decode")) decode = 1;
        else if (px_eq(a, "-w") && i + 1 < argc) {
            if (px_num(args[++i], &wrap) != 0) { px_err(err, "basenc", "largeur invalide: ", args[i]); return 1; }
        } else if (px_prefix(a, "--wrap=")) {
            if (px_num(a + 7, &wrap) != 0) { px_err(err, "basenc", "largeur invalide: ", a + 7); return 1; }
        } else if (a[0] == '-' && a[1]) { px_err(err, "basenc", "option inconnue: ", a); return 1; }
        else file = a;
    }
    if (!kind) { px_err(err, "basenc", "encodage manquant (--base64, --base32, --base16...)", 0); return 1; }
    n = px_read(io, cwd, file, g_buf, FSOPS_FILE_MAX + 1, "basenc", err);
    if (n < 0) return 1;
    if (decode) {
        len = shpx_dec(kind, g_buf, n, (unsigned char*)g_aux, FSOPS_FILE_MAX);
        if (len < 0) { px_err(err, "basenc", "entree invalide", 0); return 1; }
        px_putn(g_aux, len);
        px_flush();
        return 0;
    }
    len = shpx_enc(kind, (const unsigned char*)g_buf, n, g_aux, FSOPS_FILE_MAX);
    if (len < 0) { px_err(err, "basenc", "sortie trop grande", 0); return 1; }
    for (i = 0; i < len; i++) {
        px_putc(g_aux[i]);
        if (wrap > 0 && (i + 1) % wrap == 0) px_putc('\n');
    }
    if (len > 0 && (wrap == 0 || len % wrap != 0)) px_putc('\n');
    return 0;
}

/* ---- hexdump -C ---- */
static void hd_line(const unsigned char *p, int n, long off) {
    int k;
    px_hex((unsigned)off, 8);
    px_puts("  ");
    for (k = 0; k < 16; k++) {
        if (k < n) { px_hex(p[k], 2); px_putc(' '); }
        else px_puts("   ");
        if (k == 7) px_putc(' ');
    }
    px_puts(" |");
    for (k = 0; k < n; k++) px_putc(p[k] >= 32 && p[k] < 127 ? (char)p[k] : '.');
    px_puts("|\n");
}

static int run_hexdump(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shpx_out_fn err) {
    const char *file = 0;
    long len = -1, skip = 0, off;
    int canon = 0, i, n, squeeze = 1, starred = 0;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (px_eq(a, "-C")) canon = 1;
        else if (px_eq(a, "-v")) squeeze = 0;
        else if ((px_eq(a, "-n") || px_eq(a, "-s")) && i + 1 < argc) {
            long v = shpx_size(args[i + 1]);
            if (v < 0) { px_err(err, "hexdump", "nombre invalide: ", args[i + 1]); return 1; }
            if (a[1] == 'n') len = v; else skip = v;
            i++;
        } else if (a[0] == '-' && a[1]) { px_err(err, "hexdump", "option inconnue: ", a); return 1; }
        else file = a;
    }
    if (!canon) { px_err(err, "hexdump", "seul le format -C est disponible", 0); return 1; }
    n = px_read(io, cwd, file, g_buf, FSOPS_FILE_MAX + 1, "hexdump", err);
    if (n < 0) return 1;
    if (skip > n) skip = n;
    if (len < 0 || skip + len > n) len = n - skip;
    for (off = 0; off < len; off += 16) {
        int m = len - off < 16 ? (int)(len - off) : 16;
        const unsigned char *p = (const unsigned char*)g_buf + skip + off;
        if (squeeze && off > 0 && m == 16 && len - off >= 16) {
            int k, same = 1;
            for (k = 0; k < 16; k++) if (p[k] != p[k - 16]) same = 0;
            if (same) {
                if (!starred) px_puts("*\n");
                starred = 1;
                continue;
            }
        }
        starred = 0;
        hd_line(p, m, skip + off);
    }
    if (len > 0 || skip > 0 || n == 0) { px_hex((unsigned)(skip + len), 8); px_putc('\n'); }
    return 0;
}

/* ---- fmt (greedy fill) ---- */
int shpx_fmt(const char *in, int n, int width, int uniform, char *out, int cap) {
    int k = 0, o = 0;
    (void)uniform;
    while (k < n) {
        int ls = k, ind = 0, col = 0, first = 1, para_ind;
        /* blank lines pass through */
        while (k < n && (in[k] == ' ' || in[k] == '\t')) k++;
        if (k >= n || in[k] == '\n') {
            if (k < n) k++;
            if (o >= cap) return -1;
            out[o++] = '\n';
            continue;
        }
        for (; ls < k; ls++) ind += in[ls] == '\t' ? 8 - ind % 8 : 1;
        para_ind = ind;
        /* the paragraph: lines up to a blank line or a change of indent */
        for (;;) {
            /* words of the current line */
            while (k < n && in[k] != '\n') {
                int ws, wl;
                while (k < n && (in[k] == ' ' || in[k] == '\t')) k++;
                if (k >= n || in[k] == '\n') break;
                ws = k;
                while (k < n && in[k] != ' ' && in[k] != '\t' && in[k] != '\n') k++;
                wl = k - ws;
                if (first) {
                    int s;
                    if (o + para_ind + wl >= cap) return -1;
                    for (s = 0; s < para_ind; s++) out[o++] = ' ';
                    col = para_ind;
                    first = 0;
                } else if (col + 1 + wl > width && col > para_ind) {
                    int s;
                    if (o + 1 + para_ind + wl >= cap) return -1;
                    out[o++] = '\n';
                    for (s = 0; s < para_ind; s++) out[o++] = ' ';
                    col = para_ind;
                } else {
                    /* two spaces after a sentence end, as fmt keeps them */
                    int sent = o > 0 && (out[o - 1] == '.' || out[o - 1] == '?' || out[o - 1] == '!');
                    if (o + 2 + wl >= cap) return -1;
                    out[o++] = ' ';
                    col++;
                    if (sent && col + 1 + wl <= width) { out[o++] = ' '; col++; }
                }
                {
                    int s;
                    for (s = 0; s < wl; s++) out[o++] = in[ws + s];
                }
                col += wl;
            }
            if (k < n) k++;          /* the newline */
            /* next line: same paragraph when not blank and same indent */
            {
                int j = k, ind2 = 0, blank = 1;
                while (j < n && (in[j] == ' ' || in[j] == '\t')) { ind2 += in[j] == '\t' ? 8 - ind2 % 8 : 1; j++; }
                if (j < n && in[j] != '\n') blank = 0;
                if (k >= n || blank || ind2 != para_ind) break;
            }
        }
        if (o >= cap) return -1;
        out[o++] = '\n';
        (void)ind;
    }
    return o;
}

static int run_fmt(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shpx_out_fn err) {
    const char *file = 0;
    long width = 75;
    int uniform = 0, i, n, len;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (px_eq(a, "-u")) uniform = 1;
        else if (px_eq(a, "-w") && i + 1 < argc) {
            if (px_num(args[++i], &width) != 0 || width < 1 || width > 200) { px_err(err, "fmt", "largeur invalide: ", args[i]); return 1; }
        } else if (a[0] == '-' && a[1] >= '0' && a[1] <= '9') {
            if (px_num(a + 1, &width) != 0 || width < 1 || width > 200) { px_err(err, "fmt", "largeur invalide: ", a + 1); return 1; }
        } else if (a[0] == '-' && a[1]) { px_err(err, "fmt", "option inconnue: ", a); return 1; }
        else file = a;
    }
    n = px_read(io, cwd, file, g_buf, FSOPS_FILE_MAX + 1, "fmt", err);
    if (n < 0) return 1;
    len = shpx_fmt(g_buf, n, (int)width, uniform, g_aux, FSOPS_FILE_MAX);
    if (len < 0) { px_err(err, "fmt", "sortie trop grande", 0); return 1; }
    px_putn(g_aux, len);
    px_flush();
    return 0;
}

/* ---- shuf ---- */
void shpx_shuffle(int *idx, int n, unsigned seed) {
    unsigned x = seed ? seed : 2463534242U;
    int k;
    for (k = n - 1; k > 0; k--) {
        int j, t;
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        j = (int)(x % (unsigned)(k + 1));
        t = idx[k]; idx[k] = idx[j]; idx[j] = t;
    }
}

static int g_starts[SHPX_SHUF_LINES], g_lens[SHPX_SHUF_LINES], g_idx[SHPX_SHUF_LINES];
static int run_shuf(const fsops_io_t *io, const char *cwd, char args[][128], int argc, unsigned seed, shpx_out_fn err) {
    const char *file = 0;
    long count = -1, lo = 0, hi = -1, sv;
    int i, n = 0, lines = 0, echo_at = -1, range = 0, k;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (echo_at >= 0) break;          /* -e: the rest are words */
        if (px_eq(a, "-n") && i + 1 < argc) {
            if (px_num(args[++i], &count) != 0) { px_err(err, "shuf", "nombre invalide: ", args[i]); return 1; }
        } else if (px_eq(a, "--seed") && i + 1 < argc) {
            if (px_num(args[++i], &sv) != 0) { px_err(err, "shuf", "graine invalide: ", args[i]); return 1; }
            seed = (unsigned)sv;
        } else if (px_eq(a, "-e")) echo_at = i + 1;
        else if (px_eq(a, "-i") && i + 1 < argc) {
            const char *r = args[++i];
            char lo_s[16];
            int j = 0;
            while (r[j] && r[j] != '-' && j < 15) { lo_s[j] = r[j]; j++; }
            lo_s[j] = 0;
            if (r[j] != '-' || px_num(lo_s, &lo) != 0 || px_num(r + j + 1, &hi) != 0 || hi < lo) {
                px_err(err, "shuf", "intervalle invalide: ", r);
                return 1;
            }
            if (hi - lo + 1 > SHPX_SHUF_LINES) { px_err(err, "shuf", "intervalle trop grand (2048)", 0); return 1; }
            range = 1;
        } else if (a[0] == '-' && a[1]) { px_err(err, "shuf", "option inconnue: ", a); return 1; }
        else file = a;
    }
    if (range) {
        lines = (int)(hi - lo + 1);
    } else if (echo_at >= 0) {
        for (k = echo_at; k < argc && lines < SHPX_SHUF_LINES; k++) g_starts[lines++] = k;
    } else {
        n = px_read(io, cwd, file, g_buf, FSOPS_FILE_MAX + 1, "shuf", err);
        if (n < 0) return 1;
        k = 0;
        while (k < n) {
            int s = k;
            while (k < n && g_buf[k] != '\n') k++;
            if (lines >= SHPX_SHUF_LINES) { px_err(err, "shuf", "trop de lignes (2048)", 0); return 1; }
            g_starts[lines] = s;
            g_lens[lines] = k - s;
            lines++;
            if (k < n) k++;
        }
    }
    for (k = 0; k < lines; k++) g_idx[k] = k;
    shpx_shuffle(g_idx, lines, seed);
    if (count < 0 || count > lines) count = lines;
    for (k = 0; k < count; k++) {
        int j = g_idx[k];
        if (range) px_putu((unsigned long)(lo + j), 0, ' ');
        else if (echo_at >= 0) px_puts(args[g_starts[j]]);
        else px_putn(g_buf + g_starts[j], g_lens[j]);
        px_putc('\n');
    }
    return 0;
}

/* ---- look ---- */
static char px_fold(char c) { return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c; }
static int run_look(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shpx_out_fn err) {
    const char *prefix = 0, *file = 0;
    int fold = 0, i, n, k, pl, found = 0;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (px_eq(a, "-f")) fold = 1;
        else if (a[0] == '-' && a[1]) { px_err(err, "look", "option inconnue: ", a); return 2; }
        else if (!prefix) prefix = a;
        else file = a;
    }
    if (!prefix) { px_err(err, "look", "prefixe manquant", 0); return 2; }
    n = px_read(io, cwd, file, g_buf, FSOPS_FILE_MAX + 1, "look", err);
    if (n < 0) return 2;
    pl = px_len(prefix);
    k = 0;
    while (k < n) {
        int s = k, j, ok = 1;
        while (k < n && g_buf[k] != '\n') k++;
        if (k - s < pl) ok = 0;
        for (j = 0; ok && j < pl; j++) {
            char a = g_buf[s + j], b = prefix[j];
            if (fold) { a = px_fold(a); b = px_fold(b); }
            if (a != b) ok = 0;
        }
        if (ok) { px_putn(g_buf + s, k - s); px_putc('\n'); found = 1; }
        if (k < n) k++;
    }
    return found ? 0 : 1;          /* look: 1 when nothing matched */
}

/* ---- truncate ---- */
static int run_truncate(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shpx_out_fn err) {
    const char *spec = 0;
    int i, rc = 0, files = 0;
    for (i = 0; i < argc; i++) {
        if (px_eq(args[i], "-s") && i + 1 < argc) { spec = args[++i]; continue; }
        if (px_prefix(args[i], "--size=")) { spec = args[i] + 7; continue; }
        if (args[i][0] == '-' && args[i][1]) { px_err(err, "truncate", "option inconnue: ", args[i]); return 1; }
    }
    if (!spec) { px_err(err, "truncate", "taille manquante (-s N)", 0); return 1; }
    for (i = 0; i < argc; i++) {
        long size, cur;
        int mode = 0, n, k;
        if (px_eq(args[i], "-s")) { i++; continue; }
        if (args[i][0] == '-') continue;
        files++;
        if (spec[0] == '+' || spec[0] == '-') mode = spec[0];
        size = shpx_size(mode ? spec + 1 : spec);
        if (size < 0) { px_err(err, "truncate", "taille invalide: ", spec); return 1; }
        fsops_resolve(cwd, args[i], g_path, FSOPS_PATH_MAX);
        n = io->readfile(g_path, g_buf, FSOPS_FILE_MAX + 1);
        if (n < 0) n = 0;              /* created, as coreutils does */
        if (n > FSOPS_FILE_MAX) { px_err(err, "truncate", args[i], ": fichier trop grand (64 Kio)"); rc = 1; continue; }
        cur = n;
        if (mode == '+') size = cur + size;
        else if (mode == '-') size = cur > size ? cur - size : 0;
        if (size > FSOPS_FILE_MAX) { px_err(err, "truncate", args[i], ": taille au-dela de 64 Kio"); rc = 1; continue; }
        for (k = n; k < size; k++) g_buf[k] = 0;
        if (io->writefile(g_path, g_buf, (int)size) < 0) { px_err(err, "truncate", args[i], ": ecriture refusee"); rc = 1; }
    }
    if (!files) { px_err(err, "truncate", "fichier manquant", 0); return 1; }
    return rc;
}

/* ---- dd ---- */
static int run_dd(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shpx_out_fn err) {
    const char *in_f = 0, *out_f = 0;
    long bs = 512, count = -1, skip = 0, seek = 0, bytes, start, full, part, k;
    int ucase = 0, lcase = 0, swab = 0, notrunc = 0, quiet = 0, i, n, m = 0;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        long v;
        if (px_prefix(a, "if=")) in_f = a + 3;
        else if (px_prefix(a, "of=")) out_f = a + 3;
        else if (px_prefix(a, "bs=") || px_prefix(a, "count=") || px_prefix(a, "skip=") || px_prefix(a, "seek=")) {
            const char *val = a;
            while (*val != '=') val++;
            v = shpx_size(val + 1);
            if (v < 0 || (a[0] == 'b' && v == 0)) { px_err(err, "dd", "nombre invalide: ", a); return 1; }
            if (a[0] == 'b') bs = v;
            else if (a[0] == 'c') count = v;
            else if (a[1] == 'k') skip = v;
            else seek = v;
        } else if (px_prefix(a, "conv=")) {
            const char *p = a + 5;
            while (*p) {
                if (px_prefix(p, "ucase")) { ucase = 1; p += 5; }
                else if (px_prefix(p, "lcase")) { lcase = 1; p += 5; }
                else if (px_prefix(p, "swab")) { swab = 1; p += 4; }
                else if (px_prefix(p, "notrunc")) { notrunc = 1; p += 7; }
                else { px_err(err, "dd", "conversion inconnue: ", p); return 1; }
                if (*p == ',') p++;
                else if (*p) { px_err(err, "dd", "conversion inconnue: ", p); return 1; }
            }
        } else if (px_eq(a, "status=none")) quiet = 1;
        else if (px_eq(a, "status=noxfer")) quiet = 2;
        else { px_err(err, "dd", "operande inconnu: ", a); return 1; }
    }
    if (ucase && lcase) { px_err(err, "dd", "ucase et lcase ensemble", 0); return 1; }
    n = px_read(io, cwd, in_f, g_buf, FSOPS_FILE_MAX + 1, "dd", err);
    if (n < 0) return 1;
    start = skip * bs;
    if (start > n) start = n;
    bytes = n - start;
    if (count >= 0 && count * bs < bytes) bytes = count * bs;
    {
        char *p = g_buf + start;
        for (k = 0; k < bytes; k++) {
            if (ucase && p[k] >= 'a' && p[k] <= 'z') p[k] = (char)(p[k] - 32);
            if (lcase && p[k] >= 'A' && p[k] <= 'Z') p[k] = (char)(p[k] + 32);
        }
        if (swab) for (k = 0; k + 1 < bytes; k += 2) { char t = p[k]; p[k] = p[k + 1]; p[k + 1] = t; }
        if (out_f) {
            long at = seek * bs;
            fsops_resolve(cwd, out_f, g_path, FSOPS_PATH_MAX);
            m = io->readfile(g_path, g_aux, FSOPS_FILE_MAX + 1);
            if (m < 0) m = 0;
            if (at + bytes > FSOPS_FILE_MAX) { px_err(err, "dd", out_f, ": au-dela de 64 Kio"); return 1; }
            for (k = m; k < at; k++) g_aux[k] = 0;
            for (k = 0; k < bytes; k++) g_aux[at + k] = p[k];
            if (!notrunc || at + bytes > m) m = (int)(at + bytes);
            if (io->writefile(g_path, g_aux, m) < 0) { px_err(err, "dd", out_f, ": ecriture refusee"); return 1; }
        } else {
            px_putn(p, (int)bytes);
            px_flush();
        }
    }
    if (quiet != 1) {
        char t[160];
        int o = 0;
        long in_bytes = bytes;
        full = in_bytes / bs; part = in_bytes % bs ? 1 : 0;
        /* "N+M records in", "N+M records out", "B bytes copied" */
        {
            const char *w[2] = { " records in\n", " records out\n" };
            int r;
            for (r = 0; r < 2; r++) {
                char num[24];
                int q = 0, j;
                long v = full;
                do { num[q++] = (char)('0' + v % 10); v /= 10; } while (v);
                while (q) t[o++] = num[--q];
                t[o++] = '+';
                v = part;
                do { num[q++] = (char)('0' + v % 10); v /= 10; } while (v);
                while (q) t[o++] = num[--q];
                for (j = 0; w[r][j]; j++) t[o++] = w[r][j];
            }
            if (quiet != 2) {
                char num[24];
                int q = 0, j;
                long v = bytes;
                const char *tail = " bytes copied\n";
                do { num[q++] = (char)('0' + v % 10); v /= 10; } while (v);
                while (q) t[o++] = num[--q];
                for (j = 0; tail[j]; j++) t[o++] = tail[j];
            }
            t[o] = 0;
            err(t);
        }
    }
    return 0;
}

/* ---- yes ---- */
static int run_yes(char args[][128], int argc) {
    long total = 0;
    int i;
    for (;;) {
        int len = 0;
        if (argc == 0) len = 2;
        else for (i = 0; i < argc; i++) len += px_len(args[i]) + 1;
        if (total + len > SHPX_YES_MAX) break;
        if (argc == 0) px_puts("y\n");
        else {
            for (i = 0; i < argc; i++) {
                if (i) px_putc(' ');
                px_puts(args[i]);
            }
            px_putc('\n');
        }
        total += len;
    }
    return 0;
}

int shpx_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             unsigned seed, shpx_out_fn out, shpx_out_fn err) {
    int rc;
    g_out = out;
    g_ln = 0;
    switch (prog) {
    case SHPX_FMT: rc = run_fmt(io, cwd, args, argc, err); break;
    case SHPX_SHUF: rc = run_shuf(io, cwd, args, argc, seed, err); break;
    case SHPX_SUM: rc = run_sum(io, cwd, args, argc, err); break;
    case SHPX_HEXDUMP: rc = run_hexdump(io, cwd, args, argc, err); break;
    case SHPX_BASENC: rc = run_basenc(io, cwd, args, argc, err); break;
    case SHPX_LOOK: rc = run_look(io, cwd, args, argc, err); break;
    case SHPX_TRUNCATE: rc = run_truncate(io, cwd, args, argc, err); break;
    case SHPX_DD: rc = run_dd(io, cwd, args, argc, err); break;
    case SHPX_YES: rc = run_yes(args, argc); break;
    default: rc = 1;
    }
    px_flush();
    return rc;
}
