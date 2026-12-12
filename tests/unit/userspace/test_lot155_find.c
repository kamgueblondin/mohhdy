/* test_lot155_find.c - Lot 155: find, du, tree, basename, dirname and
 * realpath (userspace/shell_find.c) over the mock VFS. Expected outputs
 * follow GNU find / du -b / tree --charset ascii on the same tree, in
 * the fsops_list order (directories first, then files, by name). */
#define MFS_N 96
#include "../../framework/unity.h"
#include "mockfs.h"
#include <stdio.h>
#include <string.h>
#include "shell_find.h"

static char g_outbuf[16384];
static char g_errbuf[1024];

static void cap_out(const char *s) { strncat(g_outbuf, s, sizeof(g_outbuf) - strlen(g_outbuf) - 1); }
static void cap_err(const char *s) {
    strncat(g_errbuf, s, sizeof(g_errbuf) - strlen(g_errbuf) - 1);
    strncat(g_errbuf, "\n", sizeof(g_errbuf) - strlen(g_errbuf) - 1);
}

static int sh(const char *line) {
    char cmd[32], args[10][128];
    int n = 0, k = 0, c = 0, prog;
    g_outbuf[0] = 0;
    g_errbuf[0] = 0;
    while (*line && *line != ' ' && c < 31) cmd[c++] = *line++;
    cmd[c] = 0;
    while (*line && n < 10) {
        if (*line == ' ') { if (k) { args[n++][k] = 0; k = 0; } line++; continue; }
        if (k < 127) args[n][k++] = *line;
        line++;
    }
    if (k && n < 10) args[n++][k] = 0;
    prog = shfd_lookup(cmd);
    if (prog < 0) return 99;
    return shfd_run(&mfs_io, "/home", prog, args, n, cap_out, cap_err);
}

/* /home/p: a.txt(5) b.md(1200) src/{main.c(300) util.c(0) lib/{x.h(10)}} empty/ */
static void setup(void) {
    mfs_reset();
    mfs_add("/home/p", 1, 0, 0);
    mfs_add("/home/p/a.txt", 0, "hello", 5);
    {
        static char big[1200];
        memset(big, 'b', sizeof(big));
        mfs_add("/home/p/b.md", 0, big, 1200);
    }
    mfs_add("/home/p/src", 1, 0, 0);
    {
        static char c[300];
        memset(c, 'c', sizeof(c));
        mfs_add("/home/p/src/main.c", 0, c, 300);
    }
    mfs_add("/home/p/src/util.c", 0, "", 0);
    mfs_add("/home/p/src/lib", 1, 0, 0);
    mfs_add("/home/p/src/lib/x.h", 0, "0123456789", 10);
    mfs_add("/home/p/empty", 1, 0, 0);
}

static void test_find_all_and_names(void) {
    setup();
    TEST_ASSERT_EQUAL(0, sh("find p"));
    TEST_ASSERT_EQUAL_STRING("p\np/empty\np/src\np/src/lib\np/src/lib/x.h\np/src/main.c\np/src/util.c\np/a.txt\np/b.md\n",
                             g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("find p -name *.c"));
    TEST_ASSERT_EQUAL_STRING("p/src/main.c\np/src/util.c\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("find /home/p -iname *.MD"));
    TEST_ASSERT_EQUAL_STRING("/home/p/b.md\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("find p -type d"));
    TEST_ASSERT_EQUAL_STRING("p\np/empty\np/src\np/src/lib\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("find p -type f -maxdepth 1"));
    TEST_ASSERT_EQUAL_STRING("p/a.txt\np/b.md\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("find p -mindepth 2 -type f"));
    TEST_ASSERT_EQUAL_STRING("p/src/lib/x.h\np/src/main.c\np/src/util.c\n", g_outbuf);
}

static void test_find_size_empty(void) {
    setup();
    TEST_ASSERT_EQUAL(0, sh("find p -size +1k"));
    TEST_ASSERT_EQUAL_STRING("p/b.md\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("find p -size -10c"));
    TEST_ASSERT_EQUAL_STRING("p/src/util.c\np/a.txt\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("find p -size 300"));
    TEST_ASSERT_EQUAL_STRING("p/src/main.c\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("find p -empty"));
    TEST_ASSERT_EQUAL_STRING("p/empty\np/src/util.c\n", g_outbuf);
}

static void test_find_errors(void) {
    setup();
    TEST_ASSERT_EQUAL(1, sh("find nope"));
    TEST_ASSERT_EQUAL_STRING("find: nope: introuvable\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, sh("find p -type x"));
    TEST_ASSERT_EQUAL_STRING("find: x: type inconnu (f ou d)\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, sh("find p -name"));
    TEST_ASSERT_EQUAL_STRING("find: -name: argument manquant\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, sh("find p -size 1x"));
    TEST_ASSERT_EQUAL(1, sh("find p -bogus 1"));
    TEST_ASSERT_EQUAL(1, sh("find p q"));
}

/* 70 entries in one directory: the walk says it was cut */
static void test_find_bound(void) {
    char p[64];
    int i;
    setup();
    for (i = 0; i < 70 && i < MFS_N - 12; i++) {
        snprintf(p, sizeof(p), "/home/p/empty/f%02d", i);
        mfs_add(p, 0, "x", 1);
    }
    TEST_ASSERT_EQUAL(1, sh("find p/empty -name f0*"));
    TEST_ASSERT_EQUAL_STRING("find: p/empty: parcours borne (12 niveaux, 64 entrees par dossier, 4000 au total)\n",
                             g_errbuf);
    TEST_ASSERT_TRUE(strstr(g_outbuf, "p/empty/f00\n") != 0);
}

static void test_du(void) {
    setup();
    TEST_ASSERT_EQUAL(0, sh("du p"));
    TEST_ASSERT_EQUAL_STRING("0\tp/empty\n10\tp/src/lib\n310\tp/src\n1515\tp\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("du -s p"));
    TEST_ASSERT_EQUAL_STRING("1515\tp\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("du -sh p"));
    TEST_ASSERT_EQUAL_STRING("1.5K\tp\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("du -a p/src"));
    TEST_ASSERT_EQUAL_STRING("10\tp/src/lib/x.h\n10\tp/src/lib\n300\tp/src/main.c\n0\tp/src/util.c\n310\tp/src\n",
                             g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("du p/b.md"));
    TEST_ASSERT_EQUAL_STRING("1200\tp/b.md\n", g_outbuf);
    TEST_ASSERT_EQUAL(1, sh("du -x p"));
    TEST_ASSERT_EQUAL(1, sh("du nope"));
}

static void test_human(void) {
    char b[16];
    shfd_human(0, b); TEST_ASSERT_EQUAL_STRING("0", b);
    shfd_human(1023, b); TEST_ASSERT_EQUAL_STRING("1023", b);
    shfd_human(1024, b); TEST_ASSERT_EQUAL_STRING("1.0K", b);
    shfd_human(1025, b); TEST_ASSERT_EQUAL_STRING("1.1K", b);
    shfd_human(1536, b); TEST_ASSERT_EQUAL_STRING("1.5K", b);
    shfd_human(10239, b); TEST_ASSERT_EQUAL_STRING("10K", b);
    shfd_human(10240, b); TEST_ASSERT_EQUAL_STRING("10K", b);
    shfd_human(10241, b); TEST_ASSERT_EQUAL_STRING("11K", b);
    shfd_human(65536, b); TEST_ASSERT_EQUAL_STRING("64K", b);
    shfd_human(3145728, b); TEST_ASSERT_EQUAL_STRING("3.0M", b);
    shfd_human(3145729, b); TEST_ASSERT_EQUAL_STRING("3.1M", b);
}

static void test_tree(void) {
    setup();
    TEST_ASSERT_EQUAL(0, sh("tree p"));
    TEST_ASSERT_EQUAL_STRING("p\n|-- empty\n|-- src\n|   |-- lib\n|   |   \x60-- x.h\n|   |-- main.c\n|   \x60-- util.c\n"
                             "|-- a.txt\n\x60-- b.md\n\n3 dossiers, 5 fichiers\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("tree -d p"));
    TEST_ASSERT_EQUAL_STRING("p\n|-- empty\n\x60-- src\n    \x60-- lib\n\n3 dossiers\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("tree -L 1 p"));
    TEST_ASSERT_EQUAL_STRING("p\n|-- empty\n|-- src\n|-- a.txt\n\x60-- b.md\n\n2 dossiers, 2 fichiers\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("tree p/empty"));
    TEST_ASSERT_EQUAL_STRING("p/empty\n\n0 dossiers, 0 fichiers\n", g_outbuf);
    TEST_ASSERT_EQUAL(1, sh("tree p/a.txt"));
    TEST_ASSERT_EQUAL_STRING("tree: p/a.txt: dossier introuvable\n", g_errbuf);
    TEST_ASSERT_EQUAL(1, sh("tree -L 0 p"));
}

static void test_names(void) {
    TEST_ASSERT_EQUAL(0, sh("basename /a/b/c.txt"));
    TEST_ASSERT_EQUAL_STRING("c.txt\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("basename /a/b/c.txt .txt"));
    TEST_ASSERT_EQUAL_STRING("c\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("basename .txt .txt"));
    TEST_ASSERT_EQUAL_STRING(".txt\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("basename /a/b/"));
    TEST_ASSERT_EQUAL_STRING("b\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("basename /"));
    TEST_ASSERT_EQUAL_STRING("/\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("dirname /a/b/c.txt"));
    TEST_ASSERT_EQUAL_STRING("/a/b\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("dirname c.txt"));
    TEST_ASSERT_EQUAL_STRING(".\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("dirname /c.txt"));
    TEST_ASSERT_EQUAL_STRING("/\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("dirname a//b"));
    TEST_ASSERT_EQUAL_STRING("a\n", g_outbuf);
    TEST_ASSERT_EQUAL(0, sh("realpath ../x/./y"));
    TEST_ASSERT_EQUAL_STRING("/x/y\n", g_outbuf);
    TEST_ASSERT_EQUAL(1, sh("dirname a b"));
    TEST_ASSERT_EQUAL(1, sh("basename"));
}

static void test_glob(void) {
    TEST_ASSERT_TRUE(shfd_glob("*.c", "main.c", 0));
    TEST_ASSERT_FALSE(shfd_glob("*.c", "main.h", 0));
    TEST_ASSERT_TRUE(shfd_glob("m?in.*", "main.c", 0));
    TEST_ASSERT_TRUE(shfd_glob("[a-c]*", "b.md", 0));
    TEST_ASSERT_FALSE(shfd_glob("[!a-c]*", "b.md", 0));
    TEST_ASSERT_TRUE(shfd_glob("*a*b*", "xxaxxbxx", 0));
    TEST_ASSERT_FALSE(shfd_glob("*a*b", "xxaxxbxx", 0));
    TEST_ASSERT_TRUE(shfd_glob("\\*", "*", 0));
    TEST_ASSERT_FALSE(shfd_glob("\\*", "x", 0));
    TEST_ASSERT_TRUE(shfd_glob("README*", "readme.txt", 1));
    TEST_ASSERT_FALSE(shfd_glob("README*", "readme.txt", 0));
    TEST_ASSERT_TRUE(shfd_glob("[", "[", 0));
    TEST_ASSERT_TRUE(shfd_glob("", "", 0));
    TEST_ASSERT_FALSE(shfd_glob("", "a", 0));
    TEST_ASSERT_TRUE(shfd_glob("**", "", 0));
}

int main(void) {
    unity_init();
    RUN_TEST(test_find_all_and_names);
    RUN_TEST(test_find_size_empty);
    RUN_TEST(test_find_errors);
    RUN_TEST(test_find_bound);
    RUN_TEST(test_du);
    RUN_TEST(test_human);
    RUN_TEST(test_tree);
    RUN_TEST(test_names);
    RUN_TEST(test_glob);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
