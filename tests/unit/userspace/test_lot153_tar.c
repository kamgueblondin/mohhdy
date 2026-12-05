/* test_lot153_tar.c - Lot 153: the shell command tar
 * (userspace/shell_tar.c) over the mock VFS of the fsops tests: ustar
 * headers, create / list / extract, gzip archives, the path checks of
 * extraction, corrupt archives, and an archive made by Python's tarfile
 * (pax headers, a symbolic link). */
#include "../../framework/unity.h"
#define MFS_N 80   /* the 64-entry bound needs 69 nodes */
#include "mockfs.h"
#include <stdio.h>
#include <string.h>
#include "shell_tar.h"
#include "wf_deflate.h"
#include "lot153_py_tgz.inc"

static char g_outbuf[8192];
static char g_errbuf[1024];

static void cap_out(const char *s) { strncat(g_outbuf, s, sizeof(g_outbuf) - strlen(g_outbuf) - 1); }
static void cap_err(const char *s) {
    strncat(g_errbuf, s, sizeof(g_errbuf) - strlen(g_errbuf) - 1);
    strncat(g_errbuf, "\n", sizeof(g_errbuf) - strlen(g_errbuf) - 1);
}

/* runs "tar a b c" (words split on spaces) in /home */
static int tar(const char *line) {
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
    return sht_run(&mfs_io, "/home", args, n, cap_out, cap_err);
}

static const unsigned char *file_data(const char *p, int *len) {
    int i = mfs_find(p);
    if (i < 0) { *len = -1; return 0; }
    *len = mfs[i].len;
    return (const unsigned char *)mfs[i].data;
}

static void put_file(const char *p, const void *d, int n) {
    TEST_ASSERT_EQUAL(0, mfs_add(p, 0, (const char *)d, n));
}

/* a docs tree: docs/ a.txt, sub/ b.txt */
static void docs_tree(void) {
    mfs_add("/home/docs", 1, 0, 0);
    mfs_add("/home/docs/a.txt", 0, "alpha\n", 6);
    mfs_add("/home/docs/sub", 1, 0, 0);
    mfs_add("/home/docs/sub/b.txt", 0, "beta beta\n", 10);
}

static void test_octal_and_names(void) {
    TEST_ASSERT_EQUAL(16, sht_octal((const uint8_t *)"00000000020\0", 12));
    TEST_ASSERT_EQUAL(493, sht_octal((const uint8_t *)" 755 \0\0\0", 8));
    TEST_ASSERT_EQUAL(0, sht_octal((const uint8_t *)"\0\0\0\0", 4));
    TEST_ASSERT_EQUAL(-1, sht_octal((const uint8_t *)"0009\0", 5));
    TEST_ASSERT_EQUAL(-1, sht_octal((const uint8_t *)"12x4\0", 5));
    TEST_ASSERT_TRUE(sht_safe_name("a.txt"));
    TEST_ASSERT_TRUE(sht_safe_name("docs/sub/b.txt"));
    TEST_ASSERT_TRUE(sht_safe_name("docs/..x/b"));
    TEST_ASSERT_FALSE(sht_safe_name("/etc/passwd"));
    TEST_ASSERT_FALSE(sht_safe_name("../evil"));
    TEST_ASSERT_FALSE(sht_safe_name("docs/../../evil"));
    TEST_ASSERT_FALSE(sht_safe_name("docs/.."));
    TEST_ASSERT_FALSE(sht_safe_name("a//b"));
    TEST_ASSERT_FALSE(sht_safe_name(""));
}

static void test_create_one_file_ustar(void) {
    const unsigned char *a;
    int n;
    mfs_reset();
    TEST_ASSERT_EQUAL(0, tar("-cf n.tar notes.txt"));
    TEST_ASSERT_EQUAL_STRING("tar ok n.tar 1 entree 2048 octets\n", g_outbuf);
    a = file_data("/home/n.tar", &n);
    TEST_ASSERT_EQUAL(2048, n);
    TEST_ASSERT_EQUAL_STRING("notes.txt", (const char *)a);
    TEST_ASSERT_EQUAL_MEMORY("0000644", a + 100, 8);
    TEST_ASSERT_EQUAL_MEMORY("00000000020", a + 124, 12);
    TEST_ASSERT_EQUAL('0', a[156]);
    TEST_ASSERT_EQUAL_MEMORY("ustar\0" "00", a + 257, 8);
    TEST_ASSERT_EQUAL_STRING("root", (const char *)a + 265);
    TEST_ASSERT_EQUAL(sht_checksum(a), (unsigned)sht_octal(a + 148, 8));
    TEST_ASSERT_EQUAL(0, a[154]);
    TEST_ASSERT_EQUAL(' ', a[155]);
    TEST_ASSERT_EQUAL_MEMORY("ligne 1\nligne 2\n", a + 512, 16);
    TEST_ASSERT_EQUAL(0, a[512 + 16]);
    /* the end: two zero blocks */
    for (int i = 1024; i < 2048; i++) TEST_ASSERT_EQUAL(0, a[i]);
}

static void test_create_tree_verbose_and_list(void) {
    mfs_reset();
    docs_tree();
    TEST_ASSERT_EQUAL(0, tar("-cvf d.tar docs notes.txt"));
    TEST_ASSERT_EQUAL_STRING("a docs/\na docs/sub/\na docs/sub/b.txt\na docs/a.txt\na notes.txt\n"
                             "tar ok d.tar 5 entrees 5120 octets\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, tar("-tf d.tar"));
    TEST_ASSERT_EQUAL_STRING("docs/\ndocs/sub/\ndocs/sub/b.txt 10\ndocs/a.txt 6\nnotes.txt 16\ntar ok 5 entrees\n",
                             g_outbuf);
}

static void test_names_relative_to_cwd(void) {
    mfs_reset();
    docs_tree();
    /* an absolute argument under the cwd is stored relative to it */
    TEST_ASSERT_EQUAL(0, tar("-cf a.tar /home/docs/a.txt"));
    TEST_ASSERT_EQUAL(0, tar("-tf a.tar"));
    TEST_ASSERT_EQUAL_STRING("docs/a.txt 6\ntar ok 1 entree\n", g_outbuf);
    /* elsewhere: the path without its leading '/' */
    TEST_ASSERT_EQUAL(0, tar("-cf r.tar /ro/readme.txt"));
    TEST_ASSERT_EQUAL(0, tar("-tf r.tar"));
    TEST_ASSERT_EQUAL_STRING("ro/readme.txt 14\ntar ok 1 entree\n", g_outbuf);
    TEST_ASSERT_EQUAL(1, tar("-cf root.tar /"));
    TEST_ASSERT_EQUAL_STRING("tar: /: la racine ne s'archive pas\n", g_errbuf);
}

static void test_gzip_archive(void) {
    const unsigned char *a;
    int n;
    mfs_reset();
    docs_tree();
    TEST_ASSERT_EQUAL(0, tar("-czf d.tar.gz docs"));
    TEST_ASSERT_NOT_NULL(strstr(g_outbuf, "tar ok d.tar.gz 4 entrees "));
    TEST_ASSERT_NOT_NULL(strstr(g_outbuf, " octets (tar 4096)\n"));
    a = file_data("/home/d.tar.gz", &n);
    TEST_ASSERT_TRUE(n > 18 && n < 400);
    TEST_ASSERT_EQUAL(0x1f, a[0]);
    TEST_ASSERT_EQUAL(0x8b, a[1]);
    TEST_ASSERT_EQUAL(0, tar("-tf d.tar.gz"));
    TEST_ASSERT_EQUAL_STRING("docs/\ndocs/sub/\ndocs/sub/b.txt 10\ndocs/a.txt 6\ntar ok 4 entrees (gzip)\n", g_outbuf);
    /* .tgz compresses without -z */
    TEST_ASSERT_EQUAL(0, tar("-cf d.tgz docs/a.txt"));
    a = file_data("/home/d.tgz", &n);
    TEST_ASSERT_EQUAL(0x1f, a[0]);
    TEST_ASSERT_NOT_NULL(strstr(g_outbuf, "(tar 2048)"));
}

static void test_extract_round_trip(void) {
    char back[64];
    mfs_reset();
    docs_tree();
    mfs_add("/home/out", 1, 0, 0);
    TEST_ASSERT_EQUAL(0, tar("-czf d.tgz docs notes.txt"));
    TEST_ASSERT_EQUAL(0, tar("-xvf d.tgz -C out"));
    TEST_ASSERT_EQUAL_STRING("x docs/\nx docs/sub/\nx docs/sub/b.txt\nx docs/a.txt\nx notes.txt\n"
                             "tar ok 5 entrees extraites dans /home/out\n", g_outbuf);
    TEST_ASSERT_EQUAL(10, fsops_read(&mfs_io, "/home/out/docs/sub/b.txt", back, 64));
    TEST_ASSERT_EQUAL_MEMORY("beta beta\n", back, 10);
    TEST_ASSERT_EQUAL(16, fsops_read(&mfs_io, "/home/out/notes.txt", back, 64));
    TEST_ASSERT_TRUE(mfs[mfs_find("/home/out/docs/sub")].dir);
    /* the GNU long forms of -C */
    mfs_add("/home/o2", 1, 0, 0);
    mfs_add("/home/o3", 1, 0, 0);
    TEST_ASSERT_EQUAL(0, tar("-xf d.tgz --directory=o2"));
    TEST_ASSERT_EQUAL_STRING("tar ok 5 entrees extraites dans /home/o2\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, tar("-xf d.tgz --directory /home/o3"));
    TEST_ASSERT_EQUAL_STRING("tar ok 5 entrees extraites dans /home/o3\n", g_outbuf);
    TEST_ASSERT_EQUAL(1, tar("-xf d.tgz --directory="));
    TEST_ASSERT_EQUAL(1, tar("-xf d.tgz --dir=o2"));
    TEST_ASSERT_EQUAL(1, tar("-xf d.tgz --directory"));
}

static void test_extract_never_overwrites(void) {
    char back[64];
    mfs_reset();
    docs_tree();
    TEST_ASSERT_EQUAL(0, tar("-cf d.tar docs"));
    /* docs/a.txt exists: nothing is written, not even docs/sub/b.txt */
    TEST_ASSERT_EQUAL(0, fsops_rm(&mfs_io, "/home/docs/sub/b.txt"));
    TEST_ASSERT_EQUAL(1, tar("-xf d.tar"));
    TEST_ASSERT_EQUAL_STRING("tar: docs/a.txt: existe deja\n", g_errbuf);
    TEST_ASSERT_TRUE(mfs_find("/home/docs/sub/b.txt") < 0);
    /* existing directories are reused */
    TEST_ASSERT_EQUAL(0, fsops_rm(&mfs_io, "/home/docs/a.txt"));
    TEST_ASSERT_EQUAL(0, tar("-xf d.tar"));
    TEST_ASSERT_EQUAL_STRING("tar ok 4 entrees extraites dans /home\n", g_outbuf);
    TEST_ASSERT_EQUAL(6, fsops_read(&mfs_io, "/home/docs/a.txt", back, 64));
}

/* a one-entry archive with the given name, built by hand */
static int craft(unsigned char *a, const char *name, char type, const char *data, int n) {
    char sum[8];
    memset(a, 0, 512 * 4);
    strcpy((char *)a, name);
    memcpy(a + 100, "0000644", 8);
    snprintf((char *)a + 124, 12, "%011o", n);
    a[156] = (unsigned char)type;
    memcpy(a + 257, "ustar\0" "00", 8);
    snprintf(sum, sizeof(sum), "%06o", sht_checksum(a));
    memcpy(a + 148, sum, 7);
    a[155] = ' ';
    memcpy(a + 512, data, (size_t)n);
    return 512 * 4;
}

static void test_extract_refuses_unsafe_names(void) {
    static unsigned char a[2048];
    mfs_reset();
    put_file("/home/evil.tar", a, craft(a, "../evil.txt", '0', "x\n", 2));
    TEST_ASSERT_EQUAL(1, tar("-xf evil.tar"));
    TEST_ASSERT_EQUAL_STRING("tar: ../evil.txt: chemin refuse (absolu ou ..)\n", g_errbuf);
    TEST_ASSERT_TRUE(mfs_find("/evil.txt") < 0);
    put_file("/home/abs.tar", a, craft(a, "/home/abs.txt", '0', "x\n", 2));
    TEST_ASSERT_EQUAL(1, tar("-xf abs.tar"));
    TEST_ASSERT_EQUAL_STRING("tar: /home/abs.txt: chemin refuse (absolu ou ..)\n", g_errbuf);
    TEST_ASSERT_TRUE(mfs_find("/home/abs.txt") < 0);
    /* listing such an archive is harmless */
    TEST_ASSERT_EQUAL(0, tar("-tf abs.tar"));
    TEST_ASSERT_EQUAL_STRING("/home/abs.txt 2\ntar ok 1 entree\n", g_outbuf);
}

static void test_corrupt_archives(void) {
    static unsigned char a[2048];
    int n = craft(a, "ok.txt", '0', "ok\n", 3);
    mfs_reset();
    put_file("/home/plain.tar", "pas une archive du tout\n", 24);
    TEST_ASSERT_EQUAL(1, tar("-tf plain.tar"));
    TEST_ASSERT_EQUAL_STRING("tar: plain.tar: archive tronquee\n", g_errbuf);
    {
        static unsigned char junk[1024];
        memset(junk, 'a', sizeof(junk));
        put_file("/home/junk.tar", junk, 1024);
        TEST_ASSERT_EQUAL(1, tar("-tf junk.tar"));
        TEST_ASSERT_EQUAL_STRING("tar: junk.tar: pas une archive tar\n", g_errbuf);
    }
    a[600] ^= 0;           /* data bytes are not checksummed */
    a[0] = 'O';            /* the header is */
    put_file("/home/bad.tar", a, n);
    TEST_ASSERT_EQUAL(1, tar("-tf bad.tar"));
    TEST_ASSERT_EQUAL_STRING("tar: bad.tar: pas une archive tar\n", g_errbuf);
    n = craft(a, "ok.txt", '0', "ok\n", 3);
    put_file("/home/cut.tar", a, 512);   /* the data is missing */
    TEST_ASSERT_EQUAL(1, tar("-xf cut.tar"));
    TEST_ASSERT_EQUAL_STRING("tar: cut.tar: archive tronquee\n", g_errbuf);
    TEST_ASSERT_TRUE(mfs_find("/home/ok.txt") < 0);
    /* a corrupt gzip layer */
    TEST_ASSERT_EQUAL(0, tar("-czf g.tgz notes.txt"));
    mfs[mfs_find("/home/g.tgz")].data[20] ^= 0x55;
    TEST_ASSERT_EQUAL(1, tar("-tf g.tgz"));
    TEST_ASSERT_EQUAL(0, strncmp(g_errbuf, "tar: g.tgz: ", 12));
}

static void test_python_archive(void) {
    char back[64];
    mfs_reset();
    put_file("/home/py.tgz", PY_TGZ, (int)sizeof(PY_TGZ));
    TEST_ASSERT_EQUAL(0, tar("-tf py.tgz"));
    TEST_ASSERT_EQUAL_STRING("py/\npy/hello.txt 15\npy/lien (type 2 ignore)\npy/pax.txt 4\ntar ok 4 entrees (gzip)\n",
                             g_outbuf);
    TEST_ASSERT_EQUAL(0, tar("-xf py.tgz"));
    TEST_ASSERT_EQUAL_STRING("tar ok 3 entrees extraites dans /home (1 ignorees)\n", g_outbuf);
    TEST_ASSERT_EQUAL(15, fsops_read(&mfs_io, "/home/py/hello.txt", back, 64));
    TEST_ASSERT_EQUAL_MEMORY("bonjour mohhdy\n", back, 15);
    TEST_ASSERT_EQUAL(4, fsops_read(&mfs_io, "/home/py/pax.txt", back, 64));
    TEST_ASSERT_TRUE(mfs_find("/home/py/lien") < 0);
}

static int file_len_check(const char *p) {
    int i = mfs_find(p);
    return i < 0 ? -1 : mfs[i].len;
}

static void test_long_name_uses_prefix(void) {
    char dir[128], path[260], name[128];
    const unsigned char *a;
    int n, k;
    mfs_reset();
    /* /home/<60 x d>/<50 x f>.txt: 115 bytes as an entry name */
    strcpy(dir, "/home/");
    for (k = 0; k < 60; k++) strcat(dir, "d");
    mfs_add(dir, 1, 0, 0);
    strcpy(name, "");
    for (k = 0; k < 50; k++) strcat(name, "f");
    strcat(name, ".txt");
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    mfs_add(path, 0, "long\n", 5);
    TEST_ASSERT_EQUAL(0, tar("-cf l.tar /home/dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd"));
    a = file_data("/home/l.tar", &n);
    /* the second header: the file name, the directory in the prefix */
    TEST_ASSERT_EQUAL_STRING(name, (const char *)a + 512 + 0);
    TEST_ASSERT_EQUAL_MEMORY(dir + 6, a + 512 + 345, 60);
    TEST_ASSERT_EQUAL(0, fsops_rm(&mfs_io, path));
    TEST_ASSERT_EQUAL(0, tar("-xf l.tar"));
    TEST_ASSERT_EQUAL(5, file_len_check(path));
}

static void test_usage_and_errors(void) {
    mfs_reset();
    TEST_ASSERT_EQUAL(1, tar(""));
    TEST_ASSERT_EQUAL_STRING("tar: usage tar -c[z]f|-tf|-xf <archive> [chemins...] [-C dossier] [-v]\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, tar("-cf"));
    TEST_ASSERT_EQUAL(1, tar("-cf x.tar"));
    TEST_ASSERT_EQUAL(1, tar("-ctf x.tar notes.txt"));
    TEST_ASSERT_EQUAL(1, tar("-tf x.tar extra"));
    TEST_ASSERT_EQUAL(1, tar("-qf x.tar"));
    TEST_ASSERT_EQUAL(1, tar("-tf absent.tar"));
    TEST_ASSERT_EQUAL_STRING("tar: absent.tar: fichier introuvable\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, tar("-cf x.tar absent.txt"));
    TEST_ASSERT_EQUAL_STRING("tar: absent.txt: fichier introuvable\n", g_errbuf);
    TEST_ASSERT_TRUE(mfs_find("/home/x.tar") < 0);
    TEST_ASSERT_EQUAL(0, tar("-cf x.tar notes.txt"));
    TEST_ASSERT_EQUAL(1, tar("-cf x.tar notes.txt"));
    TEST_ASSERT_EQUAL_STRING("tar: x.tar: existe deja\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, tar("-xf x.tar -C nowhere"));
    TEST_ASSERT_EQUAL_STRING("tar: nowhere: dossier de destination introuvable\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, tar("-xf x.tar -C /ro"));
    TEST_ASSERT_EQUAL(0, strncmp(g_errbuf, "tar: notes.txt: ", 16));
    TEST_ASSERT_EQUAL(1, tar("-cf /ro/x.tar notes.txt"));
    TEST_ASSERT_EQUAL(0, strncmp(g_errbuf, "tar: /ro/x.tar: ", 16));
    TEST_ASSERT_EQUAL(1, tar("-tf docs"));
}

static void test_bounds(void) {
    static char big[40000];
    char p[64];
    int i;
    mfs_reset();
    /* 65 files: one entry too many (the directory counts too) */
    mfs_add("/home/many", 1, 0, 0);
    for (i = 0; i < 63; i++) {
        snprintf(p, sizeof(p), "/home/many/f%02d", i);
        mfs_add(p, 0, "x", 1);
    }
    /* 64 entries: the bound (65 KiB of tar: compressed to fit the file limit) */
    TEST_ASSERT_EQUAL(0, tar("-czf m.tgz many"));
    TEST_ASSERT_NOT_NULL(strstr(g_outbuf, " 64 entrees "));
    TEST_ASSERT_EQUAL(1, tar("-czf m2.tgz many notes.txt"));
    TEST_ASSERT_EQUAL_STRING("tar: notes.txt: trop d'entrees (64 max)\n", g_errbuf);
    /* a directory listing over the bound is refused, not cut */
    mfs_add("/home/many/f63", 0, "x", 1);
    TEST_ASSERT_EQUAL(1, tar("-czf m3.tgz many/f00 many"));
    TEST_ASSERT_EQUAL_STRING("tar: many: trop d'entrees (64 max)\n", g_errbuf);
    /* an uncompressed archive over the 64 KiB file limit asks for -z */
    mfs_reset();
    memset(big, 'z', sizeof(big));
    put_file("/home/b1", big, sizeof(big));
    put_file("/home/b2", big, sizeof(big));
    TEST_ASSERT_EQUAL(1, tar("-cf b.tar b1 b2"));
    TEST_ASSERT_EQUAL_STRING("tar: b.tar: archive trop grande (64 Kio max, essayer -z)\n", g_errbuf);
    TEST_ASSERT_EQUAL(0, tar("-czf b.tgz b1 b2"));
    TEST_ASSERT_EQUAL(0, fsops_rm(&mfs_io, "/home/b1"));
    TEST_ASSERT_EQUAL(0, fsops_rm(&mfs_io, "/home/b2"));
    TEST_ASSERT_EQUAL(0, tar("-xf b.tgz"));
    TEST_ASSERT_EQUAL(40000, mfs[mfs_find("/home/b2")].len);
}

int main(void) {
    unity_init();
    RUN_TEST(test_octal_and_names);
    RUN_TEST(test_create_one_file_ustar);
    RUN_TEST(test_create_tree_verbose_and_list);
    RUN_TEST(test_names_relative_to_cwd);
    RUN_TEST(test_gzip_archive);
    RUN_TEST(test_extract_round_trip);
    RUN_TEST(test_extract_never_overwrites);
    RUN_TEST(test_extract_refuses_unsafe_names);
    RUN_TEST(test_corrupt_archives);
    RUN_TEST(test_python_archive);
    RUN_TEST(test_long_name_uses_prefix);
    RUN_TEST(test_usage_and_errors);
    RUN_TEST(test_bounds);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
