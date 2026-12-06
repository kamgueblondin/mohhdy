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

/* Lot 154: a streaming encoder (CompressionStream). Input is gathered
 * into segments of WF_ZENC_SEG bytes; each full segment is compressed as
 * non-final blocks whose matches may reach into the previous 32 KiB, and
 * its bytes are returned at once (the last partial byte waits for the
 * next segment). wf_zenc_finish compresses the rest, ends the stream and
 * writes the trailer. The state holds no pointer (it may live in a
 * movable or collected buffer) and uses the static work area only during
 * a call. One call writes at most WF_ZENC_OUT_MAX bytes. */
#define WF_ZENC_SEG 32768
#define WF_ZENC_DICT 32768
#define WF_ZENC_OUT_MAX (WF_ZENC_SEG + 6 * (WF_ZENC_SEG / 16000 + 3) + 64)
typedef struct {
    int fmt, started, finished;
    uint32_t bb;
    int bc;
    uint32_t check, size;
    int dict, pend;            /* history bytes, then pending bytes, in buf */
    int segments;
    uint8_t buf[WF_ZENC_DICT + WF_ZENC_SEG];
} wf_zenc_t;
void wf_zenc_init(wf_zenc_t *z, int fmt);
/* takes up to WF_ZENC_SEG - pending bytes (*used); returns the bytes
 * written to out (0 until a segment is full), -1 on error */
int wf_zenc_write(wf_zenc_t *z, const uint8_t *in, int n, int *used, uint8_t *out, int cap);
int wf_zenc_finish(wf_zenc_t *z, uint8_t *out, int cap);

/* Lot 154: a streaming decoder (DecompressionStream, wf_zstream.c): a
 * resumable inflater that takes the input in pieces of any size, keeps
 * a 32 KiB window and writes into the caller's buffer, so neither the
 * input nor the output is bounded by a buffer. */
enum { WF_ZI_MORE = 0, WF_ZI_FULL, WF_ZI_END, WF_ZI_ERR };
typedef struct {
    int fmt, state, last, err;
    uint32_t bitbuf;
    int bitcnt;
    int hpos, hflg, xleft;               /* header */
    uint32_t left;                       /* stored bytes left */
    int hlit, hdist, hclen, nlen, rep_sym;
    uint8_t lens[320];
    int16_t lcnt[16], lsym[288], dcnt[16], dsym[32], ccnt[16], csym[19];
    int sym;
    uint32_t mlen, mdist;                /* a match being copied */
    uint32_t wpos, wfill;
    uint32_t check, size;
    uint8_t trail[8];
    int tpos;
    uint32_t total_in, total_out;
    int junk;                            /* buffered bytes after the end (from an earlier piece) */
    uint8_t win[32768];
} wf_zinf_t;
void wf_zinf_init(wf_zinf_t *z, int fmt);
/* decodes from in[0..n): *used bytes taken, *produced written to out.
 * WF_ZI_MORE: all input taken, the stream goes on; WF_ZI_FULL: out is
 * full, call again with the rest; WF_ZI_END: the stream ended (bytes
 * after *used are not part of it); WF_ZI_ERR: corrupt (z->err says why) */
int wf_zinf_run(wf_zinf_t *z, const uint8_t *in, int n, int *used, uint8_t *out, int cap, int *produced);
const char *wf_zinf_error(int err);
#endif
