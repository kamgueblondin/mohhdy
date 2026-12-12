/* test_lot155_awk.c - Lot 155: integer awk (userspace/shell_awk.c).
 * Expected outputs match GNU awk / mawk on the same program and input
 * (integer programs only). */
#define MFS_N 16
#include "../../framework/unity.h"
#include "mockfs.h"
#include <string.h>
#include "shell_awk.h"

static char g_res[8192];
static const char *g_msg;
static const char *IN = "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n";

static int aw(const char *prog, char fs, const char *in) {
    return shawk_exec(prog, fs, in, (int)strlen(in), g_res, sizeof(g_res), &g_msg);
}
#define AWK_EQ(expect, prog, in) do { TEST_ASSERT_EQUAL(0, aw(prog, 0, in)); TEST_ASSERT_EQUAL_STRING(expect, g_res); } while (0)
#define AWK_ERR(m, prog) do { TEST_ASSERT_EQUAL(-1, aw(prog, 0, "a b\n")); TEST_ASSERT_EQUAL_STRING(m, g_msg); } while (0)

static void test_fields_and_patterns(void) {
    AWK_EQ("alice\nbob\ncarol\n", "{ print $1 }", IN);
    AWK_EQ("paris alice\nparis carol\n", "/paris/ { print $3, $1 }", IN);
    AWK_EQ("carol 35 paris\n", "$2 > 30", IN);
    AWK_EQ("bob 25 lyon\n", "$2 < 30", IN);
    AWK_EQ("1 3\n2 3\n3 3\n", "{ print NR, NF }", IN);
    AWK_EQ("paris\nlyon\nparis\n", "{ print $NF }", IN);
    AWK_EQ("bob\n", "$3 !~ /^p/ { print $1 }", IN);
    AWK_EQ("alice\ncarol\n", "$1 ~ \"c\" { print $1 }", IN);
    AWK_EQ("bob 25 lyon\n", "NR == 2", IN);
    AWK_EQ("alice 30 paris\nbob 25 lyon\n", "NR <= 2 && $2 >= 25", IN);
    AWK_EQ("\n", "{ print $7 }", "x\n");
}

static void test_begin_end_and_vars(void) {
    AWK_EQ("90\n", "{ s += $2 } END { print s }", IN);
    AWK_EQ("start\n3\n", "BEGIN { print \"start\" } END { print NR }", IN);
    AWK_EQ("30\n", "{ s = s + $2; n++ } END { print s / n }", IN);
    AWK_EQ("max=35 carol\n", "$2 > m { m = $2; who = $1 } END { print \"max=\" m, who }", IN);
    AWK_EQ("7\n", "BEGIN { x = 3; x *= 2; x++; print x }", "");
    AWK_EQ("1 2\n", "BEGIN { a = 1; b = a++; print b, a }", "");
    AWK_EQ("2 2\n", "BEGIN { a = 1; b = ++a; print b, a }", "");
    /* Lot 156: numbers are binary64, 7 / 3 is 2.33333 (mawk 1.3.4 gives the same line) */
    AWK_EQ("-1 1 2.33333\n", "BEGIN { print -7 % 3 * 1, 7 % 3, 7 / 3 }", "");
    AWK_EQ("ab12\n", "BEGIN { x = \"ab\" 1 2; print x }", "");
    AWK_EQ("yes\n", "BEGIN { print (2 < 10) ? \"yes\" : \"no\" }", "");
    AWK_EQ("1\n", "BEGIN { print \"10\" < \"9\" }", "");   /* string constants compare as strings, as POSIX awk */
}

static void test_control_flow(void) {
    AWK_EQ("1\n2\n3\n", "BEGIN { for (i = 1; i <= 3; i++) print i }", "");
    AWK_EQ("8\n", "BEGIN { n = 1; while (n < 5) n *= 2; print n }", "");
    AWK_EQ("odd\neven\nodd\n", "{ if (NR % 2) print \"odd\"; else print \"even\" }", IN);
    AWK_EQ("odd\neven\nodd\n", "{ if (NR % 2) { print \"odd\" }\n else { print \"even\" } }", IN);
    AWK_EQ("alice\ncarol\n", "$3 == \"lyon\" { next } { print $1 }", IN);
    AWK_EQ("alice\n", "{ print $1; exit }", IN);
    AWK_EQ("1\n", "{ n++ } NR == 1 { exit } END { print n }", IN);
    TEST_ASSERT_EQUAL(3, aw("BEGIN { exit 3 }", 0, ""));
}

static void test_functions_and_fs(void) {
    AWK_EQ("5 ell 2 HELLO hello\n", "BEGIN { s = \"hello\"; print length(s), substr(s, 2, 3), index(s, \"ell\"), toupper(s), tolower(\"HeLLo\") }", "");
    AWK_EQ("lo\nhe\n", "BEGIN { print substr(\"hello\", 4); print substr(\"hello\", 0, 3) }", "");
    AWK_EQ("14\n11\n14\n", "{ print length }", IN);
    TEST_ASSERT_EQUAL(0, aw("{ print $2 }", ',', "a,b,c\nd,,f\n"));
    TEST_ASSERT_EQUAL_STRING("b\n\n", g_res);
    TEST_ASSERT_EQUAL(0, aw("{ $2 = \"X\"; print }", ',', "a,b,c\n"));
    TEST_ASSERT_EQUAL_STRING("a,X,c\n", g_res);
    AWK_EQ("a X c\n", "{ $2 = \"X\"; print }", "a  b   c\n");
    AWK_EQ("id=  7|x\n", "{ printf \"id=%3d|%s\\n\", $1, $2 }", "7 x\n");
}

static void test_errors(void) {
    AWK_ERR("erreur de syntaxe", "{ print ( }");
    AWK_ERR("} manquant", "{ print");
    AWK_ERR("chaine non terminee", "{ print \"abc }");
    AWK_ERR("division par zero", "{ print 1 / 0 }");
    /* Lot 156: no 32-bit overflow any more (binary64, as mawk) */
    AWK_EQ("2147483648\n", "BEGIN { print 2147483647 + 1 }", "");
    AWK_ERR("BEGIN et END demandent une action", "BEGIN");
    AWK_ERR("nombre d'arguments invalide", "{ print substr(\"a\") }");
    AWK_ERR("programme trop long a executer (borne de pas)", "BEGIN { while (1) x++ }");
    /* Lot 156: print > file is supported now (test_lot156_awk.c checks it
     * against mawk); its error path stays checked here */
    AWK_ERR("redirection vers un nom vide", "{ print $1 > \"\" }");
    AWK_ERR("expression reguliere invalide", "$0 ~ \"(\" { print }");
}

static char g_out[4096];
static char g_err[512];
static void cap_out(const char *s) { strncat(g_out, s, sizeof(g_out) - strlen(g_out) - 1); }
static void cap_err(const char *s) { strncat(g_err, s, sizeof(g_err) - strlen(g_err) - 1); strncat(g_err, "\n", 2); }

static void test_command(void) {
    char args[4][128];
    mfs_reset();
    mfs_add("/home/p.csv", 0, "a,1\nb,2\n", 8);
    strcpy(args[0], "-F,");
    strcpy(args[1], "{ s += $2 } END { print s }");
    strcpy(args[2], "p.csv");
    g_out[0] = g_err[0] = 0;
    TEST_ASSERT_EQUAL(0, shawk_run(&mfs_io, "/home", args, 3, cap_out, cap_err));
    TEST_ASSERT_EQUAL_STRING("3\n", g_out);
    strcpy(args[2], "nope");
    g_out[0] = g_err[0] = 0;
    TEST_ASSERT_EQUAL(2, shawk_run(&mfs_io, "/home", args, 3, cap_out, cap_err));
    TEST_ASSERT_EQUAL_STRING("awk: nope: introuvable\n", g_err);
    g_out[0] = g_err[0] = 0;
    TEST_ASSERT_EQUAL(2, shawk_run(&mfs_io, "/home", args, 0, cap_out, cap_err));
    TEST_ASSERT_EQUAL_STRING("awk: programme manquant\n", g_err);
    TEST_ASSERT_EQUAL(0, shawk_lookup("awk"));
    TEST_ASSERT_EQUAL(-1, shawk_lookup("gawk"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_fields_and_patterns);
    RUN_TEST(test_begin_end_and_vars);
    RUN_TEST(test_control_flow);
    RUN_TEST(test_functions_and_fs);
    RUN_TEST(test_errors);
    RUN_TEST(test_command);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
