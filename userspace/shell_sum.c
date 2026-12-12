/* Lot 156: md5sum, sha1sum, cksum, expand, unexpand (see shell_sum.h).
 * MD5 is RFC 1321, SHA-1 is FIPS 180-4, cksum is the POSIX CRC (the
 * polynomial 0x04C11DB7, MSB first, with the length appended). Checked
 * against GNU coreutils by tests/unit/userspace/test_lot156_sum.c. */
#include "shell_sum.h"
#include "wf_sha512.h"     /* the SHA-512/384 of the TLS code */

static int sm_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static int sm_strlen(const char *s) { int n = 0; while (s[n]) n++; return n; }

int shsm_lookup(const char *name) {
    if (!name) return -1;
    if (!sm_strcmp(name, "md5sum")) return SHSM_MD5SUM;
    if (!sm_strcmp(name, "sha1sum")) return SHSM_SHA1SUM;
    if (!sm_strcmp(name, "cksum")) return SHSM_CKSUM;
    if (!sm_strcmp(name, "expand")) return SHSM_EXPAND;
    if (!sm_strcmp(name, "unexpand")) return SHSM_UNEXPAND;
    if (!sm_strcmp(name, "base32")) return SHSM_BASE32;
    if (!sm_strcmp(name, "sha512sum")) return SHSM_SHA512SUM;
    if (!sm_strcmp(name, "sha384sum")) return SHSM_SHA384SUM;
    if (!sm_strcmp(name, "b2sum")) return SHSM_B2SUM;
    return -1;
}

/* ---- MD5 (RFC 1321) ---- */
static unsigned int rol(unsigned int x, int c) { return (x << c) | (x >> (32 - c)); }

static const unsigned int k_md5_k[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
    0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
    0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
    0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
    0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
    0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
};
static const unsigned char k_md5_r[64] = {
    7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
    5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
    4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
    6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
};

static void md5_block(unsigned int h[4], const unsigned char *b) {
    unsigned int w[16], a = h[0], bb = h[1], c = h[2], d = h[3];
    int i;
    for (i = 0; i < 16; i++)
        w[i] = (unsigned int)b[i * 4] | ((unsigned int)b[i * 4 + 1] << 8) |
               ((unsigned int)b[i * 4 + 2] << 16) | ((unsigned int)b[i * 4 + 3] << 24);
    for (i = 0; i < 64; i++) {
        unsigned int f, t;
        int g;
        if (i < 16) { f = (bb & c) | (~bb & d); g = i; }
        else if (i < 32) { f = (d & bb) | (~d & c); g = (5 * i + 1) & 15; }
        else if (i < 48) { f = bb ^ c ^ d; g = (3 * i + 5) & 15; }
        else { f = c ^ (bb | ~d); g = (7 * i) & 15; }
        t = d;
        d = c;
        c = bb;
        bb = bb + rol(a + f + k_md5_k[i] + w[g], k_md5_r[i]);
        a = t;
    }
    h[0] += a; h[1] += bb; h[2] += c; h[3] += d;
}

/* the last one or two blocks: the tail, 0x80, zeros, the bit length */
static int pad_tail(const unsigned char *p, int n, unsigned char tail[128], int big_endian) {
    int r = n & 63, i, len;
    unsigned int bits_lo = (unsigned int)n << 3, bits_hi = (unsigned int)n >> 29;
    for (i = 0; i < r; i++) tail[i] = p[n - r + i];
    tail[r] = 0x80;
    len = r + 1 <= 56 ? 64 : 128;
    for (i = r + 1; i < len; i++) tail[i] = 0;
    for (i = 0; i < 4; i++) {
        if (big_endian) {
            tail[len - 1 - i] = (unsigned char)(bits_lo >> (8 * i));
            tail[len - 5 - i] = (unsigned char)(bits_hi >> (8 * i));
        } else {
            tail[len - 8 + i] = (unsigned char)(bits_lo >> (8 * i));
            tail[len - 4 + i] = (unsigned char)(bits_hi >> (8 * i));
        }
    }
    return len;
}

void shsm_md5(const unsigned char *p, int n, unsigned char dig[16]) {
    unsigned int h[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
    unsigned char tail[128];
    int i, len;
    for (i = 0; i + 64 <= n; i += 64) md5_block(h, p + i);
    len = pad_tail(p, n, tail, 0);
    for (i = 0; i < len; i += 64) md5_block(h, tail + i);
    for (i = 0; i < 16; i++) dig[i] = (unsigned char)(h[i / 4] >> (8 * (i % 4)));
}

/* ---- SHA-1 (FIPS 180-4) ---- */
static void sha1_block(unsigned int h[5], const unsigned char *b) {
    unsigned int w[80], a = h[0], bb = h[1], c = h[2], d = h[3], e = h[4];
    int i;
    for (i = 0; i < 16; i++)
        w[i] = ((unsigned int)b[i * 4] << 24) | ((unsigned int)b[i * 4 + 1] << 16) |
               ((unsigned int)b[i * 4 + 2] << 8) | (unsigned int)b[i * 4 + 3];
    for (i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    for (i = 0; i < 80; i++) {
        unsigned int f, k, t;
        if (i < 20) { f = (bb & c) | (~bb & d); k = 0x5a827999; }
        else if (i < 40) { f = bb ^ c ^ d; k = 0x6ed9eba1; }
        else if (i < 60) { f = (bb & c) | (bb & d) | (c & d); k = 0x8f1bbcdc; }
        else { f = bb ^ c ^ d; k = 0xca62c1d6; }
        t = rol(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol(bb, 30); bb = a; a = t;
    }
    h[0] += a; h[1] += bb; h[2] += c; h[3] += d; h[4] += e;
}

void shsm_sha1(const unsigned char *p, int n, unsigned char dig[20]) {
    unsigned int h[5] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0 };
    unsigned char tail[128];
    int i, len;
    for (i = 0; i + 64 <= n; i += 64) sha1_block(h, p + i);
    len = pad_tail(p, n, tail, 1);
    for (i = 0; i < len; i += 64) sha1_block(h, tail + i);
    for (i = 0; i < 20; i++) dig[i] = (unsigned char)(h[i / 4] >> (8 * (3 - i % 4)));
}

/* ---- BLAKE2b-512 (RFC 7693) ---- */
typedef unsigned long long u64_t;
static const u64_t k_b2_iv[8] = {
    0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
    0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL
};
static const unsigned char k_b2_sigma[12][16] = {
    { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 },
    { 14, 10, 4, 8, 9, 15, 13, 6, 1, 12, 0, 2, 11, 7, 5, 3 },
    { 11, 8, 12, 0, 5, 2, 15, 13, 10, 14, 3, 6, 7, 1, 9, 4 },
    { 7, 9, 3, 1, 13, 12, 11, 14, 2, 6, 5, 10, 4, 0, 15, 8 },
    { 9, 0, 5, 7, 2, 4, 10, 15, 14, 1, 11, 12, 6, 8, 3, 13 },
    { 2, 12, 6, 10, 0, 11, 8, 3, 4, 13, 7, 5, 15, 14, 1, 9 },
    { 12, 5, 1, 15, 14, 13, 4, 10, 0, 7, 6, 3, 9, 2, 8, 11 },
    { 13, 11, 7, 14, 12, 1, 3, 9, 5, 0, 15, 4, 8, 6, 2, 10 },
    { 6, 15, 14, 9, 11, 3, 0, 8, 12, 2, 13, 7, 1, 4, 10, 5 },
    { 10, 2, 8, 4, 7, 6, 1, 5, 15, 11, 9, 14, 3, 12, 13, 0 },
    { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 },
    { 14, 10, 4, 8, 9, 15, 13, 6, 1, 12, 0, 2, 11, 7, 5, 3 }
};
static u64_t ror64(u64_t x, int c) { return (x >> c) | (x << (64 - c)); }
#define B2G(a, b, c, d, x, y) do { \
    v[a] = v[a] + v[b] + (x); v[d] = ror64(v[d] ^ v[a], 32); \
    v[c] = v[c] + v[d];       v[b] = ror64(v[b] ^ v[c], 24); \
    v[a] = v[a] + v[b] + (y); v[d] = ror64(v[d] ^ v[a], 16); \
    v[c] = v[c] + v[d];       v[b] = ror64(v[b] ^ v[c], 63); } while (0)

/* one 128-byte block; t is the byte count so far (inputs stay under 4 GiB) */
static void b2_compress(u64_t h[8], const unsigned char *blk, unsigned int t, int last) {
    u64_t m[16], v[16];
    int i, r;
    for (i = 0; i < 16; i++) {
        u64_t w = 0;
        int k;
        for (k = 7; k >= 0; k--) w = (w << 8) | blk[i * 8 + k];
        m[i] = w;
    }
    for (i = 0; i < 8; i++) { v[i] = h[i]; v[i + 8] = k_b2_iv[i]; }
    v[12] ^= (u64_t)t;
    if (last) v[14] = ~v[14];
    for (r = 0; r < 12; r++) {
        const unsigned char *s = k_b2_sigma[r];
        B2G(0, 4, 8, 12, m[s[0]], m[s[1]]);
        B2G(1, 5, 9, 13, m[s[2]], m[s[3]]);
        B2G(2, 6, 10, 14, m[s[4]], m[s[5]]);
        B2G(3, 7, 11, 15, m[s[6]], m[s[7]]);
        B2G(0, 5, 10, 15, m[s[8]], m[s[9]]);
        B2G(1, 6, 11, 12, m[s[10]], m[s[11]]);
        B2G(2, 7, 8, 13, m[s[12]], m[s[13]]);
        B2G(3, 4, 9, 14, m[s[14]], m[s[15]]);
    }
    for (i = 0; i < 8; i++) h[i] ^= v[i] ^ v[i + 8];
}

void shsm_blake2b(const unsigned char *p, int n, unsigned char dig[64]) {
    u64_t h[8];
    unsigned char blk[128];
    int i, off = 0;
    for (i = 0; i < 8; i++) h[i] = k_b2_iv[i];
    h[0] ^= 0x01010000ULL ^ 64;           /* digest 64 bytes, no key, fanout 1, depth 1 */
    while (n - off > 128) {
        b2_compress(h, p + off, (unsigned int)(off + 128), 0);
        off += 128;
    }
    for (i = 0; i < 128; i++) blk[i] = off + i < n ? p[off + i] : 0;
    b2_compress(h, blk, (unsigned int)n, 1);
    for (i = 0; i < 64; i++) dig[i] = (unsigned char)(h[i / 8] >> (8 * (i % 8)));
}

/* ---- POSIX cksum ---- */
static unsigned int crc_byte(unsigned int crc, unsigned char b) {
    int k;
    crc ^= (unsigned int)b << 24;
    for (k = 0; k < 8; k++) crc = (crc & 0x80000000U) ? (crc << 1) ^ 0x04C11DB7U : crc << 1;
    return crc;
}

unsigned int shsm_cksum(const unsigned char *p, int n) {
    unsigned int crc = 0, len = (unsigned int)n;
    int i;
    for (i = 0; i < n; i++) crc = crc_byte(crc, p[i]);
    while (len) { crc = crc_byte(crc, (unsigned char)(len & 0xFF)); len >>= 8; }
    return ~crc;
}

void shsm_hex(const unsigned char *d, int n, char *out) {
    static const char hx[] = "0123456789abcdef";
    int i;
    for (i = 0; i < n; i++) { out[2 * i] = hx[d[i] >> 4]; out[2 * i + 1] = hx[d[i] & 15]; }
    out[2 * n] = 0;
}

/* ---- expand / unexpand ---- */
typedef struct { char *p; int cap, len, over; } sb_t;
static void sb_put(sb_t *b, char c) {
    if (b->len >= b->cap - 1) { b->over = 1; return; }
    b->p[b->len++] = c;
}
static int sb_end(sb_t *b) {
    if (b->cap > 0) b->p[b->len < b->cap ? b->len : b->cap - 1] = 0;
    return b->over ? -1 : b->len;
}

int shsm_expand(const char *in, int n, int tab, int initial, char *out, int cap) {
    sb_t b;
    int i, col = 0, lead = 1;
    b.p = out; b.cap = cap; b.len = 0; b.over = 0;
    if (tab < 1) tab = 8;
    for (i = 0; i < n; i++) {
        char c = in[i];
        if (c == '\n') { sb_put(&b, c); col = 0; lead = 1; continue; }
        if (c == '\t' && (!initial || lead)) {
            do { sb_put(&b, ' '); col++; } while (col % tab);
            continue;
        }
        if (c == '\b') { sb_put(&b, c); if (col > 0) col--; continue; }
        if (c != ' ' && c != '\t') lead = 0;
        sb_put(&b, c);
        col++;
    }
    return sb_end(&b);
}

/* The algorithm of GNU unexpand (coreutils src/unexpand.c) for one tab
 * width: blanks are held until it is known whether they reach a tab
 * stop; a blank that reaches a stop right after another blank becomes a
 * tab, a single blank just before a stop becomes a tab only when more
 * blanks follow it. A line starts as if a blank preceded it. Without
 * all, conversion stops at the first other character of a line. */
int shsm_unexpand(const char *in, int n, int tab, int all, char *out, int cap) {
    sb_t b;
    char pend[SHSM_TAB_MAX + 2];
    int i = 0;
    b.p = out; b.cap = cap; b.len = 0; b.over = 0;
    if (tab < 1) tab = 8;
    while (i < n) {
        int convert = 1, column = 0, one = 0, prev_blank = 1, pending = 0;
        for (; i < n; i++) {
            char c = in[i];
            int emit = 1;
            if (convert) {
                int blank = c == ' ' || c == '\t';
                if (blank) {
                    int next = (column / tab + 1) * tab;
                    if (c == '\t') {
                        column = next;
                        if (pending) pend[0] = '\t';
                    } else {
                        column++;
                        if (!(prev_blank && column >= next)) {
                            if (column == next) one = 1;
                            if (pending < SHSM_TAB_MAX + 1) pend[pending++] = c;
                            prev_blank = 1;
                            continue;
                        }
                        sb_put(&b, '\t');
                        pend[0] = '\t';
                        emit = 0;
                    }
                    pending = one;
                } else if (c == '\b') {
                    column -= column > 0;
                } else column++;
                if (pending) {
                    int k = 0;
                    if (pending > 1 && one) { sb_put(&b, '\t'); k = 1; }
                    for (; k < pending; k++) sb_put(&b, pend[k]);
                    pending = 0;
                    one = 0;
                }
                prev_blank = blank;
                convert &= all || blank;
            }
            if (emit) sb_put(&b, c);
            if (c == '\n') { i++; break; }
        }
        if (pending) {                 /* the end of the text inside held blanks */
            int k;
            for (k = 0; k < pending; k++) sb_put(&b, pend[k]);
        }
    }
    return sb_end(&b);
}

/* ---- base32 (RFC 4648) ---- */
static const char k_b32[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";

int shsm_b32_encode(const unsigned char *in, int n, int wrap, char *out, int cap) {
    sb_t b;
    int i, col = 0;
    b.p = out; b.cap = cap; b.len = 0; b.over = 0;
    for (i = 0; i < n; i += 5) {
        unsigned char g[5] = { 0, 0, 0, 0, 0 };
        int k, take = n - i < 5 ? n - i : 5, chars;
        static const int k_chars[6] = { 0, 2, 4, 5, 7, 8 };
        for (k = 0; k < take; k++) g[k] = in[i + k];
        chars = k_chars[take];
        for (k = 0; k < 8; k++) {
            int bit = k * 5, v;
            char c;
            v = ((g[bit / 8] << 8) | (bit / 8 + 1 < 5 ? g[bit / 8 + 1] : 0)) >> (11 - bit % 8);
            c = k < chars ? k_b32[v & 31] : '=';
            if (wrap > 0 && col == wrap) { sb_put(&b, '\n'); col = 0; }
            sb_put(&b, c);
            col++;
        }
    }
    if (wrap > 0 && b.len > 0) sb_put(&b, '\n');   /* GNU: no newline with -w 0 */
    return sb_end(&b);
}

int shsm_b32_decode(const char *in, int n, unsigned char *out, int cap) {
    unsigned int acc = 0;
    int bits = 0, len = 0, i, pad = 0;
    for (i = 0; i < n; i++) {
        char c = in[i];
        int v;
        if (c == '\n' || c == '\r') continue;
        if (c == '=') { pad = 1; continue; }
        if (pad) return -1;                       /* data after the padding */
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= '2' && c <= '7') v = c - '2' + 26;
        else return -1;
        acc = (acc << 5) | (unsigned int)v;
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            if (len >= cap) return -1;
            out[len++] = (unsigned char)(acc >> bits);
            acc &= (1U << bits) - 1;
        }
    }
    return len;
}

/* ---- the commands ---- */
static char g_sm_in[FSOPS_FILE_MAX + 1];
static char g_sm_out[FSOPS_FILE_MAX * 2 + 2];

static void msg3(shsm_out_fn err, const char *cmd, const char *a, const char *m) {
    char t[224];
    int k = 0, j = 0;
    while (cmd[j] && k < 20) t[k++] = cmd[j++];
    t[k++] = ':'; t[k++] = ' ';
    for (j = 0; a && a[j] && k < 150; j++) t[k++] = a[j];
    if (m) { t[k++] = ':'; t[k++] = ' '; for (j = 0; m[j] && k < 220; j++) t[k++] = m[j]; }
    t[k] = 0;
    err(t);
}

static int parse_tab(const char *s, int *tab) {
    int v = 0;
    if (!*s) return -1;
    while (*s) {
        if (*s < '0' || *s > '9') return -1;
        v = v * 10 + (*s - '0');
        if (v > SHSM_TAB_MAX) return -1;
        s++;
    }
    if (v < 1) return -1;
    *tab = v;
    return 0;
}

static void utoa10(unsigned int v, char *o) {
    char t[12];
    int n = 0, i;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    for (i = 0; i < n; i++) o[i] = t[n - 1 - i];
    o[n] = 0;
}

static int run_sums(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
                    shsm_out_fn out, shsm_out_fn err) {
    static const char *const names[9] = { "md5sum", "sha1sum", "cksum", "", "", "", "sha512sum", "sha384sum", "b2sum" };
    int i, rc = 0;
    if (argc < 1) { msg3(err, names[prog], "fichier attendu", 0); return 1; }
    if (argc > SHSM_FILES_MAX) { msg3(err, names[prog], "trop de fichiers (borne 8)", 0); return 1; }
    for (i = 0; i < argc; i++) {
        char path[FSOPS_PATH_MAX], line[288], num[12];
        unsigned char dig[64];
        int n, k = 0, j;
        fsops_resolve(cwd, args[i], path, FSOPS_PATH_MAX);
        n = fsops_read(io, path, g_sm_in, FSOPS_FILE_MAX);
        if (n < 0) { msg3(err, names[prog], args[i], "introuvable"); rc = 1; continue; }
        if (prog == SHSM_CKSUM) {
            utoa10(shsm_cksum((const unsigned char *)g_sm_in, n), num);
            for (j = 0; num[j]; j++) line[k++] = num[j];
            line[k++] = ' ';
            utoa10((unsigned int)n, num);
            for (j = 0; num[j]; j++) line[k++] = num[j];
            line[k++] = ' ';
        } else {
            char hex[129];
            if (prog == SHSM_B2SUM) { shsm_blake2b((const unsigned char *)g_sm_in, n, dig); shsm_hex(dig, 64, hex); }
            else if (prog == SHSM_SHA512SUM) { wf_sha512((const uint8_t *)g_sm_in, (uint32_t)n, dig); shsm_hex(dig, 64, hex); }
            else if (prog == SHSM_SHA384SUM) { wf_sha384((const uint8_t *)g_sm_in, (uint32_t)n, dig); shsm_hex(dig, 48, hex); }
            else if (prog == SHSM_MD5SUM) { shsm_md5((const unsigned char *)g_sm_in, n, dig); shsm_hex(dig, 16, hex); }
            else { shsm_sha1((const unsigned char *)g_sm_in, n, dig); shsm_hex(dig, 20, hex); }
            for (j = 0; hex[j]; j++) line[k++] = hex[j];
            line[k++] = ' '; line[k++] = ' ';
        }
        for (j = 0; args[i][j] && k < 284; j++) line[k++] = args[i][j];
        line[k++] = '\n';
        line[k] = 0;
        out(line);
    }
    return rc;
}

/* base32 [-d] [-w N] FILE; a decoded text that holds a NUL byte is cut
 * there when printed (the shell prints C strings) */
static int run_b32(const fsops_io_t *io, const char *cwd, char args[][128], int argc,
                   shsm_out_fn out, shsm_out_fn err) {
    char path[FSOPS_PATH_MAX];
    int i, dec = 0, wrap = 76, file = -1, n, r;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (!sm_strcmp(a, "-d")) dec = 1;
        else if (a[0] == '-' && a[1] == 'w') {
            const char *v = a[2] ? a + 2 : (i + 1 < argc ? args[++i] : "");
            int w = 0;
            if (!*v) { msg3(err, "base32", "-w: largeur manquante", 0); return 1; }
            for (; *v; v++) {
                if (*v < '0' || *v > '9' || w > 100000) { msg3(err, "base32", "-w: largeur invalide", 0); return 1; }
                w = w * 10 + (*v - '0');
            }
            wrap = w;
        } else if (a[0] == '-' && a[1]) { msg3(err, "base32", a, "option inconnue"); return 1; }
        else if (file < 0) file = i;
        else { msg3(err, "base32", "un seul fichier", 0); return 1; }
    }
    if (file < 0) { msg3(err, "base32", "fichier attendu", 0); return 1; }
    fsops_resolve(cwd, args[file], path, FSOPS_PATH_MAX);
    n = fsops_read(io, path, g_sm_in, FSOPS_FILE_MAX);
    if (n < 0) { msg3(err, "base32", args[file], "introuvable"); return 1; }
    if (dec) {
        r = shsm_b32_decode(g_sm_in, n, (unsigned char *)g_sm_out, (int)sizeof(g_sm_out) - 1);
        if (r < 0) { msg3(err, "base32", args[file], "entree invalide"); return 1; }
        g_sm_out[r] = 0;
    } else {
        r = shsm_b32_encode((const unsigned char *)g_sm_in, n, wrap, g_sm_out, (int)sizeof(g_sm_out));
        if (r < 0) { msg3(err, "base32", args[file], "sortie trop longue"); return 1; }
    }
    out(g_sm_out);
    return 0;
}

int shsm_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             shsm_out_fn out, shsm_out_fn err) {
    const char *cmd = prog == SHSM_EXPAND ? "expand" : "unexpand";
    char path[FSOPS_PATH_MAX];
    int i, tab = 8, flag = 0, file = -1, n, r;
    if (prog < 0 || prog >= SHSM_COUNT) return 1;
    if (prog <= SHSM_CKSUM || prog == SHSM_SHA512SUM || prog == SHSM_SHA384SUM || prog == SHSM_B2SUM)
        return run_sums(io, cwd, prog, args, argc, out, err);
    if (prog == SHSM_BASE32) return run_b32(io, cwd, args, argc, out, err);
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (a[0] == '-' && a[1] == 't') {
            const char *v = a[2] ? a + 2 : (i + 1 < argc ? args[++i] : "");
            if (parse_tab(v, &tab) < 0) { msg3(err, cmd, "-t: largeur invalide (1 a 64)", 0); return 1; }
            if (prog == SHSM_UNEXPAND) flag = 1;   /* -t implies -a (GNU) */
        } else if (prog == SHSM_EXPAND && !sm_strcmp(a, "-i")) flag = 1;
        else if (prog == SHSM_UNEXPAND && !sm_strcmp(a, "-a")) flag = 1;
        else if (a[0] == '-' && a[1]) { msg3(err, cmd, a, "option inconnue"); return 1; }
        else if (file < 0) file = i;
        else { msg3(err, cmd, "un seul fichier", 0); return 1; }
    }
    if (file < 0) { msg3(err, cmd, "fichier attendu", 0); return 1; }
    fsops_resolve(cwd, args[file], path, FSOPS_PATH_MAX);
    n = fsops_read(io, path, g_sm_in, FSOPS_FILE_MAX);
    if (n < 0) { msg3(err, cmd, args[file], "introuvable"); return 1; }
    if (prog == SHSM_EXPAND) r = shsm_expand(g_sm_in, n, tab, flag, g_sm_out, (int)sizeof(g_sm_out));
    else r = shsm_unexpand(g_sm_in, n, tab, flag, g_sm_out, (int)sizeof(g_sm_out));
    if (r < 0) { msg3(err, cmd, args[file], "sortie trop longue"); return 1; }
    out(g_sm_out);
    (void)sm_strlen;
    return 0;
}
