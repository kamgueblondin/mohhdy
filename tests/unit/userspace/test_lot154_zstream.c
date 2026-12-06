/* Lot 154 (US-031): the streaming DEFLATE codec behind the Lot 154
 * CompressionStream and DecompressionStream (wf_zstream.c: a resumable
 * inflater; wf_deflate.c: a segment encoder). Every test is written by
 * hand. The decoder is checked against the Lot 153 one-shot decoder on
 * the same streams, against streams built here around raw DEFLATE data
 * (gzip headers with every optional field, stored blocks, fixed blocks
 * written bit by bit) and against two small streams made by zlib 1.3
 * (Python zlib.compress, levels 1 and 9), under every way of cutting the
 * input and the output: one byte at a time, odd piece sizes, an output
 * buffer of one byte. The encoder is checked by decoding what it writes
 * with both decoders, and for its streaming shape: bytes come out
 * before the end, no call writes more than WF_ZENC_OUT_MAX bytes and
 * matches reach back into the previous segment. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdint.h>
#include "wf_deflate.h"

#define BIG 300000
static uint8_t g_src[BIG], g_cmp[BIG + BIG / 8 + 4096], g_out[BIG + 64], g_ref[BIG + 64];
static wf_zinf_t g_zi;
static wf_zenc_t g_ze;

/* deterministic fillers: text with repeats, noise, runs */
static uint32_t g_seed;
static uint32_t rnd(void) { g_seed = g_seed * 1103515245u + 12345u; return g_seed >> 8; }

static void fill_text(uint8_t *p, int n, uint32_t seed) {
    static const char *const w[] = { "lorem ", "ipsum ", "dolor ", "sit ", "amet, ", "mohhdy ", "kernel ", "stream ",
                                     "window ", "huffman\n", "deflate ", "inflate ", "page ", "chunk " };
    int k = 0;
    g_seed = seed;
    while (k < n) {
        const char *s = w[rnd() % 14];
        while (*s && k < n) p[k++] = (uint8_t)*s++;
    }
}

static void fill_noise(uint8_t *p, int n, uint32_t seed) {
    int k;
    g_seed = seed;
    for (k = 0; k < n; k++) p[k] = (uint8_t)rnd();
}

static void fill_mixed(uint8_t *p, int n, uint32_t seed) {
    int k = 0;
    g_seed = seed;
    while (k < n) {
        int kind = (int)(rnd() % 3), len = 1 + (int)(rnd() % 3000), j;
        uint8_t b = (uint8_t)rnd();
        for (j = 0; j < len && k < n; j++, k++) p[k] = kind == 0 ? b : kind == 1 ? (uint8_t)rnd() : (uint8_t)('a' + j % 26);
    }
}

/* decodes in[0..n) feeding pieces of `piece` bytes (0: growing odd
 * sizes) into an output of `ocap` bytes at a time. Returns the final
 * wf_zinf_run code; *outn the bytes written, *usedn the bytes taken. */
static int inflate_cut(int fmt, const uint8_t *in, int n, int piece, int ocap, uint8_t *out, int outmax, int *outn, int *usedn) {
    int pos = 0, op = 0, rc = WF_ZI_MORE, step = 1;
    wf_zinf_init(&g_zi, fmt);
    for (;;) {
        int take = piece ? piece : step, used = 0, got = 0, cap = ocap;
        if (take > n - pos) take = n - pos;
        if (cap > outmax - op) cap = outmax - op;
        rc = wf_zinf_run(&g_zi, in + pos, take, &used, out + op, cap, &got);
        pos += used;
        op += got;
        if (!piece) step = step * 3 % 1013 + 1;
        if (rc == WF_ZI_ERR || rc == WF_ZI_END) break;
        if (rc == WF_ZI_MORE && pos >= n) break;
        if (rc == WF_ZI_FULL && op >= outmax) break;
    }
    *outn = op;
    *usedn = pos;
    return rc;
}

/* the whole decode must give want[0..wn) and end exactly at n */
static void expect_inflate(int fmt, const uint8_t *in, int n, const uint8_t *want, int wn, int piece, int ocap) {
    int on = 0, un = 0, rc = inflate_cut(fmt, in, n, piece, ocap, g_out, (int)sizeof(g_out), &on, &un);
    TEST_ASSERT_EQUAL(WF_ZI_END, rc);
    TEST_ASSERT_EQUAL(wn, on);
    TEST_ASSERT_EQUAL(n, un);
    TEST_ASSERT_EQUAL(0, g_zi.junk);
    TEST_ASSERT_TRUE(memcmp(g_out, want, (size_t)wn) == 0);
    TEST_ASSERT_EQUAL((uint32_t)wn, g_zi.total_out);
}

/* compresses src[0..n) with the streaming encoder in writes of `piece`
 * bytes; returns the stream length in g_cmp (-1 and g_enc_bad counted
 * when a call breaks its contract). *early: bytes written before
 * wf_zenc_finish. */
static int g_enc_bad;
static int deflate_stream(int fmt, const uint8_t *src, int n, int piece, int *early) {
    int pos = 0, cn = 0, got;
    wf_zenc_init(&g_ze, fmt);
    while (pos < n) {
        int used = 0, take = n - pos < piece ? n - pos : piece;
        got = wf_zenc_write(&g_ze, src + pos, take, &used, g_cmp + cn, WF_ZENC_OUT_MAX);
        if (got < 0 || got > WF_ZENC_OUT_MAX || (used <= 0 && take > 0)) { g_enc_bad++; return -1; }
        cn += got;
        pos += used;
    }
    if (early) *early = cn;
    got = wf_zenc_finish(&g_ze, g_cmp + cn, WF_ZENC_OUT_MAX);
    if (got <= 0) { g_enc_bad++; return -1; }
    return cn + got;
}

/* ---- decoder against the one-shot decoder ---- */

static void test_zs_inflate_matches_oneshot(void) {
    static const int sizes[] = { 0, 1, 2, 100, 32767, 32768, 32769, 65536 + 17, 150000 };
    int fmt, i, piece;
    for (fmt = 0; fmt < 3; fmt++) {
        for (i = 0; i < (int)(sizeof(sizes) / sizeof(sizes[0])); i++) {
            int n = sizes[i], cn, rn = 0;
            fill_mixed(g_src, n, 77u + (uint32_t)i);
            cn = wf_z_compress(fmt, g_src, n, g_cmp, (int)sizeof(g_cmp));
            TEST_ASSERT_TRUE(cn > 0);
            TEST_ASSERT_EQUAL(WF_Z_OK, wf_z_decompress(fmt, g_cmp, cn, g_ref, (int)sizeof(g_ref), &rn));
            TEST_ASSERT_EQUAL(n, rn);
            for (piece = 0; piece <= 4096; piece = piece ? piece * 8 : 1) {
                expect_inflate(fmt, g_cmp, cn, g_ref, rn, piece, 65536);
            }
            if (n <= 32769) expect_inflate(fmt, g_cmp, cn, g_ref, rn, 0, 1);
            expect_inflate(fmt, g_cmp, cn, g_ref, rn, 0, 13);
        }
    }
}

/* ---- streams made by zlib ---- */

/* zlib.compress(b"Mohhdy OS " * 40 + b"streams!", 9) and level 1 of
 * the same 408 bytes (Python 3, zlib 1.3) */
static const uint8_t zl9[] = {
    0x78, 0xda, 0xf3, 0xcd, 0xcf, 0xc8, 0x48, 0xa9, 0x54, 0xf0, 0x0f, 0x56, 0xf0, 0x1d, 0x65, 0x0d,
    0x02, 0x56, 0x71, 0x49, 0x51, 0x6a, 0x62, 0x6e, 0xb1, 0x22, 0x00, 0xa6, 0x68, 0x86, 0xd9
};
static const uint8_t zl1[] = {
    0x78, 0x01, 0xf3, 0xcd, 0xcf, 0xc8, 0x48, 0xa9, 0x54, 0xf0, 0x0f, 0x56, 0xf0, 0x1d, 0x65, 0x0d,
    0x82, 0x30, 0x28, 0x2e, 0x29, 0x4a, 0x4d, 0xcc, 0x2d, 0x56, 0x04, 0x00, 0xa6, 0x68, 0x86, 0xd9
};

static int zlib_text(uint8_t *p) {
    int k = 0, i;
    for (i = 0; i < 40; i++) { memcpy(p + k, "Mohhdy OS ", 10); k += 10; }
    memcpy(p + k, "streams!", 8);
    return k + 8;
}

static void test_zs_inflate_zlib_vectors(void) {
    int n = zlib_text(g_src), piece;
    for (piece = 1; piece <= 64; piece *= 2) {
        expect_inflate(WF_Z_ZLIB, zl9, (int)sizeof(zl9), g_src, n, piece, 7);
        expect_inflate(WF_Z_ZLIB, zl1, (int)sizeof(zl1), g_src, n, piece, 1);
    }
    /* the same stream read as raw DEFLATE (skipping the two header
     * bytes, leaving the four check bytes as junk) */
    {
        int on = 0, un = 0;
        TEST_ASSERT_EQUAL(WF_ZI_END, inflate_cut(WF_Z_RAW, zl9 + 2, (int)sizeof(zl9) - 2, 5, 64, g_out, (int)sizeof(g_out), &on, &un));
        TEST_ASSERT_EQUAL(n, on);
        TEST_ASSERT_TRUE(un + g_zi.junk <= (int)sizeof(zl9) - 2);
        TEST_ASSERT_TRUE(un < (int)sizeof(zl9) - 2 || g_zi.junk > 0);
    }
}

/* ---- streams built by hand ---- */

/* a bit writer for hand-made blocks (LSB first, as DEFLATE) */
typedef struct { uint8_t *p; int n; uint32_t bb; int bc; } bw_t;
static void bw_put(bw_t *w, uint32_t v, int bits) {
    w->bb |= v << w->bc;
    w->bc += bits;
    while (w->bc >= 8) { w->p[w->n++] = (uint8_t)w->bb; w->bb >>= 8; w->bc -= 8; }
}
static void bw_flush(bw_t *w) { if (w->bc) { w->p[w->n++] = (uint8_t)w->bb; w->bb = 0; w->bc = 0; } }
/* Huffman codes go MSB first */
static void bw_code(bw_t *w, uint32_t code, int len) {
    uint32_t r = 0;
    int i;
    for (i = 0; i < len; i++) r |= ((code >> i) & 1u) << (len - 1 - i);
    bw_put(w, r, len);
}
/* fixed literal/length code of a symbol */
static void bw_fixed_lit(bw_t *w, int sym) {
    if (sym < 144) bw_code(w, 0x30u + (uint32_t)sym, 8);
    else if (sym < 256) bw_code(w, 0x190u + (uint32_t)(sym - 144), 9);
    else if (sym < 280) bw_code(w, (uint32_t)(sym - 256), 7);
    else bw_code(w, 0xC0u + (uint32_t)(sym - 280), 8);
}

static void put32le(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

/* a fixed block: "abc" then a match (length 10, distance 3) then
 * "Z", end of block: "abcabcabcabcaZ" */
static int fixed_block(uint8_t *p, int final) {
    bw_t w = { p, 0, 0, 0 };
    bw_put(&w, final ? 1u : 0u, 1);
    bw_put(&w, 1, 2);
    bw_fixed_lit(&w, 'a');
    bw_fixed_lit(&w, 'b');
    bw_fixed_lit(&w, 'c');
    bw_fixed_lit(&w, 264);        /* length 10 */
    bw_code(&w, 2, 5);            /* distance code 2: distance 3 */
    bw_fixed_lit(&w, 'Z');
    bw_fixed_lit(&w, 256);
    bw_flush(&w);
    return w.n;
}

static void test_zs_inflate_handmade_blocks(void) {
    static const char want[] = "abcabcabcabcaZ";
    uint8_t s[64];
    int n = fixed_block(s, 1), piece;
    for (piece = 1; piece <= 8; piece++) expect_inflate(WF_Z_RAW, s, n, (const uint8_t *)want, 14, piece, 1);
    /* stored block, then the fixed block, both inside one raw stream */
    {
        uint8_t t[80];
        uint8_t full[32];
        int k = 0;
        t[k++] = 0x00;                       /* BFINAL 0, BTYPE 00, padding */
        t[k++] = 5; t[k++] = 0; t[k++] = 0xFA; t[k++] = 0xFF;
        memcpy(t + k, "12345", 5); k += 5;
        k += fixed_block(t + k, 1);
        memcpy(full, "12345", 5);
        memcpy(full + 5, want, 14);
        for (piece = 1; piece <= 9; piece += 2) expect_inflate(WF_Z_RAW, t, k, full, 19, piece, 3);
    }
    /* an empty stored final block */
    {
        static const uint8_t e[] = { 0x01, 0x00, 0x00, 0xFF, 0xFF };
        expect_inflate(WF_Z_RAW, e, 5, (const uint8_t *)"", 0, 1, 1);
    }
}

/* gzip around raw data with FTEXT, FEXTRA, FNAME, FCOMMENT and FHCRC */
static int gzip_full(uint8_t *g, const uint8_t *raw, int rn, const uint8_t *data, int dn, int flags) {
    int k = 0;
    g[k++] = 0x1f; g[k++] = 0x8b; g[k++] = 8; g[k++] = (uint8_t)flags;
    put32le(g + k, 0x12345678u); k += 4;
    g[k++] = 2; g[k++] = 3;
    if (flags & 4) { g[k++] = 6; g[k++] = 0; memcpy(g + k, "AB\2\0hi", 6); k += 6; }
    if (flags & 8) { memcpy(g + k, "notes.txt", 10); k += 10; }
    if (flags & 16) { memcpy(g + k, "made by hand", 13); k += 13; }
    if (flags & 2) { uint32_t c = wf_crc32(0, g, k); g[k++] = (uint8_t)c; g[k++] = (uint8_t)(c >> 8); }
    memcpy(g + k, raw, (size_t)rn); k += rn;
    put32le(g + k, wf_crc32(0, data, dn)); k += 4;
    put32le(g + k, (uint32_t)dn); k += 4;
    return k;
}

static void test_zs_inflate_gzip_headers(void) {
    static uint8_t raw[4096], g[4200];
    int n = 3000, rn, flags, piece;
    fill_text(g_src, n, 5);
    rn = wf_z_compress(WF_Z_RAW, g_src, n, raw, (int)sizeof(raw));
    TEST_ASSERT_TRUE(rn > 0);
    for (flags = 0; flags < 32; flags++) {
        int gn = gzip_full(g, raw, rn, g_src, n, flags), rn2 = 0;
        TEST_ASSERT_EQUAL(WF_Z_OK, wf_z_decompress(WF_Z_GZIP, g, gn, g_ref, (int)sizeof(g_ref), &rn2));
        for (piece = 1; piece <= 23; piece += 11) expect_inflate(WF_Z_GZIP, g, gn, g_src, n, piece, 512);
    }
    /* a wrong header CRC */
    {
        int gn = gzip_full(g, raw, rn, g_src, n, 2 | 8), on = 0, un = 0;
        g[10 + 10] ^= 1;
        TEST_ASSERT_EQUAL(WF_ZI_ERR, inflate_cut(WF_Z_GZIP, g, gn, 3, 64, g_out, (int)sizeof(g_out), &on, &un));
    }
}

/* ---- errors ---- */

static int run_all(int fmt, const uint8_t *in, int n, int piece) {
    int on = 0, un = 0;
    return inflate_cut(fmt, in, n, piece, 4096, g_out, (int)sizeof(g_out), &on, &un);
}

static void test_zs_inflate_errors(void) {
    static uint8_t c[2048];
    int n = 1500, cn, piece;
    fill_text(g_src, n, 9);
    for (piece = 1; piece <= 1000; piece *= 10) {
        /* zlib: bad method, bad FCHECK, preset dictionary, bad Adler-32 */
        cn = wf_z_compress(WF_Z_ZLIB, g_src, n, c, (int)sizeof(c));
        c[0] = 0x79;
        TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_ZLIB, c, cn, piece));
        c[0] = 0x78; c[1] ^= 1;
        TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_ZLIB, c, cn, piece));
        c[1] ^= 1;
        c[cn - 1] ^= 0x40;
        TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_ZLIB, c, cn, piece));
        TEST_ASSERT_TRUE(wf_zinf_error(g_zi.err)[0] != 0);
        c[cn - 1] ^= 0x40;
        TEST_ASSERT_EQUAL(WF_ZI_END, run_all(WF_Z_ZLIB, c, cn, piece));
        {
            static const uint8_t dict[] = { 0x78, 0xbb, 0, 0, 0, 1, 0x03, 0x00 };
            TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_ZLIB, dict, 8, piece));
        }
        /* gzip: bad magic, bad method, reserved flag, bad CRC, bad size */
        cn = wf_z_compress(WF_Z_GZIP, g_src, n, c, (int)sizeof(c));
        c[1] = 0x8c;
        TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_GZIP, c, cn, piece));
        c[1] = 0x8b; c[2] = 7;
        TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_GZIP, c, cn, piece));
        c[2] = 8; c[3] = 0x20;
        TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_GZIP, c, cn, piece));
        c[3] = 0;
        c[cn - 8] ^= 1;
        TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_GZIP, c, cn, piece));
        c[cn - 8] ^= 1;
        c[cn - 4] ^= 1;
        TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_GZIP, c, cn, piece));
        c[cn - 4] ^= 1;
        TEST_ASSERT_EQUAL(WF_ZI_END, run_all(WF_Z_GZIP, c, cn, piece));
    }
    /* raw: block type 3, stored LEN/NLEN mismatch, distance before the
     * start, a length symbol 286 */
    {
        static const uint8_t bt3[] = { 0x07, 0x00 };
        static const uint8_t st[] = { 0x01, 0x05, 0x00, 0xFA, 0xFE, 'x' };
        uint8_t far[16], bad286[16];
        bw_t w = { far, 0, 0, 0 };
        TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_RAW, bt3, 2, 1));
        TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_RAW, st, 6, 1));
        bw_put(&w, 1, 1); bw_put(&w, 1, 2);
        bw_fixed_lit(&w, 'q');
        bw_fixed_lit(&w, 257);
        bw_code(&w, 4, 5);            /* distance 5..6: only 1 byte exists */
        bw_put(&w, 0, 1);
        bw_fixed_lit(&w, 256);
        bw_flush(&w);
        TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_RAW, far, w.n, 1));
        w.p = bad286; w.n = 0; w.bb = 0; w.bc = 0;
        bw_put(&w, 1, 1); bw_put(&w, 1, 2);
        bw_fixed_lit(&w, 286);
        bw_fixed_lit(&w, 256);
        bw_flush(&w);
        TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_RAW, bad286, w.n, 1));
    }
    /* a dynamic block whose code lengths are over-subscribed */
    {
        uint8_t d[32];
        bw_t w = { d, 0, 0, 0 };
        int i;
        bw_put(&w, 1, 1); bw_put(&w, 2, 2);
        bw_put(&w, 0, 5); bw_put(&w, 0, 5); bw_put(&w, 15, 4);   /* hlit 257, hdist 1, hclen 19 */
        for (i = 0; i < 19; i++) bw_put(&w, 1, 3);               /* 19 codes of length 1 */
        bw_flush(&w);
        TEST_ASSERT_EQUAL(WF_ZI_ERR, run_all(WF_Z_RAW, d, w.n, 1));
    }
}

static void test_zs_inflate_truncated_and_junk(void) {
    static uint8_t c[4096];
    int n = 2500, cn, cut, fmt;
    fill_mixed(g_src, n, 31);
    for (fmt = 0; fmt < 3; fmt++) {
        cn = wf_z_compress(fmt, g_src, n, c, (int)sizeof(c) - 8);
        /* every cut before the end leaves the decoder waiting */
        for (cut = 0; cut < cn; cut += cn / 37 + 1) {
            int on = 0, un = 0;
            TEST_ASSERT_EQUAL(WF_ZI_MORE, inflate_cut(fmt, c, cut, 7, 1024, g_out, (int)sizeof(g_out), &on, &un));
            TEST_ASSERT_EQUAL(cut, un);
            TEST_ASSERT_TRUE(on <= n);
            TEST_ASSERT_TRUE(memcmp(g_out, g_src, (size_t)on) == 0);
        }
        /* bytes after the end are not taken, whatever the piece size */
        memcpy(c + cn, "JUNKJUNK", 8);
        {
            int piece;
            for (piece = 1; piece <= 64; piece *= 4) {
                int on = 0, un = 0;
                TEST_ASSERT_EQUAL(WF_ZI_END, inflate_cut(fmt, c, cn + 8, piece, 1024, g_out, (int)sizeof(g_out), &on, &un));
                TEST_ASSERT_EQUAL(n, on);
                TEST_ASSERT_TRUE(un < cn + 8 || g_zi.junk > 0);
                TEST_ASSERT_TRUE(un <= cn);
            }
        }
        /* a call after the end takes nothing */
        {
            int used = 9, got = 9;
            TEST_ASSERT_EQUAL(WF_ZI_END, wf_zinf_run(&g_zi, c, 4, &used, g_out, 16, &got));
            TEST_ASSERT_EQUAL(0, used);
            TEST_ASSERT_EQUAL(0, got);
        }
    }
    /* an error stays: the next call reports it again */
    {
        static const uint8_t bt3[] = { 0x07, 0x00, 0x00 };
        int used, got;
        wf_zinf_init(&g_zi, WF_Z_RAW);
        TEST_ASSERT_EQUAL(WF_ZI_ERR, wf_zinf_run(&g_zi, bt3, 3, &used, g_out, 16, &got));
        TEST_ASSERT_EQUAL(WF_ZI_ERR, wf_zinf_run(&g_zi, bt3, 3, &used, g_out, 16, &got));
        TEST_ASSERT_TRUE(strlen(wf_zinf_error(g_zi.err)) > 3);
    }
}

/* a long stream: 4 MiB of output decoded through a 4 KiB buffer, far
 * more than the Lot 153 one-shot bound */
static void test_zs_inflate_long_stream(void) {
    static uint8_t blk[40000];
    uint32_t want_crc = 0, got_crc = 0, total = 0;
    int rounds, cn, early = 0;
    fill_text(g_src, 32768, 3);
    /* the encoder: 128 writes of the same 32 KiB */
    wf_zenc_init(&g_ze, WF_Z_GZIP);
    wf_zinf_init(&g_zi, WF_Z_GZIP);
    for (rounds = 0; rounds < 128; rounds++) {
        int used = 0, got;
        got = wf_zenc_write(&g_ze, g_src, 32768, &used, blk, WF_ZENC_OUT_MAX);
        TEST_ASSERT_EQUAL(32768, used);
        want_crc = wf_crc32(want_crc, g_src, 32768);
        early += got;
        /* feed what came out straight into the decoder */
        {
            int pos = 0;
            while (pos < got) {
                int u = 0, p = 0, rc = wf_zinf_run(&g_zi, blk + pos, got - pos, &u, g_out, 4096, &p);
                TEST_ASSERT_TRUE(rc == WF_ZI_MORE || rc == WF_ZI_FULL);
                got_crc = wf_crc32(got_crc, g_out, p);
                total += (uint32_t)p;
                pos += u;
            }
        }
    }
    /* output came out before the end, much smaller than the input */
    TEST_ASSERT_TRUE(early > 0);
    TEST_ASSERT_TRUE(early < 128 * 32768 / 4);
    /* bytes decoded so far: all but at most one segment */
    TEST_ASSERT_TRUE(total + 32768u >= 127u * 32768u);
    cn = wf_zenc_finish(&g_ze, blk, WF_ZENC_OUT_MAX);
    TEST_ASSERT_TRUE(cn > 0);
    {
        int pos = 0, rc = WF_ZI_MORE;
        while (rc != WF_ZI_END) {
            int u = 0, p = 0;
            rc = wf_zinf_run(&g_zi, blk + pos, cn - pos, &u, g_out, 4096, &p);
            TEST_ASSERT_TRUE(rc != WF_ZI_ERR);
            got_crc = wf_crc32(got_crc, g_out, p);
            total += (uint32_t)p;
            pos += u;
            if (rc == WF_ZI_MORE) break;
        }
        TEST_ASSERT_EQUAL(WF_ZI_END, rc);
        TEST_ASSERT_EQUAL(cn, pos);
    }
    TEST_ASSERT_EQUAL(128u * 32768u, total);
    TEST_ASSERT_EQUAL(want_crc, got_crc);
}

/* ---- encoder ---- */

static void test_zs_deflate_roundtrip(void) {
    static const int sizes[] = { 0, 1, 31, 32767, 32768, 32769, 98304, 200001 };
    int fmt, i, pi;
    static const int pieces[] = { 1, 1000, 32768, 70000 };
    for (fmt = 0; fmt < 3; fmt++) {
        for (i = 0; i < (int)(sizeof(sizes) / sizeof(sizes[0])); i++) {
            int n = sizes[i];
            if (i % 3 == 0) fill_text(g_src, n, (uint32_t)i);
            else if (i % 3 == 1) fill_mixed(g_src, n, (uint32_t)i);
            else fill_noise(g_src, n, (uint32_t)i);
            for (pi = 0; pi < 4; pi++) {
                int cn, rn = 0;
                if (pieces[pi] == 1 && n > 40000) continue;
                cn = deflate_stream(fmt, g_src, n, pieces[pi], 0);
                TEST_ASSERT_EQUAL(WF_Z_OK, wf_z_decompress(fmt, g_cmp, cn, g_ref, (int)sizeof(g_ref), &rn));
                TEST_ASSERT_EQUAL(n, rn);
                TEST_ASSERT_TRUE(memcmp(g_ref, g_src, (size_t)n) == 0);
                expect_inflate(fmt, g_cmp, cn, g_src, n, 0, 4096);
            }
        }
    }
}

static void test_zs_deflate_streaming_shape(void) {
    int n = 5 * 32768 + 100, cn, early = 0, rn = 0;
    fill_text(g_src, n, 11);
    cn = deflate_stream(WF_Z_ZLIB, g_src, n, 4096, &early);
    /* every full segment came out before finish, the rest after */
    TEST_ASSERT_EQUAL(6, g_ze.segments);
    TEST_ASSERT_TRUE(early > 0);
    TEST_ASSERT_TRUE(early < cn);
    TEST_ASSERT_EQUAL(WF_Z_OK, wf_z_decompress(WF_Z_ZLIB, g_cmp, cn, g_ref, (int)sizeof(g_ref), &rn));
    TEST_ASSERT_EQUAL(n, rn);
    /* the text compresses well: matches reach across segments */
    TEST_ASSERT_TRUE(cn < n / 3);
    /* a segment that repeats the previous one (shifted by 1000 bytes,
     * as the farthest distance is 32767) costs little more than its
     * 1000 fresh bytes: the matches point into the history */
    {
        int c1, c2;
        fill_noise(g_src, 32768, 4);
        memcpy(g_src + 32768, g_src + 1000, 31768);
        fill_noise(g_src + 32768 + 31768, 1000, 6);
        c1 = deflate_stream(WF_Z_RAW, g_src, 32768, 32768, 0);
        c2 = deflate_stream(WF_Z_RAW, g_src, 65536, 32768, 0);
        TEST_ASSERT_TRUE(c1 > 32000);
        TEST_ASSERT_TRUE(c2 - c1 < 2500);
        expect_inflate(WF_Z_RAW, g_cmp, c2, g_src, 65536, 0, 999);
    }
}

static void test_zs_deflate_edges(void) {
    int used, got;
    /* empty input gives the same bytes as zlib level 6 */
    {
        static const uint8_t want_zlib[] = { 0x78, 0x9c, 0x03, 0x00, 0x00, 0x00, 0x00, 0x01 };
        int cn = deflate_stream(WF_Z_ZLIB, g_src, 0, 1, 0);
        TEST_ASSERT_EQUAL(8, cn);
        TEST_ASSERT_TRUE(memcmp(g_cmp, want_zlib, 8) == 0);
    }
    /* a too small output buffer is refused without losing input */
    wf_zenc_init(&g_ze, WF_Z_RAW);
    fill_noise(g_src, 32768, 2);
    got = wf_zenc_write(&g_ze, g_src, 32768, &used, g_cmp, 100);
    TEST_ASSERT_EQUAL(-1, got);
    /* after finish, writes are refused */
    wf_zenc_init(&g_ze, WF_Z_RAW);
    TEST_ASSERT_TRUE(wf_zenc_finish(&g_ze, g_cmp, WF_ZENC_OUT_MAX) > 0);
    TEST_ASSERT_EQUAL(-1, wf_zenc_write(&g_ze, g_src, 1, &used, g_cmp, WF_ZENC_OUT_MAX));
    TEST_ASSERT_EQUAL(-1, wf_zenc_finish(&g_ze, g_cmp, WF_ZENC_OUT_MAX));
    /* the states hold no pointer: a copy goes on where the original was */
    {
        static wf_zenc_t copy;
        static wf_zinf_t icopy;
        int cn = 0, n = 70000, rn = 0, pos = 0;
        fill_text(g_src, n, 8);
        wf_zenc_init(&g_ze, WF_Z_GZIP);
        got = wf_zenc_write(&g_ze, g_src, 40000, &used, g_cmp, WF_ZENC_OUT_MAX);
        TEST_ASSERT_TRUE(got >= 0);
        cn += got;
        pos += used;
        memcpy(&copy, &g_ze, sizeof(copy));
        memset(&g_ze, 0x5A, sizeof(g_ze));
        while (pos < n) {
            got = wf_zenc_write(&copy, g_src + pos, n - pos, &used, g_cmp + cn, WF_ZENC_OUT_MAX);
            TEST_ASSERT_TRUE(got >= 0);
            cn += got;
            pos += used;
        }
        cn += wf_zenc_finish(&copy, g_cmp + cn, WF_ZENC_OUT_MAX);
        TEST_ASSERT_EQUAL(WF_Z_OK, wf_z_decompress(WF_Z_GZIP, g_cmp, cn, g_ref, (int)sizeof(g_ref), &rn));
        TEST_ASSERT_EQUAL(n, rn);
        /* the decoder too */
        {
            int u = 0, p = 0, op = 0, rc;
            wf_zinf_init(&g_zi, WF_Z_GZIP);
            rc = wf_zinf_run(&g_zi, g_cmp, cn / 2, &u, g_out, (int)sizeof(g_out), &p);
            TEST_ASSERT_EQUAL(WF_ZI_MORE, rc);
            op = p;
            memcpy(&icopy, &g_zi, sizeof(icopy));
            memset(&g_zi, 0xA5, sizeof(g_zi));
            rc = wf_zinf_run(&icopy, g_cmp + u, cn - u, &u, g_out + op, (int)sizeof(g_out) - op, &p);
            TEST_ASSERT_EQUAL(WF_ZI_END, rc);
            TEST_ASSERT_EQUAL(n, op + p);
            TEST_ASSERT_TRUE(memcmp(g_out, g_src, (size_t)n) == 0);
        }
    }
}

/* no encoder call above broke its contract (deflate_stream counts) */
static void test_zs_encoder_contract(void) { TEST_ASSERT_EQUAL(0, g_enc_bad); }

int main(void) {
    unity_init();
    RUN_TEST(test_zs_inflate_matches_oneshot);
    RUN_TEST(test_zs_inflate_zlib_vectors);
    RUN_TEST(test_zs_inflate_handmade_blocks);
    RUN_TEST(test_zs_inflate_gzip_headers);
    RUN_TEST(test_zs_inflate_errors);
    RUN_TEST(test_zs_inflate_truncated_and_junk);
    RUN_TEST(test_zs_inflate_long_stream);
    RUN_TEST(test_zs_deflate_roundtrip);
    RUN_TEST(test_zs_deflate_streaming_shape);
    RUN_TEST(test_zs_deflate_edges);
    RUN_TEST(test_zs_encoder_contract);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
