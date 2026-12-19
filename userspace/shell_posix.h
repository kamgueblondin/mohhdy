/* Lot 157: more POSIX and coreutils tools on the one shell code path
 * (console and GUI terminal), over the injected VFS (fsops_io_t) so the
 * logic is host testable. Every filter reads FILE, or /dev/stdin (the
 * pipeline stage before it) when no file is named.
 *
 *   fmt [-w N] [-u] [FILE]          fill paragraphs to N columns (75)
 *   shuf [-n N] [--seed S] [FILE]   permute lines; -e WORD... ; -i LO-HI
 *   sum [-r|-s] [FILE]              BSD (default) or System V checksum
 *   hexdump -C [-n N] [-s N] [FILE] canonical hex and ASCII dump
 *   basenc --base16|--base32|--base32hex|--base64|--base64url|
 *          --base2msbf|--base2lsbf [-d] [-w N] [FILE]
 *   look [-f] PREFIX [FILE]         lines that start with PREFIX
 *   truncate -s [+|-]N FILE...      set the size (zero filled)
 *   dd [if=F] [of=F] [bs=N] [count=N] [skip=N] [seek=N]
 *      [conv=ucase,lcase,swab,notrunc] [status=none]
 *   yes [WORD...]                   lines up to 16000 bytes (one stage)
 * Freestanding C, static buffers of FSOPS_FILE_MAX bytes, no heap. */
#ifndef SHELL_POSIX_H
#define SHELL_POSIX_H
#include "fsops.h"

#define SHPX_FMT 0
#define SHPX_SHUF 1
#define SHPX_SUM 2
#define SHPX_HEXDUMP 3
#define SHPX_BASENC 4
#define SHPX_LOOK 5
#define SHPX_TRUNCATE 6
#define SHPX_DD 7
#define SHPX_YES 8
#define SHPX_COUNT 9

#define SHPX_YES_MAX 16000      /* bytes yes prints (whole lines under the 16 KiB stage) */
#define SHPX_SHUF_LINES 2048

typedef void (*shpx_out_fn)(const char *s);

int shpx_lookup(const char *name);
const char *shpx_name(int prog);
/* runs one tool; seed feeds shuf when --seed is not given. Returns the
 * exit status; errors go to err (one line, newline included). */
int shpx_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             unsigned seed, shpx_out_fn out, shpx_out_fn err);

/* pure helpers (unit tested) */
unsigned shpx_bsd_sum(const unsigned char *p, int n);   /* 16 bits */
unsigned shpx_sysv_sum(const unsigned char *p, int n);  /* 16 bits */
/* basenc encoders/decoders; kind is the option without dashes ("base16"
 * ...). Encode: length or -1 when cap is short; decode: length or -1 on
 * bad input (newlines ignored). */
int shpx_enc(const char *kind, const unsigned char *in, int n, char *out, int cap);
int shpx_dec(const char *kind, const char *in, int n, unsigned char *out, int cap);
/* fmt of one text into out: length or -1 when cap is short */
int shpx_fmt(const char *in, int n, int width, int uniform, char *out, int cap);
/* xorshift32 permutation of idx[0..n) */
void shpx_shuffle(int *idx, int n, unsigned seed);
/* size argument of truncate and dd: N with K M G (1024) or KB MB (1000)
 * suffixes; -1 when malformed */
long shpx_size(const char *s);
#endif
