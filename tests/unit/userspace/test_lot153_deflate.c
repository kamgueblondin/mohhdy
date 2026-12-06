/* test_lot153_deflate.c - Lot 153: the DEFLATE encoder and the checked
 * zlib/gzip decoders of userspace/wf_deflate.c. The byte vectors of
 * other compressors were made with zlib (Python 3 zlib and gzip, node
 * v24 CompressionStream) and are decoded here; our own output is checked
 * by decoding it again, by its size and by the block kinds chosen. */
#include <string.h>
#include "../../framework/unity.h"
#include "wf_deflate.h"
#include "wf_inflate.h"

static uint8_t g_in[140000];
static uint8_t g_z[150000];
static uint8_t g_out[140000];

/* a reproducible pseudo random byte stream (LCG) */
static uint32_t g_seed;
static uint8_t rnd(void) {
    g_seed = g_seed * 1103515245u + 12345u;
    return (uint8_t)(g_seed >> 16);
}

/* compresses then decompresses; returns the compressed size, or -1
 * when the size passes the bound, -2 when the bytes do not come back */
static int roundtrip(int fmt, const uint8_t *in, int n) {
    int c, got = -1, rc;
    c = wf_z_compress(fmt, in, n, g_z, wf_z_bound(n));
    if (c <= 0 || c > wf_z_bound(n)) return -1;
    rc = wf_z_decompress(fmt, g_z, c, g_out, (int)sizeof(g_out), &got);
    if (rc != WF_Z_OK || got != n || (n && memcmp(in, g_out, (size_t)n) != 0)) return -2;
    return c;
}

static void text_input(int n) {
    static const char *words[8] = {"stream ", "window ", "the ", "deflate ", "of ", "a ", "block\n", "huffman "};
    int k = 0, w = 0;
    g_seed = 7;
    while (k < n) {
        const char *s = words[rnd() & 7];
        while (*s && k < n) g_in[k++] = (uint8_t)*s++;
        w++;
    }
    (void)w;
}

static void test_checksums(void) {
    TEST_ASSERT_EQUAL(0xCBF43926u, wf_crc32(0, (const uint8_t *)"123456789", 9));
    TEST_ASSERT_EQUAL(0x11E60398u, wf_adler32(1, (const uint8_t *)"Wikipedia", 9));
    TEST_ASSERT_EQUAL(0u, wf_crc32(0, (const uint8_t *)"", 0));
    TEST_ASSERT_EQUAL(1u, wf_adler32(1, (const uint8_t *)"", 0));
    /* running sums: two halves give the whole */
    TEST_ASSERT_EQUAL(wf_crc32(0, (const uint8_t *)"123456789", 9),
                            wf_crc32(wf_crc32(0, (const uint8_t *)"1234", 4), (const uint8_t *)"56789", 5));
    TEST_ASSERT_EQUAL(wf_adler32(1, (const uint8_t *)"Wikipedia", 9),
                            wf_adler32(wf_adler32(1, (const uint8_t *)"Wiki", 4), (const uint8_t *)"pedia", 5));
}

static void test_adler_long_input(void) {
    /* 0xff bytes overflow a naive 32-bit sum after a few thousand bytes */
    uint32_t a = 1, b = 0;
    int i;
    memset(g_in, 0xff, 100000);
    for (i = 0; i < 100000; i++) { a = (a + 0xffu) % 65521u; b = (b + a) % 65521u; }
    TEST_ASSERT_EQUAL((b << 16) | a, wf_adler32(1, g_in, 100000));
}

static void test_format_names(void) {
    TEST_ASSERT_EQUAL(WF_Z_GZIP, wf_z_format("gzip", 4));
    TEST_ASSERT_EQUAL(WF_Z_ZLIB, wf_z_format("deflate", 7));
    TEST_ASSERT_EQUAL(WF_Z_RAW, wf_z_format("deflate-raw", 11));
    TEST_ASSERT_EQUAL(-1, wf_z_format("deflate-ra", 10));
    TEST_ASSERT_EQUAL(-1, wf_z_format("GZIP", 4));
    TEST_ASSERT_EQUAL(-1, wf_z_format("br", 2));
    TEST_ASSERT_EQUAL(-1, wf_z_format("", 0));
    TEST_ASSERT_EQUAL(-1, wf_z_format("gzipx", 5));
}

/* empty input: the same bytes as zlib and node */
static void test_empty_matches_zlib(void) {
    static const uint8_t raw[] = {3, 0};
    static const uint8_t zl[] = {120, 156, 3, 0, 0, 0, 0, 1};
    static const uint8_t gz[] = {31, 139, 8, 0, 0, 0, 0, 0, 0, 3, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    TEST_ASSERT_EQUAL(2, wf_z_compress(WF_Z_RAW, g_in, 0, g_z, 64));
    TEST_ASSERT_EQUAL_MEMORY(raw, g_z, 2);
    TEST_ASSERT_EQUAL(8, wf_z_compress(WF_Z_ZLIB, g_in, 0, g_z, 64));
    TEST_ASSERT_EQUAL_MEMORY(zl, g_z, 8);
    TEST_ASSERT_EQUAL(20, wf_z_compress(WF_Z_GZIP, g_in, 0, g_z, 64));
    TEST_ASSERT_EQUAL_MEMORY(gz, g_z, 20);
}

static void test_gzip_header_and_trailer(void) {
    int c = wf_z_compress(WF_Z_GZIP, (const uint8_t *)"hello", 5, g_z, 100);
    uint32_t crc = wf_crc32(0, (const uint8_t *)"hello", 5);
    TEST_ASSERT_TRUE(c > 18);
    TEST_ASSERT_EQUAL(0x1f, g_z[0]);
    TEST_ASSERT_EQUAL(0x8b, g_z[1]);
    TEST_ASSERT_EQUAL(8, g_z[2]);
    TEST_ASSERT_EQUAL(0, g_z[3]);
    TEST_ASSERT_EQUAL(3, g_z[9]);
    TEST_ASSERT_EQUAL((uint8_t)crc, g_z[c - 8]);
    TEST_ASSERT_EQUAL((uint8_t)(crc >> 24), g_z[c - 5]);
    TEST_ASSERT_EQUAL(5, g_z[c - 4]);
    TEST_ASSERT_EQUAL(0, g_z[c - 1]);
}

static void test_zlib_header_and_trailer(void) {
    int c = wf_z_compress(WF_Z_ZLIB, (const uint8_t *)"Wikipedia", 9, g_z, 100);
    TEST_ASSERT_TRUE(c > 6);
    TEST_ASSERT_EQUAL(0x78, g_z[0]);
    TEST_ASSERT_EQUAL(0x9c, g_z[1]);
    TEST_ASSERT_EQUAL(0, ((g_z[0] << 8) | g_z[1]) % 31);
    /* the Adler-32 big endian at the end */
    TEST_ASSERT_EQUAL(0x11, g_z[c - 4]);
    TEST_ASSERT_EQUAL(0xE6, g_z[c - 3]);
    TEST_ASSERT_EQUAL(0x03, g_z[c - 2]);
    TEST_ASSERT_EQUAL(0x98, g_z[c - 1]);
}

static void test_short_input_uses_fixed_block(void) {
    wf_z_stats_t st;
    TEST_ASSERT_TRUE(roundtrip(WF_Z_RAW, (const uint8_t *)"hello hello hello hello", 23) > 0);
    wf_z_last_stats(&st);
    TEST_ASSERT_EQUAL(0, st.blocks[0]);
    TEST_ASSERT_EQUAL(1, st.blocks[1]);
    TEST_ASSERT_EQUAL(0, st.blocks[2]);
    TEST_ASSERT_TRUE(st.matches >= 1);
}

static void test_random_input_is_stored(void) {
    wf_z_stats_t st;
    int i, c;
    g_seed = 99;
    for (i = 0; i < 100000; i++) g_in[i] = rnd();
    c = roundtrip(WF_Z_GZIP, g_in, 100000);
    TEST_ASSERT_TRUE(c > 0);
    TEST_ASSERT_TRUE(c > 0);
    wf_z_last_stats(&st);
    TEST_ASSERT_TRUE(st.blocks[0] >= 1);
    TEST_ASSERT_EQUAL(0, st.blocks[2]);
    /* stored costs 5 bytes per 64 KiB chunk plus the wrapper */
    TEST_ASSERT_TRUE(c <= 100000 + 18 + 5 * 8);
}

static void test_text_uses_dynamic_blocks(void) {
    wf_z_stats_t st;
    int c;
    text_input(120000);
    c = roundtrip(WF_Z_ZLIB, g_in, 120000);
    TEST_ASSERT_TRUE(c > 0);
    TEST_ASSERT_TRUE(c > 0);
    wf_z_last_stats(&st);
    TEST_ASSERT_TRUE(st.blocks[2] >= 1);
    TEST_ASSERT_EQUAL(0, st.blocks[0]);
    /* eight words drawn at random: about 3 bits each, well under a third */
    TEST_ASSERT_TRUE(c < 120000 / 3);
    TEST_ASSERT_TRUE(st.matches > 1000);
}

static void test_runs_and_max_match(void) {
    wf_z_stats_t st;
    int c;
    memset(g_in, 'x', 100000);
    c = roundtrip(WF_Z_RAW, g_in, 100000);
    TEST_ASSERT_TRUE(c > 0);
    TEST_ASSERT_TRUE(c > 0);
    wf_z_last_stats(&st);
    /* one literal, then matches of 258 at distance 1 */
    TEST_ASSERT_TRUE(c < 400);
    TEST_ASSERT_TRUE(st.matches >= 100000 / 258);
    TEST_ASSERT_EQUAL(1, st.literals);
}

static void test_window_limit(void) {
    int i;
    /* 40000 random bytes twice: the copy is beyond the 32 KiB window */
    g_seed = 5;
    for (i = 0; i < 40000; i++) g_in[i] = g_in[40000 + i] = rnd();
    TEST_ASSERT_TRUE(roundtrip(WF_Z_RAW, g_in, 80000) > 79000);
    /* 30000 random bytes twice: the copy is inside the window */
    g_seed = 6;
    for (i = 0; i < 30000; i++) g_in[i] = g_in[30000 + i] = rnd();
    TEST_ASSERT_TRUE(roundtrip(WF_Z_RAW, g_in, 60000) < 31000);
}

static void test_many_blocks(void) {
    int i, c;
    wf_z_stats_t st;
    /* more symbols than one block holds: text with fresh bytes mixed in */
    g_seed = 11;
    text_input(130000);
    for (i = 0; i < 130000; i += 7) g_in[i] = rnd();
    c = roundtrip(WF_Z_GZIP, g_in, 130000);
    TEST_ASSERT_TRUE(c > 0);
    TEST_ASSERT_TRUE(c > 0);
    wf_z_last_stats(&st);
    TEST_ASSERT_TRUE(st.blocks[0] + st.blocks[1] + st.blocks[2] >= 2);
    TEST_ASSERT_TRUE(c < 130000);
}

static void test_all_byte_values(void) {
    int i;
    for (i = 0; i < 256 * 40; i++) g_in[i] = (uint8_t)(i * 31 + (i >> 8));
    TEST_ASSERT_TRUE(roundtrip(WF_Z_RAW, g_in, 256 * 40) > 0);
    TEST_ASSERT_TRUE(roundtrip(WF_Z_ZLIB, g_in, 256 * 40) > 0);
    TEST_ASSERT_TRUE(roundtrip(WF_Z_GZIP, g_in, 256 * 40) > 0);
}

static void test_every_small_length(void) {
    int n, f;
    g_seed = 3;
    for (n = 0; n < 600; n++) g_in[n] = (uint8_t)("abcab"[rnd() % 5]);
    for (f = 0; f < 3; f++)
        for (n = 0; n <= 600; n += 7) TEST_ASSERT_TRUE(roundtrip(f, g_in, n) > 0);
}

static void test_output_too_small(void) {
    text_input(5000);
    TEST_ASSERT_EQUAL(-1, wf_z_compress(WF_Z_GZIP, g_in, 5000, g_z, 30));
    TEST_ASSERT_EQUAL(-1, wf_z_compress(WF_Z_RAW, g_in, 5000, g_z, 0));
    TEST_ASSERT_EQUAL(-1, wf_z_compress(7, g_in, 10, g_z, 100));
    TEST_ASSERT_EQUAL(-1, wf_z_compress(WF_Z_RAW, g_in, -1, g_z, 100));
}

/* zlib level 9 of a sentence (Python zlib.compress(s, 9)) */
static void test_decode_zlib_vector(void) {
    static const uint8_t z9[] = {120,218,11,201,72,85,40,44,205,76,206,86,72,42,202,47,207,83,72,203,175,80,200,42,205,45,40,86,200,47,75,45,82,40,1,74,231,36,86,85,42,164,228,167,235,41,132,144,160,24,0,174,209,32,47};
    static const char want[] = "The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog.";
    int got = 0;
    TEST_ASSERT_EQUAL(WF_Z_OK, wf_z_decompress(WF_Z_ZLIB, z9, (int)sizeof(z9), g_out, 1000, &got));
    TEST_ASSERT_EQUAL((int)strlen(want), got);
    TEST_ASSERT_EQUAL_MEMORY(want, g_out, (size_t)got);
}

/* a stored block (zlib level 0) */
static void test_decode_stored_vector(void) {
    static const uint8_t z0[] = {120,1,1,7,0,248,255,115,116,111,114,101,100,33,11,239,2,179};
    int got = 0;
    TEST_ASSERT_EQUAL(WF_Z_OK, wf_z_decompress(WF_Z_ZLIB, z0, (int)sizeof(z0), g_out, 100, &got));
    TEST_ASSERT_EQUAL(7, got);
    TEST_ASSERT_EQUAL_MEMORY("stored!", g_out, 7);
}

/* gzip with FEXTRA, FNAME, FCOMMENT and a header CRC */
static void test_decode_gzip_optional_fields(void) {
    uint8_t g[] = {31,139,8,30,0,0,0,0,0,255,3,0,97,98,99,110,46,116,120,116,0,110,111,116,101,0,169,2,203,200,84,40,201,72,45,74,5,0,236,118,163,227,8,0,0,0};
    int got = 0;
    TEST_ASSERT_EQUAL(WF_Z_OK, wf_z_decompress(WF_Z_GZIP, g, (int)sizeof(g), g_out, 100, &got));
    TEST_ASSERT_EQUAL(8, got);
    TEST_ASSERT_EQUAL_MEMORY("hi there", g_out, 8);
    /* a wrong header CRC */
    g[26] ^= 1;
    TEST_ASSERT_EQUAL(WF_Z_DATA, wf_z_decompress(WF_Z_GZIP, g, (int)sizeof(g), g_out, 100, &got));
}

/* node's gzip of "hello" and its broken variants, with node's codes */
static const uint8_t k_hello[] = {31,139,8,0,0,0,0,0,0,3,203,72,205,201,201,7,0,134,166,16,54,5,0,0,0};

static void test_decode_node_gzip(void) {
    int got = 0;
    TEST_ASSERT_EQUAL(WF_Z_OK, wf_z_decompress(WF_Z_GZIP, k_hello, (int)sizeof(k_hello), g_out, 100, &got));
    TEST_ASSERT_EQUAL(5, got);
    TEST_ASSERT_EQUAL_MEMORY("hello", g_out, 5);
    /* the raw body of the same stream */
    TEST_ASSERT_EQUAL(WF_Z_OK, wf_z_decompress(WF_Z_RAW, k_hello + 10, 7, g_out, 100, &got));
    TEST_ASSERT_EQUAL(5, got);
}

static void test_every_prefix_is_truncated(void) {
    int n, got;
    for (n = 0; n < (int)sizeof(k_hello); n++)
        TEST_ASSERT_EQUAL(WF_Z_BUF, wf_z_decompress(WF_Z_GZIP, k_hello, n, g_out, 100, &got));
}

static void test_corrupt_streams(void) {
    uint8_t b[sizeof(k_hello)];
    int got;
    static const uint8_t junk4[] = {1, 2, 3, 4};
    static const uint8_t ff[] = {255, 255, 255};
    TEST_ASSERT_EQUAL(WF_Z_DATA, wf_z_decompress(WF_Z_GZIP, junk4, 4, g_out, 100, &got));
    TEST_ASSERT_EQUAL(WF_Z_DATA, wf_z_decompress(WF_Z_ZLIB, junk4, 4, g_out, 100, &got));
    TEST_ASSERT_EQUAL(WF_Z_DATA, wf_z_decompress(WF_Z_RAW, ff, 3, g_out, 100, &got));
    /* a CRC off by one */
    memcpy(b, k_hello, sizeof(b));
    b[20] ^= 1;
    TEST_ASSERT_EQUAL(WF_Z_DATA, wf_z_decompress(WF_Z_GZIP, b, (int)sizeof(b), g_out, 100, &got));
    /* a wrong length */
    memcpy(b, k_hello, sizeof(b));
    b[21] = 6;
    TEST_ASSERT_EQUAL(WF_Z_DATA, wf_z_decompress(WF_Z_GZIP, b, (int)sizeof(b), g_out, 100, &got));
    /* a reserved flag */
    memcpy(b, k_hello, sizeof(b));
    b[3] = 0x20;
    TEST_ASSERT_EQUAL(WF_Z_DATA, wf_z_decompress(WF_Z_GZIP, b, (int)sizeof(b), g_out, 100, &got));
    /* method 9 */
    memcpy(b, k_hello, sizeof(b));
    b[2] = 9;
    TEST_ASSERT_EQUAL(WF_Z_DATA, wf_z_decompress(WF_Z_GZIP, b, (int)sizeof(b), g_out, 100, &got));
}

static void test_zlib_header_errors(void) {
    static const uint8_t bad_check[] = {0x78, 0x9d, 1, 2};
    static const uint8_t one[] = {0x78};
    static const uint8_t dict[] = {0x78, 0xbb, 0, 0, 0, 0};
    static const uint8_t window[] = {0x88, 0x1d};
    static const uint8_t ok[] = {120, 156, 203, 72, 205, 201, 201, 7, 0, 6, 44, 2, 21};
    static const uint8_t bad_adler[] = {120, 156, 203, 72, 205, 201, 201, 7, 0, 6, 44, 2, 22};
    int got;
    TEST_ASSERT_EQUAL(WF_Z_DATA, wf_z_decompress(WF_Z_ZLIB, bad_check, 4, g_out, 100, &got));
    TEST_ASSERT_EQUAL(WF_Z_BUF, wf_z_decompress(WF_Z_ZLIB, one, 1, g_out, 100, &got));
    TEST_ASSERT_EQUAL(WF_Z_DATA, wf_z_decompress(WF_Z_ZLIB, dict, 6, g_out, 100, &got));
    TEST_ASSERT_EQUAL(WF_Z_DATA, wf_z_decompress(WF_Z_ZLIB, window, 2, g_out, 100, &got));
    TEST_ASSERT_EQUAL(WF_Z_OK, wf_z_decompress(WF_Z_ZLIB, ok, (int)sizeof(ok), g_out, 100, &got));
    TEST_ASSERT_EQUAL_MEMORY("hello", g_out, 5);
    TEST_ASSERT_EQUAL(WF_Z_DATA, wf_z_decompress(WF_Z_ZLIB, bad_adler, (int)sizeof(bad_adler), g_out, 100, &got));
}

static void test_trailing_junk(void) {
    uint8_t b[2 * sizeof(k_hello)];
    static const uint8_t raw_junk[] = {203, 72, 205, 201, 201, 7, 0, 1};
    int got;
    memcpy(b, k_hello, sizeof(k_hello));
    memcpy(b + sizeof(k_hello), k_hello, sizeof(k_hello));
    /* a second gzip member counts as junk, as in node's DecompressionStream */
    TEST_ASSERT_EQUAL(WF_Z_JUNK, wf_z_decompress(WF_Z_GZIP, b, (int)sizeof(b), g_out, 100, &got));
    TEST_ASSERT_EQUAL(5, got);
    TEST_ASSERT_EQUAL(WF_Z_JUNK, wf_z_decompress(WF_Z_RAW, raw_junk, 8, g_out, 100, &got));
}

static void test_output_full(void) {
    int c, got = 0;
    memset(g_in, 'q', 5000);
    c = wf_z_compress(WF_Z_GZIP, g_in, 5000, g_z, (int)sizeof(g_z));
    TEST_ASSERT_EQUAL(WF_Z_FULL, wf_z_decompress(WF_Z_GZIP, g_z, c, g_out, 4999, &got));
    TEST_ASSERT_TRUE(got <= 4999);
    TEST_ASSERT_EQUAL(WF_Z_OK, wf_z_decompress(WF_Z_GZIP, g_z, c, g_out, 5000, &got));
}

static void test_inflate_ex_status(void) {
    int used = -1, st = -1, n;
    n = wf_inflate_ex(k_hello + 10, 7, &used, g_out, 100, &st);
    TEST_ASSERT_EQUAL(0, st);
    TEST_ASSERT_EQUAL(5, n);
    TEST_ASSERT_EQUAL(7, used);
    n = wf_inflate_ex(k_hello + 10, 3, &used, g_out, 100, &st);
    TEST_ASSERT_EQUAL(3, st);
    n = wf_inflate_ex(k_hello + 10, 7, &used, g_out, 2, &st);
    TEST_ASSERT_EQUAL(2, st);
    TEST_ASSERT_EQUAL(2, n);
}

static void test_strerror(void) {
    TEST_ASSERT_EQUAL_STRING("ok", wf_z_strerror(WF_Z_OK));
    TEST_ASSERT_EQUAL_STRING("donnees corrompues", wf_z_strerror(WF_Z_DATA));
    TEST_ASSERT_EQUAL_STRING("flux tronque", wf_z_strerror(WF_Z_BUF));
    TEST_ASSERT_EQUAL_STRING("donnees en trop apres la fin du flux", wf_z_strerror(WF_Z_JUNK));
    TEST_ASSERT_EQUAL_STRING("sortie trop grande", wf_z_strerror(WF_Z_FULL));
}

/* our output is read back by the HTTP body decoder of Lot 69 too */
static void test_http_decoder_reads_our_output(void) {
    int c, tr = 0, n;
    text_input(3000);
    c = wf_z_compress(WF_Z_GZIP, g_in, 3000, g_z, (int)sizeof(g_z));
    n = wf_decode_body_inplace(WF_ENC_GZIP, g_z, c, (int)sizeof(g_z), &tr);
    TEST_ASSERT_EQUAL(3000, n);
    TEST_ASSERT_EQUAL(0, tr);
    TEST_ASSERT_EQUAL_MEMORY(g_in, g_z, 3000);
    c = wf_z_compress(WF_Z_ZLIB, g_in, 3000, g_z, (int)sizeof(g_z));
    n = wf_decode_body_inplace(WF_ENC_DEFLATE, g_z, c, (int)sizeof(g_z), &tr);
    TEST_ASSERT_EQUAL(3000, n);
    TEST_ASSERT_EQUAL_MEMORY(g_in, g_z, 3000);
}

static void test_deterministic(void) {
    int a, b;
    text_input(20000);
    a = wf_z_compress(WF_Z_RAW, g_in, 20000, g_z, (int)sizeof(g_z));
    memcpy(g_out, g_z, (size_t)a);
    b = wf_z_compress(WF_Z_RAW, g_in, 20000, g_z, (int)sizeof(g_z));
    TEST_ASSERT_EQUAL(a, b);
    TEST_ASSERT_EQUAL_MEMORY(g_out, g_z, (size_t)a);
}

int main(void) {
    unity_init();
    RUN_TEST(test_checksums);
    RUN_TEST(test_adler_long_input);
    RUN_TEST(test_format_names);
    RUN_TEST(test_empty_matches_zlib);
    RUN_TEST(test_gzip_header_and_trailer);
    RUN_TEST(test_zlib_header_and_trailer);
    RUN_TEST(test_short_input_uses_fixed_block);
    RUN_TEST(test_random_input_is_stored);
    RUN_TEST(test_text_uses_dynamic_blocks);
    RUN_TEST(test_runs_and_max_match);
    RUN_TEST(test_window_limit);
    RUN_TEST(test_many_blocks);
    RUN_TEST(test_all_byte_values);
    RUN_TEST(test_every_small_length);
    RUN_TEST(test_output_too_small);
    RUN_TEST(test_decode_zlib_vector);
    RUN_TEST(test_decode_stored_vector);
    RUN_TEST(test_decode_gzip_optional_fields);
    RUN_TEST(test_decode_node_gzip);
    RUN_TEST(test_every_prefix_is_truncated);
    RUN_TEST(test_corrupt_streams);
    RUN_TEST(test_zlib_header_errors);
    RUN_TEST(test_trailing_junk);
    RUN_TEST(test_output_full);
    RUN_TEST(test_inflate_ex_status);
    RUN_TEST(test_strerror);
    RUN_TEST(test_http_decoder_reads_our_output);
    RUN_TEST(test_deterministic);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
