/* Lot 156: bc, a bounded arbitrary-precision decimal calculator (the
 * POSIX bc number rules: scale, truncation, the result scales of * / %
 * ^ and sqrt). Numbers hold up to SHBC_DIGITS decimal digits. Variables
 * are one lowercase letter; statements are expressions (printed),
 * assignments (var = e, var += e ..., scale = e) and comments. */
#ifndef SHELL_BC_H
#define SHELL_BC_H
#include "fsops.h"

#define SHBC_DIGITS 200     /* digits of one number, integer and fraction */
#define SHBC_SCALE_MAX 100  /* largest scale */
#define SHBC_OUT_MAX 8192
#define SHBC_STEPS_MAX 20000

typedef void (*shbc_out_fn)(const char *s);

/* runs a bc program; output in out (cap bytes, NUL terminated). 0, or -1
 * with *msg set (the output so far is kept) */
int shbc_exec(const char *prog, char *out, int cap, const char **msg);
/* bc FILE: the program in the file (or /dev/stdin in a pipeline) */
int shbc_run(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shbc_out_fn out, shbc_out_fn err);

#endif
