/* test_lot155_split.c - Lot 155: split and tsort (userspace/shell_split.c).
 * tsort prints Kahn's order with ties broken by first appearance; it is
 * a valid topological order, not always the one GNU tsort prints. */
#define MFS_N 48
#include "../../framework/unity.h"
#include "mockfs.h"
#include <stdio.h>
#include <string.h>
#include "shell_split.h"

static char g_out[4096];
static char g_err[512];
static void cap_out(const char *s) { strncat(g_out, s, sizeof(g_out) - strlen(g_out) - 1); }
static void cap_err(const char *s) { strncat(g_err, s, sizeof(g_err) - strlen(g_err) - 1); strncat(g_err, "\n", 2); }

static int sh(const char *cmd, int argc, const char **argv) {
    char args[8][128];
    int i;
    g_out[0] = g_err[0] = 0;
    for (i = 0; i < argc; i++) strcpy(args[i], argv[i]);
    return shsp_run(&mfs_io, "/home", shsp_lookup(cmd), args, argc, cap_out, cap_err);
}
static int rd(const char *p, char *buf) {
    int n = fsops_read(&mfs_io, p, buf, 1000);
    if (n >= 0) buf[n] = 0;
    return n;
}

static void test_tsort(void) {
    char out[512];
    const char *m;
    TEST_ASSERT_EQUAL(0, shsp_tsort("a b\nb c\n", 8, out, sizeof(out), &m));
    TEST_ASSERT_EQUAL_STRING("a\nb\nc\n", out);
    TEST_ASSERT_EQUAL(0, shsp_tsort("shirt tie tie jacket belt jacket pants shoes pants belt socks shoes", 67, out, sizeof(out), &m));
    TEST_ASSERT_EQUAL_STRING("shirt\ntie\npants\nbelt\njacket\nsocks\nshoes\n", out);
    TEST_ASSERT_EQUAL(0, shsp_tsort("x x\n", 4, out, sizeof(out), &m));
    TEST_ASSERT_EQUAL_STRING("x\n", out);
    TEST_ASSERT_EQUAL(1, shsp_tsort("a b b a", 7, out, sizeof(out), &m));
    TEST_ASSERT_EQUAL_STRING("a\nb\n", out);
    TEST_ASSERT_EQUAL(-1, shsp_tsort("a b c", 5, out, sizeof(out), &m));
    TEST_ASSERT_EQUAL_STRING("nombre impair de noms", m);
    TEST_ASSERT_EQUAL(0, shsp_tsort("", 0, out, sizeof(out), &m));
    TEST_ASSERT_EQUAL_STRING("", out);
}

static void test_tsort_bounds(void) {
    static char text[8192];
    char out[64];
    const char *m;
    int i, k = 0;
    for (i = 0; i < 300; i++) k += sprintf(text + k, "n%d n%d ", i, i + 1);
    TEST_ASSERT_EQUAL(-1, shsp_tsort(text, k, out, sizeof(out), &m));
    TEST_ASSERT_EQUAL_STRING("trop de noms (256) ou nom trop long (63)", m);
}

static void test_split_lines(void) {
    char buf[1024];
    mfs_reset();
    mfs_add("/home/f.txt", 0, "1\n2\n3\n4\n5\n", 10);
    {
        const char *a[] = { "-l", "2", "f.txt", "part" };
        TEST_ASSERT_EQUAL(0, sh("split", 4, a));
        TEST_ASSERT_EQUAL_STRING("split: 3 morceau(x)\n", g_out);
    }
    TEST_ASSERT_EQUAL(4, rd("/home/partaa", buf)); TEST_ASSERT_EQUAL_STRING("1\n2\n", buf);
    TEST_ASSERT_EQUAL(4, rd("/home/partab", buf)); TEST_ASSERT_EQUAL_STRING("3\n4\n", buf);
    TEST_ASSERT_EQUAL(2, rd("/home/partac", buf)); TEST_ASSERT_EQUAL_STRING("5\n", buf);
    TEST_ASSERT_EQUAL(-1, rd("/home/partad", buf));
    {
        const char *a[] = { "f.txt" };
        TEST_ASSERT_EQUAL(0, sh("split", 1, a));
        TEST_ASSERT_EQUAL(10, rd("/home/xaa", buf));
    }
}

static void test_split_bytes_and_errors(void) {
    char buf[1024];
    mfs_reset();
    mfs_add("/home/b", 0, "abcdefg", 7);
    {
        const char *a[] = { "-b", "3", "b", "p" };
        TEST_ASSERT_EQUAL(0, sh("split", 4, a));
        TEST_ASSERT_EQUAL(3, rd("/home/paa", buf)); TEST_ASSERT_EQUAL_STRING("abc", buf);
        TEST_ASSERT_EQUAL(3, rd("/home/pab", buf)); TEST_ASSERT_EQUAL_STRING("def", buf);
        TEST_ASSERT_EQUAL(1, rd("/home/pac", buf)); TEST_ASSERT_EQUAL_STRING("g", buf);
    }
    {
        const char *a[] = { "-l", "0", "b" };
        TEST_ASSERT_EQUAL(1, sh("split", 3, a));
        TEST_ASSERT_EQUAL_STRING("split: -l: nombre positif attendu\n", g_err);
    }
    {
        const char *a[] = { "nope" };
        TEST_ASSERT_EQUAL(1, sh("split", 1, a));
        TEST_ASSERT_EQUAL_STRING("split: nope: introuvable\n", g_err);
    }
    {
        static char big[2000];
        const char *a[] = { "-b", "2", "big" };
        memset(big, 'z', sizeof(big));
        mfs_add("/home/big", 0, big, sizeof(big));
        TEST_ASSERT_EQUAL(1, sh("split", 3, a));
        TEST_ASSERT_EQUAL_STRING("split: big: plus de 676 morceaux (aa..zz)\n", g_err);
        TEST_ASSERT_EQUAL(-1, rd("/home/xaa", buf));   /* nothing written */
    }
    {
        const char *a[] = { "deps" };
        mfs_add("/home/deps", 0, "a b\nb a\n", 8);
        TEST_ASSERT_EQUAL(1, sh("tsort", 1, a));
        TEST_ASSERT_EQUAL_STRING("a\nb\n", g_out);
        TEST_ASSERT_EQUAL_STRING("tsort: deps: cycle detecte\n", g_err);
    }
    TEST_ASSERT_EQUAL(-1, shsp_lookup("csplit"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_tsort);
    RUN_TEST(test_tsort_bounds);
    RUN_TEST(test_split_lines);
    RUN_TEST(test_split_bytes_and_errors);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
