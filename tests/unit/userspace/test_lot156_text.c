/* Lot 156: paste, fold, nl, uniq and tac as coreutils (shell_text.c).
 * Every row of k_cases is a hand-picked command whose expected output is
 * what coreutils 9 prints for the same files (checked on the build box);
 * the rest are the error messages, the bounds and the -d escapes. */
#include "../../framework/unity.h"
#include "mockfs.h"
#include <stdio.h>
#include <string.h>
#include "shell_text.h"

static char g_outbuf[65536];
static char g_errbuf[1024];
static void cap_out(const char *s) { strncat(g_outbuf, s, sizeof(g_outbuf) - strlen(g_outbuf) - 1); }
static void cap_err(const char *s) { strncat(g_errbuf, s, sizeof(g_errbuf) - strlen(g_errbuf) - 1); }

typedef struct { const char *tool; int argc; const char *argv[8]; int std; const char *want; } txcase_t;

/* coreutils outputs (see the header) */
static const txcase_t k_cases[] = {
    { "uniq", 3, { "-f", "1", "u" }, 0, "a 1 x\nc 2 y\nC 2 Y\nd 2 y\nhello\n" },
    { "uniq", 3, { "-f1", "-c", "u" }, 0, "      2 a 1 x\n      1 c 2 y\n      1 C 2 Y\n      1 d 2 y\n      4 hello\n" },
    { "uniq", 3, { "-s", "2", "u" }, 0, "a 1 x\nc 2 y\nC 2 Y\nd 2 y\nhello\nHELLO\nzz\n" },
    { "uniq", 3, { "-w", "1", "u" }, 0, "a 1 x\nb 1 x\nc 2 y\nC 2 Y\nd 2 y\nhello\nHELLO\nzz\n" },
    { "uniq", 2, { "-i", "u" }, 0, "a 1 x\nb 1 x\nc 2 y\nd 2 y\nhello\nzz\n" },
    { "uniq", 2, { "-D", "u" }, 0, "hello\nhello\n" },
    { "uniq", 2, { "-Di", "u" }, 0, "c 2 y\nC 2 Y\nhello\nhello\nHELLO\n" },
    { "uniq", 4, { "-D", "-f", "2", "u" }, 0, "a 1 x\nb 1 x\nhello\nhello\nHELLO\nzz\n" },
    { "uniq", 4, { "-ci", "-w", "3", "u" }, 0, "      1 a 1 x\n      1 b 1 x\n      2 c 2 y\n      1 d 2 y\n      3 hello\n      1 zz\n" },
    { "uniq", 4, { "-d", "-s", "4", "u" }, 0, "a 1 x\nhello\n" },
    { "uniq", 3, { "-u", "-i", "u" }, 0, "a 1 x\nb 1 x\nd 2 y\nzz\n" },
    { "uniq", 1, { "u" }, 0, "a 1 x\nb 1 x\nc 2 y\nC 2 Y\nd 2 y\nhello\nHELLO\nzz\n" },
    { "uniq", 3, { "-f", "9", "u" }, 0, "a 1 x\n" },
    { "uniq", 2, { "-c", "u" }, 0, "      1 a 1 x\n      1 b 1 x\n      1 c 2 y\n      1 C 2 Y\n      1 d 2 y\n      2 hello\n      1 HELLO\n      1 zz\n" },
    { "tac", 1, { "r2" }, 0, "threetwo\none\n" },
    { "tac", 1, { "in" }, 0, "l5\nl4\nl3\nl2\nl1\n" },
    { "tac", 3, { "-s", ",", "r" }, 0, "c,b,a," },
    { "tac", 4, { "-b", "-s", ",", "r" }, 0, ",c,,ba" },
    { "tac", 3, { "-s", "::", "r3" }, 0, "z::y::x::" },
    { "tac", 4, { "-b", "-s", "::", "r3" }, 0, "::::z::yx" },
    { "tac", 3, { "-s", "x", "r3" }, 0, "::y::z::x" },
    { "tac", 3, { "-s", "\t", "t" }, 0, "y\n  lead spaces here and there\na\bb\rcc\nx\tcd\n12345678901234567890\nthe quick brown fox jumps over the lazy dog\n\nwide\tab\t\t" },
    { "tac", 2, { "-b", "in" }, 0, "\n\nl5\nl4\nl3\nl2l1" },
    { "tac", 1, { "e" }, 0, "" },
    { "tac", 3, { "-s", "ZZ", "a" }, 0, "one\ntwo\nthree\n" },
    { "paste", 2, { "a", "b" }, 0, "one\t1\ntwo\t2\nthree\t\n" },
    { "paste", 3, { "a", "b", "c" }, 0, "one\t1\tx\ntwo\t2\ty\nthree\t\tz\n\t\tw\n" },
    { "paste", 5, { "-d", ",", "a", "b", "c" }, 0, "one,1,x\ntwo,2,y\nthree,,z\n,,w\n" },
    { "paste", 6, { "-d", ",;", "a", "b", "c", "a" }, 0, "one,1;x,one\ntwo,2;y,two\nthree,;z,three\n,;w,\n" },
    { "paste", 4, { "-s", "a", "b", "c" }, 0, "one\ttwo\tthree\n1\t2\nx\ty\tz\tw\n" },
    { "paste", 6, { "-s", "-d", ",", "a", "e", "c" }, 0, "one,two,three\n\nx,y,z,w\n" },
    { "paste", 4, { "-d", "\\n", "a", "b" }, 0, "one\n1\ntwo\n2\nthree\n\n" },
    { "paste", 4, { "-d", "\\0", "a", "b" }, 0, "one1\ntwo2\nthree\n" },
    { "paste", 4, { "-d\\t:", "a", "c", "b" }, 0, "one\tx:1\ntwo\ty:2\nthree\tz:\n\tw:\n" },
    { "paste", 2, { "-", "-" }, 1, "l1\tl2\nl3\tl4\nl5\t\n" },
    { "paste", 3, { "-", "-", "-" }, 1, "l1\tl2\tl3\nl4\tl5\t\n" },
    { "paste", 4, { "-s", "-d", "+", "-" }, 1, "l1+l2+l3+l4+l5\n" },
    { "paste", 3, { "a", "-", "b" }, 1, "one\tl1\t1\ntwo\tl2\t2\nthree\tl3\t\n\tl4\t\n\tl5\t\n" },
    { "paste", 2, { "e", "e" }, 0, "" },
    { "paste", 2, { "-s", "e" }, 0, "\n" },
    { "paste", 1, { "c" }, 0, "x\ny\nz\nw\n" },
    { "fold", 3, { "-w", "5", "t" }, 0, "\t\nab\n\t\ncd\n12345\n67890\n12345\n67890\nthe q\nuick \nbrown\n fox \njumps\n over\n the \nlazy \ndog\n\nwide\n\t\nx\n\t\ny\n  lea\nd spa\nces h\nere a\nnd th\nere\na\bb\rcc\n" },
    { "fold", 4, { "-w", "10", "-s", "t" }, 0, "\t\nab\tcd\n1234567890\n1234567890\nthe quick \nbrown fox \njumps \nover the \nlazy dog\n\nwide\t\nx\ty\n  lead \nspaces \nhere and \nthere\na\bb\rcc\n" },
    { "fold", 2, { "-w8", "t" }, 0, "\t\nab\t\ncd\n12345678\n90123456\n7890\nthe quic\nk brown \nfox jump\ns over t\nhe lazy \ndog\n\nwide\t\nx\t\ny\n  lead s\npaces he\nre and t\nhere\na\bb\rcc\n" },
    { "fold", 4, { "-b", "-w", "5", "t" }, 0, "\tab\tc\nd\n12345\n67890\n12345\n67890\nthe q\nuick \nbrown\n fox \njumps\n over\n the \nlazy \ndog\n\nwide\t\nx\ty\n  lea\nd spa\nces h\nere a\nnd th\nere\na\bb\rc\nc\n" },
    { "fold", 4, { "-bs", "-w", "7", "t" }, 0, "\tab\tcd\n1234567\n8901234\n567890\nthe \nquick \nbrown \nfox \njumps \nover \nthe \nlazy \ndog\n\nwide\tx\t\ny\n  lead \nspaces \nhere \nand \nthere\na\bb\rcc\n" },
    { "fold", 3, { "-w", "1", "a" }, 0, "o\nn\ne\nt\nw\no\nt\nh\nr\ne\ne\n" },
    { "fold", 4, { "-s", "-w", "12", "t" }, 0, "\t\nab\tcd\n123456789012\n34567890\nthe quick \nbrown fox \njumps over \nthe lazy dog\n\nwide\t\nx\ty\n  lead \nspaces here \nand there\na\bb\rcc\n" },
    { "fold", 4, { "-w", "3", "-s", "a" }, 0, "one\ntwo\nthr\nee\n" },
    { "fold", 1, { "t" }, 0, "\tab\tcd\n12345678901234567890\nthe quick brown fox jumps over the lazy dog\n\nwide\tx\ty\n  lead spaces here and there\na\bb\rcc\n" },
    { "nl", 1, { "n" }, 0, "     1\talpha\n       \n     2\tbeta\n       \n       \n     3\tgamma\n" },
    { "nl", 3, { "-b", "a", "n" }, 0, "     1\talpha\n     2\t\n     3\tbeta\n     4\t\n     5\t\n     6\tgamma\n" },
    { "nl", 4, { "-ba", "-n", "ln", "n" }, 0, "1     \talpha\n2     \t\n3     \tbeta\n4     \t\n5     \t\n6     \tgamma\n" },
    { "nl", 5, { "-n", "rz", "-w", "3", "n" }, 0, "001\talpha\n    \n002\tbeta\n    \n    \n003\tgamma\n" },
    { "nl", 7, { "-s", ": ", "-v", "10", "-i", "5", "n" }, 0, "    10: alpha\n        \n    15: beta\n        \n        \n    20: gamma\n" },
    { "nl", 2, { "-bn", "n" }, 0, "       alpha\n       \n       beta\n       \n       \n       gamma\n" },
    { "nl", 5, { "-w1", "-ba", "-s", "", "n" }, 0, "1alpha\n2\n3beta\n4\n5\n6gamma\n" },
    { "nl", 8, { "-v", "-2", "-ba", "-n", "rz", "-w", "4", "n" }, 0, "-002\talpha\n-001\t\n0000\tbeta\n0001\t\n0002\t\n0003\tgamma\n" },
    { "nl", 8, { "-v", "-2", "-ba", "-n", "ln", "-w", "4", "n" }, 0, "-2  \talpha\n-1  \t\n0   \tbeta\n1   \t\n2   \t\n3   \tgamma\n" },
    { "nl", 4, { "-v", "-2", "-ba", "n" }, 0, "    -2\talpha\n    -1\t\n     0\tbeta\n     1\t\n     2\t\n     3\tgamma\n" },
};

static void setup_files(void) {
    mfs_reset();
    mfs_add("/w", 1, 0, 0);
    mfs_add("/dev", 1, 0, 0);
    mfs_add("/w/u", 0, "a 1 x\nb 1 x\nc 2 y\nC 2 Y\nd 2 y\nhello\nhello\nHELLO\nzz\n", 51);
    mfs_add("/w/r", 0, "a,b,,c", 6);
    mfs_add("/w/r2", 0, "one\ntwo\nthree", 13);
    mfs_add("/w/r3", 0, "x::y::z::", 9);
    mfs_add("/w/a", 0, "one\ntwo\nthree\n", 14);
    mfs_add("/w/b", 0, "1\n2\n", 4);
    mfs_add("/w/c", 0, "x\ny\nz\nw", 7);
    mfs_add("/w/e", 0, "", 0);
    mfs_add("/w/in", 0, "l1\nl2\nl3\nl4\nl5\n", 15);
    mfs_add("/w/t", 0, "\tab\tcd\n12345678901234567890\nthe quick brown fox jumps over the lazy dog\n\nwide\tx\ty\n  lead spaces here and there\na\bb\rcc\n", 118);
    mfs_add("/w/n", 0, "alpha\n\nbeta\n\n\ngamma\n", 20);
}

static int run(const char *tool, int argc, const char *const *argv) {
    char args[16][128];
    int i;
    for (i = 0; i < argc; i++) snprintf(args[i], 128, "%s", argv[i]);
    g_outbuf[0] = 0;
    g_errbuf[0] = 0;
    return shtx_run(&mfs_io, "/w", shtx_lookup(tool), args, argc, cap_out, cap_err);
}

static void test_vs_coreutils(void) {
    unsigned i;
    for (i = 0; i < sizeof(k_cases) / sizeof(k_cases[0]); i++) {
        const txcase_t *c = &k_cases[i];
        int rc;
        setup_files();
        if (c->std) mfs_add("/dev/stdin", 0, "l1\nl2\nl3\nl4\nl5\n", 15);
        rc = run(c->tool, c->argc, c->argv);
        if (rc != 0 || strcmp(c->want, g_outbuf) != 0)
            printf("case %u (%s %s): rc %d [%s] err [%s]\n", i, c->tool, c->argc ? c->argv[0] : "", rc, g_outbuf, g_errbuf);
        TEST_ASSERT_EQUAL(0, rc);
        TEST_ASSERT_EQUAL_STRING(c->want, g_outbuf);
    }
}

static void test_paste_delims(void) {
    char d[8];
    TEST_ASSERT_EQUAL(3, shtx_paste_delims(",\\t;", d, 8));
    TEST_ASSERT_EQUAL(',', d[0]);
    TEST_ASSERT_EQUAL('\t', d[1]);
    TEST_ASSERT_EQUAL(';', d[2]);
    TEST_ASSERT_EQUAL(3, shtx_paste_delims("\\n\\\\\\0", d, 8));
    TEST_ASSERT_EQUAL('\n', d[0]);
    TEST_ASSERT_EQUAL('\\', d[1]);
    TEST_ASSERT_EQUAL(0, d[2]);
    TEST_ASSERT_EQUAL(-1, shtx_paste_delims("\\q", d, 8));
    TEST_ASSERT_EQUAL(-1, shtx_paste_delims("abcdefghi", d, 8));
    TEST_ASSERT_EQUAL(0, shtx_paste_delims("", d, 8));
}

static void expect_err(const char *tool, int argc, const char *const *argv, const char *msg) {
    setup_files();
    TEST_ASSERT_EQUAL(1, run(tool, argc, argv));
    TEST_ASSERT_EQUAL_STRING(msg, g_errbuf);
}

static void test_errors(void) {
    static const char *const p1[] = { "-d", "\\q", "a" };
    static const char *const p2[] = { "-x", "a" };
    static const char *const p3[] = { "a", "a", "a", "a", "a", "a", "a", "a", "a" };
    static const char *const p4[] = { "-d" };
    static const char *const p5[] = { "-s" };
    static const char *const p6[] = { "none" };
    static const char *const f1[] = { "-w", "0", "a" };
    static const char *const f2[] = { "-w1001", "a" };
    static const char *const f3[] = { "-sx", "a" };
    static const char *const n1[] = { "-b", "p", "n" };
    static const char *const n2[] = { "-n", "zz", "n" };
    static const char *const n3[] = { "-w", "21", "n" };
    static const char *const n4[] = { "-v", "x", "n" };
    static const char *const n5[] = { "-w" };
    static const char *const u1[] = { "-c", "-D", "u" };
    static const char *const u2[] = { "-f", "-1", "u" };
    static const char *const u3[] = { "-q", "u" };
    static const char *const t1[] = { "-s", "", "a" };
    static const char *const t2[] = { "-z", "a" };
    static const char *const t3[] = { "a", "b" };
    expect_err("paste", 3, p1, "paste: \\q: liste de separateurs invalide");
    expect_err("paste", 2, p2, "paste: -x: option inconnue");
    expect_err("paste", 9, p3, "paste: trop de fichiers (8)");
    expect_err("paste", 1, p4, "paste: -d: liste attendue");
    expect_err("paste", 1, p5, "paste: usage: paste [-s] [-d LISTE] FICHIER... (ou cmd | paste)");
    expect_err("paste", 1, p6, "paste: none: fichier introuvable");
    expect_err("fold", 3, f1, "fold: 0: largeur invalide (1 a 1000)");
    expect_err("fold", 2, f2, "fold: 1001: largeur invalide (1 a 1000)");
    expect_err("fold", 2, f3, "fold: -sx: option inconnue");
    expect_err("nl", 3, n1, "nl: p: style inconnu (a, t ou n)");
    expect_err("nl", 3, n2, "nl: zz: format inconnu (ln, rn ou rz)");
    expect_err("nl", 3, n3, "nl: 21: largeur invalide (1 a 20)");
    expect_err("nl", 3, n4, "nl: x: nombre invalide");
    expect_err("nl", 1, n5, "nl: -w: valeur attendue");
    expect_err("uniq", 3, u1, "uniq: -c et -D ensemble n'ont pas de sens");
    expect_err("uniq", 3, u2, "uniq: -1: nombre invalide");
    expect_err("uniq", 2, u3, "uniq: -q: option inconnue");
    expect_err("tac", 3, t1, "tac: -s: separateur vide");
    expect_err("tac", 2, t2, "tac: -z: option inconnue");
    expect_err("tac", 2, t3, "tac: un seul fichier");
}

static void test_paste_bound(void) {
    /* all inputs share one 64 KiB buffer */
    static char big[40001];
    static const char *const p[] = { "big", "big" };
    int i;
    for (i = 0; i < 40000; i++) big[i] = (i % 80 == 79) ? '\n' : 'x';
    setup_files();
    mfs_add("/w/big", 0, big, 40000);
    TEST_ASSERT_EQUAL(1, run("paste", 2, p));
    TEST_ASSERT_EQUAL_STRING("paste: entrees trop longues (64 Kio en tout)", g_errbuf);
}

int main(void) {
    unity_init();
    RUN_TEST(test_vs_coreutils);
    RUN_TEST(test_paste_delims);
    RUN_TEST(test_errors);
    RUN_TEST(test_paste_bound);
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
