/* test_lot158_diff3.c - Lot 158: 3-way merge (diff3) and diffstat
 * (userspace/shell_diff3.c). Host only. */
#include <stdio.h>
#include <string.h>
#include "shell_diff3.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static char g_out[16384], g_err[1024];
static void cap_out(const char *s) {
    size_t n = strlen(g_out), m = strlen(s);
    if (n + m + 1 < sizeof(g_out)) memcpy(g_out + n, s, m + 1);
}
static void cap_err(const char *s) {
    size_t n = strlen(g_err), m = strlen(s);
    if (n + m + 1 < sizeof(g_err)) memcpy(g_err + n, s, m + 1);
}

static void test_clean_non_overlapping_merge(void) {
    const char *older = "a\nb\nc\nd\ne\n";
    const char *mine  = "A\nb\nc\nd\ne\n";
    const char *yours = "a\nb\nc\nd\nE\n";
    shd3_result_t r;

    g_out[0] = 0;
    CHECK(shd3_merge_texts(mine, (int)strlen(mine), older, (int)strlen(older),
                           yours, (int)strlen(yours), "MINE", "BASE", "YOURS", 0, cap_out, &r) == 0);
    CHECK(strcmp(g_out, "A\nb\nc\nd\nE\n") == 0);
    CHECK(r.clean_hunks == 2 && r.conflict_hunks == 0);
}

static void test_identical_both_sides_converge(void) {
    const char *older = "x\ny\nz\n";
    const char *mine  = "x\nY\nz\n";
    const char *yours = "x\nY\nz\n";
    shd3_result_t r;

    g_out[0] = 0;
    CHECK(shd3_merge_texts(mine, (int)strlen(mine), older, (int)strlen(older),
                           yours, (int)strlen(yours), "M", "O", "Y", 0, cap_out, &r) == 0);
    CHECK(strcmp(g_out, "x\nY\nz\n") == 0);
    CHECK(r.conflict_hunks == 0);
}

static void test_true_conflict_and_diff3_style(void) {
    const char *older = "line1\nmiddle\nline3\n";
    const char *mine  = "line1\nmine_mid\nline3\n";
    const char *yours = "line1\nyours_mid\nline3\n";
    shd3_result_t r;

    g_out[0] = 0;
    CHECK(shd3_merge_texts(mine, (int)strlen(mine), older, (int)strlen(older),
                           yours, (int)strlen(yours), "MINE", "BASE", "YOURS", 1, cap_out, &r) == 1);
    CHECK(r.conflict_hunks == 1);
    CHECK(strstr(g_out, "<<<<<<< MINE\nmine_mid\n||||||| BASE\nmiddle\n=======\nyours_mid\n>>>>>>> YOURS\n") != NULL);
}

static void test_insertions_and_deletions(void) {
    const char *older = "h1\nh2\nh3\n";
    const char *mine  = "h1\nnew_m\nh2\nh3\n";
    const char *yours = "h1\nh2\n";
    shd3_result_t r;

    g_out[0] = 0;
    CHECK(shd3_merge_texts(mine, (int)strlen(mine), older, (int)strlen(older),
                           yours, (int)strlen(yours), "M", "O", "Y", 0, cap_out, &r) == 0);
    CHECK(strcmp(g_out, "h1\nnew_m\nh2\n") == 0);
}

static void test_diffstat(void) {
    const char *udiff =
        "--- a/kernel/pipe.c\n"
        "+++ b/kernel/pipe.c\n"
        "@@ -1,3 +1,5 @@\n"
        " int x;\n"
        "+int y;\n"
        "+int z;\n"
        "-int old;\n"
        "--- a/userspace/shell.c\n"
        "+++ b/userspace/shell.c\n"
        "@@ -10,2 +10,3 @@\n"
        "+add1\n";
    char args[2][128];
    strcpy(args[0], "-p"); strcpy(args[1], "1");
    g_out[0] = 0; g_err[0] = 0;
    CHECK(shd3_diffstat_cli(NULL, "/", args, 2, udiff, (int)strlen(udiff), cap_out, cap_err) == 0);
    CHECK(strstr(g_out, "kernel/pipe.c") != NULL);
    CHECK(strstr(g_out, "++") != NULL);
    CHECK(strstr(g_out, "userspace/shell.c") != NULL);
    CHECK(strstr(g_out, "2 files changed, 3 insertions(+), 1 deletions(-)") != NULL);
}

int main(void) {
    test_clean_non_overlapping_merge();
    test_identical_both_sides_converge();
    test_true_conflict_and_diff3_style();
    test_insertions_and_deletions();
    test_diffstat();
    printf("test_lot158_diff3: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
