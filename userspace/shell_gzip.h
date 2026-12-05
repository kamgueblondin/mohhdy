/* shell_gzip.h - Lot 153: the shell commands gzip, gunzip and zcat over
 * the kernel VFS (fsops) and the DEFLATE codec of wf_deflate.c (the
 * one CompressionStream uses). The console shell and the desktop
 * terminal run them through the same shell.c dispatch.
 *
 *   gzip [-k] FILE        FILE -> FILE.gz (the original name is kept in
 *                         the header); FILE is removed unless -k
 *   gzip -l FILE.gz       sizes, ratio and stored name
 *   gzip -t FILE.gz       integrity test (CRC-32 and length)
 *   gunzip [-k] FILE.gz [DEST]
 *                         FILE.gz -> FILE (or DEST); FILE.gz is removed
 *                         unless -k
 *   zcat FILE.gz          the decompressed text on the terminal
 *
 * Files are bounded by FSOPS_FILE_MAX (64 KiB) both ways; two static
 * buffers hold one file and its compressed form. */
#ifndef SHELL_GZIP_H
#define SHELL_GZIP_H
#include "fsops.h"

#define SHZ_GZIP 0
#define SHZ_GUNZIP 1
#define SHZ_ZCAT 2

typedef void (*shz_out_fn)(const char *s);

/* Runs one command: prog is SHZ_*, args/argc the words after the
 * command name, cwd the shell's directory. Normal output goes to out,
 * errors (one line, without the newline) to err. Returns 0 on success,
 * 1 on an error. */
int shz_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
            shz_out_fn out, shz_out_fn err);

/* Builds a gzip member of in[0..n) with the original name `name` (may be
 * null or empty: no FNAME field) into out[0..cap). Returns its size or -1. */
int shz_gzip_member(const uint8_t *in, int n, const char *name, uint8_t *out, int cap);

/* Reads the stored name (FNAME) of a gzip member into name[0..max), ""
 * when there is none. Returns 0, or -1 when the header is not gzip. */
int shz_gzip_name(const uint8_t *g, int n, char *name, int max);
#endif
