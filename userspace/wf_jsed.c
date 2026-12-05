/* wf_jsed.c - Lot 152 (US-031): X25519 (RFC 7748) and Ed25519 (RFC 8032)
 * for SubtleCrypto.
 *
 * A field element of GF(2^255 - 19) is sixteen signed 64-bit limbs of
 * 16 bits each (radix 2^16), the representation of the TweetNaCl paper,
 * written here from the RFCs: carries are propagated after each
 * multiplication, the final reduction is done twice by a conditional
 * subtraction without branches on secret data. X25519 is the Montgomery
 * ladder with a24 = 121665. Ed25519 uses extended coordinates (X:Y:Z:T)
 * on the twisted Edwards curve -x^2 + y^2 = 1 + d x^2 y^2, SHA-512 from
 * wf_jscrypto.c (js_hash_*), and the reduction modulo the group order L
 * of a 512-bit number. Verification follows RFC 8032 5.1.7 (the encoded
 * point must decode, s < L) and compares the encodings. Freestanding C. */
#include "wf_jspk.h"
#include "wf_jsi.h"

typedef int64_t fe[16];

static const fe k_d = { 0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
                        0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203 };
static const fe k_d2 = { 0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
                         0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406 };
static const fe k_x = { 0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
                        0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169 };
static const fe k_y = { 0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
                        0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666 };
static const fe k_i = { 0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
                        0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83 };
static const fe k_121665 = { 0xdb41, 1 };

static void fset(fe r, const fe a) { int i; for (i = 0; i < 16; i++) r[i] = a[i]; }
static void fzero(fe r) { int i; for (i = 0; i < 16; i++) r[i] = 0; }
static void fone(fe r) { fzero(r); r[0] = 1; }

/* carry: each limb back to 16 bits, the top carry times 38 into limb 0 */
static void fcarry(fe o) {
    int i;
    for (i = 0; i < 16; i++) {
        int64_t c;
        o[i] += (int64_t)1 << 16;
        c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c << 16;
    }
}

/* swap p and q when b is 1, without a branch */
static void fswap(fe p, fe q, int b) {
    int64_t c = ~(int64_t)(b - 1), t;
    int i;
    for (i = 0; i < 16; i++) {
        t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

static void fpack(uint8_t o[32], const fe n) {
    int i, j, b;
    fe m, t;
    fset(t, n);
    fcarry(t);
    fcarry(t);
    fcarry(t);
    for (j = 0; j < 2; j++) {           /* subtract p when t >= p */
        m[0] = t[0] - 0xffed;
        for (i = 1; i < 15; i++) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        b = (int)((m[15] >> 16) & 1);
        m[14] &= 0xffff;
        fswap(t, m, 1 - b);
    }
    for (i = 0; i < 16; i++) {
        o[2 * i] = (uint8_t)(t[i] & 0xff);
        o[2 * i + 1] = (uint8_t)(t[i] >> 8);
    }
}

static int fneq(const fe a, const fe b) {
    uint8_t c[32], d[32];
    int i, r = 0;
    fpack(c, a);
    fpack(d, b);
    for (i = 0; i < 32; i++) r |= c[i] ^ d[i];
    return r != 0;
}

static int fparity(const fe a) {
    uint8_t d[32];
    fpack(d, a);
    return d[0] & 1;
}

static void funpack(fe o, const uint8_t n[32]) {
    int i;
    for (i = 0; i < 16; i++) o[i] = n[2 * i] + ((int64_t)n[2 * i + 1] << 8);
    o[15] &= 0x7fff;
}

static void fadd(fe o, const fe a, const fe b) { int i; for (i = 0; i < 16; i++) o[i] = a[i] + b[i]; }
static void fsub(fe o, const fe a, const fe b) { int i; for (i = 0; i < 16; i++) o[i] = a[i] - b[i]; }

static void fmul(fe o, const fe a, const fe b) {
    int64_t t[31];
    int i, j;
    for (i = 0; i < 31; i++) t[i] = 0;
    for (i = 0; i < 16; i++)
        for (j = 0; j < 16; j++) t[i + j] += a[i] * b[j];
    for (i = 0; i < 15; i++) t[i] += 38 * t[i + 16];
    for (i = 0; i < 16; i++) o[i] = t[i];
    fcarry(o);
    fcarry(o);
}

static void fsq(fe o, const fe a) { fmul(o, a, a); }

/* a^(p-2) */
static void finv(fe o, const fe i) {
    fe c;
    int a;
    fset(c, i);
    for (a = 253; a >= 0; a--) {
        fsq(c, c);
        if (a != 2 && a != 4) fmul(c, c, i);
    }
    fset(o, c);
}

/* a^((p-5)/8) */
static void fpow2523(fe o, const fe i) {
    fe c;
    int a;
    fset(c, i);
    for (a = 250; a >= 0; a--) {
        fsq(c, c);
        if (a != 1) fmul(c, c, i);
    }
    fset(o, c);
}

/* ---- X25519 ---- */

void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]) {
    uint8_t z[32];
    int64_t r;
    int i;
    fe x, a, b, c, d, e, f;
    for (i = 0; i < 32; i++) z[i] = scalar[i];
    z[31] = (uint8_t)((z[31] & 127) | 64);          /* clamping (RFC 7748 5) */
    z[0] &= 248;
    funpack(x, point);
    fset(b, x);
    fzero(a); fzero(c); fzero(d);
    a[0] = d[0] = 1;
    for (i = 254; i >= 0; i--) {
        r = (z[i >> 3] >> (i & 7)) & 1;
        fswap(a, b, (int)r);
        fswap(c, d, (int)r);
        fadd(e, a, c);
        fsub(a, a, c);
        fadd(c, b, d);
        fsub(b, b, d);
        fsq(d, e);
        fsq(f, a);
        fmul(a, c, a);
        fmul(c, b, e);
        fadd(e, a, c);
        fsub(a, a, c);
        fsq(b, a);
        fsub(c, d, f);
        fmul(a, c, k_121665);
        fadd(a, a, d);
        fmul(c, c, a);
        fmul(a, d, f);
        fmul(d, b, x);
        fsq(b, e);
        fswap(a, b, (int)r);
        fswap(c, d, (int)r);
    }
    finv(c, c);
    fmul(a, a, c);
    fpack(out, a);
}

void x25519_base(uint8_t out[32], const uint8_t scalar[32]) {
    static const uint8_t nine[32] = { 9 };
    x25519(out, scalar, nine);
}

/* ---- Ed25519 ---- */

typedef struct { fe x, y, z, t; } ge;

static void ge_add(ge *p, const ge *q) {
    fe a, b, c, d, t, e, f, g, h;
    fsub(a, p->y, p->x);
    fsub(t, q->y, q->x);
    fmul(a, a, t);
    fadd(b, p->x, p->y);
    fadd(t, q->x, q->y);
    fmul(b, b, t);
    fmul(c, p->t, q->t);
    fmul(c, c, k_d2);
    fmul(d, p->z, q->z);
    fadd(d, d, d);
    fsub(e, b, a);
    fsub(f, d, c);
    fadd(g, d, c);
    fadd(h, b, a);
    fmul(p->x, e, f);
    fmul(p->y, h, g);
    fmul(p->z, g, f);
    fmul(p->t, e, h);
}

static void ge_cswap(ge *p, ge *q, int b) {
    fswap(p->x, q->x, b);
    fswap(p->y, q->y, b);
    fswap(p->z, q->z, b);
    fswap(p->t, q->t, b);
}

static void ge_pack(uint8_t r[32], const ge *p) {
    fe tx, ty, zi;
    finv(zi, p->z);
    fmul(tx, p->x, zi);
    fmul(ty, p->y, zi);
    fpack(r, ty);
    r[31] ^= (uint8_t)(fparity(tx) << 7);
}

/* p = s q for a 256-bit little-endian s (constant sequence of operations) */
static void ge_mul(ge *p, ge *q, const uint8_t s[32]) {
    int i;
    fzero(p->x); fone(p->y); fone(p->z); fzero(p->t);
    for (i = 255; i >= 0; i--) {
        int b = (s[i / 8] >> (i & 7)) & 1;
        ge_cswap(p, q, b);
        ge_add(q, p);
        ge_add(p, p);
        ge_cswap(p, q, b);
    }
}

static void ge_base(ge *q) {
    fset(q->x, k_x);
    fset(q->y, k_y);
    fone(q->z);
    fmul(q->t, k_x, k_y);
}

static void ge_mulbase(ge *p, const uint8_t s[32]) {
    ge q;
    ge_base(&q);
    ge_mul(p, &q, s);
}

static const int64_t k_L[32] = { 0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
                                 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10 };

/* r = x mod L for a 64-limb (8-bit) x; x is clobbered */
static void mod_l(uint8_t r[32], int64_t x[64]) {
    int64_t carry;
    int i, j;
    for (i = 63; i >= 32; --i) {
        carry = 0;
        for (j = i - 32; j < i - 12; ++j) {
            x[j] += carry - 16 * x[i] * k_L[j - (i - 32)];
            carry = (x[j] + 128) >> 8;
            x[j] -= carry << 8;
        }
        x[j] += carry;
        x[i] = 0;
    }
    carry = 0;
    for (j = 0; j < 32; ++j) {
        x[j] += carry - (x[31] >> 4) * k_L[j];
        carry = x[j] >> 8;
        x[j] &= 255;
    }
    for (j = 0; j < 32; ++j) x[j] -= carry * k_L[j];
    for (i = 0; i < 32; ++i) {
        x[i + 1] += x[i] >> 8;
        r[i] = (uint8_t)(x[i] & 255);
    }
}

static void reduce64(uint8_t r[64]) {
    int64_t x[64];
    int i;
    for (i = 0; i < 64; ++i) x[i] = (uint64_t)r[i];
    for (i = 0; i < 64; ++i) r[i] = 0;
    mod_l(r, x);
}

static void sha512_3(uint8_t out[64], const uint8_t *a, uint32_t an, const uint8_t *b, uint32_t bn, const uint8_t *c, uint32_t cn) {
    js_hash_t h;
    js_hash_init(&h, 4);
    if (an) js_hash_update(&h, a, an);
    if (bn) js_hash_update(&h, b, bn);
    if (cn) js_hash_update(&h, c, cn);
    js_hash_final(&h, out);
}

void ed25519_public(uint8_t pub[32], const uint8_t seed[32]) {
    uint8_t d[64];
    ge p;
    sha512_3(d, seed, 32, 0, 0, 0, 0);
    d[0] &= 248;
    d[31] &= 127;
    d[31] |= 64;
    ge_mulbase(&p, d);
    ge_pack(pub, &p);
}

void ed25519_sign(uint8_t sig[64], const uint8_t *m, uint32_t n, const uint8_t seed[32], const uint8_t pub[32]) {
    uint8_t d[64], h[64], r[64];
    int64_t x[64];
    int i, j;
    ge p;
    sha512_3(d, seed, 32, 0, 0, 0, 0);
    d[0] &= 248;
    d[31] &= 127;
    d[31] |= 64;
    sha512_3(r, d + 32, 32, m, n, 0, 0);
    reduce64(r);
    ge_mulbase(&p, r);
    ge_pack(sig, &p);
    sha512_3(h, sig, 32, pub, 32, m, n);
    reduce64(h);
    for (i = 0; i < 64; i++) x[i] = 0;
    for (i = 0; i < 32; i++) x[i] = (uint64_t)r[i];
    for (i = 0; i < 32; i++)
        for (j = 0; j < 32; j++) x[i + j] += h[i] * (uint64_t)d[j];
    mod_l(sig + 32, x);
}

/* -A from the encoding of A (RFC 8032 5.1.3); 0 when it does not decode */
static int ge_unpackneg(ge *r, const uint8_t p[32]) {
    fe t, chk, num, den, den2, den4, den6;
    fone(r->z);
    funpack(r->y, p);
    fsq(num, r->y);
    fmul(den, num, k_d);
    fsub(num, num, r->z);
    fadd(den, r->z, den);
    fsq(den2, den);
    fsq(den4, den2);
    fmul(den6, den4, den2);
    fmul(t, den6, num);
    fmul(t, t, den);
    fpow2523(t, t);
    fmul(t, t, num);
    fmul(t, t, den);
    fmul(t, t, den);
    fmul(r->x, t, den);
    fsq(chk, r->x);
    fmul(chk, chk, den);
    if (fneq(chk, num)) fmul(r->x, r->x, k_i);
    fsq(chk, r->x);
    fmul(chk, chk, den);
    if (fneq(chk, num)) return 0;
    if (fparity(r->x) == (p[31] >> 7)) {
        fe z0;
        fzero(z0);
        fsub(r->x, z0, r->x);
    }
    fmul(r->t, r->x, r->y);
    return 1;
}

int ed25519_point_valid(const uint8_t pub[32]) {
    ge a;
    return ge_unpackneg(&a, pub);
}

/* s < L, little endian */
static int scalar_canonical(const uint8_t s[32]) {
    int i;
    for (i = 31; i >= 0; i--) {
        if (s[i] < k_L[i]) return 1;
        if (s[i] > k_L[i]) return 0;
    }
    return 0;
}

int ed25519_verify(const uint8_t sig[64], const uint8_t *m, uint32_t n, const uint8_t pub[32]) {
    uint8_t h[64], t[32];
    int i, diff = 0;
    ge p, q;
    if (!scalar_canonical(sig + 32)) return 0;
    if (!ge_unpackneg(&q, pub)) return 0;
    sha512_3(h, sig, 32, pub, 32, m, n);
    reduce64(h);
    ge_mul(&p, &q, h);                  /* -h A */
    ge_mulbase(&q, sig + 32);           /* s B */
    ge_add(&p, &q);
    ge_pack(t, &p);
    for (i = 0; i < 32; i++) diff |= t[i] ^ sig[i];
    return diff == 0;
}
