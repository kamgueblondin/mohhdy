/* Lot 156: the binary64 printf of the shell awk (userspace/shell_awknum.c)
 * against the C library of the host. glibc rounds the exact binary value
 * (ties to even), which is the contract of akn_printf, so every case is
 * compared with snprintf on the same double: fixed vectors (ties, carries,
 * 1e23, subnormals, huge values, negative zero) and 20000 pseudo-random
 * doubles through 24 formats. Plus the awk number-to-string rule, the
 * numeric prefix of strings and "looks numeric", checked by hand. */
#include "../../framework/unity.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "shell_awknum.h"

static double d_of(jf64 v) { double d; memcpy(&d, &v, 8); return d; }
/* bit equality with a double: the parameter is a real binary64 object,
 * so the run_all_tests build (-m32 -std=c99, x87, constants evaluated
 * in long double) compares against the rounded double, not 80 bits */
static int same_bits(jf64 v, double w) { return memcmp(&v, &w, 8) == 0; }
static jf64 j_of(double d) { jf64 v; memcpy(&v, &d, 8); return v; }

static char g_a[2048], g_b[2048];
static int g_bad;

static void check1(const char *fmt, double d) {
    akn_arg_t a;
    const char *msg;
    a.isnum = 1; a.num = j_of(d); a.str = "";
    if (akn_printf(fmt, &a, 1, g_a, (int)sizeof(g_a), &msg) < 0) { printf("  %s %.17g: error %s\n", fmt, d, msg); g_bad++; return; }
    snprintf(g_b, sizeof(g_b), fmt, d);
    /* glibc prints "1.e+06" for %#g of 999999.5 (the rounding carry
     * changes the exponent and glibc keeps the old digit count); C11
     * 7.21.6.1 asks for P - 1 = 5 digits after the point */
    if (!strcmp(fmt, "%#g") && d == 999999.5) snprintf(g_b, sizeof(g_b), "1.00000e+06");
    if (strcmp(g_a, g_b)) {
        if (g_bad < 20) printf("  %s %.17g: got [%s] want [%s]\n", fmt, d, g_a, g_b);
        g_bad++;
    }
}

static void check_int(const char *fmt, double d) {
    akn_arg_t a;
    const char *msg;
    long long v = (long long)d;
    a.isnum = 1; a.num = j_of(d); a.str = "";
    (void)akn_printf(fmt, &a, 1, g_a, (int)sizeof(g_a), &msg);
    {
        /* the host conversion with a long long argument */
        char f2[32];
        int i, k = 0;
        for (i = 0; fmt[i]; i++) {
            char c = fmt[i];
            if (c == 'd' || c == 'i' || c == 'o' || c == 'u' || c == 'x' || c == 'X') { f2[k++] = 'l'; f2[k++] = 'l'; }
            f2[k++] = c;
        }
        f2[k] = 0;
        snprintf(g_b, sizeof(g_b), f2, v);
    }
    if (strcmp(g_a, g_b)) { if (g_bad < 20) printf("  %s %.17g: got [%s] want [%s]\n", fmt, d, g_a, g_b); g_bad++; }
}

static const char *const k_ffmt[] = {
    "%f", "%.0f", "%.1f", "%.2f", "%.3f", "%.10f", "%.20f", "%e", "%.0e", "%.3e", "%.15e", "%E",
    "%g", "%.1g", "%.3g", "%.10g", "%.17g", "%G", "%#g", "%#.0f", "%+.3f", "% .2e", "%12.4f", "%-12.3g|",
};

static const double k_vec[] = {
    0.0, 1.0, -1.0, 0.5, 0.125, 0.375, 2.5, 3.5, -2.5, 0.05, 0.15, 0.25, 1e-5, 1e-4, 123456.0, 1234567.0,
    9.9999995, 0.99999999, 9.5, 99.5, 999999.5, 1e15, 1e16, 1e21, 1e22, 1e23, 1.7976931348623157e308,
    2.2250738585072014e-308, 4.9406564584124654e-324, 3.141592653589793, 2.718281828459045, 1.0 / 3.0,
    0.1, 0.2, 0.30000000000000004, 1e-10, 6.02214076e23, 12345.678, -0.000123, 5e-7, 4.35, 2.675,
};

static void test_vectors_against_libc(void) {
    unsigned i, f;
    g_bad = 0;
    for (i = 0; i < sizeof(k_vec) / sizeof(k_vec[0]); i++)
        for (f = 0; f < sizeof(k_ffmt) / sizeof(k_ffmt[0]); f++) check1(k_ffmt[f], k_vec[i]);
    check1("%f", -0.0);
    check1("%g", -0.0);
    check1("%05.1f", -2.25);
    check1("%010.3e", 1234.5);
    check1("%+08.2f", 3.14159);
    TEST_ASSERT_EQUAL(0, g_bad);
}

static uint64_t g_seed = 0x9E3779B97F4A7C15ULL;
static uint64_t next64(void) {
    g_seed ^= g_seed << 13; g_seed ^= g_seed >> 7; g_seed ^= g_seed << 17;
    return g_seed;
}

static void test_random_doubles_against_libc(void) {
    int i;
    unsigned f;
    g_bad = 0;
    for (i = 0; i < 20000; i++) {
        uint64_t r = next64();
        double d;
        if (i % 3 == 0) {
            /* values of everyday size: m * 10^e with a few digits */
            int e = (int)(next64() % 17) - 8;
            double m = (double)(int64_t)(r % 2000001) - 1000000.0, p = 1.0;
            int k;
            for (k = 0; k < (e < 0 ? -e : e); k++) p *= 10.0;
            d = e < 0 ? m / p : m * p;
        } else {
            jf64 v = r;
            if (((v >> 52) & 0x7FF) == 0x7FF) v &= ~0x4000000000000000ULL;   /* no inf or NaN */
            d = d_of(v);
        }
        f = (unsigned)(next64() % (sizeof(k_ffmt) / sizeof(k_ffmt[0])));
        /* %f of huge values makes 300-digit strings: fine, but keep the
         * random run quick by using %e for them */
        if ((d > 1e60 || d < -1e60) && (k_ffmt[f][1] == 'f' || k_ffmt[f][2] == 'f' || k_ffmt[f][3] == 'f')) f = 7;
        check1(k_ffmt[f], d);
    }
    if (g_bad) printf("  %d random mismatches\n", g_bad);
    TEST_ASSERT_EQUAL(0, g_bad);
}

static void test_integer_conversions(void) {
    static const double v[] = { 0, 1, -1, 42, -42, 3.9, -3.9, 255, 65535, 2147483648.0, -2147483649.0, 1e15, 4294967296.0 };
    static const char *const f[] = { "%d", "%i", "%5d", "%-5d|", "%05d", "%+d", "% d", "%.3d", "%x", "%X", "%#x", "%o", "%#o", "%u", "%8.4x" };
    unsigned i, k;
    g_bad = 0;
    for (i = 0; i < sizeof(v) / sizeof(v[0]); i++)
        for (k = 0; k < sizeof(f) / sizeof(f[0]); k++) check_int(f[k], v[i]);
    TEST_ASSERT_EQUAL(0, g_bad);
}

static void test_strings_chars_and_star(void) {
    akn_arg_t a[4];
    const char *msg;
    a[0].isnum = 0; a[0].num = j_of(0); a[0].str = "hello";
    a[1].isnum = 1; a[1].num = j_of(65); a[1].str = "65";
    a[2].isnum = 1; a[2].num = j_of(8); a[2].str = "8";
    a[3].isnum = 1; a[3].num = j_of(3.14159); a[3].str = "3.14159";
    TEST_ASSERT_EQUAL(5, akn_printf("%s", a, 1, g_a, (int)sizeof(g_a), &msg));
    akn_printf("[%8s|%-8s|%.2s|%c|%c]", a, 4, g_a, (int)sizeof(g_a), &msg);
    /* args: hello, 65 (as %s: its text), 8 -> %.2s of "8", 3.14159 -> %c of a number */
    TEST_ASSERT_EQUAL_STRING("[   hello|65      |8|\003|]", g_a);
    akn_printf("%c%c", a, 2, g_a, (int)sizeof(g_a), &msg);
    TEST_ASSERT_EQUAL_STRING("hA", g_a);
    akn_printf("%*.*f|%-*d|", a + 2, 2, g_a, (int)sizeof(g_a), &msg);
    /* width 8 from a[2], precision from a[3] (3), value missing: 0 */
    TEST_ASSERT_EQUAL_STRING("   0.000|0|", g_a);
    akn_printf("%d%% %s|%d", a, 1, g_a, (int)sizeof(g_a), &msg);
    TEST_ASSERT_EQUAL_STRING("0% |0", g_a);
    TEST_ASSERT_EQUAL(-1, akn_printf("%k", a, 1, g_a, (int)sizeof(g_a), &msg));
    TEST_ASSERT_EQUAL_STRING("printf: conversion inconnue", msg);
    TEST_ASSERT_EQUAL(-1, akn_printf("abc%", a, 1, g_a, (int)sizeof(g_a), &msg));
    TEST_ASSERT_EQUAL_STRING("printf: format incomplet", msg);
    TEST_ASSERT_EQUAL(-1, akn_printf("%200s", a, 1, g_a, 50, &msg));
    TEST_ASSERT_EQUAL_STRING("printf: sortie trop longue", msg);
}

static void test_inf_nan(void) {
    akn_arg_t a;
    const char *msg;
    a.isnum = 1; a.str = "";
    a.num = JF_INF; akn_printf("%f %e %g %5.1f|%G", (akn_arg_t[]){ a, a, a, a, a }, 5, g_a, (int)sizeof(g_a), &msg);
    TEST_ASSERT_EQUAL_STRING("inf inf inf   inf|INF", g_a);
    a.num = JF_NINF; akn_printf("%f", &a, 1, g_a, (int)sizeof(g_a), &msg);
    TEST_ASSERT_EQUAL_STRING("-inf", g_a);
    a.num = JF_NAN; akn_printf("%g", &a, 1, g_a, (int)sizeof(g_a), &msg);
    TEST_ASSERT_EQUAL_STRING("nan", g_a);
}

static void test_num_to_str(void) {
    char o[64];
    akn_num_to_str(j_of(42), "%.6g", o, 64);           TEST_ASSERT_EQUAL_STRING("42", o);
    akn_num_to_str(j_of(-7), "%.6g", o, 64);           TEST_ASSERT_EQUAL_STRING("-7", o);
    akn_num_to_str(j_of(2147483648.0), "%.6g", o, 64); TEST_ASSERT_EQUAL_STRING("2147483648", o);
    akn_num_to_str(j_of(9007199254740992.0), "%.6g", o, 64); TEST_ASSERT_EQUAL_STRING("9007199254740992", o);
    akn_num_to_str(j_of(1152921504606846976.0), "%.6g", o, 64); TEST_ASSERT_EQUAL_STRING("1152921504606846976", o);
    akn_num_to_str(j_of(1e30), "%.6g", o, 64);         TEST_ASSERT_EQUAL_STRING("1e+30", o);
    /* the mawk range of integers: [-2^63, 2^64] */
    akn_num_to_str(j_of(9223372036854775808.0), "%.6g", o, 64);  TEST_ASSERT_EQUAL_STRING("9223372036854775808", o);
    akn_num_to_str(j_of(18446744073709551616.0), "%.6g", o, 64); TEST_ASSERT_EQUAL_STRING("18446744073709551616", o);
    akn_num_to_str(j_of(36893488147419103232.0), "%.6g", o, 64); TEST_ASSERT_EQUAL_STRING("3.68935e+19", o);
    akn_num_to_str(j_of(1e19), "%.6g", o, 64);                   TEST_ASSERT_EQUAL_STRING("10000000000000000000", o);
    akn_num_to_str(j_of(-9223372036854775808.0), "%.6g", o, 64); TEST_ASSERT_EQUAL_STRING("-9223372036854775808", o);
    akn_num_to_str(j_of(-1e19), "%.6g", o, 64);                  TEST_ASSERT_EQUAL_STRING("-1e+19", o);
    akn_num_to_str(j_of(0.1 + 0.2), "%.6g", o, 64);    TEST_ASSERT_EQUAL_STRING("0.3", o);
    akn_num_to_str(j_of(1.0 / 3.0), "%.6g", o, 64);    TEST_ASSERT_EQUAL_STRING("0.333333", o);
    akn_num_to_str(j_of(3.14159), "%.2f", o, 64);      TEST_ASSERT_EQUAL_STRING("3.14", o);
    akn_num_to_str(j_of(-0.0), "%.6g", o, 64);         TEST_ASSERT_EQUAL_STRING("0", o);
    akn_num_to_str(j_of(1e-5), "%.6g", o, 64);         TEST_ASSERT_EQUAL_STRING("1e-05", o);
    /* a bad CONVFMT falls back to %.6g */
    akn_num_to_str(j_of(2.5), "%q", o, 64);            TEST_ASSERT_EQUAL_STRING("2.5", o);
}

static void test_prefix_and_looks_num(void) {
    int u;
    jf64 v;
    TEST_ASSERT_TRUE(d_of(akn_parse_prefix(".5", &u)) == 0.5);       TEST_ASSERT_EQUAL(2, u);
    TEST_ASSERT_TRUE(d_of(akn_parse_prefix("5.", &u)) == 5.0);       TEST_ASSERT_EQUAL(2, u);
    TEST_ASSERT_TRUE(d_of(akn_parse_prefix("1e3", &u)) == 1000.0);   TEST_ASSERT_EQUAL(3, u);
    TEST_ASSERT_TRUE(d_of(akn_parse_prefix(" +2 ", &u)) == 2.0);     TEST_ASSERT_EQUAL(3, u);
    TEST_ASSERT_TRUE(d_of(akn_parse_prefix("1e", &u)) == 1.0);       TEST_ASSERT_EQUAL(1, u);
    TEST_ASSERT_TRUE(d_of(akn_parse_prefix("1e+", &u)) == 1.0);      TEST_ASSERT_EQUAL(1, u);
    TEST_ASSERT_TRUE(d_of(akn_parse_prefix("0x10", &u)) == 0.0);     TEST_ASSERT_EQUAL(1, u);
    TEST_ASSERT_TRUE(d_of(akn_parse_prefix("-.e3", &u)) == 0.0);     TEST_ASSERT_EQUAL(0, u);
    TEST_ASSERT_TRUE(d_of(akn_parse_prefix("12abc", &u)) == 12.0);   TEST_ASSERT_EQUAL(2, u);
    TEST_ASSERT_TRUE(same_bits(akn_parse_prefix("-3.25e-2x", &u), -0.0325)); TEST_ASSERT_EQUAL(8, u);
    TEST_ASSERT_EQUAL(0, akn_parse_prefix("abc", &u) != 0);          TEST_ASSERT_EQUAL(0, u);
    TEST_ASSERT_EQUAL(1, akn_looks_num(" 3.0 ", &v));                TEST_ASSERT_TRUE(d_of(v) == 3.0);
    TEST_ASSERT_EQUAL(1, akn_looks_num("1e3", &v));
    TEST_ASSERT_EQUAL(1, akn_looks_num("-.5", &v));
    TEST_ASSERT_EQUAL(0, akn_looks_num("3x", &v));
    TEST_ASSERT_EQUAL(0, akn_looks_num("", &v));
    TEST_ASSERT_EQUAL(0, akn_looks_num(" ", &v));
    TEST_ASSERT_EQUAL(0, akn_looks_num("0x1A", &v));
}

static void test_exact_decimal(void) {
    char d[AKN_DIGITS_MAX + 2];
    int p, n;
    n = akn_decimal(j_of(0.1), d, &p);
    TEST_ASSERT_EQUAL_STRING("1000000000000000055511151231257827021181583404541015625", d);
    TEST_ASSERT_EQUAL(55, n);
    TEST_ASSERT_EQUAL(0, p);
    n = akn_decimal(j_of(1e23), d, &p);
    TEST_ASSERT_EQUAL_STRING("99999999999999991611392", d);
    TEST_ASSERT_EQUAL(23, p);
    n = akn_decimal(j_of(4.9406564584124654e-324), d, &p);
    TEST_ASSERT_EQUAL(751, n);
    TEST_ASSERT_EQUAL(-323, p);
    TEST_ASSERT_EQUAL(0, akn_decimal(j_of(0.0), d, &p));
    TEST_ASSERT_EQUAL(-1, akn_decimal(JF_INF, d, &p));
}

int main(void) {
    unity_init();
    RUN_TEST(test_vectors_against_libc);
    RUN_TEST(test_random_doubles_against_libc);
    RUN_TEST(test_integer_conversions);
    RUN_TEST(test_strings_chars_and_star);
    RUN_TEST(test_inf_nan);
    RUN_TEST(test_num_to_str);
    RUN_TEST(test_prefix_and_looks_num);
    RUN_TEST(test_exact_decimal);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
