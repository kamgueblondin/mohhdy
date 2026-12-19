/* Lot 157: xargs on the one shell code path. The items come from the
 * standard input (the previous pipeline stage); each built command line
 * goes back through the shell runner (handle_line), so built-ins and
 * initrd programs work the same in the console and the GUI terminal.
 * POSIX and GNU options: -n N, -L N, -I STR, -d C, -0, -t, -r, -s N, -x.
 * Freestanding C, no heap: one line of SHX_LINE_MAX bytes. */
#ifndef SHELL_XARGS_H
#define SHELL_XARGS_H

#define SHX_LINE_MAX 512
#define SHX_ITEM_MAX 256
#define SHX_RUNS_MAX 512          /* commands per call (bounded work) */

typedef struct {
    int max_args;      /* -n, 0 none */
    int max_lines;     /* -L, 0 none */
    const char *repl;  /* -I, 0 none */
    int delim;         /* -d char, -1 none (blanks and quotes) */
    int trace;         /* -t */
    int no_empty;      /* -r */
    int size;          /* -s, line bound (<= SHX_LINE_MAX) */
    int exact;         /* -x: stop when a line does not fit */
} shx_opts_t;

typedef void (*shx_out_fn)(const char *s);
/* runs one command line, returns its exit status */
typedef int (*shx_run_fn)(const char *line, void *ctx);

/* parses the options in args[0..argc); *cmd_at is the index of the
 * command (argc when none: echo). 0, or 1 with a message in err. */
int shx_parse(char args[][128], int argc, shx_opts_t *o, int *cmd_at, char *err, int errmax);
/* splits in (n bytes) into items as xargs does; calls item(s, len, eol,
 * ctx) for each (eol: the item ended a line). 0, or 1 on an open quote
 * or an item over SHX_ITEM_MAX (message in err). */
typedef int (*shx_item_fn)(const char *s, int len, int eol, void *ctx);
int shx_split(const shx_opts_t *o, const char *in, int n, shx_item_fn item, void *ctx, char *err, int errmax);
/* appends s to line (quoted for the shell when it needs it); 0, or -1
 * when the line would pass max bytes */
int shx_append_word(char *line, int max, const char *s, int len);
/* the whole xargs: 0, 123 when a command failed, 124 never, 1 on error */
int shx_run(const shx_opts_t *o, char args[][128], int argc, int cmd_at, const char *in, int n,
            shx_run_fn run, void *ctx, shx_out_fn out, shx_out_fn err);
#endif
