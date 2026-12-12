/* shell_sed.h - Lot 155: a bounded stream editor for the shell, same code
 * for the console shell and the desktop terminal.
 *
 *   sed [-n] [-i] [-E] [-e SCRIPT]... [SCRIPT] FILE
 *
 * Script: commands separated by ';' or newlines, each with an optional
 * address (N, $, /RE/) or range (A,B) and an optional '!'.
 *   s/RE/REPL/[g][p][N][I]   substitute; & and \1..\9 in REPL
 *   d  p  q  =               delete, print, quit, line number
 *   y/SRC/DST/               transliterate
 *   a TEXT  i TEXT  c TEXT   append, insert, change
 * RE is a POSIX basic regular expression (-E: extended): . * [set] [^set]
 * ^ $ \( \) \{m,n\} and \+ \? (ERE: ( ) { } + ? |). Matching is bounded
 * by SHSED_STEPS_MAX steps per line; a line that needs more is an error,
 * never a silent wrong answer.
 *
 * Bounds: input FSOPS_FILE_MAX (64 KiB), output SHSED_OUT_MAX, 32
 * commands, 9 groups. -i writes the result back to FILE. */
#ifndef SHELL_SED_H
#define SHELL_SED_H
#include "fsops.h"

#define SHSED_CMDS_MAX 32
#define SHSED_STEPS_MAX 200000
#define SHSED_OUT_MAX 65536
#define SHSED_GROUPS 10

typedef void (*shsed_out_fn)(const char *s);

int shsed_lookup(const char *name);
int shsed_run(const fsops_io_t *io, const char *cwd, char args[][128], int argc,
              shsed_out_fn out, shsed_out_fn err);

/* Regular expression API (also used by the tests). */
typedef struct {
    int so[SHSED_GROUPS];
    int eo[SHSED_GROUPS];
} shsed_match_t;

/* Finds the POSIX leftmost-longest match (backtracking search of all
 * matches at the leftmost start, bounded by SHSED_STEPS_MAX) of
 * re in s[0..n) starting at or after from. flags: 1 = extended, 2 = ignore
 * case. Returns 1 found, 0 none, -1 bad pattern, -2 step bound reached. */
int shsed_regex(const char *re, const char *s, int n, int from, int bol, int flags, shsed_match_t *m);

/* Runs a script over a text buffer; the result goes to out (NUL
 * terminated, at most cap bytes). Returns 0, or -1 with *msg set. */
int shsed_exec(const char *script, int quiet, int flags, const char *in, int n, char *out, int cap,
               const char **msg);

#endif
