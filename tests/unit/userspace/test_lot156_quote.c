/* Lot 156: POSIX quoting of the guest shell text tools
 * (userspace/shell_util.c shell_parse_line_posix). Every expected word list
 * below was produced by bash itself (set -f; set -- LINE), so the rules
 * are the ones of sh for quotes and backslashes. The historical parser
 * (shell_parse_line) keeps its own semantics and its own tests. */
#include "../../framework/unity.h"
#include "../../../userspace/shell_util.h"
#include <stdio.h>
#include <string.h>

typedef struct { const char *line; int nargs; const char *words[8]; } qcase_t;

static const qcase_t k_cases[] = {
    { "awk '{ print $2 }' /x/t.txt", 2, { "awk", "{ print $2 }", "/x/t.txt" } },
    { "awk \"{ print \\$1, NF }\" f", 2, { "awk", "{ print $1, NF }", "f" } },
    { "sed -E 's/([A-Z]+)-([0-9]+)/\\2:\\1/g' f", 3, { "sed", "-E", "s/([A-Z]+)-([0-9]+)/\\2:\\1/g", "f" } },
    { "printf '%s=%d\\n' A 42", 3, { "printf", "%s=%d\\n", "A", "42" } },
    { "printf \"%-5s|\\n\" ab", 2, { "printf", "%-5s|\\n", "ab" } },
    { "awk -F: 'BEGIN { OFS=\"-\" } { print $1, $3 }' /etc/passwd", 3, { "awk", "-F:", "BEGIN { OFS=\"-\" } { print $1, $3 }", "/etc/passwd" } },
    { "grep a\\ b file", 2, { "grep", "a b", "file" } },
    { "tr 'a-z' 'A-Z'", 2, { "tr", "a-z", "A-Z" } },
    { "awk 'x'y'z' w", 2, { "awk", "xyz", "w" } },
    { "echo '' \"\" end", 3, { "echo", "", "", "end" } },
    { "cut -d ' ' -f 2", 4, { "cut", "-d", " ", "-f", "2" } },
    { "sed 's/it'\\''s/its/' f", 2, { "sed", "s/it's/its/", "f" } },
    { "awk '{ a[$1] += $2 } END { for (k in a) print k, a[k] }' data.txt", 2, { "awk", "{ a[$1] += $2 } END { for (k in a) print k, a[k] }", "data.txt" } },
    { "printf   '%5.2f\\n'    3.14159   ", 2, { "printf", "%5.2f\\n", "3.14159" } },
    { "expr \"a  b\"   c", 2, { "expr", "a  b", "c" } },
    { "awk 'BEGIN { printf(\"%c%c\\n\", 72, 105) }'", 1, { "awk", "BEGIN { printf(\"%c%c\\n\", 72, 105) }" } },
    { "column -t -s ,", 3, { "column", "-t", "-s", "," } },
    { "find / -name \"*.txt\"", 3, { "find", "/", "-name", "*.txt" } },
    { "seq 1 \\; 3", 3, { "seq", "1", ";", "3" } },
    { "sed -n '/^#/!p' conf", 3, { "sed", "-n", "/^#/!p", "conf" } },
    { "awk \"{ print \\\"q\\\" }\"", 1, { "awk", "{ print \"q\" }" } },
    { "paste -d '\\t' a b", 4, { "paste", "-d", "\\t", "a", "b" } },
    { "od -c 'a b'", 2, { "od", "-c", "a b" } },
    { "split -l 10 'my file' pre", 4, { "split", "-l", "10", "my file", "pre" } },
};

static char cmd[128];
static char args[32][SHELL_ARG_MAX_LEN];

static void test_quote_matches_sh(void) {
    int i, n, t, k, bad = 0;
    for (i = 0; i < (int)(sizeof(k_cases) / sizeof(k_cases[0])); i++) {
        const qcase_t *c = &k_cases[i];
        n = -1; t = -1;
        TEST_ASSERT_EQUAL(1, shell_parse_line_posix(c->line, cmd, 128, args, 32, &n, &t));
        if (strcmp(cmd, c->words[0]) != 0 || n != c->nargs || t != 0) {
            printf("case %d: cmd [%s] n %d t %d\n", i, cmd, n, t);
            bad++;
            continue;
        }
        for (k = 0; k < n; k++)
            if (strcmp(args[k], c->words[k + 1]) != 0) {
                printf("case %d word %d: [%s] want [%s]\n", i, k, args[k], c->words[k + 1]);
                bad++;
            }
    }
    TEST_ASSERT_EQUAL(0, bad);
}

static void test_quote_empty_and_blank(void) {
    int n = -1, t = -1;
    TEST_ASSERT_EQUAL(0, shell_parse_line_posix("", cmd, 128, args, 32, &n, &t));
    TEST_ASSERT_EQUAL(0, n);
    TEST_ASSERT_EQUAL(0, shell_parse_line_posix("  \t ", cmd, 128, args, 32, &n, &t));
    TEST_ASSERT_EQUAL(0, shell_parse_line_posix(NULL, cmd, 128, args, 32, &n, &t));
    /* a quoted empty command name is a word but not a command */
    TEST_ASSERT_EQUAL(0, shell_parse_line_posix("'' x", cmd, 128, args, 32, &n, &t));
}

static void test_quote_open_is_reported(void) {
    int n = -1, t = -1;
    TEST_ASSERT_EQUAL(1, shell_parse_line_posix("awk '{ print $1 ", cmd, 128, args, 32, &n, &t));
    TEST_ASSERT_TRUE((t & SHELL_PARSE_OPEN_QUOTE) != 0);
    TEST_ASSERT_EQUAL(1, n);
    TEST_ASSERT_EQUAL_STRING("{ print $1 ", args[0]);
    TEST_ASSERT_EQUAL(1, shell_parse_line_posix("printf \"abc", cmd, 128, args, 32, &n, &t));
    TEST_ASSERT_TRUE((t & SHELL_PARSE_OPEN_QUOTE) != 0);
    /* a trailing backslash is kept as is */
    TEST_ASSERT_EQUAL(1, shell_parse_line_posix("tr a\\", cmd, 128, args, 32, &n, &t));
    TEST_ASSERT_EQUAL(0, t);
    TEST_ASSERT_EQUAL_STRING("a\\", args[0]);
}

static void test_quote_bounds(void) {
    char line[600];
    int n = -1, t = -1, i, p = 0;
    /* a quoted word of 300 characters is cut at 127 */
    p += sprintf(line + p, "awk '");
    for (i = 0; i < 300; i++) line[p++] = (char)('a' + i % 26);
    p += sprintf(line + p, "' end");
    TEST_ASSERT_EQUAL(1, shell_parse_line_posix(line, cmd, 128, args, 32, &n, &t));
    TEST_ASSERT_TRUE((t & SHELL_PARSE_WORD_CUT) != 0);
    TEST_ASSERT_EQUAL(127, (int)strlen(args[0]));
    TEST_ASSERT_EQUAL_STRING("end", args[1]);
    /* more words than max_args */
    TEST_ASSERT_EQUAL(1, shell_parse_line_posix("seq 'a b' c d e", cmd, 128, args, 2, &n, &t));
    TEST_ASSERT_EQUAL(2, n);
    TEST_ASSERT_TRUE((t & SHELL_PARSE_WORDS_DROPPED) != 0);
    TEST_ASSERT_EQUAL_STRING("a b", args[0]);
    /* command name longer than cmd_max - 1 */
    TEST_ASSERT_EQUAL(1, shell_parse_line_posix("'abcdefghijkl' x", cmd, 8, args, 32, &n, &t));
    TEST_ASSERT_EQUAL_STRING("abcdefg", cmd);
    TEST_ASSERT_TRUE((t & SHELL_PARSE_COMMAND_CUT) != 0);
}

static void test_quote_command_list(void) {
    TEST_ASSERT_EQUAL(1, shell_posix_quoting("awk"));
    TEST_ASSERT_EQUAL(1, shell_posix_quoting("sed"));
    TEST_ASSERT_EQUAL(1, shell_posix_quoting("printf"));
    TEST_ASSERT_EQUAL(0, shell_posix_quoting("aw"));
    TEST_ASSERT_EQUAL(0, shell_posix_quoting("awkx"));
    TEST_ASSERT_EQUAL(0, shell_posix_quoting("echo"));
    TEST_ASSERT_EQUAL(0, shell_posix_quoting("ai"));
    TEST_ASSERT_EQUAL(0, shell_posix_quoting(NULL));
}

/* The historical parser is unchanged: the same line splits its own way. */
static void test_quote_historical_unchanged(void) {
    int n = -1, t = -1;
    TEST_ASSERT_EQUAL(1, shell_parse_line("echo \"a b\" c", cmd, 64, args, 32, &n, &t));
    TEST_ASSERT_EQUAL_STRING("ab", args[0]);
    TEST_ASSERT_EQUAL(1, shell_parse_line_posix("echo \"a b\" c", cmd, 64, args, 32, &n, &t));
    TEST_ASSERT_EQUAL_STRING("a b", args[0]);
}

int main(void) {
    unity_init();
    RUN_TEST(test_quote_matches_sh);
    RUN_TEST(test_quote_empty_and_blank);
    RUN_TEST(test_quote_open_is_reported);
    RUN_TEST(test_quote_bounds);
    RUN_TEST(test_quote_command_list);
    RUN_TEST(test_quote_historical_unchanged);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
