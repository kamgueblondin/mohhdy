/* shell_awk.h - Lot 155: a bounded awk for the shell (integer in Lot 155), same code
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
 * Lot 156 also: sub, gsub, match (RSTART, RLENGTH), sprintf, int,
 * getline [var] [< file], print / printf > file and >> file (4 files of
 * 4096 bytes per run, written at the end of the run).
 *
 * Lot 156 also: numbers are binary64 (shell_awknum.c on the software
 * float of wf_jsnum.c): fractions and exponents, ^ ** ^= **=, CONVFMT
 * and OFMT, printf %f %e %g %d %x %o %c %s with flags, width, precision
 * and *, sin cos atan2 exp log sqrt rand srand.
 *
 * Lot 156: array parameters by reference, local arrays.
 *
 * Simulated / missing (honest): no command pipes
 * (cmd | getline, print | cmd), no close(); a division by zero is an
 * error (mawk too); print of inf / nan is the C text, not mawk's. Bounds: 64 variables, 256 array elements, SHAWK_STEPS_MAX statements per run,
 * program text 1024 bytes, input FSOPS_FILE_MAX. */
#ifndef SHELL_AWK_H
#define SHELL_AWK_H
#include "fsops.h"

#define SHAWK_VARS_MAX 64
#define SHAWK_ELEMS_MAX 256   /* Lot 156: array elements, all arrays together */
#define SHAWK_KEY_MAX 48      /* bytes of a subscript (SUBSEP joined) */
#define SHAWK_STEPS_MAX 500000
#define SHAWK_OUT_MAX 65536
#define SHAWK_FILES_MAX 4     /* Lot 156: output files of print > / >> in one run */
#define SHAWK_FILE_OUT 4096   /* bytes written to one output file in one run */
#define SHAWK_FNAME_MAX 96
#define SHAWK_GETLINE_MAX 8192 /* bytes of the file a getline < file reads */
#define SHAWK_CMD_MAX 120     /* Lot 156: a command is shorter (values stop at 127 bytes, so a cut command is refused, never run) */
#define SHAWK_PIPE_MAX 8192   /* bytes of the captured output of one command */

typedef void (*shawk_out_fn)(const char *s);

int shawk_lookup(const char *name);
int shawk_run(const fsops_io_t *io, const char *cwd, char args[][128], int argc,
              shawk_out_fn out, shawk_out_fn err);

/* Runs PROGRAM over a text buffer; output in out (cap bytes, NUL
 * terminated). Returns the exit code (0 or the value of exit) or -1 with
 * *msg set on a syntax or run-time error. */
int shawk_exec(const char *prog, char fs, const char *in, int n, char *out, int cap, const char **msg);

/* Lot 156: the i-th output file of the last run (print > / >>): its name
 * as written, its bytes, and whether it was opened with >>. 0 when there
 * is no such file. shawk_run writes them through the shell's file
 * operations (resolved against cwd); shawk_exec only keeps them. */
int shawk_out_file(int i, const char **name, const char **data, int *len, int *append);
/* Lot 156: the file operations getline < file reads through (0: none,
 * then getline < file returns -1), and the directory names resolve
 * against. shawk_run sets them for its run. */
void shawk_set_io(const fsops_io_t *io, const char *cwd);

/* Lot 156: runs one shell command line, its printed output into out
 * (cap bytes, NUL terminated, cut at cap - 1); returns its exit status.
 * cmd | getline and system() use it; 0 (the default) makes them errors. */
typedef int (*shawk_cmd_fn)(const char *cmd, char *out, int cap);
void shawk_set_cmd(shawk_cmd_fn fn);
/* Lot 156: runs cmd with in (n bytes) as its standard input, output into
 * out as above; print | cmd uses it (0: print | cmd is an error) */
typedef int (*shawk_pipe_fn)(const char *cmd, const char *in, int n, char *out, int cap);
void shawk_set_pipe(shawk_pipe_fn fn);

#endif
