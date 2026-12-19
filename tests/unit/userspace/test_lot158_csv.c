/* test_lot158_csv.c - Lot 158: freestanding RFC 4180 CSV/TSV tool
 * (userspace/shell_csv.c) and CSV->JSON interoperability with shell_json.c.
 * Host only. */
#include <stdio.h>
#include <string.h>
#include "shell_csv.h"
#include "shell_json.h"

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

static int run_csv(const char *csv, int argc, const char *const *argv) {
    char args[8][128];
    int i;
    g_out[0] = 0; g_err[0] = 0;
    for (i = 0; i < argc && i < 8; i++) {
        strncpy(args[i], argv[i], 127);
        args[i][127] = 0;
    }
    return shcsv_cli(NULL, "/", args, argc, csv, (int)strlen(csv), cap_out, cap_err);
}

static const char *SAMPLE =
    "name,role,score,active\n"
    "alice,kernel,95,true\n"
    "\"bob, jr\",shell,72,true\n"
    "carol,\"web \"\"eng\"\"\",88,false\n"
    "dave,pipes,100,true\n";

static void test_headers_count_select(void) {
    {
        const char *a[] = { "count" };
        CHECK(run_csv(SAMPLE, 1, a) == 0);
        CHECK(strcmp(g_out, "rows 4 cols 4\n") == 0);
    }
    {
        const char *a[] = { "headers" };
        CHECK(run_csv(SAMPLE, 1, a) == 0);
        CHECK(strcmp(g_out, "1: name\n2: role\n3: score\n4: active\n") == 0);
    }
    {
        const char *a[] = { "select", "score,name" };
        CHECK(run_csv(SAMPLE, 2, a) == 0);
        CHECK(strstr(g_out, "score,name\n95,alice\n72,\"bob, jr\"\n88,carol\n100,dave\n") != NULL);
    }
    {
        const char *a[] = { "select", "1,3" };
        CHECK(run_csv(SAMPLE, 2, a) == 0);
        CHECK(strstr(g_out, "name,score\nalice,95\n") != NULL);
    }
}

static void test_where_sort_head_tail(void) {
    {
        const char *a[] = { "where", "score", ">=", "90" };
        CHECK(run_csv(SAMPLE, 4, a) == 0);
        CHECK(strstr(g_out, "alice,kernel,95,true") != NULL);
        CHECK(strstr(g_out, "dave,pipes,100,true") != NULL);
        CHECK(strstr(g_out, "carol") == NULL);
    }
    {
        const char *a[] = { "where", "role", "~", "eng" };
        CHECK(run_csv(SAMPLE, 4, a) == 0);
        CHECK(strstr(g_out, "carol") != NULL);
        CHECK(strstr(g_out, "alice") == NULL);
    }
    {
        const char *a[] = { "sort", "-rn", "score" };
        CHECK(run_csv(SAMPLE, 3, a) == 0);
        CHECK(strstr(g_out, "name,role,score,active\ndave,pipes,100,true\nalice,kernel,95,true\ncarol") != NULL);
    }
    {
        const char *a[] = { "head", "-n", "2" };
        CHECK(run_csv(SAMPLE, 3, a) == 0);
        CHECK(strstr(g_out, "alice") != NULL && strstr(g_out, "bob, jr") != NULL && strstr(g_out, "carol") == NULL);
    }
    {
        const char *a[] = { "tail", "-n", "1" };
        CHECK(run_csv(SAMPLE, 3, a) == 0);
        CHECK(strstr(g_out, "name,role,score,active\ndave,pipes,100,true\n") != NULL);
    }
}

static void test_stats_fmt_delim_and_json_pipe(void) {
    static char json_buf[8192];
    {
        const char *a[] = { "stats", "score" };
        CHECK(run_csv(SAMPLE, 2, a) == 0);
        CHECK(strstr(g_out, "score: count=4 nonempty=4 unique=4 min=72 max=100 sum=355 avg=88.75") != NULL);
    }
    {
        const char *a[] = { "fmt" };
        CHECK(run_csv(SAMPLE, 1, a) == 0);
        CHECK(strstr(g_out, "-+-") != NULL && strstr(g_out, "alice") != NULL);
    }
    {
        const char *tsv = "k\tv\nalpha\t10\nbeta\t20\n";
        const char *a[] = { "-d", "\\t", "stats", "v" };
        CHECK(run_csv(tsv, 4, a) == 0);
        CHECK(strstr(g_out, "sum=30 avg=15") != NULL);
    }
    /* Pipe csv to-json output straight into shjson_cli (jq)! */
    {
        const char *a[] = { "to-json" };
        char jargs[2][128];
        CHECK(run_csv(SAMPLE, 1, a) == 0);
        strncpy(json_buf, g_out, sizeof(json_buf) - 1);
        json_buf[sizeof(json_buf) - 1] = 0;
        g_out[0] = 0;
        strcpy(jargs[0], "-r");
        strcpy(jargs[1], ".[] | select(.score >= 95) | .name");
        CHECK(shjson_cli(NULL, "/", jargs, 2, json_buf, (int)strlen(json_buf), cap_out, cap_err) == 0);
        CHECK(strcmp(g_out, "alice\ndave\n") == 0);
    }
}

int main(void) {
    test_headers_count_select();
    test_where_sort_head_tail();
    test_stats_fmt_delim_and_json_pipe();
    printf("test_lot158_csv: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
