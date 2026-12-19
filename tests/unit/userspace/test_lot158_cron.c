/* test_lot158_cron.c - Lot 158: cronexpr and urlparse (userspace/shell_cron.c).
 * Host only. */
#include <stdio.h>
#include <string.h>
#include "shell_cron.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static char g_out[4096], g_err[512];
static void cap_out(const char *s) {
    size_t n = strlen(g_out), m = strlen(s);
    if (n + m + 1 < sizeof(g_out)) memcpy(g_out + n, s, m + 1);
}
static void cap_err(const char *s) {
    size_t n = strlen(g_err), m = strlen(s);
    if (n + m + 1 < sizeof(g_err)) memcpy(g_err + n, s, m + 1);
}

static void test_cron_parse_and_next(void) {
    shcron_t c;
    shcron_tm_t from, nxt;
    char args[5][128];

    /* 2026-12-19 is Saturday (dow = 6) */
    CHECK(shcron_day_of_week(2026, 12, 19) == 6);
    CHECK(shcron_day_of_week(2024, 2, 29) == 4); /* leap year Thursday */

    CHECK(shcron_parse("*/15 9-17 * * MON-FRI", &c) == 1);
    CHECK(shcron_parse("@daily", &c) == 1);
    CHECK(shcron_parse("60 * * * *", &c) == 0);
    CHECK(shcron_parse("* * * *", &c) == 0);
    CHECK(shcron_parse("0 0 1, * * *", &c) == 0);

    /* Leap-year Feb 29 */
    CHECK(shcron_parse("30 8 29 FEB *", &c) == 1);
    from.year = 2026; from.month = 12; from.day = 19; from.hour = 10; from.min = 0;
    CHECK(shcron_next(&c, &from, &nxt) == 1);
    CHECK(nxt.year == 2028 && nxt.month == 2 && nxt.day == 29 && nxt.hour == 8 && nxt.min == 30);

    /* CLI next 3 occurrences */
    strcpy(args[0], "next");
    strcpy(args[1], "*/20 9 * * *");
    strcpy(args[2], "2026-12-19");
    strcpy(args[3], "09:10");
    strcpy(args[4], "3");
    g_out[0] = 0; g_err[0] = 0;
    CHECK(shcron_cli(args, 5, cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "2026-12-19 09:20\n2026-12-19 09:40\n2026-12-20 09:00\n") == 0);

    /* CLI match */
    strcpy(args[0], "match");
    strcpy(args[1], "0 12 * * SAT");
    strcpy(args[2], "2026-12-19");
    strcpy(args[3], "12:00");
    g_out[0] = 0;
    CHECK(shcron_cli(args, 4, cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "match\n") == 0);

    /* CLI explain */
    strcpy(args[0], "explain");
    strcpy(args[1], "@hourly");
    g_out[0] = 0;
    CHECK(shcron_cli(args, 2, cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "min=1/60 hour=24/24 dom=31/31 mon=12/12 dow=7/7\n") == 0);
}

static void test_urlparse(void) {
    char args[3][128];

    strcpy(args[0], "parse");
    strcpy(args[1], "https://lite.duckduckgo.com:443/lite/?q=mohhdy+os&kl=wt-wt#top");
    g_out[0] = 0; g_err[0] = 0;
    CHECK(shurl_cli(args, 2, cap_out, cap_err) == 0);
    CHECK(strstr(g_out, "scheme=https\nhost=lite.duckduckgo.com\nport=443\npath=/lite/\nquery=q=mohhdy+os&kl=wt-wt\nfragment=top\n") != NULL);

    strcpy(args[0], "query");
    strcpy(args[2], "q");
    g_out[0] = 0;
    CHECK(shurl_cli(args, 3, cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "mohhdy os\n") == 0);

    strcpy(args[0], "encode");
    strcpy(args[1], "a b/c?d=1");
    g_out[0] = 0;
    CHECK(shurl_cli(args, 2, cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "a%20b%2Fc%3Fd%3D1\n") == 0);

    strcpy(args[0], "decode");
    strcpy(args[1], "mohhdy%20os+lot%3D158");
    g_out[0] = 0;
    CHECK(shurl_cli(args, 2, cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "mohhdy os lot=158\n") == 0);
}

int main(void) {
    test_cron_parse_and_next();
    test_urlparse();
    printf("test_lot158_cron: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
