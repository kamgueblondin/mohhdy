/* wf_deflate.h - Lot 153: DEFLATE (RFC 1951) encoder with the zlib
 * (RFC 1950) and gzip (RFC 1952) wrappers, and the matching checked
 * decoders built on wf_inflate.c. Used by CompressionStream and
 * DecompressionStream (wf_jszip.c) and by the shell commands gzip,
 * gunzip and zcat (shell_gzip.c), so the console, the desktop terminal
 * and the pages share one code path.
 *
 * The encoder is a real compressor: LZ77 over a 32 KiB window (hash
 * chains, one step of lazy matching) and, for every block, the smallest
 * of a stored, a fixed Huffman and a dynamic Huffman encoding. It is not
 * zlib: the compressed bytes can differ from zlib's for the same input,
 * but any inflater (zlib, node, browsers) decodes them. Empty input
 * gives the same bytes as zlib level 6.
 *
 * Bounded memory, no allocation: one static work area (about 150 KiB)
 * holds the hash chains and the symbol buffer; the caller gives the
 * input and the output buffers. The guest is single threaded, so the
 * static area is not shared by two calls at once. */
#ifndef WF_DEFLATE_H
#define WF_DEFLATE_H
#include <stdint.h>

#define WF_Z_RAW  0    /* "deflate-raw" */
#define WF_Z_ZLIB 1    /* "deflate" (zlib wrapper) */
#define WF_Z_GZIP 2    /* "gzip" */

/* decoder results */
#define WF_Z_OK   0
#define WF_Z_DATA 1    /* corrupt stream, bad header or bad check value (Z_DATA_ERROR) */
#define WF_Z_BUF  2    /* the input ends inside the stream (Z_BUF_ERROR) */
#define WF_Z_JUNK 3    /* bytes after the end of the stream */
#define WF_Z_FULL 4    /* the output buffer is too small */

/* Format name ("gzip", "deflate", "deflate-raw") to WF_Z_*, -1 if none. */
int wf_z_format(const char *name, int len);

uint32_t wf_crc32(uint32_t crc, const uint8_t *p, int n);     /* start with 0 */
uint32_t wf_adler32(uint32_t adler, const uint8_t *p, int n); /* start with 1 */

/* Worst case size of wf_z_compress for n input bytes. */
int wf_z_bound(int n);

/* Compresses in[0..n) into out[0..cap) in the format fmt. Returns the
 * number of bytes written, -1 when cap is too small or n < 0. */
int wf_z_compress(int fmt, const uint8_t *in, int n, uint8_t *out, int cap);

/* Decompresses in[0..n) (one whole stream in the format fmt) into
 * out[0..cap). Returns WF_Z_*; *out_len holds the bytes written so far
 * (all of them on WF_Z_OK and WF_Z_JUNK). */
int wf_z_decompress(int fmt, const uint8_t *in, int n, uint8_t *out, int cap, int *out_len);

/* Text of a decoder result for the shell ("donnees corrompues", ...). */
const char *wf_z_strerror(int rc);

/* Statistics of the last wf_z_compress, for tests and the shell:
 * blocks by kind (0 stored, 1 fixed, 2 dynamic) and matches found. */
typedef struct {
    int blocks[3];
    int matches;
    int literals;
} wf_z_stats_t;
void wf_z_last_stats(wf_z_stats_t *out);
#endif
