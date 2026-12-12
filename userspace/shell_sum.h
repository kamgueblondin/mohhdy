/* Lot 156: checksums and tab tools of the shell (md5sum, sha1sum, cksum,
 * expand, unexpand). Freestanding C, Ring 3, bounded buffers; the files
 * are read whole through the shared file operations (fsops). */
#ifndef SHELL_SUM_H
#define SHELL_SUM_H
#include "fsops.h"

#define SHSM_MD5SUM 0
#define SHSM_SHA1SUM 1
#define SHSM_CKSUM 2
#define SHSM_EXPAND 3
#define SHSM_UNEXPAND 4
#define SHSM_BASE32 5
#define SHSM_SHA512SUM 6
#define SHSM_SHA384SUM 7
#define SHSM_B2SUM 8
#define SHSM_COUNT 9
#define SHSM_TAB_MAX 64      /* largest tab width of -t */
#define SHSM_FILES_MAX 8     /* files of one checksum command */

typedef void (*shsm_out_fn)(const char *s);

int shsm_lookup(const char *name);
int shsm_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             shsm_out_fn out, shsm_out_fn err);

/* digests and the POSIX cksum CRC of a byte buffer */
void shsm_md5(const unsigned char *p, int n, unsigned char dig[16]);
void shsm_sha1(const unsigned char *p, int n, unsigned char dig[20]);
/* BLAKE2b-512 (RFC 7693), unkeyed, as b2sum */
void shsm_blake2b(const unsigned char *p, int n, unsigned char dig[64]);
unsigned int shsm_cksum(const unsigned char *p, int n);
/* hex of n bytes into out (2n + 1 bytes) */
void shsm_hex(const unsigned char *d, int n, char *out);

/* expand: tabs to blanks (initial: only the tabs of the leading blanks);
 * unexpand: blanks to tabs (all: everywhere, else the leading blanks).
 * Output NUL terminated; the length, or -1 when it does not fit in cap. */
int shsm_expand(const char *in, int n, int tab, int initial, char *out, int cap);
int shsm_unexpand(const char *in, int n, int tab, int all, char *out, int cap);

/* base32 (RFC 4648): encode with lines of wrap characters (0: one line)
 * and a final newline, as GNU base32; decode ignores newlines and stops
 * at the padding. The length, or -1 (bad input, or cap too small). */
int shsm_b32_encode(const unsigned char *in, int n, int wrap, char *out, int cap);
int shsm_b32_decode(const char *in, int n, unsigned char *out, int cap);

#endif
