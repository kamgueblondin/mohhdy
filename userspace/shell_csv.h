/* userspace/shell_csv.h - Lot 158: freestanding RFC 4180 CSV/TSV parser,
 * query, sort, stats, formatter, and JSON converter for the Mohhdy shell.
 * Zero heap, bounded table, works on files and /dev/stdin in pipelines. */
#ifndef SHELL_CSV_H
#define SHELL_CSV_H

#include <stdint.h>
#include "fsops.h"

#define SHCSV_MAX_ROWS  256
#define SHCSV_MAX_COLS  32
#define SHCSV_POOL_MAX  16384

typedef struct {
    int32_t off;
    int32_t len;
} shcsv_cell_t;

typedef struct {
    shcsv_cell_t cells[SHCSV_MAX_ROWS][SHCSV_MAX_COLS];
    int          row_cols[SHCSV_MAX_ROWS];
    int          nrows;
    int          ncols;
    char         pool[SHCSV_POOL_MAX];
    int          pool_used;
    char         delim;
    int          no_header;
} shcsv_table_t;

typedef void (*shcsv_out_fn)(const char *s);

/* Parse RFC 4180 CSV from src[0..len) into tbl. Returns 0 on success, -1 on error. */
int shcsv_parse(shcsv_table_t *tbl, const char *src, int len, char delim, int no_header);

/* Find column index (0-based) by header name or 1-based numeric index. Returns -1 if not found. */
int shcsv_find_col(const shcsv_table_t *tbl, const char *spec);

/* Shell entry point: csv [-d CHAR] [-H] SUBCMD [ARGS...] [FILE]
 * Returns 0 on success, 1 on error, 2 on usage error. */
int shcsv_cli(const fsops_io_t *io, const char *cwd,
              char args[][128], int argc,
              const char *stdin_buf, int stdin_len,
              shcsv_out_fn out, shcsv_out_fn err);

#endif /* SHELL_CSV_H */
