/* test_lot155_more.c - Lot 155: printf, od, strings, cal, column, join and
 * numfmt (userspace/shell_more.c). printf, od, numfmt and join outputs were
 * checked against GNU coreutils on the same input. */
#define MFS_N 32
#include "../../framework/unity.h"
#include "mockfs.h"
#include <string.h>
#include <stdio.h>
#include "shell_more.h"

static char g_res[4096];
static char g_out[16384];
static char g_err[512];
static void cap_out(const char *s) { strncat(g_out, s, sizeof(g_out) - strlen(g_out) - 1); }
static void cap_err(const char *s) {
    strncat(g_err, s, sizeof(g_err) - strlen(g_err) - 1);
    strncat(g_err, "\n", sizeof(g_err) - strlen(g_err) - 1);
}
static int sh(const char *cmd, int argc, const char **argv) {
    char args[12][128];
    int i;
    g_out[0] = 0;
    g_err[0] = 0;
    for (i = 0; i < argc; i++) strcpy(args[i], argv[i]);
    return shmr_run(&mfs_io, "/home", shmr_lookup(cmd), args, argc, cap_out, cap_err);
}
static int pf(const char *fmt, int argc, const char **argv, const char **msg) {
    char args[12][128];
    int i;
    for (i = 0; i < argc; i++) strcpy(args[i], argv[i]);
    return shmr_printf(fmt, args, argc, g_res, sizeof(g_res), msg);
}

static void test_printf(void) {
    const char *m;
    {
        const char *a[] = { "abc", "7", "-7", "255", "5", "7" };
        TEST_ASSERT_TRUE(pf("%5.2s|%-4d|%04d|%x|%+d|%.3d\\n", 6, a, &m) > 0);
        TEST_ASSERT_EQUAL_STRING("   ab|7   |-007|ff|+5|007\n", g_res);
    }
    {
        const char *a[] = { "a", "1", "b", "2", "c" };
        TEST_ASSERT_TRUE(pf("%s=%d;", 5, a, &m) > 0);
        TEST_ASSERT_EQUAL_STRING("a=1;b=2;c=0;", g_res);   /* format reused, missing arg is 0 */
    }
    {
        const char *a[] = { "0x1F", "017", "'A", "4294967295" };
        TEST_ASSERT_TRUE(pf("%d %d %d %u\\n", 4, a, &m) > 0);
        TEST_ASSERT_EQUAL_STRING("31 15 65 4294967295\n", g_res);
    }
    {
        const char *a[] = { "255", "255", "hello" };
        TEST_ASSERT_TRUE(pf("%X %o %c%%\\t\\101\\0101\\n", 3, a, &m) > 0);
        TEST_ASSERT_EQUAL_STRING("FF 377 h%\tA\b1\n", g_res);
    }
    {
        const char *a[] = { "x\\ty" };
        TEST_ASSERT_TRUE(pf("[%b]", 1, a, &m) > 0);
        TEST_ASSERT_EQUAL_STRING("[x\ty]", g_res);
    }
    TEST_ASSERT_EQUAL(0, pf("", 0, 0, &m));
    TEST_ASSERT_TRUE(pf("no args\\n", 0, 0, &m) > 0);
    TEST_ASSERT_EQUAL_STRING("no args\n", g_res);
    {
        const char *a[] = { "12abc" };
        TEST_ASSERT_EQUAL(-1, pf("%d", 1, a, &m));
        TEST_ASSERT_EQUAL_STRING("argument numerique invalide", m);
    }
    TEST_ASSERT_EQUAL(-1, pf("%q", 0, 0, &m));
    TEST_ASSERT_EQUAL_STRING("conversion inconnue", m);
    TEST_ASSERT_EQUAL(-1, pf("%5", 0, 0, &m));
    TEST_ASSERT_EQUAL_STRING("format incomplet", m);
    {
        const char *a[] = { "0" };
        TEST_ASSERT_TRUE(pf("[%.0d][% d]", 1, a, &m) > 0);
        TEST_ASSERT_EQUAL_STRING("[][ 0]", g_res);
    }
}

static void test_calendar_math(void) {
    TEST_ASSERT_EQUAL(6, shmr_weekday(2026, 12, 12));  /* Saturday */
    TEST_ASSERT_EQUAL(2, shmr_weekday(2026, 12, 1));   /* Tuesday */
    TEST_ASSERT_EQUAL(4, shmr_weekday(1970, 1, 1));    /* Thursday */
    TEST_ASSERT_EQUAL(6, shmr_weekday(2000, 1, 1));    /* Saturday */
    TEST_ASSERT_EQUAL(1, shmr_weekday(1, 1, 1));       /* proleptic Gregorian Monday */
    TEST_ASSERT_EQUAL(29, shmr_month_days(2024, 2));
    TEST_ASSERT_EQUAL(28, shmr_month_days(1900, 2));
    TEST_ASSERT_EQUAL(29, shmr_month_days(2000, 2));
    TEST_ASSERT_EQUAL(31, shmr_month_days(2026, 12));
    TEST_ASSERT_EQUAL(30, shmr_month_days(2026, 11));
}

static void test_cal(void) {
    {
        const char *a[] = { "12", "2026" };
        TEST_ASSERT_EQUAL(0, sh("cal", 2, a));
        TEST_ASSERT_EQUAL_STRING("   Decembre 2026\nLu Ma Me Je Ve Sa Di\n    1  2  3  4  5  6\n"
                                 " 7  8  9 10 11 12 13\n14 15 16 17 18 19 20\n21 22 23 24 25 26 27\n"
                                 "28 29 30 31\n", g_out);
    }
    {
        const char *a[] = { "2", "2021" };   /* February 2021 starts on Monday, 4 full weeks */
        TEST_ASSERT_EQUAL(0, sh("cal", 2, a));
        TEST_ASSERT_EQUAL_STRING("    Fevrier 2021\nLu Ma Me Je Ve Sa Di\n 1  2  3  4  5  6  7\n"
                                 " 8  9 10 11 12 13 14\n15 16 17 18 19 20 21\n22 23 24 25 26 27 28\n", g_out);
    }
    {
        const char *a[] = { "2027" };
        TEST_ASSERT_EQUAL(0, sh("cal", 1, a));
        TEST_ASSERT_TRUE(strstr(g_out, "    Janvier 2027\n") == g_out);
        TEST_ASSERT_TRUE(strstr(g_out, "   Decembre 2027\n") != 0);
    }
    {
        const char *a[] = { "13", "2026" };
        TEST_ASSERT_EQUAL(1, sh("cal", 2, a));
        TEST_ASSERT_EQUAL_STRING("cal: 13: mois 1..12 attendu\n", g_err);
    }
    TEST_ASSERT_EQUAL(1, sh("cal", 0, 0));
    TEST_ASSERT_EQUAL_STRING("cal: annee attendue (cal [MOIS] ANNEE)\n", g_err);
}

static void test_numfmt(void) {
    char t[32];
    shmr_to_iec(1536, t); TEST_ASSERT_EQUAL_STRING("1.5K", t);
    shmr_to_iec(10240, t); TEST_ASSERT_EQUAL_STRING("10K", t);
    shmr_to_iec(10241, t); TEST_ASSERT_EQUAL_STRING("11K", t);
    shmr_to_iec(1048575, t); TEST_ASSERT_EQUAL_STRING("1.0M", t);
    shmr_to_iec(1023, t); TEST_ASSERT_EQUAL_STRING("1023", t);
    shmr_to_iec(3221225472UL, t); TEST_ASSERT_EQUAL_STRING("3.0G", t);
    TEST_ASSERT_EQUAL(1536, shmr_from_iec("1.5K"));
    TEST_ASSERT_EQUAL(2097152, shmr_from_iec("2M"));
    TEST_ASSERT_EQUAL(103, shmr_from_iec("0.1K"));
    TEST_ASSERT_EQUAL(1035, shmr_from_iec("1.01K"));
    TEST_ASSERT_EQUAL(1073741824, shmr_from_iec("1G"));
    TEST_ASSERT_EQUAL(42, shmr_from_iec("42"));
    TEST_ASSERT_EQUAL(-1, shmr_from_iec("2G"));
    TEST_ASSERT_EQUAL(-1, shmr_from_iec("1.0001K"));
    TEST_ASSERT_EQUAL(-1, shmr_from_iec("K"));
    TEST_ASSERT_EQUAL(-1, shmr_from_iec("1X"));
    {
        const char *a[] = { "--to=iec", "1536", "x", "2048" };
        TEST_ASSERT_EQUAL(2, sh("numfmt", 4, a));
        TEST_ASSERT_EQUAL_STRING("1.5K\n2.0K\n", g_out);
        TEST_ASSERT_EQUAL_STRING("numfmt: x: nombre invalide\n", g_err);
    }
    {
        const char *a[] = { "--from=iec", "4K" };
        TEST_ASSERT_EQUAL(0, sh("numfmt", 2, a));
        TEST_ASSERT_EQUAL_STRING("4096\n", g_out);
    }
    {
        const char *a[] = { "12" };
        TEST_ASSERT_EQUAL(1, sh("numfmt", 1, a));
    }
}

static void test_od_strings(void) {
    mfs_reset();
    mfs_add("/home/h.txt", 0, "hi\tA\n\001z", 7);
    mfs_add("/home/bin", 0, "\001\002abc\377hello world\000xy\000long enough", 32);
    {
        const char *a[] = { "-c", "h.txt" };
        TEST_ASSERT_EQUAL(0, sh("od", 2, a));
        TEST_ASSERT_EQUAL_STRING("0000000   h   i  \\t   A  \\n 001   z\n0000007\n", g_out);
    }
    {
        const char *a[] = { "-b", "h.txt" };
        TEST_ASSERT_EQUAL(0, sh("od", 2, a));
        TEST_ASSERT_EQUAL_STRING("0000000 150 151 011 101 012 001 172\n0000007\n", g_out);
    }
    {
        const char *a[] = { "h.txt" };
        TEST_ASSERT_EQUAL(0, sh("od", 1, a));
        TEST_ASSERT_EQUAL_STRING("0000000 064550 040411 000412 000172\n0000007\n", g_out);
    }
    {
        const char *a[] = { "-x", "h.txt" };
        TEST_ASSERT_EQUAL(0, sh("od", 2, a));
        TEST_ASSERT_EQUAL_STRING("0000000 6968 4109 010a 007a\n0000007\n", g_out);
    }
    {
        const char *a[] = { "bin" };
        TEST_ASSERT_EQUAL(0, sh("strings", 1, a));
        TEST_ASSERT_EQUAL_STRING("hello world\nlong enough\n", g_out);
    }
    {
        const char *a[] = { "-n", "2", "bin" };
        TEST_ASSERT_EQUAL(0, sh("strings", 3, a));
        TEST_ASSERT_EQUAL_STRING("abc\nhello world\nxy\nlong enough\n", g_out);
    }
    {
        const char *a[] = { "-n", "0", "bin" };
        TEST_ASSERT_EQUAL(1, sh("strings", 3, a));
    }
    {
        const char *a[] = { "nope" };
        TEST_ASSERT_EQUAL(1, sh("od", 1, a));
        TEST_ASSERT_EQUAL_STRING("od: nope: introuvable\n", g_err);
    }
}

static void test_column_join(void) {
    mfs_reset();
    mfs_add("/home/t", 0, "name size\nkernel.bin 812345\n\na 1\n", 34);
    mfs_add("/home/c.csv", 0, "id,name\n10,alpha\n7,b\n", 21);
    mfs_add("/home/a", 0, "1 one\n2 two\n3 three\n", 20);
    mfs_add("/home/b", 0, "1 un\n3 trois\n3 tres\n4 quatre\n", 29);
    mfs_add("/home/u", 0, "2 x\n1 y\n", 8);
    {
        const char *a[] = { "-t", "t" };
        TEST_ASSERT_EQUAL(0, sh("column", 2, a));
        TEST_ASSERT_EQUAL_STRING("name        size\nkernel.bin  812345\na           1\n", g_out);
    }
    {
        const char *a[] = { "-t", "-s", ",", "c.csv" };
        TEST_ASSERT_EQUAL(0, sh("column", 4, a));
        TEST_ASSERT_EQUAL_STRING("id  name\n10  alpha\n7   b\n", g_out);
    }
    {
        const char *a[] = { "t" };
        TEST_ASSERT_EQUAL(1, sh("column", 1, a));
    }
    {
        const char *a[] = { "a", "b" };
        TEST_ASSERT_EQUAL(0, sh("join", 2, a));
        TEST_ASSERT_EQUAL_STRING("1 one un\n3 three trois\n3 three tres\n", g_out);
    }
    {
        /* field 2 of a (one, two, three) is not sorted: refused, as GNU join --check-order */
        const char *a[] = { "-1", "2", "-2", "2", "a", "b" };
        TEST_ASSERT_EQUAL(1, sh("join", 6, a));
        TEST_ASSERT_EQUAL_STRING("join: a: non trie\n", g_err);
    }
    {
        const char *a[] = { "a", "u" };
        TEST_ASSERT_EQUAL(1, sh("join", 2, a));
        TEST_ASSERT_EQUAL_STRING("join: u: non trie\n", g_err);
    }
    {
        const char *a[] = { "a" };
        TEST_ASSERT_EQUAL(1, sh("join", 1, a));
        TEST_ASSERT_EQUAL_STRING("join: deux fichiers attendus\n", g_err);
    }
    TEST_ASSERT_EQUAL(SHMR_PRINTF, shmr_lookup("printf"));
    TEST_ASSERT_EQUAL(-1, shmr_lookup("tee"));
}

/* Lot 156: printf %f %e %g (flags, width, precision, the format reused
 * for extra arguments) through shell_awknum.c; expected text from
 * Python's % operator on the same doubles (C rounding, binary64) */
typedef struct { const char *fmt; const char *a[3]; int n; const char *want; } pfcase_t;
static const pfcase_t k_pf[] = {
    { "%.2f|%e|%g", { "3.14159", "12345.678", "0.0001" }, 3, "3.14|1.234568e+04|0.0001" },
    { "%8.3f|%-8.2e|%+g", { "2.5", "-0.000123", "100000" }, 3, "   2.500|-1.23e-04|+100000" },
    { "%.0f %.0f %.0f", { "0.5", "1.5", "2.5" }, 3, "0 2 2" },
    { "%#.0f|%#g|%G", { "5", "1.5", "1e-10" }, 3, "5.|1.50000|1E-10" },
    { "%010.4f", { "-3.14159" }, 1, "-0003.1416" },
    { "%.3f\\n", { "1", "2.0005", "1e3" }, 3, "1.000\n2.001\n1000.000\n" },
    { "%g %g", { "1e300", "123456789" }, 2, "1e+300 1.23457e+08" },
    { "%5.1f%%", { "99.44" }, 1, " 99.4%" },
};

static void test_printf_floats(void) {
    unsigned k;
    for (k = 0; k < sizeof(k_pf) / sizeof(k_pf[0]); k++) {
        char args[3][128];
        const char *msg;
        int i;
        for (i = 0; i < k_pf[k].n; i++) snprintf(args[i], sizeof(args[i]), "%s", k_pf[k].a[i]);
        TEST_ASSERT_TRUE(shmr_printf(k_pf[k].fmt, args, k_pf[k].n, g_res, sizeof(g_res), &msg) >= 0);
        if (strcmp(g_res, k_pf[k].want)) printf("printf %u: got [%s] want [%s]\n", k, g_res, k_pf[k].want);
        TEST_ASSERT_EQUAL_STRING(k_pf[k].want, g_res);
    }
    {
        char args[1][128];
        const char *msg;
        snprintf(args[0], sizeof(args[0]), "3.5abc");
        TEST_ASSERT_EQUAL(-1, shmr_printf("%f", args, 1, g_res, sizeof(g_res), &msg));
        TEST_ASSERT_EQUAL_STRING("argument numerique invalide", msg);
    }
}

int main(void) {
    unity_init();
    RUN_TEST(test_printf_floats);
    RUN_TEST(test_printf);
    RUN_TEST(test_calendar_math);
    RUN_TEST(test_cal);
    RUN_TEST(test_numfmt);
    RUN_TEST(test_od_strings);
    RUN_TEST(test_column_join);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
