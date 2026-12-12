/* wf_deflate.c - Lot 153: DEFLATE encoder and checked zlib/gzip
 * decoders (see wf_deflate.h). */
#include "wf_deflate.h"
#include "wf_inflate.h"

#define WBITS 15
#define WSIZE (1 << WBITS)        /* 32 KiB window */
#define WMASK (WSIZE - 1)
#define MAXDIST (WSIZE - 1)
#define HBITS 13
#define HSIZE (1 << HBITS)
#define MIN_MATCH 3
#define MAX_MATCH 258
#define CHAIN_MAX 128             /* hash chain steps per search */
#define NICE_LEN 128              /* a match this long ends the search */
#define LAZY_MAX 32               /* lazy evaluation below this length */
#define TOO_FAR 4096              /* a 3-byte match further away costs more than 3 literals */
#define TOK_MAX 16384             /* symbols per block */

/* the static work area: hash heads (position + 1, 0 none), chain links
 * (distance to the previous position with the same hash, 0 none) and
 * the symbols of the current block */
static struct {
    int32_t head[HSIZE];
    uint16_t prev[WSIZE];
    uint16_t tlit[TOK_MAX];       /* literal byte, or match length */
    uint16_t tdist[TOK_MAX];      /* 0 for a literal, else the distance */
} W;

static wf_z_stats_t g_stats;

static const uint16_t LBASE[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
static const uint8_t LEXT[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
static const uint16_t DBASE[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
static const uint8_t DEXT[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
/* the order of the code length code lengths (RFC 1951 3.2.7) */
static const uint8_t CLORD[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};

/* ================= checksums ================= */

static uint32_t g_crc_table[256];
static int g_crc_ready;

uint32_t wf_crc32(uint32_t crc, const uint8_t *p, int n) {
    int i;
    if (!g_crc_ready) {
        uint32_t c, k;
        for (i = 0; i < 256; i++) {
            c = (uint32_t)i;
            for (k = 0; k < 8; k++) c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            g_crc_table[i] = c;
        }
        g_crc_ready = 1;
    }
    crc = ~crc;
    for (i = 0; i < n; i++) crc = g_crc_table[(crc ^ p[i]) & 0xffu] ^ (crc >> 8);
    return ~crc;
}

uint32_t wf_adler32(uint32_t adler, const uint8_t *p, int n) {
    uint32_t a = adler & 0xffffu, b = adler >> 16;
    int i = 0;
    while (i < n) {
        /* 5552 bytes keep b below 2^32 before the reduction (zlib's NMAX) */
        int end = n - i > 5552 ? i + 5552 : n;
        for (; i < end; i++) { a += p[i]; b += a; }
        a %= 65521u;
        b %= 65521u;
    }
    return (b << 16) | a;
}

int wf_z_format(const char *name, int len) {
    static const char *names[3] = {"deflate-raw", "deflate", "gzip"};
    int f, k;
    for (f = 0; f < 3; f++) {
        for (k = 0; k < len && names[f][k] && names[f][k] == name[k]; k++) { }
        if (k == len && !names[f][k]) return f;
    }
    return -1;
}

const char *wf_z_strerror(int rc) {
    switch (rc) {
    case WF_Z_OK: return "ok";
    case WF_Z_DATA: return "donnees corrompues";
    case WF_Z_BUF: return "flux tronque";
    case WF_Z_JUNK: return "donnees en trop apres la fin du flux";
    case WF_Z_FULL: return "sortie trop grande";
    default: return "erreur";
    }
}

void wf_z_last_stats(wf_z_stats_t *out) {
    if (out) *out = g_stats;
}

/* ================= bit writer ================= */

typedef struct {
    uint8_t *out;
    int cap, pos, err;
    uint32_t bb;      /* pending bits, least significant first */
    int bc;
} bw_t;

static void put(bw_t *w, uint32_t v, int n) {
    if (n <= 0) return;
    w->bb |= (v & ((1u << n) - 1u)) << w->bc;
    w->bc += n;
    while (w->bc >= 8) {
        if (w->pos >= w->cap) { w->err = 1; w->bb = 0; w->bc = 0; return; }
        w->out[w->pos++] = (uint8_t)w->bb;
        w->bb >>= 8;
        w->bc -= 8;
    }
}

static void align(bw_t *w) {
    if (w->bc) put(w, 0, 8 - w->bc);
}

static void put_byte(bw_t *w, uint8_t b) {
    if (w->pos >= w->cap) { w->err = 1; return; }
    w->out[w->pos++] = b;
}

/* ================= Huffman codes ================= */

/* Code lengths of an optimal prefix code for freq[0..n) (0 for an unused
 * symbol). Returns the longest length. Two smallest weights are merged
 * each step; ties go to the lower index so the result is reproducible. */
static int huff_lengths(const uint32_t *freq, int n, uint8_t *len) {
    uint32_t w[2 * 288];
    int16_t parent[2 * 288];
    uint8_t alive[2 * 288];
    int i, nodes = n, used = 0, maxlen = 0;
    for (i = 0; i < n; i++) {
        w[i] = freq[i];
        parent[i] = -1;
        alive[i] = freq[i] != 0;
        len[i] = 0;
        if (freq[i]) used++;
    }
    if (used == 0) return 0;
    if (used == 1) {
        for (i = 0; i < n; i++) if (freq[i]) len[i] = 1;
        return 1;
    }
    while (used > 1) {
        int a = -1, b = -1;
        for (i = 0; i < nodes; i++) {
            if (!alive[i]) continue;
            if (a < 0 || w[i] < w[a]) { b = a; a = i; }
            else if (b < 0 || w[i] < w[b]) b = i;
        }
        w[nodes] = w[a] + w[b];
        parent[nodes] = -1;
        alive[nodes] = 1;
        alive[a] = alive[b] = 0;
        parent[a] = parent[b] = (int16_t)nodes;
        nodes++;
        used--;
    }
    for (i = 0; i < n; i++) {
        int d = 0, k = i;
        if (!freq[i]) continue;
        while (parent[k] >= 0) { k = parent[k]; d++; }
        len[i] = (uint8_t)(d > 255 ? 255 : d);
        if (d > maxlen) maxlen = d;
    }
    return maxlen;
}

/* Lengths limited to maxbits: the weights are halved (keeping every used
 * symbol at 1 or more) until the tree is shallow enough. Halving ends
 * with equal weights, a balanced tree, which always fits here. */
static void limited_lengths(const uint32_t *freq, int n, int maxbits, uint8_t *len) {
    uint32_t f[288];
    int i;
    for (i = 0; i < n; i++) f[i] = freq[i];
    while (huff_lengths(f, n, len) > maxbits) {
        for (i = 0; i < n; i++) if (f[i]) f[i] = (f[i] >> 1) | 1u;
    }
}

static uint16_t reverse(uint16_t code, int n) {
    uint16_t r = 0;
    int i;
    for (i = 0; i < n; i++) { r = (uint16_t)((r << 1) | (code & 1u)); code >>= 1; }
    return r;
}

/* canonical codes (RFC 1951 3.2.2), bit reversed for the LSB-first writer */
static void make_codes(const uint8_t *len, int n, uint16_t *code) {
    uint16_t count[16], next[16];
    uint16_t c = 0;
    int i, bits;
    for (i = 0; i < 16; i++) count[i] = 0;
    for (i = 0; i < n; i++) count[len[i]]++;
    count[0] = 0;
    next[0] = 0;
    for (bits = 1; bits < 16; bits++) {
        c = (uint16_t)((c + count[bits - 1]) << 1);
        next[bits] = c;
    }
    for (i = 0; i < n; i++) code[i] = len[i] ? reverse(next[len[i]]++, len[i]) : 0;
}

static int len_code(int len) {
    int c;
    if (len >= MAX_MATCH) return 28;
    for (c = 27; c > 0 && LBASE[c] > len; c--) { }
    return c;
}

static int dist_code(int d) {
    int c;
    for (c = 29; c > 0 && DBASE[c] > d; c--) { }
    return c;
}

/* ================= blocks ================= */

typedef struct {
    uint8_t lll[288], dl[30], cll[19];
    uint16_t llc[288], dc[30], clc[19];
    uint8_t rle_sym[286 + 30];
    uint8_t rle_ext[286 + 30];
    int nrle, hlit, hdist, hclen;
} dyn_t;

static void fixed_lengths(uint8_t *lll, uint8_t *dl) {
    int i;
    for (i = 0; i < 144; i++) lll[i] = 8;
    for (; i < 256; i++) lll[i] = 9;
    for (; i < 280; i++) lll[i] = 7;
    for (; i < 288; i++) lll[i] = 8;
    for (i = 0; i < 30; i++) dl[i] = 5;
}

/* run-length coding of the code lengths with the symbols 16, 17, 18 */
static void rle_lengths(dyn_t *t) {
    uint8_t lens[286 + 30];
    int total = t->hlit + t->hdist, i = 0, k;
    for (k = 0; k < t->hlit; k++) lens[k] = t->lll[k];
    for (k = 0; k < t->hdist; k++) lens[t->hlit + k] = t->dl[k];
    t->nrle = 0;
    while (i < total) {
        int cur = lens[i], run = 1;
        while (i + run < total && lens[i + run] == cur) run++;
        if (cur == 0) {
            while (run >= 11) {
                int r = run > 138 ? 138 : run;
                t->rle_sym[t->nrle] = 18; t->rle_ext[t->nrle++] = (uint8_t)(r - 11);
                run -= r; i += r;
            }
            if (run >= 3) {
                t->rle_sym[t->nrle] = 17; t->rle_ext[t->nrle++] = (uint8_t)(run - 3);
                i += run; run = 0;
            }
            while (run-- > 0) { t->rle_sym[t->nrle] = 0; t->rle_ext[t->nrle++] = 0; i++; }
        } else {
            t->rle_sym[t->nrle] = (uint8_t)cur; t->rle_ext[t->nrle++] = 0;
            i++; run--;
            while (run >= 3) {
                int r = run > 6 ? 6 : run;
                t->rle_sym[t->nrle] = 16; t->rle_ext[t->nrle++] = (uint8_t)(r - 3);
                run -= r; i += r;
            }
            while (run-- > 0) { t->rle_sym[t->nrle] = (uint8_t)cur; t->rle_ext[t->nrle++] = 0; i++; }
        }
    }
}

static int rle_extra_bits(int sym) {
    return sym == 16 ? 2 : sym == 17 ? 3 : sym == 18 ? 7 : 0;
}

/* at least two used codes: some inflaters refuse a one-code tree */
static void two_codes(uint32_t *f, int n) {
    int i, used = 0;
    for (i = 0; i < n; i++) if (f[i]) used++;
    for (i = 0; i < n && used < 2; i++) if (!f[i]) { f[i] = 1; used++; }
}

/* the bits of the block's symbols with the given lengths */
static uint32_t data_bits(int ntok, const uint8_t *lll, const uint8_t *dl) {
    uint32_t bits = lll[256];
    int i;
    for (i = 0; i < ntok; i++) {
        if (!W.tdist[i]) { bits += lll[W.tlit[i]]; continue; }
        {
            int lc = len_code(W.tlit[i]), dcode = dist_code(W.tdist[i]);
            bits += lll[257 + lc] + LEXT[lc] + dl[dcode] + DEXT[dcode];
        }
    }
    return bits;
}

static void emit_symbols(bw_t *w, int ntok, const uint8_t *lll, const uint16_t *llc, const uint8_t *dl, const uint16_t *dc) {
    int i;
    for (i = 0; i < ntok && !w->err; i++) {
        if (!W.tdist[i]) {
            put(w, llc[W.tlit[i]], lll[W.tlit[i]]);
        } else {
            int len = W.tlit[i], d = W.tdist[i];
            int lc = len_code(len), dcode = dist_code(d);
            put(w, llc[257 + lc], lll[257 + lc]);
            put(w, (uint32_t)(len - LBASE[lc]), LEXT[lc]);
            put(w, dc[dcode], dl[dcode]);
            put(w, (uint32_t)(d - DBASE[dcode]), DEXT[dcode]);
        }
    }
    put(w, llc[256], lll[256]);
}

static void stored_block(bw_t *w, const uint8_t *p, int n, int final) {
    int first = 1;
    while (first || n > 0) {
        int chunk = n > 65535 ? 65535 : n, k;
        int last = final && chunk == n;
        put(w, last ? 1u : 0u, 1);
        put(w, 0, 2);
        align(w);
        put_byte(w, (uint8_t)(chunk & 0xff));
        put_byte(w, (uint8_t)(chunk >> 8));
        put_byte(w, (uint8_t)(~chunk & 0xff));
        put_byte(w, (uint8_t)((~chunk >> 8) & 0xff));
        for (k = 0; k < chunk; k++) put_byte(w, p[k]);
        p += chunk;
        n -= chunk;
        first = 0;
    }
}

/* writes the block of the bytes in[start..end) whose symbols are in W,
 * as the smallest of the three block kinds */
static void write_block(bw_t *w, const uint8_t *in, int start, int end, int ntok, int final) {
    static dyn_t t;
    static uint8_t flll[288], fdl[30];
    static uint16_t fllc[288], fdc[30];
    uint32_t llf[288], df[30], clf[19];
    uint32_t cost_fixed, cost_dyn, cost_stored;
    int i, raw = end - start, chunks;
    for (i = 0; i < 288; i++) llf[i] = 0;
    for (i = 0; i < 30; i++) df[i] = 0;
    for (i = 0; i < ntok; i++) {
        if (!W.tdist[i]) llf[W.tlit[i]]++;
        else { llf[257 + len_code(W.tlit[i])]++; df[dist_code(W.tdist[i])]++; }
    }
    llf[256] = 1;
    two_codes(llf, 286);
    two_codes(df, 30);
    limited_lengths(llf, 286, 15, t.lll);
    t.lll[286] = t.lll[287] = 0;
    limited_lengths(df, 30, 15, t.dl);
    t.hlit = 286;
    while (t.hlit > 257 && !t.lll[t.hlit - 1]) t.hlit--;
    t.hdist = 30;
    while (t.hdist > 1 && !t.dl[t.hdist - 1]) t.hdist--;
    rle_lengths(&t);
    for (i = 0; i < 19; i++) clf[i] = 0;
    for (i = 0; i < t.nrle; i++) clf[t.rle_sym[i]]++;
    two_codes(clf, 19);
    limited_lengths(clf, 19, 7, t.cll);
    t.hclen = 19;
    while (t.hclen > 4 && !t.cll[CLORD[t.hclen - 1]]) t.hclen--;

    cost_dyn = 3 + 14 + 3u * (uint32_t)t.hclen;
    for (i = 0; i < t.nrle; i++) cost_dyn += t.cll[t.rle_sym[i]] + (uint32_t)rle_extra_bits(t.rle_sym[i]);
    cost_dyn += data_bits(ntok, t.lll, t.dl);
    fixed_lengths(flll, fdl);
    cost_fixed = 3 + data_bits(ntok, flll, fdl);
    chunks = raw > 0 ? (raw + 65534) / 65535 : 1;
    cost_stored = (uint32_t)chunks * (3 + 7 + 32) + 8u * (uint32_t)raw;

    if (cost_fixed <= cost_dyn && cost_fixed <= cost_stored) {
        g_stats.blocks[1]++;
        make_codes(flll, 288, fllc);
        make_codes(fdl, 30, fdc);
        put(w, final ? 1u : 0u, 1);
        put(w, 1, 2);
        emit_symbols(w, ntok, flll, fllc, fdl, fdc);
    } else if (cost_dyn <= cost_stored) {
        g_stats.blocks[2]++;
        make_codes(t.lll, t.hlit, t.llc);
        make_codes(t.dl, t.hdist, t.dc);
        make_codes(t.cll, 19, t.clc);
        put(w, final ? 1u : 0u, 1);
        put(w, 2, 2);
        put(w, (uint32_t)(t.hlit - 257), 5);
        put(w, (uint32_t)(t.hdist - 1), 5);
        put(w, (uint32_t)(t.hclen - 4), 4);
        for (i = 0; i < t.hclen; i++) put(w, t.cll[CLORD[i]], 3);
        for (i = 0; i < t.nrle; i++) {
            int s = t.rle_sym[i];
            put(w, t.clc[s], t.cll[s]);
            put(w, t.rle_ext[i], rle_extra_bits(s));
        }
        emit_symbols(w, ntok, t.lll, t.llc, t.dl, t.dc);
    } else {
        g_stats.blocks[0]++;
        stored_block(w, in + start, raw, final);
    }
}

/* ================= LZ77 ================= */

static uint32_t hash3(const uint8_t *p) {
    uint32_t v = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
    return (v * 2654435761u) >> (32 - HBITS);
}

static void insert(const uint8_t *in, int n, int pos) {
    uint32_t h;
    int old, d;
    if (pos + MIN_MATCH > n) return;
    h = hash3(in + pos);
    old = W.head[h] - 1;
    d = old >= 0 ? pos - old : 0;
    W.prev[pos & WMASK] = (uint16_t)(d > 0 && d <= MAXDIST ? d : 0);
    W.head[h] = pos + 1;
}

/* the longest earlier match of in[pos..] in the window; *dist set */
static int longest(const uint8_t *in, int n, int pos, int *dist) {
    int limit = n - pos, best = 0, bestd = 0, chain = CHAIN_MAX, cand;
    if (limit < MIN_MATCH) return 0;
    if (limit > MAX_MATCH) limit = MAX_MATCH;
    cand = W.head[hash3(in + pos)] - 1;
    while (cand >= 0 && chain-- > 0) {
        int d = pos - cand, l, pd;
        if (d <= 0 || d > MAXDIST) break;
        if (in[cand + best] == in[pos + best] && in[cand] == in[pos]) {
            for (l = 0; l < limit && in[cand + l] == in[pos + l]; l++) { }
            if (l > best) {
                best = l;
                bestd = d;
                if (l >= NICE_LEN || l == limit) break;
            }
        }
        pd = W.prev[cand & WMASK];
        if (!pd) break;
        cand -= pd;
    }
    if (best < MIN_MATCH || (best == MIN_MATCH && bestd > TOO_FAR)) return 0;
    *dist = bestd;
    return best;
}

/* Lot 154: in[0..dict) is history (a streaming encoder's last 32 KiB):
 * it is put in the hash chains so matches may point into it, and only
 * in[dict..n) is encoded. final: the last block gets BFINAL and the
 * writer is byte aligned; otherwise the bits of the last partial byte
 * stay in w (the next call continues the bit stream). */
static int deflate_seg(const uint8_t *in, int dict, int n, bw_t *w, int final) {
    int i = dict, ins = 0, ntok = 0, bstart = dict, have = 0, plen = 0, pdist = 0, final_done = 0, k;
    for (k = 0; k < HSIZE; k++) W.head[k] = 0;
    for (k = 0; k < WSIZE; k++) W.prev[k] = 0;
    if (dict > WSIZE) {
        /* only the last window of history can be referenced */
        ins = dict - WSIZE;
    }
    while (i < n && !w->err) {
        int len, dist = 0;
        while (ins < i) insert(in, n, ins++);
        if (have) { len = plen; dist = pdist; have = 0; }
        else len = longest(in, n, i, &dist);
        if (len >= MIN_MATCH) {
            int lazy = 0;
            if (len < LAZY_MAX && i + 1 < n) {
                int d2 = 0, l2;
                while (ins < i + 1) insert(in, n, ins++);
                l2 = longest(in, n, i + 1, &d2);
                if (l2 > len) {
                    /* a longer match one byte later: a literal now */
                    W.tlit[ntok] = in[i]; W.tdist[ntok++] = 0;
                    g_stats.literals++;
                    i++;
                    have = 1; plen = l2; pdist = d2;
                    lazy = 1;
                }
            }
            if (!lazy) {
                W.tlit[ntok] = (uint16_t)len; W.tdist[ntok++] = (uint16_t)dist;
                g_stats.matches++;
                i += len;
            }
        } else {
            W.tlit[ntok] = in[i]; W.tdist[ntok++] = 0;
            g_stats.literals++;
            i++;
        }
        if (ntok >= TOK_MAX - 1) {
            int fin = final && i >= n;
            write_block(w, in, bstart, i, ntok, fin);
            final_done = i >= n;
            bstart = i;
            ntok = 0;
        }
    }
    if (!final_done) write_block(w, in, bstart, n, ntok, final);
    if (final) align(w);
    return w->err ? -1 : w->pos;
}

static int deflate_raw(const uint8_t *in, int n, bw_t *w) { return deflate_seg(in, 0, n, w, 1); }

/* ================= Lot 154: the streaming encoder ================= */

static void enc_header(wf_zenc_t *z, bw_t *w) {
    int k;
    if (z->started) return;
    z->started = 1;
    if (z->fmt == WF_Z_GZIP) {
        static const uint8_t hdr[10] = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 3};
        for (k = 0; k < 10; k++) put_byte(w, hdr[k]);
    } else if (z->fmt == WF_Z_ZLIB) {
        put_byte(w, 0x78);
        put_byte(w, 0x9c);
    }
}

void wf_zenc_init(wf_zenc_t *z, int fmt) {
    z->fmt = fmt;
    z->started = 0;
    z->finished = 0;
    z->bb = 0;
    z->bc = 0;
    z->check = fmt == WF_Z_ZLIB ? 1u : 0u;
    z->size = 0;
    z->dict = 0;
    z->pend = 0;
    z->segments = 0;
}

/* compresses the pending bytes as one or more non-final blocks (or the
 * final ones) after the history; slides the history */
static int enc_segment(wf_zenc_t *z, uint8_t *out, int cap, int final) {
    bw_t w;
    int total = z->dict + z->pend, keep, k;
    w.out = out; w.cap = cap; w.pos = 0; w.err = 0; w.bb = z->bb; w.bc = z->bc;
    enc_header(z, &w);
    if (z->pend || final) {
        if (deflate_seg(z->buf, z->dict, total, &w, final) < 0) return -1;
        if (z->fmt == WF_Z_GZIP) z->check = wf_crc32(z->check, z->buf + z->dict, z->pend);
        else if (z->fmt == WF_Z_ZLIB) z->check = wf_adler32(z->check, z->buf + z->dict, z->pend);
        z->size += (uint32_t)z->pend;
        z->segments++;
    }
    if (final) {
        if (z->fmt == WF_Z_GZIP) {
            for (k = 0; k < 4; k++) put_byte(&w, (uint8_t)(z->check >> (8 * k)));
            for (k = 0; k < 4; k++) put_byte(&w, (uint8_t)(z->size >> (8 * k)));
        } else if (z->fmt == WF_Z_ZLIB) {
            for (k = 3; k >= 0; k--) put_byte(&w, (uint8_t)(z->check >> (8 * k)));
        }
        z->finished = 1;
    }
    if (w.err) return -1;
    z->bb = w.bb;
    z->bc = w.bc;
    keep = total < WF_ZENC_DICT ? total : WF_ZENC_DICT;
    if (keep && total - keep > 0) for (k = 0; k < keep; k++) z->buf[k] = z->buf[total - keep + k];
    z->dict = keep;
    z->pend = 0;
    return w.pos;
}

int wf_zenc_write(wf_zenc_t *z, const uint8_t *in, int n, int *used, uint8_t *out, int cap) {
    int room, k;
    *used = 0;
    if (z->finished || n < 0) return -1;
    room = WF_ZENC_SEG - z->pend;
    if (n < room) room = n;
    for (k = 0; k < room; k++) z->buf[z->dict + z->pend + k] = in[k];
    z->pend += room;
    *used = room;
    if (z->pend < WF_ZENC_SEG) return 0;
    return enc_segment(z, out, cap, 0);
}

int wf_zenc_finish(wf_zenc_t *z, uint8_t *out, int cap) {
    if (z->finished) return -1;
    return enc_segment(z, out, cap, 1);
}

int wf_z_bound(int n) {
    if (n < 0) return -1;
    return n + 6 * (n / 16000 + 3) + 32;
}

int wf_z_compress(int fmt, const uint8_t *in, int n, uint8_t *out, int cap) {
    bw_t w;
    int k;
    if (n < 0 || fmt < WF_Z_RAW || fmt > WF_Z_GZIP || (!in && n > 0) || !out || cap < 0) return -1;
    g_stats.blocks[0] = g_stats.blocks[1] = g_stats.blocks[2] = 0;
    g_stats.matches = g_stats.literals = 0;
    w.out = out; w.cap = cap; w.pos = 0; w.err = 0; w.bb = 0; w.bc = 0;
    if (fmt == WF_Z_GZIP) {
        /* ID1 ID2 CM=8 FLG=0 MTIME=0 XFL=0 OS=3 (Unix), as node writes it */
        static const uint8_t hdr[10] = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 3};
        for (k = 0; k < 10; k++) put_byte(&w, hdr[k]);
    } else if (fmt == WF_Z_ZLIB) {
        put_byte(&w, 0x78);   /* CM 8, 32 KiB window */
        put_byte(&w, 0x9c);   /* default level, no dictionary, check bits */
    }
    if (w.err || deflate_raw(in, n, &w) < 0) return -1;
    if (fmt == WF_Z_GZIP) {
        uint32_t crc = wf_crc32(0, in, n), size = (uint32_t)n;
        for (k = 0; k < 4; k++) put_byte(&w, (uint8_t)(crc >> (8 * k)));
        for (k = 0; k < 4; k++) put_byte(&w, (uint8_t)(size >> (8 * k)));
    } else if (fmt == WF_Z_ZLIB) {
        uint32_t a = wf_adler32(1, in, n);
        for (k = 3; k >= 0; k--) put_byte(&w, (uint8_t)(a >> (8 * k)));
    }
    return w.err ? -1 : w.pos;
}

/* ================= decoding ================= */

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* the gzip member header; *pos past it. WF_Z_OK, WF_Z_DATA or WF_Z_BUF */
static int gzip_header(const uint8_t *in, int n, int *pos) {
    int p, flg;
    if (n > 0 && in[0] != 0x1f) return WF_Z_DATA;
    if (n > 1 && in[1] != 0x8b) return WF_Z_DATA;
    if (n > 2 && in[2] != 8) return WF_Z_DATA;
    if (n > 3 && (in[3] & 0xe0)) return WF_Z_DATA;    /* reserved flags */
    if (n < 10) return WF_Z_BUF;
    flg = in[3];
    p = 10;
    if (flg & 4) {            /* FEXTRA */
        if (p + 2 > n) return WF_Z_BUF;
        p += 2 + (in[p] | (in[p + 1] << 8));
        if (p > n) return WF_Z_BUF;
    }
    if (flg & 8) {            /* FNAME */
        while (p < n && in[p]) p++;
        if (p >= n) return WF_Z_BUF;
        p++;
    }
    if (flg & 16) {           /* FCOMMENT */
        while (p < n && in[p]) p++;
        if (p >= n) return WF_Z_BUF;
        p++;
    }
    if (flg & 2) {            /* FHCRC: the low 16 bits of the header's CRC-32 */
        uint32_t c;
        if (p + 2 > n) return WF_Z_BUF;
        c = wf_crc32(0, in, p) & 0xffffu;
        if (c != (uint32_t)(in[p] | (in[p + 1] << 8))) return WF_Z_DATA;
        p += 2;
    }
    *pos = p;
    return WF_Z_OK;
}

static int zlib_header(const uint8_t *in, int n, int *pos) {
    if (n > 0 && ((in[0] & 0x0f) != 8 || (in[0] >> 4) > 7)) return WF_Z_DATA;
    if (n < 2) return WF_Z_BUF;
    if (((in[0] << 8) | in[1]) % 31) return WF_Z_DATA;
    if (in[1] & 0x20) return WF_Z_DATA;   /* a preset dictionary: none is known */
    *pos = 2;
    return WF_Z_OK;
}

int wf_z_decompress(int fmt, const uint8_t *in, int n, uint8_t *out, int cap, int *out_len) {
    int p = 0, used = 0, st = 0, got, rc;
    if (out_len) *out_len = 0;
    if (n < 0 || cap < 0 || fmt < WF_Z_RAW || fmt > WF_Z_GZIP || (!in && n > 0)) return WF_Z_DATA;
    if (fmt == WF_Z_GZIP) rc = gzip_header(in, n, &p);
    else if (fmt == WF_Z_ZLIB) rc = zlib_header(in, n, &p);
    else rc = WF_Z_OK;
    if (rc != WF_Z_OK) return rc;
    got = wf_inflate_ex(in + p, n - p, &used, out, cap, &st);
    if (out_len) *out_len = got;
    if (st == 1) return WF_Z_DATA;
    if (st == 2) return WF_Z_FULL;
    if (st == 3) return WF_Z_BUF;
    p += used;
    if (fmt == WF_Z_GZIP) {
        if (p + 8 > n) return WF_Z_BUF;
        if (le32(in + p) != wf_crc32(0, out, got)) return WF_Z_DATA;
        if (le32(in + p + 4) != (uint32_t)got) return WF_Z_DATA;
        p += 8;
    } else if (fmt == WF_Z_ZLIB) {
        uint32_t a;
        if (p + 4 > n) return WF_Z_BUF;
        a = ((uint32_t)in[p] << 24) | ((uint32_t)in[p + 1] << 16) | ((uint32_t)in[p + 2] << 8) | in[p + 3];
        if (a != wf_adler32(1, out, got)) return WF_Z_DATA;
        p += 4;
    }
    return p < n ? WF_Z_JUNK : WF_Z_OK;
}
