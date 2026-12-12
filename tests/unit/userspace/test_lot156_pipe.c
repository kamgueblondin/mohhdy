/* Lot 156: shell pipelines and tee (shell_pipe.c). The stage lists are
 * the ones bash cuts the same lines into (a | inside quotes or after a
 * backslash is not a pipe; || is not a pipeline). */
#include "../../framework/unity.h"
#include "mockfs.h"
#include <string.h>
#include <stdio.h>
#include "shell_pipe.h"

static char st[SHPIPE_STAGES_MAX][SHPIPE_LINE_MAX];

typedef struct { const char *line; int n; const char *s[4]; } splitcase_t;
static const splitcase_t k_split[] = {
    { "cat a | wc", 2, { "cat a", "wc" } },
    { "  awk '{ print $1 }' f|sort -r |  uniq -c  ", 3, { "awk '{ print $1 }' f", "sort -r", "uniq -c" } },
    { "grep 'a|b' f | wc", 2, { "grep 'a|b' f", "wc" } },
    { "grep \"x | y\" f", 1, { "grep \"x | y\" f" } },
    { "echo a\\|b | cat", 2, { "echo a\\|b", "cat" } },
    { "awk \"{ print \\\"|\\\" }\" f | tac", 2, { "awk \"{ print \\\"|\\\" }\" f", "tac" } },
    { "a|b|c|d", 4, { "a", "b", "c", "d" } },
    { "sed 's/|/-/' f", 1, { "sed 's/|/-/' f" } },
};

static void test_split(void) {
    unsigned k;
    int n, i;
    for (k = 0; k < sizeof(k_split) / sizeof(k_split[0]); k++) {
        TEST_ASSERT_EQUAL(0, shpipe_split(k_split[k].line, st, SHPIPE_STAGES_MAX, &n));
        if (n != k_split[k].n) printf("split %u: %d stages\n", k, n);
        TEST_ASSERT_EQUAL(k_split[k].n, n);
        for (i = 0; i < n; i++) TEST_ASSERT_EQUAL_STRING(k_split[k].s[i], st[i]);
        TEST_ASSERT_EQUAL(n > 1, shpipe_has_pipe(k_split[k].line));
    }
}

static void test_split_errors(void) {
    int n;
    char big[700];
    TEST_ASSERT_EQUAL(SHPIPE_E_EMPTY, shpipe_split("cat a |", st, SHPIPE_STAGES_MAX, &n));
    TEST_ASSERT_EQUAL(SHPIPE_E_EMPTY, shpipe_split("| wc", st, SHPIPE_STAGES_MAX, &n));
    TEST_ASSERT_EQUAL(SHPIPE_E_EMPTY, shpipe_split("a |  | b", st, SHPIPE_STAGES_MAX, &n));
    TEST_ASSERT_EQUAL(SHPIPE_E_OR, shpipe_split("a || b", st, SHPIPE_STAGES_MAX, &n));
    TEST_ASSERT_EQUAL(0, shpipe_has_pipe("a || b"));
    TEST_ASSERT_EQUAL(0, shpipe_has_pipe("calc 2 + 3"));
    TEST_ASSERT_EQUAL(SHPIPE_E_QUOTE, shpipe_split("grep 'a | wc", st, SHPIPE_STAGES_MAX, &n));
    TEST_ASSERT_EQUAL(SHPIPE_E_MANY, shpipe_split("a|b|c|d|e|f|g|h|i", st, SHPIPE_STAGES_MAX, &n));
    TEST_ASSERT_EQUAL(0, shpipe_split("a|b|c|d|e|f|g|h", st, SHPIPE_STAGES_MAX, &n));
    TEST_ASSERT_EQUAL(8, n);
    TEST_ASSERT_EQUAL(SHPIPE_E_MANY, shpipe_split("a|b|c", st, 2, &n));
    memset(big, 'x', 600);
    memcpy(big + 600, " | wc", 6);
    TEST_ASSERT_EQUAL(SHPIPE_E_LONG, shpipe_split(big, st, SHPIPE_STAGES_MAX, &n));
    TEST_ASSERT_EQUAL_STRING("commande vide dans le pipeline", shpipe_strerror(SHPIPE_E_EMPTY));
    TEST_ASSERT_EQUAL_STRING("|| non disponible", shpipe_strerror(SHPIPE_E_OR));
}

typedef struct { const char *stage; int want; } wantcase_t;
static const wantcase_t k_want[] = {
    { "wc", 1 }, { "wc f.txt", 0 }, { "sort", 1 }, { "head -n 3", 1 }, { "head -n 3 f", 0 },
    { "head -5", 1 }, { "grep foo", 1 }, { "grep foo f", 0 }, { "grep", 0 },
    { "awk '{ print $1 }'", 1 }, { "awk -F : '{ print $1 }'", 1 }, { "awk -F: '{ print $1 }' f", 0 },
    { "sed -E 's/a/b/'", 1 }, { "cut -d , -f 2", 1 }, { "cut -d , -f 2 f", 0 },
    { "tr a-z A-Z", 1 }, { "tr -d x", 1 }, { "tr a-z A-Z f", 0 }, { "tr x", 0 },
    { "md5sum", 1 }, { "base32 -w 10", 1 }, { "expand -t 4", 1 }, { "cat /dev/stdin", 0 },
    { "uniq -c", 1 }, { "tee out.txt", 0 }, { "ls", 0 }, { "echo hi", 0 }, { "fold -w 5", 1 }, { "bc", 1 }, { "bc p.bc", 0 }, { "bc -l", 1 }, { "bc -l p.bc", 0 }, { "paste -s -d ,", 1 }, { "paste - -", 0 }, { "paste a b", 0 }, { "nl -b a -w 3", 1 }, { "nl -ba f", 0 }, { "uniq -f 1 -c", 1 }, { "uniq -w 2 f", 0 }, { "tac -s ,", 1 }, { "tac -b f", 0 }, { "fold -w5 -s", 1 },
};

static void test_wants_input(void) {
    unsigned k;
    char w[64];
    for (k = 0; k < sizeof(k_want) / sizeof(k_want[0]); k++) {
        int r = shpipe_wants_input(k_want[k].stage);
        if (r != k_want[k].want) printf("want %u [%s]: %d\n", k, k_want[k].stage, r);
        TEST_ASSERT_EQUAL(k_want[k].want, r);
    }
    shpipe_first_word("  'aw'k '{ x }' f", w, sizeof(w));
    TEST_ASSERT_EQUAL_STRING("awk", w);
}

static char g_out[4096];
static int g_on;
static void cap(const char *s) { while (*s && g_on < (int)sizeof(g_out) - 1) g_out[g_on++] = *s++; g_out[g_on] = 0; }
static char g_err[256];
static void cap_err(const char *s) { snprintf(g_err, sizeof(g_err), "%s", s); }

static int tee(const char *in, int argc, const char *a0, const char *a1, const char *a2) {
    char args[3][128];
    snprintf(args[0], 128, "%s", a0 ? a0 : "");
    snprintf(args[1], 128, "%s", a1 ? a1 : "");
    snprintf(args[2], 128, "%s", a2 ? a2 : "");
    g_on = 0; g_out[0] = 0; g_err[0] = 0;
    return shpipe_tee(&mfs_io, "/w", args, argc, in, in ? (int)strlen(in) : 0, cap, cap_err);
}

static const char *file_of(const char *p) {
    int e = mfs_find(p);
    if (e < 0) return 0;
    mfs[e].data[mfs[e].len] = 0;
    return mfs[e].data;
}

static void test_tee(void) {
    mfs_reset();
    mfs_add("/w", 1, 0, 0);
    mfs_add("/w/old.txt", 0, "old\n", 4);
    TEST_ASSERT_EQUAL(0, tee("a\nb\n", 2, "x.txt", "/w/y.txt", 0));
    TEST_ASSERT_EQUAL_STRING("a\nb\n", g_out);
    TEST_ASSERT_EQUAL_STRING("a\nb\n", file_of("/w/x.txt"));
    TEST_ASSERT_EQUAL_STRING("a\nb\n", file_of("/w/y.txt"));
    TEST_ASSERT_EQUAL(0, tee("new\n", 2, "-a", "old.txt", 0));
    TEST_ASSERT_EQUAL_STRING("old\nnew\n", file_of("/w/old.txt"));
    TEST_ASSERT_EQUAL(0, tee("z\n", 1, "old.txt", 0, 0));
    TEST_ASSERT_EQUAL_STRING("z\n", file_of("/w/old.txt"));
    /* no file: only the copy to the output */
    TEST_ASSERT_EQUAL(0, tee("q\n", 0, 0, 0, 0));
    TEST_ASSERT_EQUAL_STRING("q\n", g_out);
    TEST_ASSERT_EQUAL(1, tee(0, 1, "x.txt", 0, 0));
    TEST_ASSERT_EQUAL_STRING("tee: entree standard absente: utiliser un pipeline (cmd | tee FICHIER)", g_err);
    TEST_ASSERT_EQUAL(1, tee("a\n", 1, "-z", 0, 0));
    TEST_ASSERT_EQUAL_STRING("tee: -z: option inconnue", g_err);
    TEST_ASSERT_EQUAL(1, tee("a\n", 1, "/ro/f", 0, 0));
    TEST_ASSERT_EQUAL_STRING("tee: /ro/f: ecriture impossible", g_err);
    TEST_ASSERT_EQUAL_STRING("a\n", g_out);
}

int main(void) {
    unity_init();
    RUN_TEST(test_split);
    RUN_TEST(test_split_errors);
    RUN_TEST(test_wants_input);
    RUN_TEST(test_tee);
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
