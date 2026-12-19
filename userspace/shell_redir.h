/* userspace/shell_redir.h - Lot 158: POSIX shell I/O redirections
 * (>, >>, <, <<<, 2>, 2>>, 2>&1, &>) on the shared shell path.
 * Freestanding C, no heap, no libc. */
#ifndef SHELL_REDIR_H
#define SHELL_REDIR_H

#include "fsops.h"

#define SHREDIR_MAX       8
#define SHREDIR_PATH_MAX  160
#define SHREDIR_CMD_MAX   512
#define SHREDIR_IN_MAX    16384

typedef enum {
    SHREDIR_NONE = 0,
    SHREDIR_OUT_TRUNC,   /* > file  or 1> file */
    SHREDIR_OUT_APPEND,  /* >> file or 1>> file */
    SHREDIR_IN_FILE,     /* < file  or 0< file */
    SHREDIR_HERESTRING,  /* <<< word */
    SHREDIR_ERR_TRUNC,   /* 2> file */
    SHREDIR_ERR_APPEND,  /* 2>> file */
    SHREDIR_ERR_TO_OUT,  /* 2>&1 */
    SHREDIR_BOTH_TRUNC,  /* &> file */
    SHREDIR_BOTH_APPEND  /* &>> file */
} shredir_kind_t;

typedef struct {
    shredir_kind_t kind;
    char           target[SHREDIR_PATH_MAX];
} shredir_item_t;

typedef struct {
    char           cmd[SHREDIR_CMD_MAX];
    shredir_item_t items[SHREDIR_MAX];
    int            count;
    int            has_stdout;
    int            has_stderr;
    int            has_stdin;
    int            merge_err;
} shredir_spec_t;

#define SHREDIR_OK         0
#define SHREDIR_E_SYNTAX (-1)
#define SHREDIR_E_MANY   (-2)
#define SHREDIR_E_LONG   (-3)
#define SHREDIR_E_QUOTE  (-4)
#define SHREDIR_E_IO     (-5)

/* Quick check: 1 if line contains an unquoted redirection operator
 * (>, >>, <, <<<, 2>, &>). */
int shredir_has_redir(const char *line);

/* Parse line into command text (with redirections stripped) and spec->items[].
 * Returns SHREDIR_OK or a negative SHREDIR_E_* error code. */
int shredir_parse(const char *line, shredir_spec_t *spec);

/* Human-readable error string for SHREDIR_E_* codes. */
const char *shredir_strerror(int rc);

/* Resolve any stdin redirection (< file or <<< herestring) in spec into
 * in_buf[0..in_cap-1], storing the byte length in *in_len.
 * Returns SHREDIR_OK (0) or SHREDIR_E_IO on read failure. */
int shredir_prepare_stdin(const fsops_io_t *io, const char *cwd,
                          const shredir_spec_t *spec,
                          char *in_buf, int in_cap, int *in_len,
                          char *err_msg, int err_cap);

/* Apply stdout/stderr redirections in spec using the captured output buffers.
 * Returns SHREDIR_OK (0) or SHREDIR_E_IO on write failure. */
int shredir_apply_outputs(const fsops_io_t *io, const char *cwd,
                          const shredir_spec_t *spec,
                          const char *out_buf, int out_len,
                          const char *err_buf, int err_len,
                          char *err_msg, int err_cap);

#endif /* SHELL_REDIR_H */
