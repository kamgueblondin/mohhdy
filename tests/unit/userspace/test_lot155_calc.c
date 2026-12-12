/* test_lot155_calc.c - Lot 155: expr, calc and factor (userspace/shell_calc.c).
 * expr expectations match GNU coreutils expr 9.x on the same arguments. */
#include "../../framework/unity.h"
#include <string.h>
#include "shell_calc.h"

static char g_out[4096];
static char g_err[512];
static void cap_out(const char *s) { strncat(g_out, s, sizeof(g_out) - strlen(g_out) - 1); }
static void cap_err(const char *s) {
    strncat(g_err, s, sizeof(g_err) - strlen(g_err) - 1);
    strncat(g_err, "\n", sizeof(g_err) - strlen(g_err) - 1);
}

/* words separated by single spaces; "~" stands for an empty argument */
static int sh(const char *line) {
    char cmd[32], args[24][128];
    int n = 0, k = 0, c = 0, prog;
    g_out[0] = 0;
    g_err[0] = 0;
    while (*line && *line != ' ' && c < 31) cmd[c++] = *line++;
    cmd[c] = 0;
    if (*line == ' ') line++;
    while (*line && n < 24) {
        if (*line == ' ') { args[n][k] = 0; if (!strcmp(args[n], "~")) args[n][0] = 0; n++; k = 0; line++; continue; }
        if (k < 127) args[n][k++] = *line;
        line++;
    }
    if (k && n < 24) { args[n][k] = 0; if (!strcmp(args[n], "~")) args[n][0] = 0; n++; }
    prog = shcl_lookup(cmd);
    if (prog < 0) return 99;
    return shcl_run(prog, args, n, cap_out, cap_err);
}

static long ev(const char *t, int *ok) {
    long v = 0;
    const char *m;
    *ok = shcl_eval(t, &v, &m) == 0;
    return v;
}

#define CALC_EQ(expect, text) do { int ok_; long v_ = ev(text, &ok_); TEST_ASSERT_TRUE(ok_); TEST_ASSERT_EQUAL((int)(expect), (int)v_); } while (0)
#define CALC_ERR(msgx, text) do { long v_; const char *m_ = 0; TEST_ASSERT_EQUAL(-1, shcl_eval(text, &v_, &m_)); TEST_ASSERT_EQUAL_STRING(msgx, m_); } while (0)

static void test_lookup(void) {
    TEST_ASSERT_EQUAL(SHCL_EXPR, shcl_lookup("expr"));
    TEST_ASSERT_EQUAL(SHCL_CALC, shcl_lookup("calc"));
    TEST_ASSERT_EQUAL(SHCL_FACTOR, shcl_lookup("factor"));
    TEST_ASSERT_EQUAL(-1, shcl_lookup("bc"));
    TEST_ASSERT_EQUAL(-1, shcl_lookup(0));
}

static void test_calc_precedence(void) {
    CALC_EQ(7, "1 + 2 * 3");
    CALC_EQ(9, "(1 + 2) * 3");
    CALC_EQ(-3, "-7 / 2");
    CALC_EQ(-1, "-7 % 2");
    CALC_EQ(1, "7 % -2");
    CALC_EQ(1024, "2 ** 10");
    CALC_EQ(512, "2 ** 3 ** 2");
    CALC_EQ(-4, "-2 ** 2");
    CALC_EQ(1, "1 ** 1000000000");
    CALC_EQ(-1, "(-1) ** 1000000001");
    CALC_EQ(1, "0 ** 0");
    CALC_EQ(0, "0 ** 5");
    CALC_EQ(255, "0xff");
    CALC_EQ(5, "0b101");
    CALC_EQ(12, "3 << 2");
    CALC_EQ(-2, "-8 >> 2");
    CALC_EQ(6, "0x0e & 7");
    CALC_EQ(7, "4 | 3");
    CALC_EQ(6, "5 ^ 3");
    CALC_EQ(-1, "~0");
    CALC_EQ(1, "!0");
    CALC_EQ(1, "3 < 4 && 4 <= 4");
    CALC_EQ(0, "3 > 4 || 4 >= 5");
    CALC_EQ(1, "2 == 2 != 0");
    CALC_EQ(10, "1 ? 10 : 20");
    CALC_EQ(30, "0 ? 10 : 1 ? 30 : 40");
    CALC_EQ(1, "1 + 2 == 3 & 1");
    CALC_EQ(-2147483647 - 1, "-2147483648");
    CALC_EQ(2147483647, "2147483647");
    CALC_EQ(2147483647, "0x7fffffff");
}

static void test_calc_errors(void) {
    CALC_ERR("depassement 32 bits", "2147483647 + 1");
    CALC_ERR("depassement 32 bits", "-2147483648 - 1");
    CALC_ERR("depassement 32 bits", "65536 * 65536");
    CALC_ERR("depassement 32 bits", "-(-2147483648)");
    CALC_ERR("depassement 32 bits", "-2147483648 / -1");
    CALC_ERR("depassement 32 bits", "2 ** 31");
    CALC_ERR("depassement 32 bits", "1 << 31");
    CALC_ERR("depassement 32 bits", "2147483648");
    CALC_ERR("depassement 32 bits", "99999999999");
    CALC_ERR("division par zero", "1 / 0");
    CALC_ERR("division par zero", "1 % (2 - 2)");
    CALC_ERR("decalage hors de 0..31", "1 << 32");
    CALC_ERR("decalage hors de 0..31", "1 >> -1");
    CALC_ERR("exposant negatif", "2 ** -1");
    CALC_ERR("erreur de syntaxe", "1 +");
    CALC_ERR("erreur de syntaxe", "(1");
    CALC_ERR("erreur de syntaxe", "1 2");
    CALC_ERR("erreur de syntaxe", "0x");
    CALC_ERR("erreur de syntaxe", "12abc");
    CALC_ERR("erreur de syntaxe", "1 ? 2");
    CALC_ERR("erreur de syntaxe", "");
}

static void test_calc_depth(void) {
    char t[400];
    int i;
    for (i = 0; i < 100; i++) t[i] = '(';
    t[100] = '1';
    for (i = 0; i < 100; i++) t[101 + i] = ')';
    t[201] = 0;
    CALC_ERR("expression trop imbriquee", t);
    for (i = 0; i < 20; i++) t[i] = '(';
    t[20] = '1';
    for (i = 0; i < 20; i++) t[21 + i] = ')';
    t[41] = 0;
    CALC_EQ(1, t);
}

static void test_calc_cmd(void) {
    TEST_ASSERT_EQUAL(0, sh("calc 6 * 7"));
    TEST_ASSERT_EQUAL_STRING("42\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("calc (1+2)*-3"));
    TEST_ASSERT_EQUAL_STRING("-9\n", g_out);
    TEST_ASSERT_EQUAL(1, sh("calc 1/0"));
    TEST_ASSERT_EQUAL_STRING("calc: division par zero\n", g_err);
    TEST_ASSERT_EQUAL(1, sh("calc"));
    TEST_ASSERT_EQUAL_STRING("calc: expression manquante\n", g_err);
}

static void test_expr_arith(void) {
    TEST_ASSERT_EQUAL(0, sh("expr 1 + 2 * 3"));
    TEST_ASSERT_EQUAL_STRING("7\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr ( 1 + 2 ) * 3"));
    TEST_ASSERT_EQUAL_STRING("9\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr -7 / 2"));
    TEST_ASSERT_EQUAL_STRING("-3\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr -7 % 2"));
    TEST_ASSERT_EQUAL_STRING("-1\n", g_out);
    TEST_ASSERT_EQUAL(1, sh("expr 2 - 2"));
    TEST_ASSERT_EQUAL_STRING("0\n", g_out);
    TEST_ASSERT_EQUAL(2, sh("expr 1 / 0"));
    TEST_ASSERT_EQUAL_STRING("expr: division par zero\n", g_err);
    TEST_ASSERT_EQUAL(2, sh("expr a + 1"));
    TEST_ASSERT_EQUAL_STRING("expr: argument non entier\n", g_err);
    TEST_ASSERT_EQUAL(2, sh("expr 2147483647 + 1"));
    TEST_ASSERT_EQUAL_STRING("expr: depassement 32 bits\n", g_err);
    TEST_ASSERT_EQUAL(2, sh("expr 1 +"));
    TEST_ASSERT_EQUAL(2, sh("expr ( 1"));
    TEST_ASSERT_EQUAL_STRING("expr: ')' attendu\n", g_err);
    TEST_ASSERT_EQUAL(2, sh("expr 1 2"));
    TEST_ASSERT_EQUAL_STRING("expr: erreur de syntaxe\n", g_err);
    TEST_ASSERT_EQUAL(2, sh("expr"));
}

static void test_expr_compare_logic(void) {
    TEST_ASSERT_EQUAL(0, sh("expr 10 > 9"));
    TEST_ASSERT_EQUAL_STRING("1\n", g_out);
    TEST_ASSERT_EQUAL(1, sh("expr 10 < 9"));
    TEST_ASSERT_EQUAL_STRING("0\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr 10 < 9a"));   /* string compare, as GNU expr */
    TEST_ASSERT_EQUAL_STRING("1\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr abc = abc"));
    TEST_ASSERT_EQUAL_STRING("1\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr abc != abd"));
    TEST_ASSERT_EQUAL(0, sh("expr 01 = 1"));
    TEST_ASSERT_EQUAL_STRING("1\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr ~ | b"));
    TEST_ASSERT_EQUAL_STRING("b\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr a | b"));
    TEST_ASSERT_EQUAL_STRING("a\n", g_out);
    TEST_ASSERT_EQUAL(1, sh("expr 0 | ~"));
    TEST_ASSERT_EQUAL_STRING("0\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr a & b"));
    TEST_ASSERT_EQUAL_STRING("a\n", g_out);
    TEST_ASSERT_EQUAL(1, sh("expr a & 0"));
    TEST_ASSERT_EQUAL_STRING("0\n", g_out);
}

static void test_expr_strings(void) {
    TEST_ASSERT_EQUAL(0, sh("expr length hello"));
    TEST_ASSERT_EQUAL_STRING("5\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr substr hello 2 3"));
    TEST_ASSERT_EQUAL_STRING("ell\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr substr hello 4 10"));
    TEST_ASSERT_EQUAL_STRING("lo\n", g_out);
    TEST_ASSERT_EQUAL(1, sh("expr substr hello 9 1"));
    TEST_ASSERT_EQUAL_STRING("\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr index hello lo"));
    TEST_ASSERT_EQUAL_STRING("3\n", g_out);
    TEST_ASSERT_EQUAL(1, sh("expr index hello z"));
    TEST_ASSERT_EQUAL_STRING("0\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr hello.txt : .*"));
    TEST_ASSERT_EQUAL_STRING("9\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr hello.txt : \\(.*\\)\\.txt"));
    TEST_ASSERT_EQUAL_STRING("hello\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr match abc123 abc"));
    TEST_ASSERT_EQUAL_STRING("3\n", g_out);
    TEST_ASSERT_EQUAL(1, sh("expr abc : b"));
    TEST_ASSERT_EQUAL_STRING("0\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr aaab : a*"));
    TEST_ASSERT_EQUAL_STRING("3\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr abc : abc$"));
    TEST_ASSERT_EQUAL_STRING("3\n", g_out);
    TEST_ASSERT_EQUAL(1, sh("expr abcd : abc$"));
    TEST_ASSERT_EQUAL(0, sh("expr + length"));
    TEST_ASSERT_EQUAL_STRING("length\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("expr length length"));
    TEST_ASSERT_EQUAL_STRING("6\n", g_out);
}

static void test_factor(void) {
    TEST_ASSERT_EQUAL(0, sh("factor 360 97 1 2147483647 2147483646"));
    TEST_ASSERT_EQUAL_STRING("360: 2 2 2 3 3 5\n97: 97\n1:\n2147483647: 2147483647\n"
                             "2147483646: 2 3 3 7 11 31 151 331\n", g_out);
    TEST_ASSERT_EQUAL(0, sh("factor 65536 4294"));
    TEST_ASSERT_EQUAL_STRING("65536: 2 2 2 2 2 2 2 2 2 2 2 2 2 2 2 2\n4294: 2 19 113\n", g_out);
    TEST_ASSERT_EQUAL(1, sh("factor 0 x 12"));
    TEST_ASSERT_EQUAL_STRING("factor: 0: entier positif 32 bits attendu\nfactor: x: entier positif 32 bits attendu\n", g_err);
    TEST_ASSERT_EQUAL_STRING("12: 2 2 3\n", g_out);
    TEST_ASSERT_EQUAL(1, sh("factor 2147483648"));
    TEST_ASSERT_EQUAL(1, sh("factor"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_lookup);
    RUN_TEST(test_calc_precedence);
    RUN_TEST(test_calc_errors);
    RUN_TEST(test_calc_depth);
    RUN_TEST(test_calc_cmd);
    RUN_TEST(test_expr_arith);
    RUN_TEST(test_expr_compare_logic);
    RUN_TEST(test_expr_strings);
    RUN_TEST(test_factor);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
