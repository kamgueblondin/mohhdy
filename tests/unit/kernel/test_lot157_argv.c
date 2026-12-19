/* Lot 157: the full argv of a spawned Ring 3 ELF program
 * (kernel/exec_args.c): bounds of the copy, the layout at the top of the
 * user stack as start.s reads it, alignment, and the EBX compatibility
 * pointer. Host only: the block is checked as the child would see it. */
#include <stdio.h>
#include <string.h>
#include "../../../kernel/exec_args.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

#define TOP 0xB0000000u
static exec_args_t g_a;
static uint8_t g_block[EXEC_ARGS_BLOCK];

static uint32_t get32(uint32_t va) {
    const uint8_t *p = g_block + (va - (TOP - EXEC_ARGS_BLOCK));
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static const char *str_at(uint32_t va) {
    if (va < TOP - EXEC_ARGS_BLOCK || va >= TOP) return "";
    return (const char *)g_block + (va - (TOP - EXEC_ARGS_BLOCK));
}
static int in_block(uint32_t va) { return va >= TOP - EXEC_ARGS_BLOCK && va < TOP; }

/* packs argv and checks every pointer as the child reads it */
static int pack_check(char *const *argv, int want_argc) {
    uint32_t av = 0, sp = 0, a1 = 0;
    int rc, k;
    CHECK(exec_args_copy(&g_a, argv) == EXEC_ARGS_OK);
    CHECK(g_a.argc == want_argc);
    rc = exec_args_pack(&g_a, TOP, g_block, (int)sizeof(g_block), &av, &sp, &a1);
    CHECK(rc > 0 && rc <= (int)sizeof(g_block));
    CHECK((av & 3u) == 0);
    CHECK((sp & 15u) == 0);
    CHECK(sp + 16u <= av);                       /* pushes never reach the block */
    CHECK(in_block(av) && in_block(sp));
    for (k = 0; k < want_argc; k++) {
        uint32_t p = get32(av + 4u * (uint32_t)k);
        CHECK(in_block(p) && p > av);
        CHECK(!strcmp(str_at(p), argv[k]));
    }
    CHECK(get32(av + 4u * (uint32_t)want_argc) == 0);   /* argv[argc] == NULL */
    if (want_argc > 1) CHECK(a1 == get32(av + 4u));
    else if (want_argc == 1) CHECK(a1 == get32(av));
    return rc;
}

int main(void) {
    char *one[] = { "argecho", 0 };
    char *three[] = { "argecho", "one", "two words", 0 };
    char *empty[] = { "argecho", "", "x", "", 0 };
    char *many[EXEC_ARGS_MAX + 2];
    static char longarg[EXEC_ARG_LEN + 2], big[8][200];
    char *toolong[] = { "argecho", longarg, 0 };
    char *maxlen[] = { "argecho", longarg, 0 };
    char *bytes[] = { "argecho", big[0], big[1], big[2], big[3], big[4], big[5], 0 };
    uint32_t av, sp, a1;
    int k;

    /* no argv: argc 0, the old start (EBX = 0) */
    CHECK(exec_args_copy(&g_a, 0) == EXEC_ARGS_OK && g_a.argc == 0);
    CHECK(exec_args_pack(&g_a, TOP, g_block, (int)sizeof(g_block), &av, &sp, &a1) > 0);
    CHECK(get32(av) == 0 && a1 == 0);

    pack_check(one, 1);
    pack_check(three, 3);
    pack_check(empty, 4);                        /* empty strings keep their slot */

    /* EXEC_ARGS_MAX strings pass, one more is refused */
    for (k = 0; k < EXEC_ARGS_MAX; k++) many[k] = (char *)"a";
    many[EXEC_ARGS_MAX] = 0;
    pack_check(many, EXEC_ARGS_MAX);
    many[EXEC_ARGS_MAX] = (char *)"b";
    many[EXEC_ARGS_MAX + 1] = 0;
    CHECK(exec_args_copy(&g_a, many) == EXEC_ARGS_TOO_MANY);
    CHECK(g_a.argc == 0 && g_a.used == 0);

    /* one argument of EXEC_ARG_LEN bytes passes, one byte more is refused */
    memset(longarg, 'L', EXEC_ARG_LEN);
    longarg[EXEC_ARG_LEN] = 0;
    pack_check(maxlen, 2);
    longarg[EXEC_ARG_LEN] = 'L';
    longarg[EXEC_ARG_LEN + 1] = 0;
    CHECK(exec_args_copy(&g_a, toolong) == EXEC_ARGS_TOO_LONG);

    /* the total of EXEC_ARGS_BYTES is enforced across arguments */
    for (k = 0; k < 8; k++) { memset(big[k], 'a' + k, 199); big[k][199] = 0; }
    CHECK(exec_args_copy(&g_a, bytes) == EXEC_ARGS_TOO_LONG);
    bytes[5] = 0;
    pack_check(bytes, 5);

    /* a block too small for the layout is refused, nothing half written */
    CHECK(exec_args_copy(&g_a, three) == EXEC_ARGS_OK);
    CHECK(exec_args_pack(&g_a, TOP, g_block, 24, &av, &sp, &a1) == EXEC_ARGS_TOO_LONG);
    CHECK(exec_args_pack(0, TOP, g_block, (int)sizeof(g_block), &av, &sp, &a1) == EXEC_ARGS_BAD);
    CHECK(exec_args_pack(&g_a, 16, g_block, (int)sizeof(g_block), &av, &sp, &a1) == EXEC_ARGS_BAD);
    CHECK(exec_args_copy(0, three) == EXEC_ARGS_BAD);

    /* the strings end exactly at the top of the stack */
    CHECK(exec_args_pack(&g_a, TOP, g_block, (int)sizeof(g_block), &av, &sp, &a1) > 0);
    CHECK(g_block[sizeof(g_block) - 1] == 0);
    CHECK(!strcmp((const char *)g_block + sizeof(g_block) - 10, "two words"));
    CHECK(!strcmp(str_at(a1), "one"));

    /* every argument count from 0 to EXEC_ARGS_MAX with words of rising
     * length: the array, the strings and the stack pointer never overlap
     * and every string reads back whole */
    {
        static char words[EXEC_ARGS_MAX][40];
        char *vec[EXEC_ARGS_MAX + 1];
        int n, j;
        for (n = 0; n <= EXEC_ARGS_MAX; n++) {
            uint32_t av2 = 0, sp2 = 0, a12 = 0;
            int rc;
            for (j = 0; j < n; j++) {
                memset(words[j], 'a' + j, (size_t)(j * 2 + 1));
                words[j][j * 2 + 1] = 0;
                vec[j] = words[j];
            }
            vec[n] = 0;
            CHECK(exec_args_copy(&g_a, n ? vec : 0) == EXEC_ARGS_OK);
            CHECK(g_a.argc == n);
            rc = exec_args_pack(&g_a, TOP, g_block, (int)sizeof(g_block), &av2, &sp2, &a12);
            CHECK(rc > 0);
            CHECK(av2 + 4u * (uint32_t)(n + 1) <= TOP - (uint32_t)g_a.used);   /* array below the strings */
            CHECK(sp2 + 16u <= av2 && (sp2 & 15u) == 0);
            for (j = 0; j < n; j++) CHECK(!strcmp(str_at(get32(av2 + 4u * (uint32_t)j)), words[j]));
            CHECK(get32(av2 + 4u * (uint32_t)n) == 0);
            CHECK(n == 0 ? a12 == 0 : a12 == get32(av2 + (n > 1 ? 4u : 0u)));
        }
    }

    printf("test_lot157_argv: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
