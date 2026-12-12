/* test_lot157_xargs.c - Lot 157: xargs (userspace/shell_xargs.c). The
 * runner records each command line the shell would run; the expected
 * lines follow GNU findutils xargs 4.9 (xargs -t prints the same words). */
#include <stdio.h>
#include <string.h>
#include "shell_xargs.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static char runs[64][SHX_LINE_MAX];
static int nruns, fail_on = -1, quit_on = -1;
static char errs[1024], outs[256];
static int rec(const char *line, void *ctx) {
    (void)ctx;
    if (nruns < 64) strcpy(runs[nruns], line);
    nruns++;
    if (nruns - 1 == quit_on) return 255;
    return nruns - 1 == fail_on ? 1 : 0;
}
static void err_fn(const char *s) { strncat(errs, s, sizeof(errs) - strlen(errs) - 1); }
static void out_fn(const char *s) { strncat(outs, s, sizeof(outs) - strlen(outs) - 1); }

/* xargs WORDS... with input in: the status */
static int xa(const char *words, const char *in, int n) {
    static char args[16][128];
    char tmp[256], *p, *q;
    shx_opts_t o;
    int argc = 0, at = 0, rc;
    nruns = 0; errs[0] = 0; outs[0] = 0;
    strcpy(tmp, words);
    p = tmp;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        q = p;
        while (*q && *q != ' ') q++;
        if (*q) *q++ = 0;
        strcpy(args[argc++], p);
        p = q;
    }
    rc = shx_parse(args, argc, &o, &at, errs, (int)sizeof(errs));
    if (rc) return 1;
    return shx_run(&o, args, argc, at, in, n < 0 ? (int)strlen(in) : n, rec, 0, out_fn, err_fn);
}

static void t_default(void) {
    CHECK(xa("", "a b\nc\n", -1) == 0);
    CHECK(nruns == 1 && strcmp(runs[0], "echo a b c") == 0);
    CHECK(xa("ls -l", "x y", -1) == 0);
    CHECK(nruns == 1 && strcmp(runs[0], "ls -l x y") == 0);
    /* empty input: GNU runs the command once, -r does not */
    CHECK(xa("echo hi", "", -1) == 0 && nruns == 1 && strcmp(runs[0], "echo hi") == 0);
    CHECK(xa("-r echo hi", "", -1) == 0 && nruns == 0);
    CHECK(xa("-r echo hi", " \n\n ", -1) == 0 && nruns == 0);
}

static void t_quotes(void) {
    CHECK(xa("", "'a b' \"c d\" e\\ f g\n", -1) == 0);
    CHECK(nruns == 1 && strcmp(runs[0], "echo 'a b' 'c d' 'e f' g") == 0);
    CHECK(xa("", "it\\'s\n", -1) == 0);
    CHECK(nruns == 1 && strcmp(runs[0], "echo 'it'\\''s'") == 0);
    CHECK(xa("", "'open\n", -1) == 1 && nruns == 0);
    CHECK(strstr(errs, "guillemet non ferme") != 0);
    CHECK(xa("", "\"open", -1) == 1);
    CHECK(xa("", "a|b c;d\n", -1) == 0);
    CHECK(strcmp(runs[0], "echo 'a|b' 'c;d'") == 0);
    CHECK(xa("", "''\n", -1) == 0);                   /* an empty quoted item counts */
    CHECK(strcmp(runs[0], "echo ''") == 0);
}

static void t_n_and_L(void) {
    CHECK(xa("-n 2 echo", "1 2 3 4 5\n", -1) == 0);
    CHECK(nruns == 3);
    CHECK(strcmp(runs[0], "echo 1 2") == 0 && strcmp(runs[1], "echo 3 4") == 0 && strcmp(runs[2], "echo 5") == 0);
    CHECK(xa("-n1", "a b", -1) == 0 && nruns == 2 && strcmp(runs[1], "echo b") == 0);
    CHECK(xa("-L 1 echo", "a b\nc\n\nd e f\n", -1) == 0);
    CHECK(nruns == 3);
    CHECK(strcmp(runs[0], "echo a b") == 0 && strcmp(runs[1], "echo c") == 0 && strcmp(runs[2], "echo d e f") == 0);
    CHECK(xa("-L 2", "1\n2\n3\n", -1) == 0);
    CHECK(nruns == 2 && strcmp(runs[0], "echo 1 2") == 0 && strcmp(runs[1], "echo 3") == 0);
    /* the last option of -n / -L wins, as GNU */
    CHECK(xa("-n 1 -L 2", "1\n2\n3\n", -1) == 0 && nruns == 2);
    CHECK(xa("-L 2 -n 1", "1\n2\n3\n", -1) == 0 && nruns == 3);
}

static void t_I(void) {
    CHECK(xa("-I {} cp {} /b/{}.bak", "f1\n  f 2\n\nf3", -1) == 0);
    CHECK(nruns == 3);
    CHECK(strcmp(runs[0], "cp f1 /b/f1.bak") == 0);
    CHECK(strcmp(runs[1], "cp 'f 2' '/b/f 2.bak'") == 0);
    CHECK(strcmp(runs[2], "cp f3 /b/f3.bak") == 0);
    CHECK(xa("-IX echo X-X", "a\n", -1) == 0 && nruns == 1 && strcmp(runs[0], "echo a-a") == 0);
    CHECK(xa("-I {}", "q\n", -1) == 0 && nruns == 1 && strcmp(runs[0], "echo") == 0);
    CHECK(xa("-I {} echo {}", "", -1) == 0 && nruns == 0);   /* -I runs per line only */
}

static void t_delims(void) {
    CHECK(xa("-0 echo", "a b\0c\0", 6) == 0);
    CHECK(nruns == 1 && strcmp(runs[0], "echo 'a b' c") == 0);
    CHECK(xa("-d , echo", "x,,y z,", -1) == 0);
    CHECK(nruns == 1 && strcmp(runs[0], "echo x '' 'y z'") == 0);
    CHECK(xa("-d \\n echo", "a 'b\nc\n", -1) == 0);
    CHECK(nruns == 1 && strcmp(runs[0], "echo 'a '\\''b' c") == 0);
    CHECK(xa("-d \\x2c -n 1", "p,q", -1) == 0 && nruns == 2 && strcmp(runs[1], "echo q") == 0);
    CHECK(xa("-d ab", "x", -1) == 1 && strstr(errs, "delimiteur invalide") != 0);
    CHECK(xa("-d \\q", "x", -1) == 1);
}

static void t_size(void) {
    char big[600];
    int k;
    /* -s 20: "echo" + words up to 19 bytes per line */
    CHECK(xa("-s 20", "aaaa bbbb cccc dddd eeee\n", -1) == 0);
    CHECK(nruns == 2);
    CHECK(strcmp(runs[0], "echo aaaa bbbb cccc") == 0);
    CHECK(strcmp(runs[1], "echo dddd eeee") == 0);
    CHECK(xa("-s 20 -x", "aaaaaaaaaaaaaaaaaaaa\n", -1) == 1 && nruns == 0);
    CHECK(strstr(errs, "trop longue") != 0);
    CHECK(xa("-s 8", "a", -1) == 1 && strstr(errs, "-s trop petit") != 0);
    for (k = 0; k < 300; k++) big[k] = 'z';
    big[300] = 0;
    CHECK(xa("", big, -1) == 1 && strstr(errs, "argument trop long") != 0);
}

static void t_status_and_trace(void) {
    fail_on = 1;
    CHECK(xa("-n 1 false", "a b c", -1) == 123);
    CHECK(nruns == 3);                        /* all still run */
    fail_on = -1;
    quit_on = 0;
    CHECK(xa("-n 1 x", "a b c", -1) == 124);
    CHECK(nruns == 1);                        /* 255 stops at once */
    quit_on = -1;
    CHECK(xa("-t -n 2 echo", "a b c", -1) == 0);
    CHECK(strcmp(errs, "echo a b\necho c\n") == 0);
    CHECK(xa("-q", "a", -1) == 1 && strstr(errs, "option inconnue") != 0);
    CHECK(xa("-n", "a", -1) == 1 && strstr(errs, "sans valeur") != 0);
    CHECK(xa("-n 0", "a", -1) == 1 && strstr(errs, "nombre invalide") != 0);
    CHECK(xa("-n x", "a", -1) == 1);
    CHECK(xa("-- -n", "a", -1) == 0 && strcmp(runs[0], "-n a") == 0);
}

static void t_bound_runs(void) {
    static char in[2000];
    int k, o = 0;
    for (k = 0; k < 600; k++) { in[o++] = 'a'; in[o++] = '\n'; }
    in[o] = 0;
    CHECK(xa("-n 1", in, -1) == 1);
    CHECK(nruns == SHX_RUNS_MAX);
    CHECK(strstr(errs, "trop de commandes") != 0);
}

static void t_append(void) {
    char line[16] = "";
    CHECK(shx_append_word(line, 16, "ab", 2) == 0 && strcmp(line, "ab") == 0);
    CHECK(shx_append_word(line, 16, "c d", 3) == 0 && strcmp(line, "ab 'c d'") == 0);
    CHECK(shx_append_word(line, 16, "xyzxyzx", 7) == -1);   /* would pass 15 */
    CHECK(strcmp(line, "ab 'c d'") == 0);                   /* unchanged */
    CHECK(shx_append_word(line, 16, "", 0) == 0 && strcmp(line, "ab 'c d' ''") == 0);
}

int main(void) {
    t_default();
    t_quotes();
    t_n_and_L();
    t_I();
    t_delims();
    t_size();
    t_status_and_trace();
    t_bound_runs();
    t_append();
    printf("test_lot157_xargs: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
