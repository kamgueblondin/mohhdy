/* shell_awk.h - Lot 155: a bounded integer awk for the shell, same code
 * for the console shell and the desktop terminal.
 *
 *   awk [-F C] 'PROGRAM' FILE
 *
 * PROGRAM: rules "PATTERN { ACTIONS }" with BEGIN, END, /RE/ (the sed
 * regex engine, ERE) or an expression as pattern. Actions: print [list],
 * printf FMT, list (the shell printf), assignments (= += -= *= /= %=,
 * ++ --), if / else, while, for (;;), next, exit, blocks. Expressions:
 * integer and string constants, variables, $N fields (NR NF), string
 * concatenation, + - * / %, comparisons (numeric when both sides look
 * like numbers, else string), ~ !~, && || !, ?:, and the functions
 * length, substr, index, toupper, tolower. Lot 156: associative arrays
 * (a[k], a[i, j] with SUBSEP, (k) in a, for (k in a), delete, split)
 * and user functions (function f(a, b) { return a + b }, recursion,
 * scalar parameters as locals; 16 functions, depth 32).
 *
 * Simulated / missing (honest): numbers are 32-bit integers (no floating
 * point), no array parameters, no getline, no output
 * redirection. Bounds: 64 variables, 256 array elements, SHAWK_STEPS_MAX statements per run,
 * program text 1024 bytes, input FSOPS_FILE_MAX. */
#ifndef SHELL_AWK_H
#define SHELL_AWK_H
#include "fsops.h"

#define SHAWK_VARS_MAX 64
#define SHAWK_ELEMS_MAX 256   /* Lot 156: array elements, all arrays together */
#define SHAWK_KEY_MAX 48      /* bytes of a subscript (SUBSEP joined) */
#define SHAWK_STEPS_MAX 500000
#define SHAWK_OUT_MAX 65536

typedef void (*shawk_out_fn)(const char *s);

int shawk_lookup(const char *name);
int shawk_run(const fsops_io_t *io, const char *cwd, char args[][128], int argc,
              shawk_out_fn out, shawk_out_fn err);

/* Runs PROGRAM over a text buffer; output in out (cap bytes, NUL
 * terminated). Returns the exit code (0 or the value of exit) or -1 with
 * *msg set on a syntax or run-time error. */
int shawk_exec(const char *prog, char fs, const char *in, int n, char *out, int cap, const char **msg);

#endif
