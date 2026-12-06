/* test_lot153_gzip.c - Lot 153: the shell commands gzip, gunzip and zcat
 * (userspace/shell_gzip.c) over the mock VFS of the fsops tests. The
 * console shell and the desktop terminal run the same functions. */
#include "../../framework/unity.h"
#include "mockfs.h"
#include <stdio.h>
#include <string.h>
#include "shell_gzip.h"
#include "wf_deflate.h"

static char g_outbuf[8192];
static char g_errbuf[1024];

static void cap_out(const char *s) { strncat(g_outbuf, s, sizeof(g_outbuf) - strlen(g_outbuf) - 1); }
static void cap_err(const char *s) {
    strncat(g_errbuf, s, sizeof(g_errbuf) - strlen(g_errbuf) - 1);
    strncat(g_errbuf, "\n", sizeof(g_errbuf) - strlen(g_errbuf) - 1);
}

/* runs "prog a b c" (words split on spaces) in /home */
static int sh(int prog, const char *line) {
    char args[6][128];
    int n = 0, k = 0;
    g_outbuf[0] = 0;
    g_errbuf[0] = 0;
    while (*line && n < 6) {
        if (*line == ' ') { if (k) { args[n++][k] = 0; k = 0; } line++; continue; }
        if (k < 127) args[n][k++] = *line;
        line++;
    }
    if (k && n < 6) args[n++][k] = 0;
    return shz_run(&mfs_io, "/home", prog, args, n, cap_out, cap_err);
}

static int file_len(const char *p) {
    int i = mfs_find(p);
    return i < 0 ? -1 : mfs[i].len;
}

static void test_gzip_replaces_file(void) {
    mfs_reset();
    TEST_ASSERT_EQUAL(0, sh(SHZ_GZIP, "notes.txt"));
    TEST_ASSERT_EQUAL_STRING("gzip ok notes.txt.gz 16 -> 41 octets (-156%)\n", g_outbuf);
    TEST_ASSERT_TRUE(mfs_find("/home/notes.txt") < 0);
    TEST_ASSERT_EQUAL(41, file_len("/home/notes.txt.gz"));
    /* the stored name follows the header */
    TEST_ASSERT_EQUAL(8, (unsigned char)mfs[mfs_find("/home/notes.txt.gz")].data[3]);
}

static void test_gzip_keep_and_exists(void) {
    mfs_reset();
    TEST_ASSERT_EQUAL(0, sh(SHZ_GZIP, "-k notes.txt"));
    TEST_ASSERT_TRUE(mfs_find("/home/notes.txt") >= 0);
    TEST_ASSERT_EQUAL(1, sh(SHZ_GZIP, "notes.txt"));
    TEST_ASSERT_EQUAL_STRING("gzip: notes.txt.gz: existe deja\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, sh(SHZ_GZIP, "notes.txt.gz"));
    TEST_ASSERT_EQUAL_STRING("gzip: notes.txt.gz: a deja le suffixe .gz\n", g_errbuf);
}

static void test_gunzip_restores(void) {
    char back[64];
    mfs_reset();
    TEST_ASSERT_EQUAL(0, sh(SHZ_GZIP, "notes.txt"));
    TEST_ASSERT_EQUAL(0, sh(SHZ_GUNZIP, "notes.txt.gz"));
    TEST_ASSERT_EQUAL_STRING("gunzip ok notes.txt 16 octets\n", g_outbuf);
    TEST_ASSERT_TRUE(mfs_find("/home/notes.txt.gz") < 0);
    TEST_ASSERT_EQUAL(16, fsops_read(&mfs_io, "/home/notes.txt", back, 64));
    TEST_ASSERT_EQUAL_MEMORY("ligne 1\nligne 2\n", back, 16);
}

static void test_gunzip_dest_and_keep(void) {
    char back[64];
    mfs_reset();
    mfs_add("/home/out", 1, 0, 0);
    TEST_ASSERT_EQUAL(0, sh(SHZ_GZIP, "notes.txt"));
    TEST_ASSERT_EQUAL(0, sh(SHZ_GUNZIP, "-k notes.txt.gz copie.txt"));
    TEST_ASSERT_EQUAL_STRING("gunzip ok copie.txt 16 octets\n", g_outbuf);
    TEST_ASSERT_TRUE(mfs_find("/home/notes.txt.gz") >= 0);
    TEST_ASSERT_EQUAL(16, fsops_read(&mfs_io, "/home/copie.txt", back, 64));
    /* into a directory: the name without .gz */
    TEST_ASSERT_EQUAL(0, sh(SHZ_GUNZIP, "-k notes.txt.gz out"));
    TEST_ASSERT_EQUAL(16, file_len("/home/out/notes.txt"));
    TEST_ASSERT_EQUAL(1, sh(SHZ_GUNZIP, "-k notes.txt.gz copie.txt"));
    TEST_ASSERT_EQUAL_STRING("gunzip: copie.txt: existe deja\n", g_errbuf);
}

static void test_zcat_prints(void) {
    mfs_reset();
    TEST_ASSERT_EQUAL(0, sh(SHZ_GZIP, "-k notes.txt"));
    TEST_ASSERT_EQUAL(0, sh(SHZ_ZCAT, "notes.txt.gz"));
    TEST_ASSERT_EQUAL_STRING("ligne 1\nligne 2\n", g_outbuf);
    /* a missing final newline is added; a NUL byte shows as '.' */
    mfs_add("/home/b.bin", 0, "a\0b", 3);
    TEST_ASSERT_EQUAL(0, sh(SHZ_GZIP, "b.bin"));
    TEST_ASSERT_EQUAL(0, sh(SHZ_ZCAT, "/home/b.bin.gz"));
    TEST_ASSERT_EQUAL_STRING("a.b\n", g_outbuf);
}

static void test_zcat_long_text_in_pieces(void) {
    static char text[3000];
    int i;
    mfs_reset();
    for (i = 0; i < 3000; i++) text[i] = (char)(i % 61 == 60 ? '\n' : 'a' + i % 26);
    mfs_add("/home/long.txt", 0, text, 3000);
    TEST_ASSERT_EQUAL(0, sh(SHZ_GZIP, "long.txt"));
    TEST_ASSERT_EQUAL(0, sh(SHZ_ZCAT, "long.txt.gz"));
    TEST_ASSERT_EQUAL(3001, (int)strlen(g_outbuf));
    TEST_ASSERT_EQUAL_MEMORY(text, g_outbuf, 3000);
}

static void test_list_and_test(void) {
    static char text[4000];
    int i;
    mfs_reset();
    for (i = 0; i < 4000; i++) text[i] = "abcabcabd\n"[i % 10];
    mfs_add("/home/rep.txt", 0, text, 4000);
    TEST_ASSERT_EQUAL(0, sh(SHZ_GZIP, "rep.txt"));
    TEST_ASSERT_TRUE(file_len("/home/rep.txt.gz") < 100);
    TEST_ASSERT_EQUAL(0, sh(SHZ_GZIP, "-l rep.txt.gz"));
    TEST_ASSERT_TRUE(strstr(g_outbuf, "original 4000 ratio 9") != 0);
    TEST_ASSERT_TRUE(strstr(g_outbuf, "% nom rep.txt\n") != 0);
    TEST_ASSERT_EQUAL(0, sh(SHZ_GZIP, "-t rep.txt.gz"));
    TEST_ASSERT_EQUAL_STRING("gzip ok rep.txt.gz intact (4000 octets)\n", g_outbuf);
}

static void test_corrupt_and_not_gzip(void) {
    int i;
    mfs_reset();
    TEST_ASSERT_EQUAL(0, sh(SHZ_GZIP, "notes.txt"));
    i = mfs_find("/home/notes.txt.gz");
    mfs[i].data[mfs[i].len - 6] ^= 0x40;      /* inside the CRC */
    TEST_ASSERT_EQUAL(1, sh(SHZ_GZIP, "-t notes.txt.gz"));
    TEST_ASSERT_EQUAL_STRING("gzip: notes.txt.gz: donnees corrompues\n", g_errbuf);
    mfs[i].len -= 4;
    TEST_ASSERT_EQUAL(1, sh(SHZ_GUNZIP, "notes.txt.gz"));
    TEST_ASSERT_EQUAL_STRING("gunzip: notes.txt.gz: flux tronque\n", g_errbuf);
    TEST_ASSERT_TRUE(mfs_find("/home/notes.txt.gz") >= 0);   /* kept on error */
    TEST_ASSERT_TRUE(mfs_find("/home/notes.txt") < 0);
    mfs_add("/home/plain.gz", 0, "hello", 5);
    TEST_ASSERT_EQUAL(1, sh(SHZ_ZCAT, "plain.gz"));
    TEST_ASSERT_EQUAL_STRING("zcat: plain.gz: pas au format gzip\n", g_errbuf);
}

static void test_errors_and_usage(void) {
    mfs_reset();
    TEST_ASSERT_EQUAL(1, sh(SHZ_GZIP, ""));
    TEST_ASSERT_EQUAL_STRING("gzip: usage gzip [-k] [-l] [-t] <fichier>\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, sh(SHZ_GZIP, "-x notes.txt"));
    TEST_ASSERT_EQUAL(1, sh(SHZ_GZIP, "-l -t notes.txt"));
    TEST_ASSERT_EQUAL(1, sh(SHZ_ZCAT, "-k notes.txt.gz"));
    TEST_ASSERT_EQUAL_STRING("zcat: usage zcat <fichier.gz>\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, sh(SHZ_GZIP, "absent.txt"));
    TEST_ASSERT_EQUAL_STRING("gzip: absent.txt: fichier introuvable\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, sh(SHZ_GZIP, "/home"));
    TEST_ASSERT_EQUAL_STRING("gzip: /home: est un repertoire\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, sh(SHZ_GUNZIP, "notes.txt"));
    TEST_ASSERT_EQUAL_STRING("gunzip: notes.txt: suffixe .gz inconnu\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, sh(SHZ_GUNZIP, "a.gz b c"));
    TEST_ASSERT_EQUAL_STRING("gunzip: usage gunzip [-k] <fichier.gz> [destination]\n", g_errbuf);
}

static void test_read_only_source(void) {
    mfs_reset();
    /* the initrd is read only: the .gz goes next to it only where writing is allowed */
    TEST_ASSERT_EQUAL(1, sh(SHZ_GZIP, "/ro/readme.txt"));
    TEST_ASSERT_EQUAL_STRING("gzip: readme.txt.gz: protege (initrd)\n", g_errbuf);
    TEST_ASSERT_TRUE(mfs_find("/ro/readme.txt") >= 0);
}

static void test_too_big(void) {
    static char big[FSOPS_FILE_MAX + 10];
    mfs_reset();
    memset(big, 'z', sizeof(big));
    mfs_add("/home/big.txt", 0, big, (int)sizeof(big));
    TEST_ASSERT_EQUAL(1, sh(SHZ_GZIP, "big.txt"));
    TEST_ASSERT_EQUAL_STRING("gzip: big.txt: fichier trop grand (64 Kio max)\n", g_errbuf);
}

static void test_decompressed_too_big(void) {
    static uint8_t big[100000], packed[2000];
    int c;
    mfs_reset();
    memset(big, 'z', sizeof(big));
    c = shz_gzip_member(big, (int)sizeof(big), "big", packed, (int)sizeof(packed));
    TEST_ASSERT_TRUE(c > 0 && c < 2000);
    mfs_add("/home/big.gz", 0, (const char *)packed, c);
    TEST_ASSERT_EQUAL(1, sh(SHZ_GUNZIP, "big.gz"));
    TEST_ASSERT_EQUAL_STRING("gunzip: big.gz: fichier decompresse trop grand (64 Kio max)\n", g_errbuf);
}

static void test_member_helpers(void) {
    uint8_t g[200], out[64];
    char name[32];
    int c, got = 0;
    c = shz_gzip_member((const uint8_t *)"abc", 3, "x.txt", g, (int)sizeof(g));
    TEST_ASSERT_TRUE(c > 0);
    TEST_ASSERT_EQUAL(0, shz_gzip_name(g, c, name, (int)sizeof(name)));
    TEST_ASSERT_EQUAL_STRING("x.txt", name);
    TEST_ASSERT_EQUAL(WF_Z_OK, wf_z_decompress(WF_Z_GZIP, g, c, out, 64, &got));
    TEST_ASSERT_EQUAL(3, got);
    c = shz_gzip_member((const uint8_t *)"abc", 3, "", g, (int)sizeof(g));
    TEST_ASSERT_EQUAL(0, g[3]);
    TEST_ASSERT_EQUAL(0, shz_gzip_name(g, c, name, (int)sizeof(name)));
    TEST_ASSERT_EQUAL_STRING("", name);
    TEST_ASSERT_EQUAL(-1, shz_gzip_name((const uint8_t *)"not gzip at all....", 19, name, 32));
    TEST_ASSERT_EQUAL(-1, shz_gzip_member((const uint8_t *)"abc", 3, "x", g, 10));
}

int main(void) {
    unity_init();
    RUN_TEST(test_gzip_replaces_file);
    RUN_TEST(test_gzip_keep_and_exists);
    RUN_TEST(test_gunzip_restores);
    RUN_TEST(test_gunzip_dest_and_keep);
    RUN_TEST(test_zcat_prints);
    RUN_TEST(test_zcat_long_text_in_pieces);
    RUN_TEST(test_list_and_test);
    RUN_TEST(test_corrupt_and_not_gzip);
    RUN_TEST(test_errors_and_usage);
    RUN_TEST(test_read_only_source);
    RUN_TEST(test_too_big);
    RUN_TEST(test_decompressed_too_big);
    RUN_TEST(test_member_helpers);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
