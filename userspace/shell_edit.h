/* Lot 157: ed, patch, pr and csplit on the one shell code path (console
 * and GUI terminal), over the injected VFS (fsops_io_t), host testable.
 *
 *   ed [-s] [FILE]       line editor; commands come from /dev/stdin (the
 *                        pipeline stage before it): addresses N . $ +N -N
 *                        /RE/ ?RE? , ; and A,B; commands a i c d p n l =
 *                        j m t s/RE/REP/[g N p] g/RE/CMD v/RE/CMD r w W
 *                        e f u q Q k (marks 'x). Errors print "?" and the
 *                        exit status is 1, as GNU ed reading a script.
 *   patch [-p N] [-R] [-s] [--dry-run] [-i PATCH] [FILE]
 *                        applies a unified diff (several files and hunks,
 *                        offsets, "\ No newline at end of file", new and
 *                        removed files); a file with a failed hunk is left
 *                        unchanged (no .rej file).
 *   pr [-t] [-n] [-d] [-h HDR] [-l N] [-o N] [-w N] [-COLS] [FILE]
 *                        pages with the 5 line header and trailer, line
 *                        numbers, columns (down); the header date is given
 *                        by the shell.
 *   csplit [-f PFX] [-n N] [-s] [-k] [-z] FILE PATTERN...
 *                        N, /RE/[+-OFF], %RE%[+-OFF], {N} and {*}.
 * Freestanding C, static buffers of FSOPS_FILE_MAX bytes, no heap. */
#ifndef SHELL_EDIT_H
#define SHELL_EDIT_H
#include "fsops.h"

#define SHED_ED 0
#define SHED_PATCH 1
#define SHED_PR 2
#define SHED_CSPLIT 3
#define SHED_COUNT 4

#define SHED_LINES_MAX 4096     /* lines of an ed buffer, a patch, a csplit input */
#define SHED_HUNKS_MAX 64
#define SHED_PIECES_MAX 100     /* files csplit writes */

typedef void (*shed_out_fn)(const char *s);

int shed_lookup(const char *name);
const char *shed_name(int prog);
/* date is the "YYYY-MM-DD HH:MM" of the pr header (0: 1970-01-01 00:00) */
int shed_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             const char *date, shed_out_fn out, shed_out_fn err);

/* pure helpers (unit tested) */
/* runs an ed script over text (n bytes) into out; returns the exit
 * status (0, or 1 after an error); *outn the length of the buffer */
int shed_ed_exec(const char *text, int n, const char *script, int sn, char *out, int cap, int *outn,
                 shed_out_fn print);
#endif
