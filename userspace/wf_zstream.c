/* wf_zstream.c - Lot 154: a streaming DEFLATE decoder (RFC 1951) with
 * the zlib (RFC 1950) and gzip (RFC 1952) wrappers (see wf_deflate.h).
 *
 * wf_inflate.c (Lot 67) decodes one whole buffer: DecompressionStream
 * kept every byte it was given and decoded everything again after each
 * chunk, with a 512 KiB input and a 1 MiB output bound. This decoder is
 * resumable: its state (a few hundred bytes of tables and a 32 KiB
 * window) says where it stopped, it takes the input in pieces of any
 * size, down to one byte, and writes into the caller's buffer until it
 * is full. So a page can decompress a stream of any length in bounded
 * memory.
 *
 * Every step consumes its bits only when all of them are there: a
 * Huffman code is decoded from the bits at hand and, when it needs more
 * than the input has, the step waits for the next piece without
 * consuming anything. A match is copied byte by byte and resumes after
 * a full output buffer. The checks are those of zlib: header fields
 * (method 8, window at most 32 KiB, no preset dictionary, header check
 * bits; the gzip flags, extra field, name, comment and header CRC),
 * block types, stored lengths, over-subscribed or incomplete codes, a
 * distance before the start of the output, and the trailer (Adler-32,
 * or CRC-32 and the size modulo 2^32). Freestanding C, no allocation. */
#include "wf_deflate.h"

enum {
    S_HEAD = 0, S_BLOCK, S_STORED_LEN, S_STORED, S_DYN_HDR, S_DYN_CL, S_DYN_LENS, S_CODES, S_LEN_EXTRA,
    S_DIST, S_DIST_EXTRA, S_COPY, S_TRAILER, S_DONE, S_ERROR
};

enum {
    E_NONE = 0, E_HEADER, E_METHOD, E_WINDOW, E_DICT, E_FLAGS, E_BTYPE, E_STORED_LEN, E_CODES,
    E_LENS, E_REPEAT, E_SYMBOL, E_DIST, E_FAR, E_CHECK, E_SIZE, E_HCRC
};

static const uint16_t LBASE[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
static const uint8_t LEXT[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
static const uint16_t DBASE[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
static const uint8_t DEXT[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
static const uint8_t CLORD[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};

const char *wf_zinf_error(int err) {
    switch (err) {
    case E_HEADER: return "incorrect header check";
    case E_METHOD: return "unknown compression method";
    case E_WINDOW: return "invalid window size";
    case E_DICT: return "need dictionary";
    case E_FLAGS: return "unknown header flags set";
    case E_BTYPE: return "invalid block type";
    case E_STORED_LEN: return "invalid stored block lengths";
    case E_CODES: return "invalid code lengths set";
    case E_LENS: return "invalid literal/lengths set";
    case E_REPEAT: return "invalid bit length repeat";
    case E_SYMBOL: return "invalid literal/length code";
    case E_DIST: return "invalid distance code";
    case E_FAR: return "invalid distance too far back";
    case E_CHECK: return "incorrect data check";
    case E_SIZE: return "incorrect length check";
    case E_HCRC: return "header crc mismatch";
    default: return "ok";
    }
}

void wf_zinf_init(wf_zinf_t *z, int fmt) {
    uint32_t i;
    uint8_t *p = (uint8_t *)z;
    for (i = 0; i < (uint32_t)sizeof(*z) - (uint32_t)sizeof(z->win); i++) p[i] = 0;
    z->fmt = fmt;
    z->state = fmt == WF_Z_RAW ? S_BLOCK : S_HEAD;
    z->check = fmt == WF_Z_ZLIB ? 1u : 0u;
}

/* ---- input ---- */

typedef struct {
    const uint8_t *in;
    int n, pos;
} src_t;

/* at least k bits (k <= 24) in the bit buffer, 0 when the input ran out */
static int need(wf_zinf_t *z, src_t *s, int k) {
    while (z->bitcnt < k) {
        if (s->pos >= s->n) return 0;
        z->bitbuf |= (uint32_t)s->in[s->pos++] << z->bitcnt;
        z->bitcnt += 8;
    }
    return 1;
}

static uint32_t peek(wf_zinf_t *z, int k) { return k ? z->bitbuf & ((1u << k) - 1u) : 0; }

static void drop(wf_zinf_t *z, int k) {
    z->bitbuf = k >= 32 ? 0 : z->bitbuf >> k;
    z->bitcnt -= k;
}

/* one whole byte (the header and trailer are byte aligned) */
static int get_byte(wf_zinf_t *z, src_t *s, int *b) {
    if (!need(z, s, 8)) return 0;
    *b = (int)peek(z, 8);
    drop(z, 8);
    return 1;
}

/* ---- Huffman tables (counts per length, symbols by code) ---- */

/* returns 0 for a complete code, > 0 incomplete, < 0 over-subscribed */
static int build(int16_t *cnt, int16_t *sym, const uint8_t *len, int n) {
    int16_t offs[16];
    int i, left = 1;
    for (i = 0; i < 16; i++) cnt[i] = 0;
    for (i = 0; i < n; i++) cnt[len[i]]++;
    if (cnt[0] == n) return 0;
    for (i = 1; i < 16; i++) {
        left <<= 1;
        left -= cnt[i];
        if (left < 0) return left;
    }
    offs[1] = 0;
    for (i = 1; i < 15; i++) offs[i + 1] = (int16_t)(offs[i] + cnt[i]);
    for (i = 0; i < n; i++) if (len[i]) sym[offs[len[i]]++] = (int16_t)i;
    return left;
}

/* -1: more input is needed (nothing consumed); -2: no such code */
static int decode(wf_zinf_t *z, src_t *s, const int16_t *cnt, const int16_t *sym) {
    int code = 0, first = 0, index = 0, len;
    (void)need(z, s, 15);
    for (len = 1; len <= 15; len++) {
        int count;
        if (len > z->bitcnt) return -1;
        code |= (int)((z->bitbuf >> (len - 1)) & 1u);
        count = cnt[len];
        if (code - count < first) {
            drop(z, len);
            return sym[index + (code - first)];
        }
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -2;
}

static int fail(wf_zinf_t *z, int err) {
    z->err = err;
    z->state = S_ERROR;
    return WF_ZI_ERR;
}

/* ---- output ---- */

typedef struct {
    uint8_t *out;
    int cap, pos;
} dst_t;

static void emit(wf_zinf_t *z, dst_t *d, uint8_t b) {
    d->out[d->pos++] = b;
    z->win[z->wpos] = b;
    z->wpos = (z->wpos + 1u) & 32767u;
    if (z->wfill < 32768u) z->wfill++;
}

/* the bytes out[*from..pos) into the check value and the size */
static void add_check(wf_zinf_t *z, dst_t *d, int *from) {
    int n = d->pos - *from;
    if (n <= 0) return;
    if (z->fmt == WF_Z_GZIP) z->check = wf_crc32(z->check, d->out + *from, n);
    else if (z->fmt == WF_Z_ZLIB) z->check = wf_adler32(z->check, d->out + *from, n);
    z->size += (uint32_t)n;
    z->total_out += (uint32_t)n;
    *from = d->pos;
}

static void fixed_tables(wf_zinf_t *z) {
    int i;
    for (i = 0; i < 144; i++) z->lens[i] = 8;
    for (; i < 256; i++) z->lens[i] = 9;
    for (; i < 280; i++) z->lens[i] = 7;
    for (; i < 288; i++) z->lens[i] = 8;
    (void)build(z->lcnt, z->lsym, z->lens, 288);
    for (i = 0; i < 30; i++) z->lens[i] = 5;
    (void)build(z->dcnt, z->dsym, z->lens, 30);
}

/* the gzip header: 10 bytes, then the optional fields its flags announce */
static int gzip_head(wf_zinf_t *z, src_t *s) {
    int b;
    for (;;) {
        if (z->hpos < 10) {
            if (!get_byte(z, s, &b)) return 0;
            if ((z->hpos == 0 && b != 0x1f) || (z->hpos == 1 && b != 0x8b)) return fail(z, E_HEADER), -1;
            if (z->hpos == 2 && b != 8) return fail(z, E_METHOD), -1;
            if (z->hpos == 3) {
                if (b & 0xE0) return fail(z, E_FLAGS), -1;
                z->hflg = b;
            }
            z->trail[z->hpos & 7] = (uint8_t)b;
            z->hpos++;
            z->check = wf_crc32(z->check, (const uint8_t *)&z->trail[(z->hpos - 1) & 7], 1);
            if (z->hpos == 10) z->hpos = 100;
            continue;
        }
        if (z->hpos == 100) {                 /* FEXTRA: XLEN then the field */
            if (!(z->hflg & 4)) { z->hpos = 110; continue; }
            if (z->xleft == 0 && z->tpos < 2) {
                if (!get_byte(z, s, &b)) return 0;
                z->trail[z->tpos++] = (uint8_t)b;
                z->check = wf_crc32(z->check, (const uint8_t *)&z->trail[z->tpos - 1], 1);
                if (z->tpos == 2) {
                    z->xleft = z->trail[0] | (z->trail[1] << 8);
                    if (!z->xleft) { z->tpos = 0; z->hpos = 110; }
                }
                continue;
            }
            if (!get_byte(z, s, &b)) return 0;
            z->trail[2] = (uint8_t)b;
            z->check = wf_crc32(z->check, &z->trail[2], 1);
            if (--z->xleft == 0) { z->tpos = 0; z->hpos = 110; }
            continue;
        }
        if (z->hpos == 110 || z->hpos == 120) {   /* FNAME, FCOMMENT: zero terminated */
            int bit = z->hpos == 110 ? 8 : 16;
            if (!(z->hflg & bit)) { z->hpos += 10; continue; }
            if (!get_byte(z, s, &b)) return 0;
            z->trail[2] = (uint8_t)b;
            z->check = wf_crc32(z->check, &z->trail[2], 1);
            if (!b) z->hpos += 10;
            continue;
        }
        if (z->hpos == 130) {                 /* FHCRC: the low 16 bits of the header's CRC-32 */
            if (!(z->hflg & 2)) break;
            if (!get_byte(z, s, &b)) return 0;
            z->trail[z->tpos++] = (uint8_t)b;
            if (z->tpos == 2) {
                if ((uint32_t)(z->trail[0] | (z->trail[1] << 8)) != (z->check & 0xFFFFu)) return fail(z, E_HCRC), -1;
                break;
            }
            continue;
        }
        break;
    }
    z->tpos = 0;
    z->check = 0;
    return 1;
}

static int zlib_head(wf_zinf_t *z, src_t *s) {
    int b;
    while (z->hpos < 2) {
        if (!get_byte(z, s, &b)) return 0;
        z->trail[z->hpos++] = (uint8_t)b;
    }
    if ((z->trail[0] & 15) != 8) return fail(z, E_METHOD), -1;
    if ((z->trail[0] >> 4) > 7) return fail(z, E_WINDOW), -1;
    if (((z->trail[0] << 8) | z->trail[1]) % 31) return fail(z, E_HEADER), -1;
    if (z->trail[1] & 0x20) return fail(z, E_DICT), -1;
    return 1;
}

int wf_zinf_run(wf_zinf_t *z, const uint8_t *in, int n, int *used, uint8_t *out, int cap, int *produced) {
    src_t s;
    dst_t d;
    int rc = WF_ZI_MORE, r, chk = 0;
    s.in = in; s.n = n < 0 ? 0 : n; s.pos = 0;
    d.out = out; d.cap = cap < 0 ? 0 : cap; d.pos = 0;
    for (;;) {
        switch (z->state) {
        case S_HEAD:
            r = z->fmt == WF_Z_GZIP ? gzip_head(z, &s) : zlib_head(z, &s);
            if (r < 0) { rc = WF_ZI_ERR; goto out; }
            if (!r) goto out;
            z->state = S_BLOCK;
            break;
        case S_BLOCK: {
            int type;
            if (!need(z, &s, 3)) goto out;
            z->last = (int)peek(z, 1);
            type = (int)((z->bitbuf >> 1) & 3u);
            drop(z, 3);
            if (type == 0) {
                drop(z, z->bitcnt & 7);
                z->state = S_STORED_LEN;
            } else if (type == 1) {
                fixed_tables(z);
                z->state = S_CODES;
            } else if (type == 2) {
                z->state = S_DYN_HDR;
            } else {
                rc = fail(z, E_BTYPE);
                goto out;
            }
            break;
        }
        case S_STORED_LEN: {
            uint32_t len, nlen;
            /* LEN and NLEN: 32 bits; the buffer holds whole bytes here */
            while (z->bitcnt < 32 && s.pos < s.n) {
                z->bitbuf |= (uint32_t)s.in[s.pos++] << z->bitcnt;
                z->bitcnt += 8;
            }
            if (z->bitcnt < 32) goto out;
            len = z->bitbuf & 0xFFFFu;
            nlen = z->bitbuf >> 16;
            if ((len ^ 0xFFFFu) != nlen) { rc = fail(z, E_STORED_LEN); goto out; }
            z->bitbuf = 0;
            z->bitcnt = 0;
            z->left = len;
            z->state = S_STORED;
            break;
        }
        case S_STORED:
            while (z->left) {
                uint8_t b;
                if (d.pos >= d.cap) { rc = WF_ZI_FULL; goto out; }
                if (z->bitcnt >= 8) { b = (uint8_t)peek(z, 8); drop(z, 8); }
                else if (s.pos < s.n) b = s.in[s.pos++];
                else goto out;
                emit(z, &d, b);
                z->left--;
            }
            z->state = z->last ? S_TRAILER : S_BLOCK;
            if (z->last) drop(z, z->bitcnt & 7);
            break;
        case S_DYN_HDR:
            if (!need(z, &s, 14)) goto out;
            z->hlit = (int)peek(z, 5) + 257;
            z->hdist = (int)((z->bitbuf >> 5) & 31u) + 1;
            z->hclen = (int)((z->bitbuf >> 10) & 15u) + 4;
            drop(z, 14);
            if (z->hlit > 286 || z->hdist > 30) { rc = fail(z, E_LENS); goto out; }
            z->nlen = 0;
            for (r = 0; r < 19; r++) z->lens[r] = 0;
            z->state = S_DYN_CL;
            break;
        case S_DYN_CL:
            while (z->nlen < z->hclen) {
                if (!need(z, &s, 3)) goto out;
                z->lens[CLORD[z->nlen++]] = (uint8_t)peek(z, 3);
                drop(z, 3);
            }
            if (build(z->ccnt, z->csym, z->lens, 19) != 0) { rc = fail(z, E_CODES); goto out; }
            z->nlen = 0;
            z->rep_sym = -1;
            z->state = S_DYN_LENS;
            break;
        case S_DYN_LENS:
            while (z->nlen < z->hlit + z->hdist) {
                int sym = z->rep_sym, rep = 0, val = 0, eb = 0;
                if (sym < 0) {
                    sym = decode(z, &s, z->ccnt, z->csym);
                    if (sym == -1) goto out;
                    if (sym < 0) { rc = fail(z, E_CODES); goto out; }
                }
                if (sym < 16) {
                    z->lens[z->nlen++] = (uint8_t)sym;
                    z->rep_sym = -1;
                    continue;
                }
                /* a repeat: its extra bits may still be missing */
                eb = sym == 16 ? 2 : sym == 17 ? 3 : 7;
                if (!need(z, &s, eb)) { z->rep_sym = sym; goto out; }
                z->rep_sym = -1;
                if (sym == 16) {
                    if (z->nlen == 0) { rc = fail(z, E_REPEAT); goto out; }
                    val = z->lens[z->nlen - 1];
                    rep = 3 + (int)peek(z, 2);
                } else if (sym == 17) {
                    rep = 3 + (int)peek(z, 3);
                } else {
                    rep = 11 + (int)peek(z, 7);
                }
                drop(z, eb);
                if (z->nlen + rep > z->hlit + z->hdist) { rc = fail(z, E_REPEAT); goto out; }
                while (rep--) z->lens[z->nlen++] = (uint8_t)val;
            }
            if (z->lens[256] == 0) { rc = fail(z, E_LENS); goto out; }
            r = build(z->lcnt, z->lsym, z->lens, z->hlit);
            if (r < 0 || (r > 0 && z->hlit - z->lcnt[0] != 1)) { rc = fail(z, E_LENS); goto out; }
            {
                uint8_t dl[32];
                int k;
                for (k = 0; k < z->hdist; k++) dl[k] = z->lens[z->hlit + k];
                r = build(z->dcnt, z->dsym, dl, z->hdist);
                if (r < 0 || (r > 0 && z->hdist - z->dcnt[0] != 1)) { rc = fail(z, E_DIST); goto out; }
            }
            z->state = S_CODES;
            break;
        case S_CODES:
            for (;;) {
                int sym;
                if (d.pos >= d.cap) { rc = WF_ZI_FULL; goto out; }
                sym = decode(z, &s, z->lcnt, z->lsym);
                if (sym == -1) goto out;
                if (sym < 0) { rc = fail(z, E_SYMBOL); goto out; }
                if (sym < 256) { emit(z, &d, (uint8_t)sym); continue; }
                if (sym == 256) { z->state = z->last ? S_TRAILER : S_BLOCK; if (z->last) drop(z, z->bitcnt & 7); break; }
                sym -= 257;
                if (sym >= 29) { rc = fail(z, E_SYMBOL); goto out; }
                z->sym = sym;
                z->state = S_LEN_EXTRA;
                break;
            }
            break;
        case S_LEN_EXTRA:
            if (!need(z, &s, LEXT[z->sym])) goto out;
            z->mlen = LBASE[z->sym] + peek(z, LEXT[z->sym]);
            drop(z, LEXT[z->sym]);
            z->state = S_DIST;
            break;
        case S_DIST: {
            int sym = decode(z, &s, z->dcnt, z->dsym);
            if (sym == -1) goto out;
            if (sym < 0 || sym >= 30) { rc = fail(z, E_DIST); goto out; }
            z->sym = sym;
            z->state = S_DIST_EXTRA;
            break;
        }
        case S_DIST_EXTRA:
            if (!need(z, &s, DEXT[z->sym])) goto out;
            z->mdist = DBASE[z->sym] + peek(z, DEXT[z->sym]);
            drop(z, DEXT[z->sym]);
            if (z->mdist > z->wfill) { rc = fail(z, E_FAR); goto out; }
            z->state = S_COPY;
            break;
        case S_COPY:
            while (z->mlen) {
                if (d.pos >= d.cap) { rc = WF_ZI_FULL; goto out; }
                emit(z, &d, z->win[(z->wpos - z->mdist) & 32767u]);
                z->mlen--;
            }
            z->state = S_CODES;
            break;
        case S_TRAILER: {
            int need_n = z->fmt == WF_Z_GZIP ? 8 : z->fmt == WF_Z_ZLIB ? 4 : 0, b;
            add_check(z, &d, &chk);
            while (z->tpos < need_n) {
                if (!get_byte(z, &s, &b)) goto out;
                z->trail[z->tpos++] = (uint8_t)b;
            }
            if (z->fmt == WF_Z_ZLIB) {
                uint32_t a = ((uint32_t)z->trail[0] << 24) | ((uint32_t)z->trail[1] << 16) | ((uint32_t)z->trail[2] << 8) | z->trail[3];
                if (a != z->check) { rc = fail(z, E_CHECK); goto out; }
            } else if (z->fmt == WF_Z_GZIP) {
                uint32_t c = z->trail[0] | ((uint32_t)z->trail[1] << 8) | ((uint32_t)z->trail[2] << 16) | ((uint32_t)z->trail[3] << 24);
                uint32_t sz = z->trail[4] | ((uint32_t)z->trail[5] << 8) | ((uint32_t)z->trail[6] << 16) | ((uint32_t)z->trail[7] << 24);
                if (c != z->check) { rc = fail(z, E_CHECK); goto out; }
                if (sz != z->size) { rc = fail(z, E_SIZE); goto out; }
            }
            /* whole bytes still buffered come after the stream: give
             * back those read from this input, count the others */
            {
                int k = z->bitcnt / 8;
                if (k > s.pos) { z->junk = k - s.pos; k = s.pos; }
                s.pos -= k;
                z->bitbuf = 0;
                z->bitcnt = 0;
            }
            z->state = S_DONE;
            rc = WF_ZI_END;
            goto out;
        }
        case S_DONE:
            *used = 0;
            *produced = 0;
            return WF_ZI_END;
        default:
            *used = s.pos;
            *produced = 0;
            return WF_ZI_ERR;
        }
    }
out:
    add_check(z, &d, &chk);
    *used = s.pos;
    *produced = d.pos;
    z->total_in += (uint32_t)s.pos;
    return rc;
}
