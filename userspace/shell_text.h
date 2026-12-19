/* shell_text.h - Lot 155: text and file tools of the shell over the
 * kernel VFS (fsops). The console shell and the desktop terminal run them
 * through the same shell.c dispatch; the file explorer's [Diff] and
 * [Somme] actions call shtx_run too (one code path).
 *
 *   uniq [-c] [-d] [-u] [-i] FILE      adjacent duplicate lines
 *   cut -f LIST [-d C] [-s] FILE       fields (TAB by default)
 *   cut -c LIST FILE                   characters (bytes)
 *   tr [-d] [-s] SET1 [SET2] FILE      translate, delete, squeeze
 *   nl [-b a|t] FILE                   number lines (t: non-empty only)
 *   tac FILE / rev FILE                lines reversed / each line reversed
 *   seq [-s SEP] [-w] [FIRST [STEP]] LAST
 *   diff [-u] [-q] [-i] A B            unified diff (3 lines of context)
 *   cmp A B                            first differing byte
 *   sha256sum FILE... / sha256sum -c LIST
 *   crc32 FILE...                      CRC-32 (zlib/gzip polynomial)
 *   base64 [-d] FILE [OUT]             RFC 4648, 76-column lines
 *   xxd [-s OFF] [-l LEN] FILE         hex dump, 16 bytes per line
 *   fold [-w N] [-s] FILE              wrap lines at N columns
 *   paste [-d C] A B                   lines side by side
 *   comm [-1] [-2] [-3] A B            lines of two sorted files
 *
 * Bounds: one file is at most FSOPS_FILE_MAX bytes (64 KiB) and
 * SHTX_LINES_MAX lines; diff stops after SHTX_DIFF_MAX_EDITS edits and
 * says so (exit 2) instead of printing a partial diff. Exit status as
 * POSIX: diff/cmp 0 same, 1 different, 2 trouble; others 0 or 1. */
#ifndef SHELL_TEXT_H
#define SHELL_TEXT_H
#include "fsops.h"

#define SHTX_UNIQ 0
#define SHTX_CUT 1
#define SHTX_TR 2
#define SHTX_NL 3
#define SHTX_TAC 4
#define SHTX_REV 5
#define SHTX_SEQ 6
#define SHTX_DIFF 7
#define SHTX_CMP 8
#define SHTX_SHA256 9
#define SHTX_CRC32 10
#define SHTX_BASE64 11
#define SHTX_XXD 12
#define SHTX_FOLD 13
#define SHTX_PASTE 14
#define SHTX_COMM 15
#define SHTX_COUNT 16

#define SHTX_LINES_MAX 4096
#define SHTX_DIFF_MAX_EDITS 256
#define SHTX_SEQ_MAX 10000

typedef void (*shtx_out_fn)(const char *s);

/* Command name -> SHTX_* id, -1 when the name is not one of them. */
int shtx_lookup(const char *name);
const char *shtx_name(int prog);

/* Runs one command (prog is SHTX_*), args/argc the words after the
 * command name, cwd the shell's directory. Output goes to out, errors
 * (one line, without the newline) to err. Returns the exit status. */
int shtx_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             shtx_out_fn out, shtx_out_fn err);

/* Pure helpers (unit tested). */
/* RFC 4648 base64; returns the output length or -1 when cap is short
 * (encode) or the input is not base64 (decode, blanks ignored). */
int shtx_b64_encode(const unsigned char *in, int n, char *out, int cap);
int shtx_b64_decode(const char *in, int n, unsigned char *out, int cap);
/* Expands a tr set ("a-z", "[:digit:]", "\\n") into out (<= 256 bytes);
 * returns its length or -1 when malformed. */
int shtx_tr_set(const char *spec, unsigned char *out);
/* Parses a cut LIST ("1,3-5,7-") into sel[1..max] (1 = selected);
 * returns 0 or -1. */
int shtx_cut_list(const char *spec, unsigned char *sel, int max);
/* Myers diff of two line arrays (hashes compared first). Fills ops with
 * 'K' keep, 'D' delete (from a), 'I' insert (from b) and returns their
 * count, or -1 when more than max_edits edits are needed or ops_cap is
 * too small. */
int shtx_diff_ops(const char *const *a, const int *alen, int na,
                  const char *const *b, const int *blen, int nb,
                  int icase, int max_edits, char *ops, int ops_cap);

/* paste -d LIST: the delimiters with \n \t \\ \0 (0 = none) in out;
 * their count, or -1 for an unknown escape or more than cap */
int shtx_paste_delims(const char *s, char *out, int cap);

#endif
