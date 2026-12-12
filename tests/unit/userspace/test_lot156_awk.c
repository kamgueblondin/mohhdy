/* test_lot156_awk.c - Lot 156: awk associative arrays
 * (userspace/shell_awk.c): a[k], a[i, j] with SUBSEP, (k) in a,
 * for (k in a), delete a[k] / delete a, split(s, a [, sep]). Every
 * expected output was produced by mawk 1.3.4 on the same program and
 * input; for (k in a) results do not depend on the order of the keys
 * (awk leaves it unspecified). The bounds (256 elements in all, a key of
 * 47 bytes) are errors, never wrong answers. */
#define MFS_N 16
#include "../../framework/unity.h"
#include "mockfs.h"
#include <string.h>
#include <stdio.h>
#include "shell_awk.h"

static char g_res[8192];
static const char *g_msg;

typedef struct { const char *prog, *in, *want; } acase_t;

static const acase_t k_cases[] = {
    { "{ c[$3]++ } END { print c[\"paris\"], c[\"lyon\"], c[\"rome\"] + 0 }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "2 1 0\n" },
    { "{ s[$3] += $2 } END { print s[\"paris\"], s[\"lyon\"] }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "65 25\n" },
    { "{ n[NR] = $1 } END { for (i = NR; i >= 1; i--) print n[i] }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "carol\nbob\nalice\n" },
    { "{ c[$3]++ } END { t = 0; for (k in c) t += c[k]; print t }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "3\n" },
    { "{ c[$3]++ } END { k = 0; for (x in c) k++; print k }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "2\n" },
    { "BEGIN { a[\"x\"] = 1; if (\"x\" in a) print \"yes\"; if (!(\"y\" in a)) print \"no\" }",
      "", "yes\nno\n" },
    { "BEGIN { a[1] = 5; delete a[1]; print (1 in a), length(a[1]) }",
      "", "0 0\n" },
    { "BEGIN { a[1]; a[2]; delete a; n = 0; for (k in a) n++; print n }",
      "", "0\n" },
    { "BEGIN { n = split(\"a:b:c\", p, \":\"); print n, p[1], p[3] }",
      "", "3 a c\n" },
    { "{ n = split($0, w); print n, w[n] }",
      "one two  three\n", "3 three\n" },
    { "BEGIN { n = split(\"\", p, \",\"); print n }",
      "", "0\n" },
    { "BEGIN { n = split(\"1,2,,4\", p, \",\"); print n, p[3] == \"\", p[1] + p[4] }",
      "", "4 1 5\n" },
    { "BEGIN { m[1, 2] = 7; print m[1, 2]; if ((1, 2) in m) print \"pair\" }",
      "", "7\npair\n" },
    { "{ if (!($1 in seen)) { seen[$1] = 1; print $1 } }",
      "b\na\nb\nc\na\n", "b\na\nc\n" },
    { "{ last[$1] = $2 } END { print last[\"a\"], last[\"b\"] }",
      "a 1\nb 2\na 3\n", "3 2\n" },
    { "BEGIN { a[\"k\"]++; a[\"k\"] += 4; ++a[\"k\"]; print a[\"k\"] }",
      "", "6\n" },
    { "BEGIN { a[1] = 10; i = 1; print a[i]++, a[i] }",
      "", "10 11\n" },
    { "BEGIN { split(\"5 3 9\", v); m = v[1]; for (i = 2; i <= 3; i++) if (v[i] > m) m = v[i]; print m }",
      "", "9\n" },
};

static void test_arrays_vs_mawk(void) {
    unsigned k;
    for (k = 0; k < sizeof(k_cases) / sizeof(k_cases[0]); k++) {
        int rc = shawk_exec(k_cases[k].prog, 0, k_cases[k].in, (int)strlen(k_cases[k].in), g_res, sizeof(g_res), &g_msg);
        if (rc != 0 || strcmp(g_res, k_cases[k].want)) printf("case %u: rc %d got [%s] msg %s\n", k, rc, g_res, g_msg ? g_msg : "");
        TEST_ASSERT_EQUAL(0, rc);
        TEST_ASSERT_EQUAL_STRING(k_cases[k].want, g_res);
    }
}

static void test_array_bound(void) {
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { for (i = 0; i < 300; i++) a[i] = i }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("tableaux pleins (borne de 256 elements)", g_msg);
    /* deleted elements are reused: 300 inserts with at most 10 live */
    TEST_ASSERT_EQUAL(0, shawk_exec("BEGIN { for (i = 0; i < 300; i++) { a[i] = i; if (i >= 10) delete a[i - 10] } n = 0; for (k in a) n++; print n }",
                                    0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("10\n", g_res);
}

static void test_array_syntax_errors(void) {
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { delete 3 }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("nom de tableau attendu apres delete", g_msg);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { x = 1 in 2 }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("nom de tableau attendu apres in", g_msg);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { split(\"a b\", 3) }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("split: le deuxieme argument doit etre un tableau", g_msg);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { a[1 }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
}

int main(void) {
    unity_init();
    RUN_TEST(test_arrays_vs_mawk);
    RUN_TEST(test_array_bound);
    RUN_TEST(test_array_syntax_errors);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
