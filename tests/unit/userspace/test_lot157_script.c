/* test_lot157_script.c - Lot 157: command lists, parameter expansion and
 * assignments (userspace/shell_script.c). The expected words follow dash
 * 0.5 (sh -c 'set -u'-free runs of the same lines, printed with printf
 * '[%s]'); the expansion keeps quotes for the shell parser, so the checks
 * compare the line handed to it. */
#include <stdio.h>
#include <string.h>
#include "shell_script.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static char vn[16][SHS_NAME_MAX], vv[16][SHS_VALUE_MAX];
static int nv;
static const char *get(void *ctx, const char *name) {
    int k;
    (void)ctx;
    for (k = 0; k < nv; k++) if (!strcmp(vn[k], name)) return vv[k];
    return 0;
}
static int set(void *ctx, const char *name, const char *value) {
    int k;
    (void)ctx;
    for (k = 0; k < nv; k++) if (!strcmp(vn[k], name)) { strcpy(vv[k], value); return 0; }
    if (nv >= 16) return -1;
    strcpy(vn[nv], name);
    strcpy(vv[nv], value);
    nv++;
    return 0;
}
static shs_env_t env = { get, set, 0, 0, 42, 0 };
static char out[SHS_LINE_MAX], err[128];
static int ex(const char *line) { return shs_expand(line, out, (int)sizeof(out), &env, err, (int)sizeof(err)); }
static int exq(const char *line, const char *want) {
    int rc = ex(line);
    if (rc != 0 || strcmp(out, want) != 0) { printf("  got [%s] rc %d err [%s] for [%s]\n", out, rc, err, line); return 0; }
    return 1;
}

static void t_lists(void) {
    char items[SHS_ITEMS_MAX][SHS_LINE_MAX];
    int ops[SHS_ITEMS_MAX], n = 0;
    CHECK(shs_has_list("a ; b") == 1);
    CHECK(shs_has_list("a && b") == 1);
    CHECK(shs_has_list("a || b") == 1);
    CHECK(shs_has_list("a | b") == 0);
    CHECK(shs_has_list("echo 'a;b' \"c&&d\" e\\;f") == 0);
    CHECK(shs_has_list("awk '{ print; }' f") == 0);
    CHECK(shs_has_list("a & b") == 0);
    CHECK(shs_split_list("echo a ; echo b && false || echo c", items, ops, SHS_ITEMS_MAX, &n) == 0);
    CHECK(n == 4);
    CHECK(!strcmp(items[0], "echo a") && ops[0] == SHS_OP_SEQ);
    CHECK(!strcmp(items[1], "echo b") && ops[1] == SHS_OP_AND);
    CHECK(!strcmp(items[2], "false") && ops[2] == SHS_OP_OR);
    CHECK(!strcmp(items[3], "echo c") && ops[3] == SHS_OP_END);
    CHECK(shs_split_list("a|b && c | d", items, ops, SHS_ITEMS_MAX, &n) == 0);
    CHECK(n == 2 && !strcmp(items[0], "a|b") && !strcmp(items[1], "c | d"));
    CHECK(shs_split_list("a;b;", items, ops, SHS_ITEMS_MAX, &n) == 0);
    CHECK(n == 2 && ops[1] == SHS_OP_END);
    CHECK(shs_split_list("a ;  ", items, ops, SHS_ITEMS_MAX, &n) == 0 && n == 1 && ops[0] == SHS_OP_END);
    CHECK(shs_split_list("a &&", items, ops, SHS_ITEMS_MAX, &n) == SHS_E_EMPTY);
    CHECK(shs_split_list("a ||  ", items, ops, SHS_ITEMS_MAX, &n) == SHS_E_EMPTY);
    CHECK(shs_split_list("; a", items, ops, SHS_ITEMS_MAX, &n) == SHS_E_EMPTY);
    CHECK(shs_split_list("a ;; b", items, ops, SHS_ITEMS_MAX, &n) == SHS_E_EMPTY);
    CHECK(shs_split_list(";", items, ops, SHS_ITEMS_MAX, &n) == SHS_E_EMPTY);
    CHECK(shs_split_list("a && 'b", items, ops, SHS_ITEMS_MAX, &n) == SHS_E_QUOTE);
    CHECK(shs_split_list("1;2;3", items, ops, 2, &n) == SHS_E_MANY);
    CHECK(shs_split_list("x 'a ; b' ; \"c || d\"", items, ops, SHS_ITEMS_MAX, &n) == 0);
    CHECK(n == 2 && !strcmp(items[0], "x 'a ; b'") && !strcmp(items[1], "\"c || d\""));
    CHECK(shs_split_list("a\\;b ; c", items, ops, SHS_ITEMS_MAX, &n) == 0 && n == 2 && !strcmp(items[0], "a\\;b"));
    {
        static char big[700];
        memset(big, 'x', 600);
        strcpy(big + 600, " ; y");
        CHECK(shs_split_list(big, items, ops, SHS_ITEMS_MAX, &n) == SHS_E_LONG);
    }
    /* sh: a && b || c */
    CHECK(shs_should_run(SHS_OP_SEQ, 1) == 1);
    CHECK(shs_should_run(SHS_OP_AND, 0) == 1);
    CHECK(shs_should_run(SHS_OP_AND, 1) == 0);
    CHECK(shs_should_run(SHS_OP_OR, 0) == 0);
    CHECK(shs_should_run(SHS_OP_OR, 2) == 1);
    CHECK(shs_should_run(SHS_OP_END, 5) == 1);
    CHECK(strcmp(shs_strerror(SHS_E_MANY), "liste trop longue (16 commandes au plus)") == 0);
    CHECK(strcmp(shs_strerror(99), "erreur de liste") == 0);
}

static void t_expand_basic(void) {
    nv = 0;
    set(0, "A", "one");
    set(0, "B", "two words");
    set(0, "E", "");
    set(0, "Q", "it's");
    env.last_rc = 3;
    CHECK(shs_has_expansion("echo $A") == 1);
    CHECK(shs_has_expansion("echo '$A'") == 0);
    CHECK(shs_has_expansion("echo \\$A") == 0);
    CHECK(shs_has_expansion("echo \"$A\"") == 1);
    CHECK(shs_has_expansion("price 5$") == 0);
    CHECK(shs_has_expansion("awk '{ print $1 }'") == 0);
    CHECK(shs_has_expansion("echo $1") == 0);
    CHECK(shs_has_expansion("echo $?") == 1);
    CHECK(shs_has_expansion("echo ${A}") == 1);
    CHECK(exq("echo $A", "echo one"));
    CHECK(exq("echo $A$A-x", "echo oneone-x"));
    CHECK(exq("echo ${A}x", "echo onex"));
    CHECK(exq("echo $Ax", "echo "));                 /* Ax is unset */
    CHECK(exq("echo $B", "echo 'two words'"));       /* kept one word for the parser */
    CHECK(exq("echo \"$B\"", "echo \"two words\""));
    CHECK(exq("echo '$A'", "echo '$A'"));
    CHECK(exq("echo \\$A", "echo \\$A"));
    CHECK(exq("echo $Q", "echo 'it'\\''s'"));
    CHECK(exq("echo \"$Q\"", "echo \"it's\""));
    CHECK(exq("echo $? $$ $#", "echo 3 42 0"));
    CHECK(exq("echo ${?}", "echo 3"));
    CHECK(exq("echo a$ b", "echo a$ b"));
    CHECK(exq("echo $1 $9", "echo $1 $9"));          /* positional words left to the command */
    CHECK(exq("echo \"a\\\"$A\"", "echo \"a\\\"one\""));
    env.last_rc = -2;
    CHECK(exq("echo $?", "echo -2"));
    env.last_rc = 0;
}

static void t_expand_ops(void) {
    nv = 0;
    set(0, "A", "one");
    set(0, "E", "");
    CHECK(exq("echo ${A:-d}", "echo one"));
    CHECK(exq("echo ${U:-d}", "echo d"));
    CHECK(exq("echo ${E:-d}", "echo d"));
    CHECK(exq("echo ${E-d}", "echo "));             /* set but empty: no colon keeps it */
    CHECK(exq("echo ${U-d}", "echo d"));
    CHECK(exq("echo ${U:-two words}", "echo 'two words'"));
    CHECK(exq("echo ${U:-$A}", "echo one"));
    CHECK(exq("echo ${U:-'$A'}", "echo '$A'"));
    CHECK(exq("echo ${A:+alt}", "echo alt"));
    CHECK(exq("echo ${U:+alt}", "echo "));
    CHECK(exq("echo ${E:+alt}", "echo "));
    CHECK(exq("echo ${E+alt}", "echo alt"));
    CHECK(exq("echo ${N:=new} $N", "echo new new"));
    CHECK(get(0, "N") && !strcmp(get(0, "N"), "new"));
    CHECK(exq("echo ${N:=other}", "echo new"));
    CHECK(exq("echo ${#A} ${#U} ${#E}", "echo 3 0 0"));
    CHECK(exq("echo ${A:?boom}", "echo one"));
    CHECK(ex("echo ${U:?boom}") == SHS_E_UNSET && !strcmp(err, "U: boom"));
    CHECK(ex("echo ${U:?}") == SHS_E_UNSET && !strcmp(err, "U: parametre non defini"));
    CHECK(ex("echo ${E?x}") == 0);                 /* set: no error without colon */
    CHECK(ex("echo ${A") == SHS_E_BAD);
    CHECK(ex("echo ${A:-x") == SHS_E_BAD);
    CHECK(ex("echo ${1}") == SHS_E_BAD);
    CHECK(ex("echo ${A%x}") == SHS_E_BAD);
    CHECK(ex("echo ${}") == SHS_E_BAD);
    CHECK(ex("echo \"$A") == SHS_E_QUOTE);
    CHECK(exq("echo \"${U:-a b}\"", "echo \"a b\""));
}

static void t_expand_bound(void) {
    static char big[SHS_VALUE_MAX];
    char small[16];
    int k;
    nv = 0;
    for (k = 0; k < SHS_VALUE_MAX - 1; k++) big[k] = 'v';
    big[SHS_VALUE_MAX - 1] = 0;
    set(0, "V", big);
    CHECK(shs_expand("$V$V$V$V$V", out, (int)sizeof(out), &env, err, (int)sizeof(err)) == SHS_E_LONG);
    CHECK(strstr(err, "trop longue") != 0);
    CHECK(shs_expand("echo $V", small, (int)sizeof(small), &env, err, (int)sizeof(err)) == SHS_E_LONG);
    CHECK(strlen(small) == 15);
}

static void t_assign(void) {
    char names[8][SHS_NAME_MAX], values[8][SHS_VALUE_MAX];
    int n = 0;
    CHECK(shs_assignments("A=1", names, values, 8, &n) == 1 && n == 1);
    CHECK(!strcmp(names[0], "A") && !strcmp(values[0], "1"));
    CHECK(shs_assignments("  X_1=a  Y='b c' Z=\"d'e\" W=f\\ g E=", names, values, 8, &n) == 1 && n == 5);
    CHECK(!strcmp(names[1], "Y") && !strcmp(values[1], "b c"));
    CHECK(!strcmp(values[2], "d'e"));
    CHECK(!strcmp(values[3], "f g"));
    CHECK(!strcmp(names[4], "E") && !strcmp(values[4], ""));
    CHECK(shs_assignments("A=1 echo", names, values, 8, &n) == 0);
    CHECK(shs_assignments("echo A=1", names, values, 8, &n) == 0);
    CHECK(shs_assignments("1A=2", names, values, 8, &n) == 0);
    CHECK(shs_assignments("A-B=2", names, values, 8, &n) == 0);
    CHECK(shs_assignments("A='open", names, values, 8, &n) == 0);
    CHECK(shs_assignments("A=b|c", names, values, 8, &n) == 0);
    CHECK(shs_assignments("A='b|c'", names, values, 8, &n) == 1 && !strcmp(values[0], "b|c"));
    CHECK(shs_assignments("A=1 B=2 C=3", names, values, 2, &n) == 0);
    CHECK(shs_assignments("", names, values, 8, &n) == 0 && n == 0);
    CHECK(shs_assignments("A==x", names, values, 8, &n) == 1 && !strcmp(values[0], "=x"));
    CHECK(shs_valid_name("_a9") == 1);
    CHECK(shs_valid_name("9a") == 0);
    CHECK(shs_valid_name("a.b") == 0);
    CHECK(shs_valid_name("") == 0);
    CHECK(shs_valid_name("abcdefghijabcdefghijabcdefghijab") == 0);   /* 32: too long */
}

int main(void) {
    t_lists();
    t_expand_basic();
    t_expand_ops();
    t_expand_bound();
    t_assign();
    printf("test_lot157_script: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
