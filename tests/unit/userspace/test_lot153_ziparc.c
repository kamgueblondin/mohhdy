/* test_lot153_ziparc.c - Lot 153: the shell commands zip and unzip
 * (userspace/shell_zip.c) over the mock VFS: PKZIP headers, deflate and
 * stored members, listing, testing, extraction checks, corrupt archives,
 * and archives made by Python's zipfile (deflate, stored, bzip2). */
#include "../../framework/unity.h"
#include "mockfs.h"
#include <stdio.h>
#include <string.h>
#include "shell_zip.h"
#include "wf_deflate.h"
#include "lot153_py_zip.inc"

static char g_outbuf[8192];
static char g_errbuf[1024];

static void cap_out(const char *s) { strncat(g_outbuf, s, sizeof(g_outbuf) - strlen(g_outbuf) - 1); }
static void cap_err(const char *s) {
    strncat(g_errbuf, s, sizeof(g_errbuf) - strlen(g_errbuf) - 1);
    strncat(g_errbuf, "\n", sizeof(g_errbuf) - strlen(g_errbuf) - 1);
}

static int run(int prog, const char *line) {
    char args[12][128];
    int n = 0, k = 0;
    g_outbuf[0] = 0;
    g_errbuf[0] = 0;
    while (*line && n < 12) {
        if (*line == ' ') { if (k) { args[n++][k] = 0; k = 0; } line++; continue; }
        if (k < 127) args[n][k++] = *line;
        line++;
    }
    if (k && n < 12) args[n++][k] = 0;
    return shzip_run(&mfs_io, "/home", prog, args, n, cap_out, cap_err);
}

#define ZIP(l) run(SHZIP_ZIP, l)
#define UNZIP(l) run(SHZIP_UNZIP, l)

static unsigned g16(const unsigned char *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
static unsigned long g32(const unsigned char *p) { return g16(p) | ((unsigned long)g16(p + 2) << 16); }

static unsigned char *file_of(const char *p, int *len) {
    int i = mfs_find(p);
    if (i < 0) { *len = -1; return 0; }
    *len = mfs[i].len;
    return (unsigned char *)mfs[i].data;
}

static void docs_tree(void) {
    static char rep[400];
    int i;
    for (i = 0; i < 20; i++) memcpy(rep + i * 20, "repetition repetee\n.", 20);
    mfs_add("/home/docs", 1, 0, 0);
    mfs_add("/home/docs/rep.txt", 0, rep, 400);
    mfs_add("/home/docs/sub", 1, 0, 0);
    mfs_add("/home/docs/sub/c.txt", 0, "court\n", 6);
}

static void test_zip_one_file_headers(void) {
    unsigned char *a;
    int n;
    mfs_reset();
    TEST_ASSERT_EQUAL(0, ZIP("n.zip notes.txt"));
    TEST_ASSERT_EQUAL(0, strncmp(g_outbuf, "zip ok n.zip 1 entree ", 22));
    a = file_of("/home/n.zip", &n);
    /* "ligne 1\nligne 2\n" deflates to 13 bytes (unzip -lv: Defl:N 13) */
    TEST_ASSERT_TRUE((unsigned long)0x04034b50 == g32(a));
    TEST_ASSERT_EQUAL(8, g16(a + 8));
    TEST_ASSERT_EQUAL(0x0021, g16(a + 12));
    TEST_ASSERT_TRUE((unsigned long)0xec6af574UL == g32(a + 14));
    TEST_ASSERT_EQUAL(13, g32(a + 18));
    TEST_ASSERT_EQUAL(16, g32(a + 22));
    TEST_ASSERT_EQUAL(9, g16(a + 26));
    TEST_ASSERT_EQUAL_MEMORY("notes.txt", a + 30, 9);
    /* central directory, then the end record */
    TEST_ASSERT_TRUE((unsigned long)0x02014b50 == g32(a + 52));
    TEST_ASSERT_EQUAL(0, g32(a + 52 + 42));
    TEST_ASSERT_TRUE((0100644UL << 16) == g32(a + 52 + 38));
    TEST_ASSERT_EQUAL(129, n);
    TEST_ASSERT_TRUE((unsigned long)0x06054b50 == g32(a + n - 22));
    TEST_ASSERT_EQUAL(1, g16(a + n - 22 + 10));
    TEST_ASSERT_EQUAL(52, g32(a + n - 22 + 16));
    /* a 6-byte file does not shrink: stored */
    mfs_add("/home/c.txt", 0, "court\n", 6);
    TEST_ASSERT_EQUAL(0, ZIP("c.zip c.txt"));
    a = file_of("/home/c.zip", &n);
    TEST_ASSERT_EQUAL(0, g16(a + 8));
    TEST_ASSERT_EQUAL(6, g32(a + 18));
    TEST_ASSERT_EQUAL_MEMORY("court\n", a + 30 + 5, 6);
    TEST_ASSERT_EQUAL(30 + 5 + 6 + 46 + 5 + 22, n);
}

static void test_zip_tree_deflates_and_lists(void) {
    mfs_reset();
    docs_tree();
    TEST_ASSERT_EQUAL(0, ZIP("-r -v d.zip docs notes.txt"));
    TEST_ASSERT_NOT_NULL(strstr(g_outbuf, "a docs/\na docs/sub/\na docs/sub/c.txt (stocke)\na docs/rep.txt (deflate "));
    TEST_ASSERT_NOT_NULL(strstr(g_outbuf, "a notes.txt (deflate 18%)\nzip ok d.zip 5 entrees "));
    TEST_ASSERT_EQUAL(0, UNZIP("-l d.zip"));
    TEST_ASSERT_EQUAL_STRING("docs/\ndocs/sub/\ndocs/sub/c.txt 6\ndocs/rep.txt 400\nnotes.txt 16\nunzip ok 5 entrees\n",
                             g_outbuf);
    TEST_ASSERT_EQUAL(0, UNZIP("-t d.zip"));
    TEST_ASSERT_EQUAL_STRING("unzip ok d.zip intact (5 entrees)\n", g_outbuf);
}

static void test_unzip_round_trip(void) {
    char back[512];
    mfs_reset();
    docs_tree();
    mfs_add("/home/out", 1, 0, 0);
    TEST_ASSERT_EQUAL(0, ZIP("d.zip docs"));
    TEST_ASSERT_EQUAL(0, UNZIP("-v d.zip -d out"));
    TEST_ASSERT_EQUAL_STRING("x docs/\nx docs/sub/\nx docs/sub/c.txt\nx docs/rep.txt\n"
                             "unzip ok 4 entrees extraites dans /home/out\n", g_outbuf);
    TEST_ASSERT_EQUAL(400, fsops_read(&mfs_io, "/home/out/docs/rep.txt", back, 512));
    TEST_ASSERT_EQUAL_MEMORY(mfs[mfs_find("/home/docs/rep.txt")].data, back, 400);
    TEST_ASSERT_EQUAL(6, fsops_read(&mfs_io, "/home/out/docs/sub/c.txt", back, 512));
    /* again: nothing is overwritten */
    TEST_ASSERT_EQUAL(1, UNZIP("d.zip -d out"));
    TEST_ASSERT_EQUAL_STRING("unzip: docs/sub/c.txt: existe deja\n", g_errbuf);
}

static void test_python_archives(void) {
    char back[256];
    mfs_reset();
    TEST_ASSERT_EQUAL(0, mfs_add("/home/py.zip", 0, (const char *)PY_ZIP, (int)sizeof(PY_ZIP)));
    TEST_ASSERT_EQUAL(0, UNZIP("-l py.zip"));
    TEST_ASSERT_EQUAL_STRING("pz/\npz/deflated.txt 220\npz/stored.txt 7\nunzip ok 3 entrees\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, UNZIP("py.zip"));
    TEST_ASSERT_EQUAL_STRING("unzip ok 3 entrees extraites dans /home\n", g_outbuf);
    TEST_ASSERT_EQUAL(220, fsops_read(&mfs_io, "/home/pz/deflated.txt", back, 256));
    TEST_ASSERT_EQUAL_MEMORY("mohhdy zip mohhdy zip ", back, 22);
    TEST_ASSERT_EQUAL(7, fsops_read(&mfs_io, "/home/pz/stored.txt", back, 256));
    TEST_ASSERT_EQUAL(0, mfs_add("/home/bz.zip", 0, (const char *)PY_BZ2, (int)sizeof(PY_BZ2)));
    TEST_ASSERT_EQUAL(0, UNZIP("-l bz.zip"));
    TEST_ASSERT_EQUAL_STRING("b.txt 13\nunzip ok 1 entree\n", g_outbuf);
    TEST_ASSERT_EQUAL(1, UNZIP("bz.zip"));
    TEST_ASSERT_EQUAL_STRING("unzip: b.txt: methode 12 non geree\n", g_errbuf);
    TEST_ASSERT_TRUE(mfs_find("/home/b.txt") < 0);
}

/* rewrites the name of the only member (central and local) */
static void rename_member(unsigned char *a, int n, const char *name) {
    int cd = (int)g32(a + n - 22 + 16), nl = (int)g16(a + 26);
    TEST_ASSERT_EQUAL((int)strlen(name), nl);
    memcpy(a + 30, name, (size_t)nl);
    memcpy(a + cd + 46, name, (size_t)nl);
}

static void test_unsafe_names_and_corruption(void) {
    unsigned char *a;
    int n;
    mfs_reset();
    mfs_add("/home/evil.txt", 0, "x\n", 2);
    TEST_ASSERT_EQUAL(0, ZIP("e.zip evil.txt"));
    a = file_of("/home/e.zip", &n);
    rename_member(a, n, "../evilx");
    TEST_ASSERT_EQUAL(1, UNZIP("e.zip"));
    TEST_ASSERT_EQUAL_STRING("unzip: ../evilx: chemin refuse (absolu ou ..)\n", g_errbuf);
    rename_member(a, n, "/abs.txt");
    TEST_ASSERT_EQUAL(1, UNZIP("e.zip"));
    TEST_ASSERT_EQUAL_STRING("unzip: /abs.txt: chemin refuse (absolu ou ..)\n", g_errbuf);
    rename_member(a, n, "ab\\c.txt");
    TEST_ASSERT_EQUAL(1, UNZIP("e.zip"));
    TEST_ASSERT_EQUAL_STRING("unzip: ab\\c.txt: chemin refuse (absolu ou ..)\n", g_errbuf);
    TEST_ASSERT_EQUAL(0, UNZIP("-l e.zip"));          /* listing is harmless */
    rename_member(a, n, "evil.txt");
    /* a flipped data byte: the CRC catches it */
    a[30 + 8] ^= 1;
    TEST_ASSERT_EQUAL(1, UNZIP("-t e.zip"));
    TEST_ASSERT_EQUAL_STRING("unzip: evil.txt: crc incorrect\n", g_errbuf);
    a[30 + 8] ^= 1;
    /* encrypted flag */
    a[n - 22 - 46 - 8 + 8] |= 1;
    TEST_ASSERT_EQUAL(1, UNZIP("-t e.zip"));
    TEST_ASSERT_EQUAL_STRING("unzip: evil.txt: membre chiffre non gere\n", g_errbuf);
    /* not a zip, truncated */
    mfs_add("/home/t.zip", 0, "ceci n'est pas un zip, juste du texte\n", 38);
    TEST_ASSERT_EQUAL(1, UNZIP("-l t.zip"));
    TEST_ASSERT_EQUAL_STRING("unzip: t.zip: pas une archive zip\n", g_errbuf);
    mfs_reset();
    docs_tree();
    TEST_ASSERT_EQUAL(0, ZIP("d.zip docs"));
    a = file_of("/home/d.zip", &n);
    mfs[mfs_find("/home/d.zip")].len = n - 30;    /* the end record is cut */
    TEST_ASSERT_EQUAL(1, UNZIP("-l d.zip"));
    TEST_ASSERT_EQUAL_STRING("unzip: d.zip: pas une archive zip\n", g_errbuf);
    mfs[mfs_find("/home/d.zip")].len = n;
    a[g32(a + n - 22 + 16)] = 'X';                 /* central directory signature */
    TEST_ASSERT_EQUAL(1, UNZIP("-l d.zip"));
    TEST_ASSERT_EQUAL_STRING("unzip: d.zip: repertoire central corrompu\n", g_errbuf);
}

static void test_usage_and_errors(void) {
    mfs_reset();
    TEST_ASSERT_EQUAL(1, ZIP(""));
    TEST_ASSERT_EQUAL_STRING("zip: usage zip [-r] [-v] <archive.zip> <chemins...>\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, ZIP("x.zip"));
    TEST_ASSERT_EQUAL(1, ZIP("-q x.zip notes.txt"));
    TEST_ASSERT_EQUAL(1, UNZIP(""));
    TEST_ASSERT_EQUAL_STRING("unzip: usage unzip [-l|-t] [-v] <archive.zip> [-d dossier]\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, UNZIP("-l x.zip -d out"));
    TEST_ASSERT_EQUAL(1, UNZIP("x.zip -d"));
    TEST_ASSERT_EQUAL(1, UNZIP("a.zip b.zip"));
    TEST_ASSERT_EQUAL(1, ZIP("x.zip absent"));
    TEST_ASSERT_EQUAL_STRING("zip: absent: fichier introuvable\n", g_errbuf);
    TEST_ASSERT_TRUE(mfs_find("/home/x.zip") < 0);
    TEST_ASSERT_EQUAL(0, ZIP("x.zip notes.txt"));
    TEST_ASSERT_EQUAL(1, ZIP("x.zip notes.txt"));
    TEST_ASSERT_EQUAL_STRING("zip: x.zip: existe deja\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, ZIP("r.zip /"));
    TEST_ASSERT_EQUAL_STRING("zip: /: la racine ne s'archive pas\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, UNZIP("absent.zip"));
    TEST_ASSERT_EQUAL_STRING("unzip: absent.zip: fichier introuvable\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, UNZIP("x.zip -d nowhere"));
    TEST_ASSERT_EQUAL_STRING("unzip: nowhere: dossier de destination introuvable\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, UNZIP("x.zip -d /ro"));
    TEST_ASSERT_EQUAL(0, strncmp(g_errbuf, "unzip: notes.txt: ", 18));
    TEST_ASSERT_EQUAL(1, ZIP("/ro/x.zip notes.txt"));
    TEST_ASSERT_EQUAL(0, strncmp(g_errbuf, "zip: /ro/x.zip: ", 16));
    /* a file where the archive wants a directory */
    mfs_reset();
    mfs_add("/home/dd", 1, 0, 0);
    mfs_add("/home/dd/f", 0, "f\n", 2);
    TEST_ASSERT_EQUAL(0, ZIP("dd.zip dd"));
    TEST_ASSERT_EQUAL(0, fsops_rm(&mfs_io, "/home/dd/f"));
    TEST_ASSERT_EQUAL(0, fsops_rmdir(&mfs_io, "/home/dd"));
    mfs_add("/home/dd", 0, "fichier\n", 8);
    TEST_ASSERT_EQUAL(1, UNZIP("dd.zip"));
    TEST_ASSERT_EQUAL_STRING("unzip: dd: existe et n'est pas un dossier\n", g_errbuf);
}

static void test_bounds(void) {
    static char big[40000];
    unsigned i;
    mfs_reset();
    /* incompressible bytes: two 40000-byte members overflow 64 KiB */
    unsigned x = 2463534242u;
    for (i = 0; i < sizeof(big); i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; big[i] = (char)(x >> 24); }
    mfs_add("/home/b1", 0, big, (int)sizeof(big));
    mfs_add("/home/b2", 0, big, (int)sizeof(big));
    TEST_ASSERT_EQUAL(1, ZIP("b.zip b1 b2"));
    TEST_ASSERT_EQUAL_STRING("zip: b2: archive trop grande (64 Kio max)\n", g_errbuf);
    TEST_ASSERT_TRUE(mfs_find("/home/b.zip") < 0);
    /* compressible: both fit */
    memset(big, 'z', sizeof(big));
    mfs_reset();
    mfs_add("/home/b1", 0, big, (int)sizeof(big));
    mfs_add("/home/b2", 0, big, (int)sizeof(big));
    TEST_ASSERT_EQUAL(0, ZIP("b.zip b1 b2"));
    TEST_ASSERT_EQUAL(0, UNZIP("-t b.zip"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_zip_one_file_headers);
    RUN_TEST(test_zip_tree_deflates_and_lists);
    RUN_TEST(test_unzip_round_trip);
    RUN_TEST(test_python_archives);
    RUN_TEST(test_unsafe_names_and_corruption);
    RUN_TEST(test_usage_and_errors);
    RUN_TEST(test_bounds);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
