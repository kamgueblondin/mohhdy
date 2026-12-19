/* Lot 157: the shell's question test for AI mode (a URL with a query
 * typed at the prompt went to the assistant: measured live on
 * 2026-12-12, "web-open https://en.wikipedia.org/w/index.php?title=..."
 * ran ai_assistant) and the argv the spawn builtin hands the kernel
 * (shell_util.c, host only). */
#include <stdio.h>
#include <string.h>
#include "shell_util.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static char g_args[40][SHELL_ARG_MAX_LEN];
static char *g_out[40];

static void set_args(int n, const char *const *w) {
    int k;
    memset(g_args, 0, sizeof(g_args));
    for (k = 0; k < n; k++) snprintf(g_args[k], SHELL_ARG_MAX_LEN, "%s", w[k]);
}

int main(void) {
    /* questions */
    CHECK(shell_is_question("quelle heure est-il ?", 0));
    CHECK(shell_is_question("what is the time", 0));
    CHECK(shell_is_question("how do I list files", 0));
    CHECK(shell_is_question("why", 0));
    CHECK(shell_is_question("pourquoi le ciel est bleu", 0));
    CHECK(shell_is_question("comment lister les fichiers", 0));
    CHECK(shell_is_question("qu'est-ce qu'un noyau", 0));
    CHECK(shell_is_question("explain paging", 0));
    CHECK(shell_is_question("c'est quoi un ELF?", 0));
    CHECK(shell_is_question("vraiment?!", 0));
    CHECK(shell_is_question("  is it on?", 0));
    CHECK(shell_is_question("(really?)", 0));

    /* a known command first is never a question */
    CHECK(!shell_is_question("web-open https://en.wikipedia.org/w/index.php?title=Special:Search", 1));
    CHECK(!shell_is_question("fetch http://10.0.2.2:8080/lot157/results?q=a", 1));
    CHECK(!shell_is_question("echo why?", 1));
    CHECK(!shell_is_question("grep what file", 1));

    /* a '?' inside a word or a URL is not a question mark */
    CHECK(!shell_is_question("https://lite.duckduckgo.com/lite/?q=mohhdy", 0));
    CHECK(!shell_is_question("open http://h/p?a=1&b=2 now", 0));
    CHECK(!shell_is_question("ls a?b", 0));
    CHECK(!shell_is_question("frobnicate x", 0));
    CHECK(!shell_is_question("", 0));
    CHECK(!shell_is_question(0, 0));
    CHECK(!shell_is_question("   ", 0));

    /* opening words count as whole words only */
    CHECK(!shell_is_question("however this works", 0));
    CHECK(!shell_is_question("whatever", 0));
    CHECK(!shell_is_question("whyte", 0));
    CHECK(!shell_is_question("commentaire", 0));
    CHECK(shell_is_question("how, exactly", 0));
    CHECK(shell_is_question("what?", 0));

    /* a URL word with a query next to a real question still asks */
    CHECK(shell_is_question("what is https://x/y?z=1", 0));
    CHECK(shell_is_question("is https://x/y?z=1 safe?", 0));

    /* spawn argv */
    {
        static const char *w3[] = { "one", "two words", "three" };
        set_args(3, w3);
        CHECK(shell_spawn_argv("argecho", g_args, 3, g_out, 40) == 4);
        CHECK(!strcmp(g_out[0], "argecho"));
        CHECK(!strcmp(g_out[1], "one"));
        CHECK(!strcmp(g_out[2], "two words"));
        CHECK(!strcmp(g_out[3], "three"));
        CHECK(g_out[4] == 0);
        CHECK(g_out[1] == g_args[0]);           /* no copy: the shell words */
    }
    CHECK(shell_spawn_argv("argecho", g_args, 0, g_out, 40) == 1);
    CHECK(!strcmp(g_out[0], "argecho") && g_out[1] == 0);
    CHECK(shell_spawn_argv("argecho", 0, 0, g_out, 40) == 1);
    {
        /* 15 arguments + the program = 16 strings pass, 16 + 1 do not */
        int k;
        for (k = 0; k < 16; k++) snprintf(g_args[k], SHELL_ARG_MAX_LEN, "a%d", k);
        CHECK(shell_spawn_argv("p", g_args, 15, g_out, 40) == 16);
        CHECK(g_out[16] == 0);
        CHECK(shell_spawn_argv("p", g_args, 16, g_out, 40) == -1);
        /* the array the caller gives bounds it too */
        CHECK(shell_spawn_argv("p", g_args, 5, g_out, 6) == -1);
        CHECK(shell_spawn_argv("p", g_args, 4, g_out, 6) == 5);
    }
    {
        /* 1024 bytes in all: 9 words of 127 bytes do not fit, 7 do */
        int k;
        for (k = 0; k < 9; k++) { memset(g_args[k], 'x', SHELL_ARG_MAX_LEN - 1); g_args[k][SHELL_ARG_MAX_LEN - 1] = 0; }
        CHECK(shell_spawn_argv("p", g_args, 9, g_out, 40) == -1);
        CHECK(shell_spawn_argv("p", g_args, 7, g_out, 40) == 8);
        /* a word without its NUL is refused */
        memset(g_args[0], 'y', SHELL_ARG_MAX_LEN);
        CHECK(shell_spawn_argv("p", g_args, 1, g_out, 40) == -1);
    }
    CHECK(shell_spawn_argv(0, g_args, 0, g_out, 40) == -1);
    CHECK(shell_spawn_argv("p", g_args, -1, g_out, 40) == -1);
    CHECK(shell_spawn_argv("p", g_args, 0, 0, 40) == -1);
    CHECK(shell_spawn_argv("p", g_args, 0, g_out, 1) == -1);

    printf("test_lot157_shellq: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
