/* exec_args.c - Lot 157: the full argv of a spawned program (see exec_args.h). */
#include "exec_args.h"

int exec_args_copy(exec_args_t *a, char *const *argv) {
    int k, n;
    if (!a) return EXEC_ARGS_BAD;
    a->argc = 0;
    a->used = 0;
    if (!argv) return EXEC_ARGS_OK;
    for (k = 0; argv[k]; k++) {
        const char *s = argv[k];
        if (k >= EXEC_ARGS_MAX) { a->argc = 0; a->used = 0; return EXEC_ARGS_TOO_MANY; }
        for (n = 0; s[n]; n++) {
            if (n >= EXEC_ARG_LEN || a->used + n + 1 >= EXEC_ARGS_BYTES) {
                a->argc = 0;
                a->used = 0;
                return EXEC_ARGS_TOO_LONG;
            }
        }
        a->off[k] = a->used;
        for (n = 0; s[n]; n++) a->str[a->used + n] = s[n];
        a->str[a->used + n] = 0;
        a->used += n + 1;
        a->argc = k + 1;
    }
    return EXEC_ARGS_OK;
}

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

int exec_args_pack(const exec_args_t *a, uint32_t top, uint8_t *block, int cap,
                   uint32_t *argv_va, uint32_t *sp, uint32_t *arg1_va) {
    uint32_t base, strs, arr, k;
    int need, i;
    if (!a || !block || cap <= 0 || a->argc < 0 || a->argc > EXEC_ARGS_MAX || a->used < 0 ||
        a->used > EXEC_ARGS_BYTES || top < (uint32_t)cap)
        return EXEC_ARGS_BAD;
    base = top - (uint32_t)cap;                 /* user address of block[0] */
    strs = top - (uint32_t)a->used;             /* the strings end at top */
    arr = (strs & ~3u) - 4u * (uint32_t)(a->argc + 1);
    need = (int)(top - (arr & ~15u));
    if (need + 16 > cap) return EXEC_ARGS_TOO_LONG;
    for (i = 0; i < cap; i++) block[i] = 0;
    for (i = 0; i < a->used; i++) block[strs - base + (uint32_t)i] = (uint8_t)a->str[i];
    for (k = 0; k < (uint32_t)a->argc; k++) put32(block + (arr - base) + 4u * k, strs + (uint32_t)a->off[k]);
    put32(block + (arr - base) + 4u * (uint32_t)a->argc, 0);
    if (argv_va) *argv_va = arr;
    if (sp) *sp = (arr & ~15u) - 16u;
    if (arg1_va) *arg1_va = a->argc > 1 ? strs + (uint32_t)a->off[1] : a->argc == 1 ? strs + (uint32_t)a->off[0] : 0;
    return need + 16;
}
