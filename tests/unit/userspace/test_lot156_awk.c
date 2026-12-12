/* test_lot156_awk.c - Lot 156: awk associative arrays and user functions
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

static const acase_t k_funcs[] = {
    { "function sq(x) { return x * x } BEGIN { print sq(7), sq(sq(2)) }",
      "", "49 16\n" },
    { "function fact(n) { if (n <= 1) return 1; return n * fact(n - 1) } BEGIN { print fact(10) }",
      "", "3628800\n" },
    { "function fib(n) { return n < 2 ? n : fib(n - 1) + fib(n - 2) } BEGIN { print fib(15) }",
      "", "610\n" },
    { "function max(a, b) { return a > b ? a : b } { m = max(m, $2) } END { print m }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "35\n" },
    { "function greet(who) { return \"hi \" who } { print greet($1) }",
      "ann\nbo\n", "hi ann\nhi bo\n" },
    { "function loc(a,   tmp) { tmp = a + 1; return tmp } BEGIN { tmp = 5; print loc(1), tmp }",
      "", "2 5\n" },
    { "function noret(x) { y = x } BEGIN { r = noret(3); print \"[\" r \"]\", y }",
      "", "[] 3\n" },
    { "function setg(v) { g = v; return } BEGIN { setg(9); print g }",
      "", "9\n" },
    { "function cnt(s,  n, i) { n = 0; for (i = 1; i <= length(s); i++) if (substr(s, i, 1) == \"a\") n++; return n } { print cnt($0) }",
      "banana\nxyz\n", "3\n0\n" },
    { "function early(n,  i) { for (i = 0; i < 100; i++) if (i == n) return i * 10; return -1 } BEGIN { print early(4), early(200) }",
      "", "40 -1\n" },
    { "function add(a, b) { return a + b } BEGIN { print add(1), add(2, 3) }",
      "", "1 5\n" },
    { "{ print twice($1) } function twice(s) { return s s }",
      "ab\n", "abab\n" },
};

/* Lot 156: user functions (scalar parameters are locals, extra
 * parameters are the usual awk locals, recursion, return without value) */
static void test_functions_vs_mawk(void) {
    unsigned k;
    for (k = 0; k < sizeof(k_funcs) / sizeof(k_funcs[0]); k++) {
        int rc = shawk_exec(k_funcs[k].prog, 0, k_funcs[k].in, (int)strlen(k_funcs[k].in), g_res, sizeof(g_res), &g_msg);
        if (rc != 0 || strcmp(g_res, k_funcs[k].want)) printf("func %u: rc %d got [%s] msg %s\n", k, rc, g_res, g_msg ? g_msg : "");
        TEST_ASSERT_EQUAL(0, rc);
        TEST_ASSERT_EQUAL_STRING(k_funcs[k].want, g_res);
    }
}

static void test_function_errors(void) {
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { print nope(1) }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("fonction non definie", g_msg);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { return 1 }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("return hors d'une fonction", g_msg);
    TEST_ASSERT_EQUAL(-1, shawk_exec("function f(x) { return 1 } function f(y) { return 2 } BEGIN { }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("fonction definie deux fois", g_msg);
    TEST_ASSERT_EQUAL(-1, shawk_exec("function r(n) { return r(n + 1) } BEGIN { r(0) }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("appels de fonctions trop profonds (borne 32)", g_msg);
    /* Lot 156: array parameters are supported; a scalar given to one is an error */
    TEST_ASSERT_EQUAL(-1, shawk_exec("function f(a) { a[1] = 2 } BEGIN { f(3) }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("tableau attendu en argument", g_msg);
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

/* Lot 156: sub, gsub (& and \&, empty matches, dynamic regexes, a field
 * or variable target), match with RSTART / RLENGTH, sprintf and int;
 * every expected output is the one of mawk 1.3.4 */
static const acase_t k_builtins[] = {
    { "{ sub(/a/, \"A\"); print }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "Alice 30 paris\nbob 25 lyon\ncArol 35 paris\n" },
    { "{ n = gsub(/a/, \"A\"); print n, $0 }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "2 Alice 30 pAris\n0 bob 25 lyon\n2 cArol 35 pAris\n" },
    { "{ gsub(/[0-9]+/, \"<&>\"); print }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "alice <30> paris\nbob <25> lyon\ncarol <35> paris\n" },
    { "{ gsub(/a/, \"\\\\&\"); print }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "&lice 30 p&ris\nbob 25 lyon\nc&rol 35 p&ris\n" },
    { "{ sub(/[a-z]+/, \"[&]\", $3); print $3, NF }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "[paris] 3\n[lyon] 3\n[paris] 3\n" },
    { "{ x = $1; gsub(/[aeiou]/, \"\", x); print x, $1 }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "lc alice\nbb bob\ncrl carol\n" },
    { "BEGIN { s = \"aaa\"; print gsub(/a/, \"bb\", s), s }",
      "", "3 bbbbbb\n" },
    { "BEGIN { s = \"abc\"; gsub(/x*/, \"-\", s); print s }",
      "", "-a-b-c-\n" },
    { "BEGIN { s = \"hello world\"; gsub(/o/, \"0\", s); print s }",
      "", "hell0 w0rld\n" },
    { "BEGIN { s = \"foo.bar.baz\"; n = gsub(/\\./, \"/\", s); print n, s }",
      "", "2 foo/bar/baz\n" },
    { "BEGIN { s = \"a b  c\"; gsub(/ +/, \" \", s); print s }",
      "", "a b c\n" },
    { "BEGIN { re = \"[0-9]+\"; s = \"x12y345\"; gsub(re, \"#\", s); print s }",
      "", "x#y#\n" },
    { "BEGIN { print match(\"foobar\", /ob/), RSTART, RLENGTH }",
      "", "3 3 2\n" },
    { "BEGIN { print match(\"foobar\", /z/), RSTART, RLENGTH }",
      "", "0 0 -1\n" },
    { "{ if (match($0, /[0-9]+/)) print substr($0, RSTART, RLENGTH) }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "30\n25\n35\n" },
    { "BEGIN { print match(\"aaab\", /a+/), RLENGTH }",
      "", "1 3\n" },
    { "BEGIN { s = sprintf(\"%s-%d\", \"x\", 42); print s, length(s) }",
      "", "x-42 4\n" },
    { "BEGIN { printf \"%s\\n\", sprintf(\"%5s|%-5s|\", \"ab\", \"cd\") }",
      "", "   ab|cd   |\n" },
    { "{ line = sprintf(\"%-6s %3d\", $1, $2); print line }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "alice   30\nbob     25\ncarol   35\n" },
    { "BEGIN { print sprintf(\"%03d\", 7), sprintf(\"%x\", 255), sprintf(\"%c\", 65) }",
      "", "007 ff A\n" },
    { "BEGIN { print int(42), int(\"17abc\"), int(-3) }",
      "", "42 17 -3\n" },
    { "BEGIN { print sprintf(\"%d%%\", 50) }",
      "", "50%\n" },
    { "{ gsub(/paris/, toupper(\"&\")); print }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n" },
    { "{ c += gsub(/a/, \"a\") } END { print c }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "4\n" },
    { "{ sub(/^/, NR \": \"); print }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "1: alice 30 paris\n2: bob 25 lyon\n3: carol 35 paris\n" },
    { "{ sub(/$/, \" !\"); print }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "alice 30 paris !\nbob 25 lyon !\ncarol 35 paris !\n" },
    { "{ a[NR] = $1 } END { for (i = 1; i <= NR; i++) { s = a[i]; sub(/^./, \"\", s); printf \"%s \", s } print \"\" }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "lice ob arol \n" },
    { "function strip(s) { gsub(/^ +| +$/, \"\", s); return s } BEGIN { print \"[\" strip(\"  hi there  \") \"]\" }",
      "", "[hi there]\n" },
    { "{ $2 = sprintf(\"%04d\", $2); print }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "alice 0030 paris\nbob 0025 lyon\ncarol 0035 paris\n" },
    { "{ if (sub(/lyon/, \"LYON\")) print \"changed\", $0; else print \"same\" }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "same\nchanged bob 25 LYON\nsame\n" },
};

static void test_builtins_vs_mawk(void) {
    unsigned k;
    for (k = 0; k < sizeof(k_builtins) / sizeof(k_builtins[0]); k++) {
        int rc = shawk_exec(k_builtins[k].prog, 0, k_builtins[k].in, (int)strlen(k_builtins[k].in), g_res, sizeof(g_res), &g_msg);
        if (rc != 0 || strcmp(g_res, k_builtins[k].want)) printf("builtin %u: rc %d got [%s] msg %s\n", k, rc, g_res, g_msg ? g_msg : "");
        TEST_ASSERT_EQUAL(0, rc);
        TEST_ASSERT_EQUAL_STRING(k_builtins[k].want, g_res);
    }
}

static void test_builtin_errors(void) {
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { sub(/a/, \"b\", 3) }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("sub/gsub: la cible doit etre une variable", g_msg);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { gsub(/a/) }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("nombre d'arguments invalide", g_msg);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { match(\"a\") }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { s = \"a\"; gsub(\"[\", \"b\", s) }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("expression reguliere invalide", g_msg);
    /* gsub growing a value stops at the 127-byte value bound */
    TEST_ASSERT_EQUAL(0, shawk_exec("BEGIN { s = \"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"; gsub(/a/, \"bb\", s); print length(s) }",
                                    0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("127\n", g_res);
}

/* Lot 156: print > / >> file, getline, getline var, getline [var] < file,
 * run through shawk_run on the in-memory VFS of the host tests (cwd /w,
 * input /w/input.txt). The output and every checked file are the ones
 * mawk 1.3.4 gives in a directory with the same files. */
typedef struct { const char *prog, *in, *want; const char *pre[6]; const char *post[6]; } iocase_t;
static const iocase_t k_io[] = {
    { "{ print $1 > \"out.txt\" } END { print \"done\" }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "done\n",
      {  0 }, { "out.txt", "alice\nbob\ncarol\n", 0 } },
    { "{ print $1 >> \"log.txt\" }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "",
      { "log.txt", "old\n", 0 }, { "log.txt", "old\nalice\nbob\ncarol\n", 0 } },
    { "{ print $2 > ($3 \".txt\") }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "",
      {  0 }, { "paris.txt", "30\n35\n", "lyon.txt", "25\n", 0 } },
    { "{ printf \"%s;%d\\n\", $1, $2 > \"csv.txt\" } END { print NR }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "3\n",
      {  0 }, { "csv.txt", "alice;30\nbob;25\ncarol;35\n", 0 } },
    { "BEGIN { print \"a\" > \"t.txt\"; print \"b\" > \"t.txt\" }",
      "", "",
      { "t.txt", "zzz\n", 0 }, { "t.txt", "a\nb\n", 0 } },
    { "{ print > \"copy.txt\" }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "",
      {  0 }, { "copy.txt", "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", 0 } },
    { "{ print($1, $2) > \"p.txt\" }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "",
      {  0 }, { "p.txt", "alice 30\nbob 25\ncarol 35\n", 0 } },
    { "NR == 1 { while ((getline line) > 0) n++; print \"rest\", n, NR, $1 }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "rest 2 3 alice\n",
      {  0 }, {  0 } },
    { "NR == 1 { getline; print \"now\", $1, NR }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "now bob 2\n",
      {  0 }, {  0 } },
    { "{ getline x; print $1, x }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\ndave 40 nice\n", "alice bob 25 lyon\ncarol dave 40 nice\n",
      {  0 }, {  0 } },
    { "BEGIN { while ((getline l < \"in.txt\") > 0) s = s l \",\"; print s, NR }",
      "", "x,y,z, 0\n",
      { "in.txt", "x\ny\nz\n", 0 }, {  0 } },
    { "BEGIN { getline < \"in.txt\"; print $2, NF, NR }",
      "", "q 3 0\n",
      { "in.txt", "p q r\n", 0 }, {  0 } },
    { "BEGIN { r = (getline l < \"nope.txt\"); print r }",
      "", "-1\n",
      {  0 }, {  0 } },
    { "BEGIN { while ((getline l < \"k.txt\") > 0) { split(l, f, \":\"); m[f[1]] = f[2] } } { print $1, ($3 in m) ? m[$3] : \"?\" }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "alice FR\nbob ?\ncarol FR\n",
      { "k.txt", "paris:FR\nrome:IT\n", 0 }, {  0 } },
    { "{ print $1 > \"a.txt\"; print $2 > \"b.txt\" } END { print \"two\" }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "two\n",
      {  0 }, { "a.txt", "alice\nbob\ncarol\n", "b.txt", "30\n25\n35\n", 0 } },
    { "BEGIN { print \"x\" > \"/dev/stdout\" }",
      "", "x\n",
      {  0 }, {  0 } },
    { "BEGIN { getline; print \"begin\", $0, NR } { print \"main\", $0 }",
      "l1\nl2\n", "begin l1 1\nmain l2\n",
      {  0 }, {  0 } },
    { "END { r = getline; print r, NR }",
      "a\nb\n", "0 2\n",
      {  0 }, {  0 } },
    /* close(): write now, read back, start a > file again, reread a
     * getline file, an unknown name, more files than slots */
    { "BEGIN { print \"a\" > \"f.txt\"; close(\"f.txt\"); while ((getline l < \"f.txt\") > 0) print \"got \" l }",
      "", "got a\n", { 0 }, { "f.txt", "a\n", 0 } },
    { "BEGIN { print \"a\" > \"g.txt\"; close(\"g.txt\"); print \"b\" > \"g.txt\" }",
      "", "", { 0 }, { "g.txt", "b\n", 0 } },
    { "BEGIN { getline l < \"in2.txt\"; close(\"in2.txt\"); getline m < \"in2.txt\"; print l, m, close(\"nope\") }",
      "", "x x -1\n", { "in2.txt", "x\ny\n", 0 }, { 0 } },
    { "BEGIN { for (i = 1; i <= 6; i++) { f = \"o\" i; print i * 2 > f; close(f) } }",
      "", "", { 0 }, { "o6", "12\n", "o1", "2\n", 0 } },
    { "{ print > \"h.txt\" } END { close(\"h.txt\"); while ((getline l < \"h.txt\") > 0) n++; print n }",
      "x\ny\n", "2\n", { 0 }, { "h.txt", "x\ny\n", 0 } },
};

static char g_run_out[8192];
static int g_run_len;
static void cap_out(const char *t) {
    while (*t && g_run_len < (int)sizeof(g_run_out) - 1) g_run_out[g_run_len++] = *t++;
    g_run_out[g_run_len] = 0;
}
static char g_run_err[512];
static void cap_err(const char *t) { snprintf(g_run_err, sizeof(g_run_err), "%s", t); }

static void test_io_vs_mawk(void) {
    unsigned k;
    int j;
    for (k = 0; k < sizeof(k_io) / sizeof(k_io[0]); k++) {
        char args[2][128];
        char path[160];
        int rc;
        mfs_reset();
        mfs_add("/w", 1, 0, 0);
        mfs_add("/w/input.txt", 0, k_io[k].in, (int)strlen(k_io[k].in));
        for (j = 0; k_io[k].pre[j]; j += 2) {
            snprintf(path, sizeof(path), "/w/%s", k_io[k].pre[j]);
            mfs_add(path, 0, k_io[k].pre[j + 1], (int)strlen(k_io[k].pre[j + 1]));
        }
        snprintf(args[0], sizeof(args[0]), "%s", k_io[k].prog);
        snprintf(args[1], sizeof(args[1]), "input.txt");
        g_run_len = 0; g_run_out[0] = 0; g_run_err[0] = 0;
        rc = shawk_run(&mfs_io, "/w", args, 2, cap_out, cap_err);
        if (rc != 0 || strcmp(g_run_out, k_io[k].want)) printf("io %u: rc %d got [%s] err %s\n", k, rc, g_run_out, g_run_err);
        TEST_ASSERT_EQUAL(0, rc);
        TEST_ASSERT_EQUAL_STRING(k_io[k].want, g_run_out);
        for (j = 0; k_io[k].post[j]; j += 2) {
            int e;
            snprintf(path, sizeof(path), "/w/%s", k_io[k].post[j]);
            e = mfs_find(path);
            if (e < 0) { printf("io %u: %s missing\n", k, path); TEST_ASSERT_TRUE(e >= 0); continue; }
            mfs[e].data[mfs[e].len] = 0;
            if (strcmp(mfs[e].data, k_io[k].post[j + 1])) printf("io %u: %s = [%s]\n", k, path, mfs[e].data);
            TEST_ASSERT_EQUAL_STRING(k_io[k].post[j + 1], mfs[e].data);
        }
    }
}

/* Lot 156: cmd | getline, system() and close() of a command, through a
 * fake runner that knows echo, seq N and exit N (the expected outputs
 * are mawk 1.3.4's with /bin/sh running the same commands) */
static int g_ncmd;
static int num_of(const char *p) { int v = 0; while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0'); return v; }
static int fake_cmd(const char *cmd, char *out, int cap) {
    g_ncmd++;
    if (!strncmp(cmd, "echo ", 5)) { snprintf(out, cap, "%s\n", cmd + 5); return 0; }
    if (!strncmp(cmd, "seq ", 4)) {
        int n = num_of(cmd + 4), i, len = 0;
        out[0] = 0;
        for (i = 1; i <= n && len < cap - 12; i++) len += snprintf(out + len, cap - len, "%d\n", i);
        return 0;
    }
    if (!strncmp(cmd, "exit ", 5)) { out[0] = 0; return num_of(cmd + 5); }
    snprintf(out, cap, "?\n");
    return 127;
}

typedef struct { const char *prog, *want; } cmdcase_t;
static const cmdcase_t k_cmds[] = {
    { "BEGIN { \"echo a b c\" | getline; print $2, NF, NR }", "b 3 0\n" },
    { "BEGIN { while ((\"seq 3\" | getline x) > 0) s += x; print s, NR }", "6 0\n" },
    { "BEGIN { \"echo hi\" | getline v; close(\"echo hi\"); \"echo hi\" | getline w; print v w }", "hihi\n" },
    { "BEGIN { r = system(\"echo inside\"); print \"rc\", r }", "inside\nrc 0\n" },
    { "BEGIN { print close(\"exit 3\"); \"exit 3\" | getline; print close(\"exit 3\") }", "-1\n3\n" },
    { "BEGIN { c = \"seq 2\"; c | getline a; c | getline b; print a + b, (c | getline z) }", "3 0\n" },
    { "BEGIN { print system(\"exit 4\") }", "4\n" },
    { "{ c = \"echo \" $1; c | getline u; print u, NR }", "l1 1\nl2 2\n" },
    { "BEGIN { x = \"seq\"; (x \" 4\") | getline; print $0 }", "1\n" },
};

static void test_cmd_pipes_vs_mawk(void) {
    unsigned k;
    shawk_set_cmd(fake_cmd);
    for (k = 0; k < sizeof(k_cmds) / sizeof(k_cmds[0]); k++) {
        int rc = shawk_exec(k_cmds[k].prog, 0, "l1\nl2\n", 6, g_res, sizeof(g_res), &g_msg);
        if (rc != 0 || strcmp(g_res, k_cmds[k].want)) printf("cmd %u: rc %d got [%s] %s\n", k, rc, g_res, g_msg ? g_msg : "");
        TEST_ASSERT_EQUAL(0, rc);
        TEST_ASSERT_EQUAL_STRING(k_cmds[k].want, g_res);
    }
    /* one run per command until close(): the runner is called once */
    g_ncmd = 0;
    TEST_ASSERT_EQUAL(0, shawk_exec("BEGIN { while ((\"seq 5\" | getline x) > 0) n++; print n }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("5\n", g_res);
    TEST_ASSERT_EQUAL(1, g_ncmd);
    /* bounds and errors */
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { system(\"\") }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("commande vide", g_msg);
    /* print | cmd exists now (test_print_pipes_vs_mawk); without a pipe
     * runner it is a run-time error instead of the former syntax error */
    shawk_set_pipe(0);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { print \"x\" | \"cat\" }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("print | commande non disponible ici", g_msg);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { x = 1 | 2 }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("| : getline attendu", g_msg);
    {
        char prog[400];
        int i, len = snprintf(prog, sizeof(prog), "BEGIN { system(\"echo ");
        for (i = 0; i < 130; i++) prog[len++] = 'a';
        snprintf(prog + len, sizeof(prog) - len, "\") }");
        TEST_ASSERT_EQUAL(-1, shawk_exec(prog, 0, "", 0, g_res, sizeof(g_res), &g_msg));
        TEST_ASSERT_EQUAL_STRING("commande trop longue", g_msg);
    }
    shawk_set_cmd(0);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { \"echo x\" | getline }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("commandes externes non disponibles ici", g_msg);
}

/* Lot 156: print | cmd through a fake runner that knows cat, sort,
 * sort -r and tac (outputs: mawk 1.3.4 with the real commands; only
 * cases whose order does not depend on stdio buffering) */
static int g_npipe;
static char g_pl[64][128];
static int line_cmp(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }
static int fake_pipe(const char *cmd, const char *in, int n, char *out, int cap) {
    int nl = 0, i, k = 0, len = 0, rev = 0;
    g_npipe++;
    for (i = 0; i < n && nl < 64; i++) {
        if (in[i] == '\n') { g_pl[nl++][k] = 0; k = 0; continue; }
        if (k < 127) g_pl[nl][k++] = in[i];
    }
    if (!strcmp(cmd, "sort") || !strcmp(cmd, "sort -r")) {
        int a, b;
        for (a = 0; a < nl; a++) for (b = a + 1; b < nl; b++) {
            int c = line_cmp(g_pl[a], g_pl[b]);
            if (cmd[4] ? c < 0 : c > 0) { char t[128]; strcpy(t, g_pl[a]); strcpy(g_pl[a], g_pl[b]); strcpy(g_pl[b], t); }
        }
    } else if (!strcmp(cmd, "tac")) rev = 1;
    else if (strcmp(cmd, "cat")) { snprintf(out, cap, "?\n"); return 127; }
    out[0] = 0;
    for (i = 0; i < nl; i++) len += snprintf(out + len, cap - len, "%s\n", g_pl[rev ? nl - 1 - i : i]);
    return 0;
}

static const cmdcase_t k_ppipes[] = {
    { "{ print $2 | \"sort\" } END { close(\"sort\"); print \"after\" }", "25\n30\n35\nafter\n" },
    { "BEGIN { print \"b\" | \"cat\"; print \"a\" | \"cat\"; r = close(\"cat\"); print \"rc\", r; print close(\"cat\") }", "b\na\nrc 0\n-1\n" },
    { "BEGIN { printf \"%s\\n\", \"z\" | \"cat\"; print (\"y\") | \"cat\" }", "z\ny\n" },
    { "{ print $1 | \"sort -r\" }", "carol\nbob\nalice\n" },
    { "{ print $1 | \"tac\"; n++ } END { close(\"tac\"); print n }", "carol\nbob\nalice\n3\n" },
    { "{ c = \"so\" \"rt\"; print length($1) | c }", "3\n5\n5\n" },
};

static void test_print_pipes_vs_mawk(void) {
    unsigned k;
    shawk_set_pipe(fake_pipe);
    for (k = 0; k < sizeof(k_ppipes) / sizeof(k_ppipes[0]); k++) {
        const char *in = "alice 30\nbob 25\ncarol 35\n";
        int rc = shawk_exec(k_ppipes[k].prog, 0, in, (int)strlen(in), g_res, sizeof(g_res), &g_msg);
        if (rc != 0 || strcmp(g_res, k_ppipes[k].want)) printf("ppipe %u: rc %d got [%s] %s\n", k, rc, g_res, g_msg ? g_msg : "");
        TEST_ASSERT_EQUAL(0, rc);
        TEST_ASSERT_EQUAL_STRING(k_ppipes[k].want, g_res);
    }
    /* one run of the command per close (or exit) */
    g_npipe = 0;
    TEST_ASSERT_EQUAL(0, shawk_exec("BEGIN { for (i = 0; i < 5; i++) print i | \"cat\" }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("0\n1\n2\n3\n4\n", g_res);
    TEST_ASSERT_EQUAL(1, g_npipe);
    /* a pipe and a file of the same name are two outputs; the file is
     * kept for shawk_out_file, the pipe is not a file */
    {
        const char *name, *data;
        int len, app;
        TEST_ASSERT_EQUAL(0, shawk_exec("BEGIN { print \"p\" | \"cat\"; print \"f\" > \"cat\" }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
        TEST_ASSERT_EQUAL_STRING("p\n", g_res);
        TEST_ASSERT_EQUAL(0, shawk_out_file(0, &name, &data, &len, &app));
        TEST_ASSERT_EQUAL(1, shawk_out_file(1, &name, &data, &len, &app));
        TEST_ASSERT_EQUAL_STRING("cat", name);
    }
    /* an unknown command gives its own output and status */
    TEST_ASSERT_EQUAL(0, shawk_exec("BEGIN { print 1 | \"nope\"; print close(\"nope\") }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("?\n127\n", g_res);
    shawk_set_pipe(0);
}

static void test_io_bounds_and_errors(void) {
    const char *name, *data;
    int len, app, i;
    char prog[120];
    /* without file operations an output file cannot be closed */
    TEST_ASSERT_EQUAL(0, shawk_exec("BEGIN { print \"x\" > \"f9\"; print close(\"f9\") }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("-1\n", g_res);
    /* shawk_exec alone keeps the files */
    TEST_ASSERT_EQUAL(0, shawk_exec("BEGIN { print \"x\" > \"f1\"; print \"y\" >> \"f2\" }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL(1, shawk_out_file(0, &name, &data, &len, &app));
    TEST_ASSERT_EQUAL_STRING("f1", name);
    TEST_ASSERT_EQUAL(2, len);
    TEST_ASSERT_EQUAL(0, app);
    TEST_ASSERT_EQUAL(1, shawk_out_file(1, &name, &data, &len, &app));
    TEST_ASSERT_EQUAL(1, app);
    TEST_ASSERT_EQUAL(0, shawk_out_file(2, &name, &data, &len, &app));
    /* a fifth file */
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { for (i = 0; i < 5; i++) print i > (\"f\" i) }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("trop de fichiers de sortie (borne 4)", g_msg);
    /* over 4096 bytes in one file */
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { for (i = 0; i < 1000; i++) print \"abcdefghij\" > \"big\" }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("fichier de sortie trop long (borne 4096 octets)", g_msg);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { print 1 > \"\" }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("redirection vers un nom vide", g_msg);
    /* getline < file without file operations: -1, as a missing file */
    TEST_ASSERT_EQUAL(0, shawk_exec("BEGIN { print (getline l < \"x\") }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("-1\n", g_res);
    /* getline 3 is (getline) 3, a concatenation (mawk prints 03 at the end of input) */
    TEST_ASSERT_EQUAL(0, shawk_exec("BEGIN { x = getline 3; print x }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("03\n", g_res);
    /* a read-only target is reported, the output still printed */
    mfs_reset();
    for (i = 0; i < 2; i++) prog[i] = 0;
    snprintf(prog, sizeof(prog), "BEGIN { print \"ok\"; print 1 > \"/ro/x.txt\" }");
    {
        char args[1][128];
        snprintf(args[0], sizeof(args[0]), "%s", prog);
        g_run_len = 0; g_run_out[0] = 0; g_run_err[0] = 0;
        TEST_ASSERT_EQUAL(2, shawk_run(&mfs_io, "/home", args, 1, cap_out, cap_err));
        TEST_ASSERT_EQUAL_STRING("ok\n", g_run_out);
        TEST_ASSERT_EQUAL_STRING("awk: ecriture impossible: /ro/x.txt", g_run_err);
    }
}

/* Lot 156: binary64 numbers (shell_awknum.c): fractions and exponents
 * in constants and input, ^ and ^=, CONVFMT and OFMT, printf %f %e %g
 * and %d of a fraction, the math built-ins, rand/srand determinism,
 * numeric strings. Every expected output is the one of mawk 1.3.4. */
static const acase_t k_float[] = {
    { "{ t += $2 * $3 } END { print t, t / NR }",
      "apple 1.25 3\npear 0.5 10\nfig 2.75 4\n", "19.75 6.58333\n" },
    { "{ printf \"%-6s %6.2f %e\\n\", $1, $2 * $3, $2 }",
      "apple 1.25 3\npear 0.5 10\nfig 2.75 4\n", "apple    3.75 1.250000e+00\npear     5.00 5.000000e-01\nfig     11.00 2.750000e+00\n" },
    { "{ s += $2 } END { printf \"avg %.3f max %g\\n\", s / NR, 2.75 }",
      "apple 1.25 3\npear 0.5 10\nfig 2.75 4\n", "avg 1.500 max 2.75\n" },
    { "BEGIN { print 2^10, -2^2, 2^3^2, 2^-1, 2^0.5 * 2^0.5 }",
      "", "1024 -4 512 0.5 2\n" },
    { "BEGIN { x = 3; x ^= 2; y = 2; y ^= 0.5; print x, y, 2^64, 1e19, -1e19, 2^62 * 3 }",
      "", "9 1.41421 18446744073709551616 10000000000000000000 -1e+19 13835058055282163712\n" },
    { "BEGIN { print 1/3, 2/3, 10/4, 1e6, 1e16, 1e300, 0.1 * 3, 100 / 3 * 3, 123456789012 }",
      "", "0.333333 0.666667 2.5 1000000 10000000000000000 1e+300 0.3 100 123456789012\n" },
    { "BEGIN { CONVFMT = \"%.2f\"; a = 3.14159; b = a \"\"; print b; OFMT = \"%.1f\"; print a, 10, 2.25 }",
      "", "3.14\n3.1 10 2.2\n" },
    { "BEGIN { printf \"%d %d %i %d\\n\", 3.9, -3.9, \"12abc\", 2147483648 * 2 }",
      "", "3 -3 12 4294967296\n" },
    { "BEGIN { printf \"%.2f %.2f %.0f %.0f %.3e %g %g %G\\n\", 0.125, 0.375, 2.5, 3.5, 12345.678, 0.0001, 0.00001, 1e-10 }",
      "", "0.12 0.38 2 4 1.235e+04 0.0001 1e-05 1E-10\n" },
    { "BEGIN { printf \"%5.1f|%-8.3e|%+d|% d|%05d|%x|%o|%c|%c|%5s|%.2s\\n\", 3.14159, 1234.5, 5, 5, 42, 255, 8, 65, \"hello\", \"ab\", \"xyz\" }",
      "", "  3.1|1.234e+03|+5| 5|00042|ff|10|A|h|   ab|xy\n" },
    { "BEGIN { printf \"%.6f %.6f %.6f %.6f %.6f %.6f\\n\", sqrt(2), exp(1), log(10), sin(1), cos(1), atan2(1, 1) * 4 }",
      "", "1.414214 2.718282 2.302585 0.841471 0.540302 3.141593\n" },
    { "BEGIN { print int(-3.7), int(\"4.9x\"), int(7.999), sqrt(16), exp(0), log(1) }",
      "", "-3 4 7 4 1 0\n" },
    { "BEGIN { print \".5\" + 0, \"5.\" + 0, \"1e3\" + 0, \" +2 \" + 0, \"1e\" + 0, \"0x10\" + 0, \"-.e3\" + 0, \"3.5abc\" * 2 }",
      "", "0.5 5 1000 2 1 0 0 7\n" },
    { "{ print ($2 == 0.5), ($2 < 1), ($3 > 9) }",
      "apple 1.25 3\npear 0.5 10\nfig 2.75 4\n", "0 0 0\n1 1 1\n0 0 0\n" },
    { "BEGIN { a[0.1 + 0.2] = 1; for (k in a) print k; b[1.0] = 2; print (1 in b), (\"1\" in b) }",
      "", "0.3\n1 1\n" },
    { "BEGIN { print 7.5 % 2, -7.5 % 2, 2.5 % 0.5 }",
      "", "1.5 -1.5 0\n" },
    { "BEGIN { x = 1.5; x++; ++x; x += 0.25; print x }",
      "", "3.75\n" },
    { "BEGIN { for (i = 0; i < 10; i++) s += 0.1; printf \"%.17g %s\\n\", s, (s == 1) ? \"eq\" : \"ne\" }",
      "", "0.99999999999999989 ne\n" },
    { "BEGIN { print 2^53, 2^53 + 1, 2^63, 1e18, 1e19 }",
      "", "9007199254740992 9007199254740992 9223372036854775808 1000000000000000000 10000000000000000000\n" },
    { "BEGIN { srand(1); a = rand(); srand(1); b = rand(); print (a == b), (a >= 0 && a < 1), srand(5), srand(7) }",
      "", "1 1 1 5\n" },
    { "BEGIN { n = split(\"1.5 2.25 3\", p); for (i = 1; i <= n; i++) s += p[i]; print s, p[2] * 4 }",
      "", "6.75 9\n" },
    { "{ $2 = $2 * 2; print }",
      "apple 1.25 3\npear 0.5 10\nfig 2.75 4\n", "apple 2.5 3\npear 1 10\nfig 5.5 4\n" },
    { "{ printf \"%s:%s\\n\", $1, $2 / 0.25 }",
      "apple 1.25 3\npear 0.5 10\nfig 2.75 4\n", "apple:5\npear:2\nfig:11\n" },
    { "function avg(a, b) { return (a + b) / 2 } BEGIN { print avg(1, 2), avg(0.1, 0.2) }",
      "", "1.5 0.15\n" },
    { "BEGIN { x = 0.1 + 0.2; print (x == 0.3), (x - 0.3 < 1e-15), x }",
      "", "0 1 0.3\n" },
    { "BEGIN { printf \"%10.4f|%-10.2e|%#.0f|%#x\\n\", -3.14159, 0.000123, 5, 255 }",
      "", "   -3.1416|1.23e-04  |5.|0xff\n" },
    { "BEGIN { print length(12345.678), length(1/3), substr(3.14159, 1, 4) }",
      "", "7 8 3.14\n" },
    { "BEGIN { printf \"%s %s\\n\", 1e-5, 123456789 }",
      "", "1e-05 123456789\n" },
    { "BEGIN { print 1 - 0.9, 3 * 1.1 }",
      "", "0.1 3.3\n" },
    { "BEGIN { x = \"3.0\"; y = 3; print (x == y), (x \"\" == y \"\") }",
      "", "0 0\n" },
};

static void test_float_vs_mawk(void) {
    unsigned k;
    for (k = 0; k < sizeof(k_float) / sizeof(k_float[0]); k++) {
        int rc = shawk_exec(k_float[k].prog, 0, k_float[k].in, (int)strlen(k_float[k].in), g_res, sizeof(g_res), &g_msg);
        if (rc != 0 || strcmp(g_res, k_float[k].want)) printf("float %u: rc %d got [%s] msg %s\n", k, rc, g_res, g_msg ? g_msg : "");
        TEST_ASSERT_EQUAL(0, rc);
        TEST_ASSERT_EQUAL_STRING(k_float[k].want, g_res);
    }
}

/* ** and **= (gawk and POSIX 2024 spellings; mawk 1.3.4 has only ^) */
static void test_float_extras(void) {
    TEST_ASSERT_EQUAL(0, shawk_exec("BEGIN { x = 2; x **= 3; print 2 ** 10, x, 2 ** 3 ** 2 }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("1024 8 512\n", g_res);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { print 1 % 0 }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("division par zero", g_msg);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { print 1 / 0.0 }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("division par zero", g_msg);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { printf \"%k\", 1 }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("printf: conversion inconnue", g_msg);
    TEST_ASSERT_EQUAL(-1, shawk_exec("BEGIN { print atan2(1) }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("nombre d'arguments invalide", g_msg);
    /* rand stays in [0, 1) over many draws and repeats for a seed */
    TEST_ASSERT_EQUAL(0, shawk_exec("BEGIN { srand(42); for (i = 0; i < 1000; i++) { r = rand(); if (r < 0 || r >= 1) bad++; s = s + r } print bad + 0, (s > 400 && s < 600) }",
                                    0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("0 1\n", g_res);
}

/* Lot 156: array parameters (by reference), local arrays (an array
 * parameter given no argument, empty at each call), arrays handed on
 * through two calls, recursion with an array; outputs from mawk 1.3.4 */
static const acase_t k_arrparams[] = {
    { "function fill(a, n,   i) { for (i = 1; i <= n; i++) a[i] = i * i } BEGIN { fill(sq, 4); print sq[1], sq[2], sq[3], sq[4] }",
      "", "1 4 9 16\n" },
    { "function sum(a,   k, s) { for (k in a) s += a[k]; return s } { t[NR] = $2 } END { print sum(t) }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "90\n" },
    { "function count(a, key) { return (key in a) } BEGIN { m[\"x\"] = 1; print count(m, \"x\"), count(m, \"y\") }",
      "", "1 0\n" },
    { "function clear(a) { delete a } BEGIN { z[1] = 1; z[2] = 2; clear(z); n = 0; for (k in z) n++; print n }",
      "", "0\n" },
    { "function wipe(a, k) { delete a[k] } BEGIN { z[1] = 1; z[2] = 2; wipe(z, 1); print (1 in z), (2 in z) }",
      "", "0 1\n" },
    { "function words(s, w) { return split(s, w) } BEGIN { n = words(\"a b c\", arr); print n, arr[3] }",
      "", "3 c\n" },
    { "function inner(a) { a[\"k\"] = \"v\" } function outer(b) { inner(b) } BEGIN { outer(q); print q[\"k\"] }",
      "", "v\n" },
    { "function f(   loc) { loc[1] = 5; return loc[1] + length(loc) } BEGIN { print f(), f() }",
      "", "6 6\n" },
    { "function f(   loc, n) { n = 0; for (k in loc) n++; loc[\"x\"] = 1; return n } BEGIN { print f(), f() }",
      "", "0 0\n" },
    { "function maxof(a,   k, m, first) { first = 1; for (k in a) if (first || a[k] > m) { m = a[k]; first = 0 } return m } { v[$1] = $2 } END { print maxof(v) }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "35\n" },
    { "function grid(g, r, c,   i, j) { for (i = 1; i <= r; i++) for (j = 1; j <= c; j++) g[i, j] = i * j } BEGIN { grid(G, 3, 3); print G[2, 3], G[3, 3], ((1, 2) in G) }",
      "", "6 9 1\n" },
    { "function rec(a, n) { if (n == 0) return 0; a[n] = n; return n + rec(a, n - 1) } BEGIN { print rec(A, 5), A[5], A[1] }",
      "", "15 5 1\n" },
    { "function cp(src, dst,   k) { for (k in src) dst[k] = src[k] } BEGIN { s[\"a\"] = 1; s[\"b\"] = 2; cp(s, d); print d[\"a\"] + d[\"b\"] }",
      "", "3\n" },
    { "function keys(a,   k, n) { for (k in a) n++; return n + 0 } { c[$3]++ } END { print keys(c), c[\"paris\"] }",
      "alice 30 paris\nbob 25 lyon\ncarol 35 paris\n", "2 2\n" },
    { "function h(x, arr) { arr[x] = x * 2; return x } BEGIN { h(3, T); h(4, T); print T[3], T[4] }",
      "", "6 8\n" },
};

static void test_array_params_vs_mawk(void) {
    unsigned k;
    for (k = 0; k < sizeof(k_arrparams) / sizeof(k_arrparams[0]); k++) {
        int rc = shawk_exec(k_arrparams[k].prog, 0, k_arrparams[k].in, (int)strlen(k_arrparams[k].in), g_res, sizeof(g_res), &g_msg);
        if (rc != 0 || strcmp(g_res, k_arrparams[k].want)) printf("arrparam %u: rc %d got [%s] msg %s\n", k, rc, g_res, g_msg ? g_msg : "");
        TEST_ASSERT_EQUAL(0, rc);
        TEST_ASSERT_EQUAL_STRING(k_arrparams[k].want, g_res);
    }
    /* local arrays are freed with their frame: 300 calls with 10
     * elements each stay inside the 256-element pool */
    TEST_ASSERT_EQUAL(0, shawk_exec("function f(   t, i) { for (i = 0; i < 10; i++) t[i] = i; return length(t) } BEGIN { for (n = 0; n < 300; n++) s += f(); print s }",
                                    0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("3000\n", g_res);
    /* length(array) on a global array (mawk 1.3.4 prints "3 3 0") */
    TEST_ASSERT_EQUAL(0, shawk_exec("BEGIN { a[1]; a[2]; a[\"x\"] = 1; print length(a), length(\"abc\"), length() }", 0, "", 0, g_res, sizeof(g_res), &g_msg));
    TEST_ASSERT_EQUAL_STRING("3 3 0\n", g_res);
}

int main(void) {
    unity_init();
    RUN_TEST(test_arrays_vs_mawk);
    RUN_TEST(test_functions_vs_mawk);
    RUN_TEST(test_function_errors);
    RUN_TEST(test_array_bound);
    RUN_TEST(test_array_syntax_errors);
    RUN_TEST(test_builtins_vs_mawk);
    RUN_TEST(test_builtin_errors);
    RUN_TEST(test_io_vs_mawk);
    RUN_TEST(test_io_bounds_and_errors);
    RUN_TEST(test_cmd_pipes_vs_mawk);
    RUN_TEST(test_print_pipes_vs_mawk);
    RUN_TEST(test_float_vs_mawk);
    RUN_TEST(test_float_extras);
    RUN_TEST(test_array_params_vs_mawk);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
