/* test_lot158_json.c - Lot 158: freestanding RFC 8259 JSON parser, serializer,
 * and jq filter engine (userspace/shell_json.c). Host only. */
#include <stdio.h>
#include <string.h>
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

static int run_jq(const char *json, int argc, const char *const *argv) {
    char args[8][128];
    int i;
    g_out[0] = 0;
    g_err[0] = 0;
    for (i = 0; i < argc && i < 8; i++) {
        strncpy(args[i], argv[i], 127);
        args[i][127] = 0;
    }
    return shjson_cli(NULL, "/", args, argc, json, json ? (int)strlen(json) : 0, cap_out, cap_err);
}

static void test_parser_strictness(void) {
    static shjson_doc_t doc;
    int r;

    /* Valid JSON with escapes and unicode */
    const char *ok = "{\"name\":\"Mohhdy\\nOS\",\"u\":\"\\u0041\\u00e9\",\"n\":-42,\"f\":3.14,\"b\":true,\"z\":null,\"a\":[1,2,3]}";
    r = shjson_parse(&doc, ok, (int)strlen(ok));
    CHECK(r >= 0);
    CHECK(doc.nodes[r].type == SHJSON_OBJECT);
    CHECK(doc.nodes[r].count == 7);

    /* Reject malformed JSON */
    CHECK(shjson_parse(&doc, "", 0) < 0);
    CHECK(shjson_parse(&doc, "{", 1) < 0);
    CHECK(shjson_parse(&doc, "[1,2,]", 6) < 0);
    CHECK(shjson_parse(&doc, "{\"a\":1,}", 8) < 0);
    CHECK(shjson_parse(&doc, "01", 2) < 0);
    CHECK(shjson_parse(&doc, "1.", 2) < 0);
    CHECK(shjson_parse(&doc, "1e", 2) < 0);
    CHECK(shjson_parse(&doc, "\"unterminated", 13) < 0);
    CHECK(shjson_parse(&doc, "true false", 10) < 0);
    CHECK(shjson_parse(&doc, "\"\\u123g\"", 8) < 0);
}

static void test_queries_and_paths(void) {
    const char *data =
        "{\"os\":\"mohhdy\",\"lot\":158,\"tags\":[\"kernel\",\"pipes\",\"shell\"],"
        "\"items\":[{\"name\":\"a\",\"val\":10},{\"name\":\"b\",\"val\":25},{\"name\":\"c\",\"val\":5}]}";

    {
        const char *a[] = { "-r", ".os" };
        CHECK(run_jq(data, 2, a) == 0);
        CHECK(strcmp(g_out, "mohhdy\n") == 0);
    }
    {
        const char *a[] = { ".lot" };
        CHECK(run_jq(data, 1, a) == 0);
        CHECK(strcmp(g_out, "158\n") == 0);
    }
    {
        const char *a[] = { "-r", ".tags[1]" };
        CHECK(run_jq(data, 2, a) == 0);
        CHECK(strcmp(g_out, "pipes\n") == 0);
    }
    {
        const char *a[] = { "-r", ".tags[-1]" };
        CHECK(run_jq(data, 2, a) == 0);
        CHECK(strcmp(g_out, "shell\n") == 0);
    }
    {
        const char *a[] = { "-c", ".tags[0:2]" };
        CHECK(run_jq(data, 2, a) == 0);
        CHECK(strcmp(g_out, "[\"kernel\",\"pipes\"]\n") == 0);
    }
    {
        const char *a[] = { "-r", ".items[] | select(.val >= 10) | .name" };
        CHECK(run_jq(data, 2, a) == 0);
        CHECK(strcmp(g_out, "a\nb\n") == 0);
    }
    {
        const char *a[] = { "-c", ".items | map(.val * 2)" };
        CHECK(run_jq(data, 2, a) == 0);
        CHECK(strcmp(g_out, "[20,50,10]\n") == 0);
    }
    {
        const char *a[] = { ".items | map(.val) | add" };
        CHECK(run_jq(data, 1, a) == 0);
        CHECK(strcmp(g_out, "40\n") == 0);
    }
    {
        const char *a[] = { ".items | map(.val) | min, max" };
        CHECK(run_jq(data, 1, a) == 0);
        CHECK(strcmp(g_out, "5\n25\n") == 0);
    }
    {
        const char *a[] = { "-c", ".items | map(.val) | sort | reverse" };
        CHECK(run_jq(data, 2, a) == 0);
        CHECK(strcmp(g_out, "[25,10,5]\n") == 0);
    }
    {
        const char *a[] = { "-c", "keys" };
        CHECK(run_jq(data, 2, a) == 0);
        CHECK(strcmp(g_out, "[\"items\",\"lot\",\"os\",\"tags\"]\n") == 0);
    }
    {
        const char *a[] = { ".missing" };
        CHECK(run_jq(data, 1, a) == 0);
        CHECK(strcmp(g_out, "null\n") == 0);
    }
}

static void test_builtins_and_constructors(void) {
    {
        const char *a[] = { "-c", "unique" };
        CHECK(run_jq("[3,1,2,1,3,2]", 2, a) == 0);
        CHECK(strcmp(g_out, "[1,2,3]\n") == 0);
    }
    {
        const char *a[] = { "-c", "flatten" };
        CHECK(run_jq("[[1,2],[3],[4,5]]", 2, a) == 0);
        CHECK(strcmp(g_out, "[1,2,3,4,5]\n") == 0);
    }
    {
        const char *a[] = { "-r", "ascii_upcase" };
        CHECK(run_jq("\"mohhdy\"", 2, a) == 0);
        CHECK(strcmp(g_out, "MOHHDY\n") == 0);
    }
    {
        const char *a[] = { "-r", "ascii_downcase" };
        CHECK(run_jq("\"PIPES\"", 2, a) == 0);
        CHECK(strcmp(g_out, "pipes\n") == 0);
    }
    {
        const char *a[] = { "-c", "split(\",\") | join(\"-\")" };
        CHECK(run_jq("\"a,b,c\"", 2, a) == 0);
        CHECK(strcmp(g_out, "\"a-b-c\"\n") == 0);
    }
    {
        const char *a[] = { "startswith(\"mo\") and endswith(\"dy\") and contains(\"hh\")" };
        CHECK(run_jq("\"mohhdy\"", 1, a) == 0);
        CHECK(strcmp(g_out, "true\n") == 0);
    }
    {
        const char *a[] = { "has(\"x\"), has(\"y\")" };
        CHECK(run_jq("{\"x\":1}", 1, a) == 0);
        CHECK(strcmp(g_out, "true\nfalse\n") == 0);
    }
    {
        const char *a[] = { "-c", "to_entries | from_entries" };
        CHECK(run_jq("{\"a\":1,\"b\":2}", 2, a) == 0);
        CHECK(strcmp(g_out, "{\"a\":1,\"b\":2}\n") == 0);
    }
    {
        const char *a[] = { "-c", "{id: .a, sum: (.b + 10)}" };
        CHECK(run_jq("{\"a\":\"k1\",\"b\":5}", 2, a) == 0);
        CHECK(strcmp(g_out, "{\"id\":\"k1\",\"sum\":15}\n") == 0);
    }
    {
        const char *a[] = { "-c", "[.[] | select(. > 2)]" };
        CHECK(run_jq("[1,2,3,4,5]", 2, a) == 0);
        CHECK(strcmp(g_out, "[3,4,5]\n") == 0);
    }
    {
        const char *a[] = { "-r", "tostring" };
        CHECK(run_jq("42", 2, a) == 0);
        CHECK(strcmp(g_out, "42\n") == 0);
    }
    {
        const char *a[] = { "tonumber + 8" };
        CHECK(run_jq("\"34\"", 1, a) == 0);
        CHECK(strcmp(g_out, "42\n") == 0);
    }
}

static void test_cli_flags(void) {
    /* -e exit status on false/null vs truthy */
    {
        const char *a[] = { "-e", ".ok" };
        CHECK(run_jq("{\"ok\":false}", 2, a) == 1);
        CHECK(run_jq("{\"ok\":true}", 2, a) == 0);
        CHECK(run_jq("{}", 2, a) == 1);
    }
    /* -n null input */
    {
        const char *a[] = { "-n", "-c", "[1, 2, 3] | add" };
        CHECK(run_jq("", 3, a) == 0);
        CHECK(strcmp(g_out, "6\n") == 0);
    }
    /* -s slurp multiple JSON values */
    {
        const char *a[] = { "-s", "add" };
        CHECK(run_jq("10\n20\n30\n", 2, a) == 0);
        CHECK(strcmp(g_out, "60\n") == 0);
    }
    /* -S sort object keys */
    {
        const char *a[] = { "-c", "-S", "." };
        CHECK(run_jq("{\"z\":1,\"a\":2,\"m\":3}", 3, a) == 0);
        CHECK(strcmp(g_out, "{\"a\":2,\"m\":3,\"z\":1}\n") == 0);
    }
}

int main(void) {
    test_parser_strictness();
    test_queries_and_paths();
    test_builtins_and_constructors();
    test_cli_flags();
    printf("test_lot158_json: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
