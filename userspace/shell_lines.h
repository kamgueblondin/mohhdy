/* Lot 157: POSIX grep, head, tail, sort and wc on the one shell code
 * path, over the injected VFS (fsops_io_t), 64 KiB and 4096 lines per
 * input (the historical commands kept 32 lines of 127 bytes). Every tool
 * reads its FILEs, or /dev/stdin (the pipeline stage before it) when none
 * is named or for "-".
 *
 *   grep [-E|-F|-G] [-i] [-v] [-n] [-c] [-o] [-l] [-q] [-w] [-x] [-h|-H]
 *        [-e PATTERN] PATTERN [FILE...]   (regex engine of shell_sed.c)
 *   head [-n [-]N] [-c N] [-N] [-q|-v] [FILE...]
 *   tail [-n [+]N] [-c [+]N] [-N] [+N] [-q|-v] [FILE...]
 *   sort [-r] [-n] [-u] [-f] [-b] [-t C] [-k F[,G]] [FILE...]
 *   wc [-l] [-w] [-c] [-m] [FILE...]
 * Exit status as POSIX: grep 0 match, 1 none, 2 error. */
#ifndef SHELL_LINES_H
#define SHELL_LINES_H
#include "fsops.h"

#define SHLN_GREP 0
#define SHLN_HEAD 1
#define SHLN_TAIL 2
#define SHLN_SORT 3
#define SHLN_WC 4
#define SHLN_COUNT 5
#define SHLN_LINES_MAX 4096
#define SHLN_FILES_MAX 8

typedef void (*shln_out_fn)(const char *s);

int shln_lookup(const char *name);
int shln_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             shln_out_fn out, shln_out_fn err);
/* 1 when the words are the historical form of the command (grep PAT
 * FILE, sort FILE, head/tail [-n N|-N] FILE, wc FILE): the shell then
 * adds its historical status line ("grep hits N" ...) at the prompt */
int shln_historical(int prog, char args[][128], int argc);
/* sort key compare of two lines (pure, unit tested); opts as parsed */
typedef struct {
    int reverse, numeric, unique, fold, blanks;
    int sep;            /* -t char, -1 blanks */
    int key1, key2;     /* -k fields, 0 whole line, key2 0 = to the end */
} shln_sort_t;
int shln_sort_cmp(const shln_sort_t *o, const char *a, int al, const char *b, int bl);
#endif
