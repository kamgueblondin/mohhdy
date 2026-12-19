/* userspace/shell_diff3.h - Lot 158: POSIX 3-way merge (diff3 -m) and
 * unified-diff histogram summary (diffstat) on the shared shell path.
 * Freestanding C, zero heap, no libc. */
#ifndef SHELL_DIFF3_H
#define SHELL_DIFF3_H

#include <stdint.h>
#include "fsops.h"

#define SHD3_MAX_LINES  256
#define SHD3_LINE_LEN   160
#define SHD3_MAX_FILES  64

typedef void (*shd3_out_fn)(const char *s);

typedef struct {
    int clean_hunks;
    int conflict_hunks;
    int out_lines;
} shd3_result_t;

/* 3-way merge of mine/older/yours texts. Writes merged text to out.
 * Returns 0 if clean merge, 1 if conflicts were emitted, 2 on error. */
int shd3_merge_texts(const char *mine, int mine_len,
                     const char *older, int older_len,
                     const char *yours, int yours_len,
                     const char *lbl_mine, const char *lbl_older, const char *lbl_yours,
                     int show_base,
                     shd3_out_fn out, shd3_result_t *res);

/* Shell CLI: diff3 [-m] [-3] [-E] [-L L1] [-L L2] [-L L3] MINE OLDER YOURS */
int shd3_cli(const fsops_io_t *io, const char *cwd,
             char args[][128], int argc,
             shd3_out_fn out, shd3_out_fn err);

/* Shell CLI: diffstat [-p N] [FILE] (reads unified diff from FILE or stdin) */
int shd3_diffstat_cli(const fsops_io_t *io, const char *cwd,
                      char args[][128], int argc,
                      const char *in, int in_len,
                      shd3_out_fn out, shd3_out_fn err);

#endif /* SHELL_DIFF3_H */
