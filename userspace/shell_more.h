/* shell_more.h - Lot 155: more POSIX-style tools for the shell, same code
 * for the console shell and the desktop terminal.
 *
 *   printf FORMAT [ARG]...          %s %d %i %u %x %X %o %c %% with flags
 *                                   - 0 + space, width and precision;
 *                                   \n \t \\ \a \r escapes; the format is
 *                                   reused while arguments remain (POSIX)
 *   od [-b|-c|-x] FILE              octal offsets, 16 bytes per line;
 *                                   default octal 2-byte words (as od)
 *   strings [-n N] FILE             printable runs of at least N (4)
 *   cal [MONTH] YEAR                month or year calendar (Monday first,
 *                                   French names); the year is required
 *   column -t [-s SEP] FILE         align columns
 *   join [-t C] [-1 F] [-2 F] A B   join sorted files on a field
 *   numfmt --to=iec|--from=iec N... 1024-based suffixes K M G T
 *
 * Bounds: files FSOPS_FILE_MAX (64 KiB), output SHMR_OUT_MAX, 64 columns,
 * 1024 lines per join file. */
#ifndef SHELL_MORE_H
#define SHELL_MORE_H
#include "fsops.h"

#define SHMR_PRINTF 0
#define SHMR_OD 1
#define SHMR_STRINGS 2
#define SHMR_CAL 3
#define SHMR_COLUMN 4
#define SHMR_JOIN 5
#define SHMR_NUMFMT 6
#define SHMR_COUNT 7

#define SHMR_OUT_MAX 65536
#define SHMR_COLS_MAX 64
#define SHMR_JOIN_LINES 1024

typedef void (*shmr_out_fn)(const char *s);

int shmr_lookup(const char *name);
int shmr_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             shmr_out_fn out, shmr_out_fn err);

/* Pure helpers (unit tested). */
/* printf into out (cap bytes, NUL terminated); returns length or -1 with
 * *msg on an invalid format or a non-numeric argument. */
int shmr_printf(const char *fmt, char args[][128], int argc, char *out, int cap, const char **msg);
/* 0 = Sunday .. 6 = Saturday (Gregorian, any year >= 1). */
int shmr_weekday(int year, int month, int day);
int shmr_month_days(int year, int month);
/* numfmt --to=iec: 1536 -> "1.5K" (one decimal under 10, rounded up). */
void shmr_to_iec(unsigned long v, char *out);
/* numfmt --from=iec: "1.5K" -> 1536; -1 when malformed or too large. */
long shmr_from_iec(const char *s);

#endif
