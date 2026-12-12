/* exec_args.h - Lot 157: the full argv of a spawned Ring 3 ELF program.
 *
 * SYS_EXEC and SYS_SPAWN used to pass one string (argv[1], else argv[0])
 * in EBX, and start.s built argc = 2, argv = { 0, EBX }. A program now
 * gets every argument: the kernel copies the NULL-terminated argv of the
 * caller (bounded: EXEC_ARGS_MAX strings, EXEC_ARG_LEN bytes each,
 * EXEC_ARGS_BYTES in all), packs the strings and the pointer array at
 * the top of the child's user stack and starts it with
 *   ECX = argc, EDX = argv (user address), ESI = EXEC_ARGS_MAGIC,
 *   EBX = argv[1] (else argv[0]) as before, ESP below the block.
 * start.s calls main(argc, argv) with them when ESI holds the magic, and
 * keeps the old two-slot argv otherwise (the boot shell, workers).
 *
 * exec_args_pack is pure (no paging, no task): host unit tests run it. */
#ifndef EXEC_ARGS_H
#define EXEC_ARGS_H

#include <stdint.h>

#define EXEC_ARGS_MAX 16
#define EXEC_ARG_LEN 255
#define EXEC_ARGS_BYTES 1024
#define EXEC_ARGS_BLOCK 1536            /* strings + pointers + alignment */
#define EXEC_ARGS_MAGIC 0x41524756u     /* "ARGV" */

#define EXEC_ARGS_OK 0
#define EXEC_ARGS_TOO_MANY (-1)
#define EXEC_ARGS_TOO_LONG (-2)
#define EXEC_ARGS_BAD (-3)

typedef struct {
    int argc;
    char str[EXEC_ARGS_BYTES];          /* the strings, each NUL-terminated */
    int off[EXEC_ARGS_MAX];             /* start of argument k in str */
    int used;                           /* bytes of str used */
} exec_args_t;

/* Copies the NULL-terminated array argv (at most EXEC_ARGS_MAX strings,
 * each at most EXEC_ARG_LEN bytes, EXEC_ARGS_BYTES with their NULs) into
 * a. argv == 0 gives argc 0. Returns EXEC_ARGS_OK or a negative code
 * (a is then empty). */
int exec_args_copy(exec_args_t *a, char *const *argv);

/* Lays out a for a stack whose top (exclusive) is top: the strings end
 * at top, the pointer array (argc + 1 entries, the last 0) sits below
 * them on a 4-byte boundary. block receives the bytes of
 * [top - cap, top) (block[cap - 1] is the byte at top - 1). On success
 * *argv_va is the user address of the array, *sp a 16-byte aligned
 * stack pointer below it, *arg1_va the address of argv[1] (else argv[0],
 * else 0) and the result is the bytes used; EXEC_ARGS_TOO_LONG when cap
 * is too small. */
int exec_args_pack(const exec_args_t *a, uint32_t top, uint8_t *block, int cap,
                   uint32_t *argv_va, uint32_t *sp, uint32_t *arg1_va);

#endif
