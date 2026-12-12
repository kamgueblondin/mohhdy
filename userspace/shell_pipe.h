/* Lot 156: shell pipelines (cmd1 | cmd2 | ...). The line is cut at the
 * unquoted | signs; each stage runs on the one shell code path (console
 * and GUI terminal) with its printed output captured in a bounded buffer
 * that the next stage reads as /dev/stdin: the stage gets " /dev/stdin"
 * appended when it names no input file of its own (shpipe_wants_input).
 * tee copies its standard input to files. Freestanding C, no heap. */
#ifndef SHELL_PIPE_H
#define SHELL_PIPE_H
#include "fsops.h"

#define SHPIPE_STAGES_MAX 8
#define SHPIPE_LINE_MAX 512        /* bytes of one stage, NUL included */
#define SHPIPE_BUF_MAX 16384       /* captured output of one stage */
#define SHPIPE_TEE_FILES 4
#define SHPIPE_STDIN "/dev/stdin"

#define SHPIPE_E_EMPTY (-1)        /* a stage with no command: "a |", "| b", "a | | b" */
#define SHPIPE_E_MANY (-2)         /* more than SHPIPE_STAGES_MAX stages */
#define SHPIPE_E_LONG (-3)         /* a stage longer than SHPIPE_LINE_MAX - 1 */
#define SHPIPE_E_QUOTE (-4)        /* a quote left open */
#define SHPIPE_E_OR (-5)           /* an unquoted ||: not a pipeline */

typedef void (*shpipe_out_fn)(const char *s);

/* 1 when the line holds an unquoted single |, 0 otherwise (|| included) */
int shpipe_has_pipe(const char *line);
/* cuts the line into stages (blanks around each stage trimmed); 0 and *n,
 * or a SHPIPE_E_ code */
int shpipe_split(const char *line, char stages[][SHPIPE_LINE_MAX], int max, int *n);
const char *shpipe_strerror(int e);
/* the first word of a stage, quotes applied, into out (max bytes) */
void shpipe_first_word(const char *stage, char *out, int max);
/* 1 when the stage is a filter that names no input file yet, so the
 * pipeline appends /dev/stdin; 0 for other commands and for a stage that
 * already names its file */
int shpipe_wants_input(const char *stage);

/* tee [-a] FILE...: in (n bytes) to every file (with -a appended), then
 * to out. 0, or 1 with a message through err. */
int shpipe_tee(const fsops_io_t *io, const char *cwd, char args[][128], int argc,
               const char *in, int n, shpipe_out_fn out, shpipe_out_fn err);

#endif
