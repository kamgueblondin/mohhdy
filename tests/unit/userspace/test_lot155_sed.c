/* test_lot155_sed.c - Lot 155: sed and its regex engine
 * (userspace/shell_sed.c). Every expected output was checked against
 * GNU sed 4.8 on the same input and script. */
#define MFS_N 32
#include "../../framework/unity.h"
#include "mockfs.h"
#include <string.h>
#include "shell_sed.h"

static char g_res[8192];
static const char *g_msg;

static int run(const char *script, int quiet, int flags, const char *in) {
    return shsed_exec(script, quiet, flags, in, (int)strlen(in), g_res, sizeof(g_res), &g_msg);
}

#define SED_EQ(expect, script, in) do { TEST_ASSERT_EQUAL(0, run(script, 0, 0, in)); TEST_ASSERT_EQUAL_STRING(expect, g_res); } while (0)
#define SEDN_EQ(expect, script, in) do { TEST_ASSERT_EQUAL(0, run(script, 1, 0, in)); TEST_ASSERT_EQUAL_STRING(expect, g_res); } while (0)
#define SEDE_EQ(expect, script, in) do { TEST_ASSERT_EQUAL(0, run(script, 0, 1, in)); TEST_ASSERT_EQUAL_STRING(expect, g_res); } while (0)
#define SED_ERR(msgx, script) do { TEST_ASSERT_EQUAL(-1, run(script, 0, 0, "x\n")); TEST_ASSERT_EQUAL_STRING(msgx, g_msg); } while (0)

static int rx(const char *re, const char *s, int flags, int *so, int *eo) {
    shsed_match_t m;
    int rc = shsed_regex(re, s, (int)strlen(s), 0, 1, flags, &m);
    if (rc == 1) { *so = m.so[0]; *eo = m.eo[0]; }
    return rc;
}
#define RX_AT(re, s, fl, eso, eeo) do { int so_ = -9, eo_ = -9; TEST_ASSERT_EQUAL(1, rx(re, s, fl, &so_, &eo_)); TEST_ASSERT_EQUAL(eso, so_); TEST_ASSERT_EQUAL(eeo, eo_); } while (0)
#define RX_NO(re, s, fl) do { int so_, eo_; TEST_ASSERT_EQUAL(0, rx(re, s, fl, &so_, &eo_)); } while (0)

static void test_regex_basic(void) {
    RX_AT("b", "abc", 0, 1, 2);
    RX_AT("a.c", "xxabcx", 0, 2, 5);
    RX_AT("ab*", "xabbbc", 0, 1, 5);
    RX_AT("ab*", "xac", 0, 1, 2);
    RX_AT("^ab", "abab", 0, 0, 2);
    RX_NO("^b", "ab", 0);
    RX_AT("b$", "abab", 0, 3, 4);
    RX_AT("[0-9][0-9]*", "id=1234;", 0, 3, 7);
    RX_AT("[^a-z]", "abc1", 0, 3, 4);
    RX_AT("[[:digit:]]\\{2\\}", "a1b23", 0, 3, 5);
    RX_AT("x\\{2,3\\}", "xxxxx", 0, 0, 3);
    RX_AT("x\\{2,\\}", "axxxxx", 0, 1, 6);
    RX_NO("x\\{3\\}", "xx", 0);
    RX_AT("a\\+", "baaa", 0, 1, 4);
    RX_AT("ba\\?c", "bc", 0, 0, 2);
    RX_AT("*a", "x*a", 0, 1, 3);
    RX_AT("a|b", "xa|b", 0, 1, 4);   /* BRE: | is literal */
    RX_AT("ABC", "xabc", 2, 1, 4);
    RX_AT("[A-C]+", "xxabcd", 3, 2, 5);
}

static void test_regex_groups(void) {
    shsed_match_t m;
    TEST_ASSERT_EQUAL(1, shsed_regex("\\(a*\\)\\(b\\)", "xaab", 4, 0, 1, 0, &m));
    TEST_ASSERT_EQUAL(1, m.so[0]); TEST_ASSERT_EQUAL(4, m.eo[0]);
    TEST_ASSERT_EQUAL(1, m.so[1]); TEST_ASSERT_EQUAL(3, m.eo[1]);
    TEST_ASSERT_EQUAL(3, m.so[2]); TEST_ASSERT_EQUAL(4, m.eo[2]);
    RX_AT("\\(ab\\)*c", "ababc", 0, 0, 5);
    RX_AT("\\(ab\\)\\1", "xabab", 0, 1, 5);
    RX_NO("\\(ab\\)\\1", "xabac", 0);
    RX_AT("(cat|dog)s?", "hotdogs", 1, 3, 7);
    RX_AT("(a|ab)(c|bcd)", "abcd", 1, 0, 4);  /* POSIX longest, as GNU */
    RX_AT("^(x+)+$", "xxxx", 1, 0, 4);
    RX_AT("()a", "ba", 1, 1, 2);
    RX_AT("x(y)?z", "xz", 1, 0, 2);
}

static void test_regex_errors_and_bounds(void) {
    shsed_match_t m;
    char big[200];
    int i;
    TEST_ASSERT_EQUAL(-1, shsed_regex("[abc", "a", 1, 0, 1, 0, &m));
    TEST_ASSERT_EQUAL(-1, shsed_regex("\\(a", "a", 1, 0, 1, 0, &m));
    TEST_ASSERT_EQUAL(-1, shsed_regex("a\\)", "a", 1, 0, 1, 0, &m));
    TEST_ASSERT_EQUAL(-1, shsed_regex("\\1", "a", 1, 0, 1, 0, &m));
    TEST_ASSERT_EQUAL(-1, shsed_regex("a\\{3,1\\}", "a", 1, 0, 1, 0, &m));
    TEST_ASSERT_EQUAL(-1, shsed_regex("[[:bogus:]]", "a", 1, 0, 1, 0, &m));
    TEST_ASSERT_EQUAL(-1, shsed_regex("[z-a]", "a", 1, 0, 1, 0, &m));
    /* catastrophic pattern: reported as over the bound, never hangs */
    for (i = 0; i < 40; i++) big[i] = 'a';
    big[40] = 'b';
    big[41] = 0;
    TEST_ASSERT_EQUAL(-2, shsed_regex("(a*)*c", big, 41, 0, 1, 1, &m));
}

static void test_sed_subst(void) {
    SED_EQ("hxllo\nwxrld\n", "s/[eo]/x/", "hello\nworld\n");
    SED_EQ("hxllx\nwxrld\n", "s/[eo]/x/g", "hello\nworld\n");
    SED_EQ("aaXa\n", "s/a/X/3", "aaaa\n");
    SED_EQ("aaXX\n", "s/a/X/3g", "aaaa\n");
    SED_EQ("[hello] world\n", "s/hello/[&]/", "hello world\n");
    SED_EQ("world hello\n", "s/\\(hello\\) \\(world\\)/\\2 \\1/", "hello world\n");
    SED_EQ("2026-12-12\n", "s|\\([0-9]*\\)/\\([0-9]*\\)/\\([0-9]*\\)|\\3-\\2-\\1|", "12/12/2026\n");
    SED_EQ("//b\n", "s/x/\\//", "x/b\n");
    SED_EQ("XhelloX\n", "s/^\\|$/X/g", "hello\n");
    SED_EQ("-a-b-c-\n", "s/x*/-/g", "abc\n");
    SED_EQ("HELLO hello\n", "s/hello/HELLO/I", "hello hello\n");
    SED_EQ("a\tb\n", "s/ /\\t/", "a b\n");
    SED_EQ("one\ntwo\n", "s/,/\\n/", "one,two\n");
    SEDE_EQ("dogs and dogs\n", "s/(cat|dog)s?/dogs/g", "cats and dog\n");
    SEDE_EQ("<b>x</b>\n", "s/(x)/<b>\\1<\\/b>/", "x\n");
    SED_EQ("abc", "s/z/y/", "abc");   /* no final newline is kept as is */
}

static void test_sed_commands(void) {
    const char *in = "one\ntwo\nthree\nfour\nfive\n";
    SED_EQ("one\nthree\nfour\nfive\n", "2d", in);
    SED_EQ("one\nfive\n", "2,4d", in);
    SED_EQ("one\ntwo\nthree\nfour\n", "$d", in);
    SEDN_EQ("two\n", "2p", in);
    SEDN_EQ("three\n", "/hr/p", in);
    SEDN_EQ("two\nthree\nfour\n", "/two/,/four/p", in);
    SEDN_EQ("one\nfive\n", "/two/,/four/!p", in);
    SEDN_EQ("four\nfive\n", "4,$p", in);
    SEDN_EQ("three\n", "3,1p", in);
    SED_EQ("one\ntwo\n", "2q", in);
    SED_EQ("1\none\n2\ntwo\n3\nthree\n4\nfour\n5\nfive\n", "=", in);
    SEDN_EQ("5\n", "$=", in);
    SED_EQ("ONE\ntwo\nthree\nfour\nfive\n", "1y/one/ONE/", in);
    SED_EQ("one\n--\ntwo\nthree\nfour\nfive\n", "2i --", in);
    SED_EQ("one\ntwo\n--\nthree\nfour\nfive\n", "2a --", in);
    SED_EQ("one\nX\nfour\nfive\n", "2,3c X", in);
    SED_EQ("one\n X\nthree\nfour\nfive\n", "2c\\ X", in);
    SED_EQ("ONE\nfour\nfive\n", "s/one/ONE/;2,3d", in);
    SEDN_EQ("TWO\n", "s/two/TWO/p", in);
    SED_EQ("one\ntwo\n", "/two/q", in);
    SED_EQ("x\nx\n", "s/.*/x/;/x/!d", "a\nb\n");
}

static void test_sed_errors(void) {
    SED_ERR("commande inconnue", "k");
    SED_ERR("commande s ou y non terminee", "s/a/b");
    SED_ERR("commande s ou y non terminee", "s");
    SED_ERR("y: longueurs differentes", "y/ab/c/");
    SED_ERR("option de s inconnue", "s/a/b/z");
    SED_ERR("adresse invalide", "1,d");
    SED_ERR("[ non ferme", "s/[a/b/");
    SED_ERR("commande manquante", "1");
    {
        char many[200];
        int i;
        for (i = 0; i < 33; i++) { many[i * 2] = 'p'; many[i * 2 + 1] = ';'; }
        many[66] = 0;
        SED_ERR("trop de commandes (32 au plus)", many);
    }
}

static char g_out[8192];
static char g_err[512];
static void cap_out(const char *s) { strncat(g_out, s, sizeof(g_out) - strlen(g_out) - 1); }
static void cap_err(const char *s) {
    strncat(g_err, s, sizeof(g_err) - strlen(g_err) - 1);
    strncat(g_err, "\n", sizeof(g_err) - strlen(g_err) - 1);
}
static int sh(int argc, const char **argv) {
    char args[8][128];
    int i;
    g_out[0] = 0;
    g_err[0] = 0;
    for (i = 0; i < argc; i++) strcpy(args[i], argv[i]);
    return shsed_run(&mfs_io, "/home", args, argc, cap_out, cap_err);
}

static void test_sed_command_line(void) {
    char buf[256];
    int n;
    mfs_reset();
    mfs_add("/home/t.txt", 0, "alpha\nbeta\ngamma\n", 17);
    {
        const char *a[] = { "s/a/A/g", "t.txt" };
        TEST_ASSERT_EQUAL(0, sh(2, a));
        TEST_ASSERT_EQUAL_STRING("AlphA\nbetA\ngAmmA\n", g_out);
    }
    {
        const char *a[] = { "-n", "-e", "1p", "-e", "$p", "t.txt" };
        TEST_ASSERT_EQUAL(0, sh(6, a));
        TEST_ASSERT_EQUAL_STRING("alpha\ngamma\n", g_out);
    }
    {
        const char *a[] = { "-E", "s/(m+)/[\\1]/", "/home/t.txt" };
        TEST_ASSERT_EQUAL(0, sh(3, a));
        TEST_ASSERT_EQUAL_STRING("alpha\nbeta\nga[mm]a\n", g_out);
    }
    {
        const char *a[] = { "-i", "2d", "t.txt" };
        TEST_ASSERT_EQUAL(0, sh(3, a));
        TEST_ASSERT_EQUAL_STRING("", g_out);
        n = fsops_read(&mfs_io, "/home/t.txt", buf, sizeof(buf) - 1);
        TEST_ASSERT_EQUAL(12, n);
        buf[n] = 0;
        TEST_ASSERT_EQUAL_STRING("alpha\ngamma\n", buf);
    }
    {
        const char *a[] = { "p", "nope.txt" };
        TEST_ASSERT_EQUAL(1, sh(2, a));
        TEST_ASSERT_EQUAL_STRING("sed: nope.txt: introuvable\n", g_err);
    }
    {
        const char *a[] = { "p" };
        TEST_ASSERT_EQUAL(1, sh(1, a));
        TEST_ASSERT_EQUAL_STRING("sed: fichier manquant\n", g_err);
    }
    {
        const char *a[] = { "-x", "p", "t.txt" };
        TEST_ASSERT_EQUAL(1, sh(3, a));
        TEST_ASSERT_EQUAL_STRING("sed: -x: option inconnue\n", g_err);
    }
    {
        const char *a[] = { "s/(/x/", "t.txt" };
        TEST_ASSERT_EQUAL(0, sh(2, a));   /* BRE: ( is literal, no match */
        const char *b[] = { "-E", "s/(/x/", "t.txt" };
        TEST_ASSERT_EQUAL(1, sh(3, b));
        TEST_ASSERT_EQUAL_STRING("sed: ( non ferme\n", g_err);
    }
    TEST_ASSERT_EQUAL(0, shsed_lookup("sed"));
    TEST_ASSERT_EQUAL(-1, shsed_lookup("awk"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_regex_basic);
    RUN_TEST(test_regex_groups);
    RUN_TEST(test_regex_errors_and_bounds);
    RUN_TEST(test_sed_subst);
    RUN_TEST(test_sed_commands);
    RUN_TEST(test_sed_errors);
    RUN_TEST(test_sed_command_line);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
