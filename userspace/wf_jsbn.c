/* wf_jsbn.c - Lot 152 (US-031): unsigned big integers for the public-key
 * algorithms of SubtleCrypto (RSA up to 4096 bits, the NIST curves).
 *
 * Numbers are fixed arrays of 32-bit limbs (pk_bn, wf_jspk.h), so the
 * guest never allocates; a product or a key that does not fit is
 * refused by the caller. Division is Knuth's algorithm D with the
 * 64-by-32 bit step done by the i386 divl instruction (the guest has no
 * libgcc for 64-bit division). Modular exponentiation is Montgomery
 * multiplication (CIOS) with a 4-bit fixed window; the inverse is the
 * extended Euclid algorithm on residues (any modulus, also the even
 * lambda of RSA). Primes: trial division by the small primes, then
 * Miller-Rabin with random bases. Freestanding C. */
#include "wf_jspk.h"

static void lzero(uint32_t *d, int n) { int i; for (i = 0; i < n; i++) d[i] = 0; }

static void norm(pk_bn *a) {
    while (a->n > 0 && a->d[a->n - 1] == 0) a->n--;
}

void bn_zero(pk_bn *a) { a->n = 0; lzero(a->d, PK_LIMBS); }

void bn_set(pk_bn *a, uint32_t v) {
    bn_zero(a);
    a->d[0] = v;
    a->n = v ? 1 : 0;
}

void bn_copy(pk_bn *r, const pk_bn *a) {
    int i;
    if (r == a) return;
    r->n = a->n;
    for (i = 0; i < PK_LIMBS; i++) r->d[i] = a->d[i];
}

int bn_from_be(pk_bn *a, const uint8_t *b, uint32_t len) {
    uint32_t i;
    bn_zero(a);
    while (len > 0 && *b == 0) { b++; len--; }
    if (len > (uint32_t)(PK_LIMBS - 1) * 4u) return 0;
    for (i = 0; i < len; i++) {
        uint32_t pos = len - 1 - i;           /* byte significance */
        a->d[pos / 4] |= (uint32_t)b[i] << (8 * (pos % 4));
    }
    a->n = (int)((len + 3) / 4);
    norm(a);
    return 1;
}

uint32_t bn_bytes(const pk_bn *a) { return (uint32_t)(bn_bits(a) + 7) / 8u; }

int bn_to_be(const pk_bn *a, uint8_t *b, uint32_t len) {
    uint32_t i;
    if (bn_bytes(a) > len) return 0;
    for (i = 0; i < len; i++) {
        uint32_t pos = len - 1 - i;
        b[i] = pos / 4 < (uint32_t)PK_LIMBS ? (uint8_t)(a->d[pos / 4] >> (8 * (pos % 4))) : 0;
    }
    return 1;
}

static int hexv(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int bn_from_hex(pk_bn *a, const char *hex) {
    int n = 0, i;
    bn_zero(a);
    while (hex[n]) n++;
    if (n > (PK_LIMBS - 1) * 8) return 0;
    for (i = 0; i < n; i++) {
        int v = hexv(hex[n - 1 - i]);
        if (v < 0) return 0;
        a->d[i / 8] |= (uint32_t)v << (4 * (i % 8));
    }
    a->n = (n + 7) / 8;
    norm(a);
    return 1;
}

int bn_bits(const pk_bn *a) {
    uint32_t top;
    int b;
    if (a->n == 0) return 0;
    top = a->d[a->n - 1];
    for (b = 0; top; b++) top >>= 1;
    return (a->n - 1) * 32 + b;
}

int bn_bit(const pk_bn *a, int i) {
    if (i < 0 || i / 32 >= a->n) return 0;
    return (int)((a->d[i / 32] >> (i % 32)) & 1u);
}

int bn_cmp(const pk_bn *a, const pk_bn *b) {
    int i;
    if (a->n != b->n) return a->n < b->n ? -1 : 1;
    for (i = a->n - 1; i >= 0; i--)
        if (a->d[i] != b->d[i]) return a->d[i] < b->d[i] ? -1 : 1;
    return 0;
}

int bn_is_zero(const pk_bn *a) { return a->n == 0; }
int bn_is_one(const pk_bn *a) { return a->n == 1 && a->d[0] == 1; }
int bn_is_odd(const pk_bn *a) { return a->n > 0 && (a->d[0] & 1u); }

void bn_add(pk_bn *r, const pk_bn *a, const pk_bn *b) {
    int i, n = a->n > b->n ? a->n : b->n;
    uint64_t c = 0;
    for (i = 0; i < n; i++) {
        c += (uint64_t)(i < a->n ? a->d[i] : 0) + (i < b->n ? b->d[i] : 0);
        r->d[i] = (uint32_t)c;
        c >>= 32;
    }
    if (c && n < PK_LIMBS) r->d[n++] = (uint32_t)c;
    for (i = n; i < PK_LIMBS; i++) r->d[i] = 0;
    r->n = n;
    norm(r);
}

void bn_sub(pk_bn *r, const pk_bn *a, const pk_bn *b) {
    int i, n = a->n;
    uint32_t br = 0;
    for (i = 0; i < n; i++) {
        uint32_t x = a->d[i], y = i < b->n ? b->d[i] : 0;
        uint32_t t = x - y - br;
        br = (x < y || (x == y && br)) ? 1u : 0u;
        r->d[i] = t;
    }
    for (i = n; i < PK_LIMBS; i++) r->d[i] = 0;
    r->n = n;
    norm(r);
}

void bn_add_u32(pk_bn *r, const pk_bn *a, uint32_t v) {
    pk_bn t;
    bn_set(&t, v);
    bn_add(r, a, &t);
}

void bn_sub_u32(pk_bn *r, const pk_bn *a, uint32_t v) {
    pk_bn t;
    bn_set(&t, v);
    bn_sub(r, a, &t);
}

void bn_shr(pk_bn *r, const pk_bn *a, int bits) {
    int w = bits / 32, s = bits % 32, i, n = a->n - w;
    if (n <= 0) { bn_zero(r); return; }
    for (i = 0; i < n; i++) {
        uint32_t lo = a->d[i + w], hi = i + w + 1 < a->n ? a->d[i + w + 1] : 0;
        r->d[i] = s ? (lo >> s) | (hi << (32 - s)) : lo;
    }
    for (i = n; i < PK_LIMBS; i++) r->d[i] = 0;
    r->n = n;
    norm(r);
}

void bn_shl(pk_bn *r, const pk_bn *a, int bits) {
    int w = bits / 32, s = bits % 32, i, n = a->n + w + 1;
    uint32_t t[PK_LIMBS];
    if (n > PK_LIMBS) n = PK_LIMBS;
    lzero(t, PK_LIMBS);
    for (i = 0; i < a->n; i++) {
        if (i + w < PK_LIMBS) t[i + w] |= a->d[i] << s;
        if (s && i + w + 1 < PK_LIMBS) t[i + w + 1] |= a->d[i] >> (32 - s);
    }
    for (i = 0; i < PK_LIMBS; i++) r->d[i] = t[i];
    r->n = n;
    norm(r);
}

/* (hi:lo) / d with hi < d: the quotient, *rem the remainder */
static uint32_t div64(uint32_t hi, uint32_t lo, uint32_t d, uint32_t *rem) {
    uint32_t q, r;
    __asm__("divl %4" : "=a"(q), "=d"(r) : "a"(lo), "d"(hi), "rm"(d) : "cc");
    if (rem) *rem = r;
    return q;
}

uint32_t bn_mod_u32(const pk_bn *a, uint32_t m) {
    uint32_t r = 0;
    int i;
    for (i = a->n - 1; i >= 0; i--) div64(r, a->d[i], m, &r);
    return r;
}

/* r[0..an+bn-1] = a * b (limb arrays) */
static void mul_raw(uint32_t *r, const uint32_t *a, int an, const uint32_t *b, int bn) {
    int i, j;
    lzero(r, an + bn);
    for (i = 0; i < an; i++) {
        uint64_t c = 0;
        for (j = 0; j < bn; j++) {
            c += (uint64_t)a[i] * b[j] + r[i + j];
            r[i + j] = (uint32_t)c;
            c >>= 32;
        }
        r[i + bn] = (uint32_t)c;
    }
}

int bn_mul(pk_bn *r, const pk_bn *a, const pk_bn *b) {
    uint32_t t[2 * PK_LIMBS];
    int i, n = a->n + b->n;
    if (a->n == 0 || b->n == 0) { bn_zero(r); return 1; }
    mul_raw(t, a->d, a->n, b->d, b->n);
    while (n > 0 && t[n - 1] == 0) n--;
    if (n > PK_LIMBS) return 0;
    for (i = 0; i < PK_LIMBS; i++) r->d[i] = i < n ? t[i] : 0;
    r->n = n;
    return 1;
}

/* Knuth's algorithm D: q (qcap limbs, may be 0) and r of the limb array
 * u[0..un-1] divided by v (normalized pk_bn, v->n >= 1) */
static void divmod_raw(uint32_t *q, int qcap, pk_bn *r, const uint32_t *u_in, int un, const pk_bn *v) {
    uint32_t u[2 * PK_LIMBS + 2], vn[PK_LIMBS];
    int n = v->n, m, s = 0, i, j;
    uint32_t top = v->d[n - 1];
    while (un > 0 && u_in[un - 1] == 0) un--;
    if (q) lzero(q, qcap);
    if (un < n) {           /* the quotient is 0 */
        bn_zero(r);
        for (i = 0; i < un; i++) r->d[i] = u_in[i];
        r->n = un;
        norm(r);
        return;
    }
    if (n == 1) {
        uint32_t rem = 0;
        for (i = un - 1; i >= 0; i--) {
            uint32_t qq = div64(rem, u_in[i], top, &rem);
            if (q && i < qcap) q[i] = qq;
        }
        bn_set(r, rem);
        return;
    }
    while (!(top & 0x80000000u)) { top <<= 1; s++; }
    for (i = n - 1; i > 0; i--) vn[i] = (v->d[i] << s) | (s ? v->d[i - 1] >> (32 - s) : 0);
    vn[0] = v->d[0] << s;
    u[un] = s ? u_in[un - 1] >> (32 - s) : 0;
    for (i = un - 1; i > 0; i--) u[i] = (u_in[i] << s) | (s ? u_in[i - 1] >> (32 - s) : 0);
    u[0] = u_in[0] << s;
    m = un - n;
    for (j = m; j >= 0; j--) {
        uint32_t qhat, rhat;
        uint64_t p, t;
        int64_t b;
        int over = 0;
        /* the estimate from the two top limbs */
        if (u[j + n] >= vn[n - 1]) {
            qhat = 0xFFFFFFFFu;
            t = ((uint64_t)u[j + n] << 32 | u[j + n - 1]) - (uint64_t)qhat * vn[n - 1];
            if (t >> 32) over = 1;
            rhat = (uint32_t)t;
        } else qhat = div64(u[j + n], u[j + n - 1], vn[n - 1], &rhat);
        while (!over && (uint64_t)qhat * vn[n - 2] > ((uint64_t)rhat << 32 | u[j + n - 2])) {
            qhat--;
            if ((uint64_t)rhat + vn[n - 1] > 0xFFFFFFFFu) break;
            rhat += vn[n - 1];
        }
        /* multiply and subtract */
        b = 0;
        p = 0;
        for (i = 0; i < n; i++) {
            uint64_t prod = (uint64_t)qhat * vn[i] + p;
            int64_t sub;
            p = prod >> 32;
            sub = (int64_t)u[i + j] - (int64_t)(uint32_t)prod + b;
            u[i + j] = (uint32_t)sub;
            b = sub >> 32;                 /* 0 or -1 */
        }
        {
            int64_t sub = (int64_t)u[j + n] - (int64_t)p + b;
            u[j + n] = (uint32_t)sub;
            b = sub >> 32;
        }
        if (b < 0) {        /* added back: the estimate was one too large */
            uint64_t c = 0;
            qhat--;
            for (i = 0; i < n; i++) {
                c += (uint64_t)u[i + j] + vn[i];
                u[i + j] = (uint32_t)c;
                c >>= 32;
            }
            u[j + n] += (uint32_t)c;
        }
        if (q && j < qcap) q[j] = qhat;
    }
    bn_zero(r);
    for (i = 0; i < n; i++) r->d[i] = (u[i] >> s) | (s ? u[i + 1] << (32 - s) : 0);
    r->n = n;
    norm(r);
}

void bn_mod_raw(pk_bn *r, const uint32_t *a, int an, const pk_bn *m) { divmod_raw(0, 0, r, a, an, m); }

void bn_mod(pk_bn *r, const pk_bn *a, const pk_bn *m) {
    pk_bn t;
    bn_copy(&t, a);
    divmod_raw(0, 0, r, t.d, t.n, m);
}

void bn_divmod(pk_bn *q, pk_bn *r, const pk_bn *a, const pk_bn *m) {
    pk_bn rr, t;
    uint32_t qq[PK_LIMBS];
    int i;
    bn_copy(&t, a);
    divmod_raw(qq, PK_LIMBS, &rr, t.d, t.n, m);
    if (q) {
        for (i = 0; i < PK_LIMBS; i++) q->d[i] = qq[i];
        q->n = PK_LIMBS;
        norm(q);
    }
    if (r) bn_copy(r, &rr);
}

void bn_mulmod(pk_bn *r, const pk_bn *a, const pk_bn *b, const pk_bn *m) {
    uint32_t t[2 * PK_LIMBS];
    if (a->n == 0 || b->n == 0) { bn_zero(r); return; }
    mul_raw(t, a->d, a->n, b->d, b->n);
    divmod_raw(0, 0, r, t, a->n + b->n, m);
}

void bn_addmod(pk_bn *r, const pk_bn *a, const pk_bn *b, const pk_bn *m) {
    bn_add(r, a, b);
    if (bn_cmp(r, m) >= 0) bn_sub(r, r, m);
}

void bn_submod(pk_bn *r, const pk_bn *a, const pk_bn *b, const pk_bn *m) {
    if (bn_cmp(a, b) >= 0) bn_sub(r, a, b);
    else {
        pk_bn t;
        bn_sub(&t, m, b);
        bn_add(r, a, &t);
    }
}

void bn_gcd(pk_bn *r, const pk_bn *a, const pk_bn *b) {
    pk_bn x, y, t;
    bn_copy(&x, a);
    bn_copy(&y, b);
    while (!bn_is_zero(&y)) {
        bn_mod(&t, &x, &y);
        bn_copy(&x, &y);
        bn_copy(&y, &t);
    }
    bn_copy(r, &x);
}

/* the extended Euclid algorithm with the Bezout coefficient of a kept as
 * a residue modulo m: t_{i+1} = t_{i-1} - q_i t_i (mod m) */
int bn_modinv(pk_bn *r, const pk_bn *a, const pk_bn *m) {
    pk_bn r0, r1, t0, t1, q, rem, qt, nt;
    if (bn_is_zero(m) || bn_is_one(m)) return 0;
    bn_copy(&r0, m);
    bn_mod(&r1, a, m);
    bn_zero(&t0);
    bn_set(&t1, 1);
    while (!bn_is_zero(&r1)) {
        bn_divmod(&q, &rem, &r0, &r1);
        bn_mulmod(&qt, &q, &t1, m);
        bn_submod(&nt, &t0, &qt, m);
        bn_copy(&t0, &t1);
        bn_copy(&t1, &nt);
        bn_copy(&r0, &r1);
        bn_copy(&r1, &rem);
    }
    if (!bn_is_one(&r0)) return 0;
    bn_copy(r, &t0);
    return 1;
}

/* ---- Montgomery ---- */

int mont_init(pk_mont *c, const pk_bn *m) {
    uint32_t inv = 1, m0;
    int i;
    uint32_t t[2 * PK_LIMBS + 1];
    if (!bn_is_odd(m) || bn_is_one(m) || m->n > PK_LIMBS - 2) return 0;
    bn_copy(&c->m, m);
    c->n = m->n;
    m0 = m->d[0];
    for (i = 0; i < 5; i++) inv *= 2u - m0 * inv;      /* Newton: m0 * inv = 1 mod 2^32 */
    c->minv = 0u - inv;
    /* R mod m and R^2 mod m with R = 2^(32 n) */
    lzero(t, 2 * PK_LIMBS + 1);
    t[c->n] = 1;
    divmod_raw(0, 0, &c->one, t, c->n + 1, m);
    lzero(t, 2 * PK_LIMBS + 1);
    t[2 * c->n] = 1;
    divmod_raw(0, 0, &c->rr, t, 2 * c->n + 1, m);
    return 1;
}

/* CIOS: r = a b R^-1 mod m (a, b < m) */
void mont_mul(const pk_mont *c, pk_bn *r, const pk_bn *a, const pk_bn *b) {
    uint32_t t[PK_LIMBS + 2];
    int n = c->n, i, j;
    lzero(t, n + 2);
    for (i = 0; i < n; i++) {
        uint32_t ai = i < a->n ? a->d[i] : 0, mq;
        uint64_t cy = 0;
        for (j = 0; j < n; j++) {
            cy += (uint64_t)ai * (j < b->n ? b->d[j] : 0) + t[j];
            t[j] = (uint32_t)cy;
            cy >>= 32;
        }
        cy += t[n];
        t[n] = (uint32_t)cy;
        t[n + 1] = (uint32_t)(cy >> 32);
        mq = t[0] * c->minv;
        cy = ((uint64_t)mq * c->m.d[0] + t[0]) >> 32;
        for (j = 1; j < n; j++) {
            cy += (uint64_t)mq * c->m.d[j] + t[j];
            t[j - 1] = (uint32_t)cy;
            cy >>= 32;
        }
        cy += t[n];
        t[n - 1] = (uint32_t)cy;
        t[n] = t[n + 1] + (uint32_t)(cy >> 32);
        t[n + 1] = 0;
    }
    {
        pk_bn x;
        bn_zero(&x);
        for (i = 0; i <= n; i++) x.d[i] = t[i];
        x.n = n + 1;
        norm(&x);
        if (bn_cmp(&x, &c->m) >= 0) bn_sub(&x, &x, &c->m);
        bn_copy(r, &x);
    }
}

void mont_to(const pk_mont *c, pk_bn *r, const pk_bn *a) { mont_mul(c, r, a, &c->rr); }

void mont_from(const pk_mont *c, pk_bn *r, const pk_bn *a) {
    pk_bn one;
    bn_set(&one, 1);
    mont_mul(c, r, a, &one);
}

/* fixed 4-bit window; the table is static (the guest stack stays small;
 * the JavaScript engine is single-threaded) */
static pk_bn g_win[16];

void bn_modexp(pk_bn *r, const pk_bn *a, const pk_bn *e, const pk_bn *m) {
    pk_mont c;
    pk_bn base, acc;
    int i, bits = bn_bits(e);
    if (!mont_init(&c, m)) { bn_zero(r); return; }
    bn_mod(&base, a, m);
    mont_to(&c, &g_win[1], &base);
    bn_copy(&g_win[0], &c.one);
    for (i = 2; i < 16; i++) mont_mul(&c, &g_win[i], &g_win[i - 1], &g_win[1]);
    bn_copy(&acc, &c.one);
    for (i = ((bits + 3) / 4) * 4 - 4; i >= 0; i -= 4) {
        int w = bn_bit(e, i) | bn_bit(e, i + 1) << 1 | bn_bit(e, i + 2) << 2 | bn_bit(e, i + 3) << 3;
        mont_mul(&c, &acc, &acc, &acc);
        mont_mul(&c, &acc, &acc, &acc);
        mont_mul(&c, &acc, &acc, &acc);
        mont_mul(&c, &acc, &acc, &acc);
        mont_mul(&c, &acc, &acc, &g_win[w]);
    }
    mont_from(&c, r, &acc);
}

/* ---- random numbers and primes ---- */

void bn_random_below(pk_bn *r, const pk_bn *m, pk_rnd_fn rnd, void *ctx) {
    uint8_t b[PK_LIMBS * 4];
    uint32_t len = bn_bytes(m);
    int bits = bn_bits(m), guard;
    for (guard = 0; guard < 1000; guard++) {
        rnd(ctx, b, len);
        if (bits % 8) b[0] &= (uint8_t)((1u << (bits % 8)) - 1u);
        bn_from_be(r, b, len);
        if (!bn_is_zero(r) && bn_cmp(r, m) < 0) return;
    }
    bn_set(r, 1);
}

static const uint16_t k_small_primes[] = {
    3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61, 67, 71, 73, 79, 83, 89, 97, 101, 103, 107,
    109, 113, 127, 131, 137, 139, 149, 151, 157, 163, 167, 173, 179, 181, 191, 193, 197, 199, 211, 223, 227, 229,
    233, 239, 241, 251, 257, 263, 269, 271, 277, 281, 283, 293, 307, 311, 313, 317, 331, 337, 347, 349, 353, 359,
    367, 373, 379, 383, 389, 397, 401, 409, 419, 421, 431, 433, 439, 443, 449, 457, 461, 463, 467, 479, 487, 491,
    499, 503, 509, 521, 523, 541, 547, 557, 563, 569, 571, 577, 587, 593, 599, 601, 607, 613, 617, 619, 631, 641,
    643, 647, 653, 659, 661, 673, 677, 683, 691, 701, 709, 719, 727, 733, 739, 743, 751, 757, 761, 769, 773, 787,
    797, 809, 811, 821, 823, 827, 829, 839, 853, 857, 859, 863, 877, 881, 883, 887, 907, 911, 919, 929, 937, 941,
    947, 953, 967, 971, 977, 983, 991, 997
};
#define N_SMALL ((int)(sizeof(k_small_primes) / sizeof(k_small_primes[0])))

int bn_is_probable_prime(const pk_bn *a, int rounds, pk_rnd_fn rnd, void *ctx) {
    pk_mont c;
    pk_bn d, nm1, x, base, lim;
    int s = 0, i, k;
    if (a->n == 0) return 0;
    if (a->n == 1 && a->d[0] < 4) return a->d[0] >= 2;
    if (!bn_is_odd(a)) return 0;
    for (i = 0; i < N_SMALL; i++) {
        if (a->n == 1 && a->d[0] == k_small_primes[i]) return 1;
        if (bn_mod_u32(a, k_small_primes[i]) == 0) return 0;
    }
    bn_sub_u32(&nm1, a, 1);
    bn_copy(&d, &nm1);
    while (!bn_is_odd(&d)) { bn_shr(&d, &d, 1); s++; }
    if (!mont_init(&c, a)) return 0;
    bn_sub_u32(&lim, a, 3);          /* bases in [2, a-2] */
    for (k = 0; k < rounds; k++) {
        bn_random_below(&base, &lim, rnd, ctx);
        bn_add_u32(&base, &base, 1);
        bn_modexp(&x, &base, &d, a);
        if (bn_is_one(&x) || bn_cmp(&x, &nm1) == 0) continue;
        for (i = 1; i < s; i++) {
            bn_mulmod(&x, &x, &x, a);
            if (bn_cmp(&x, &nm1) == 0) break;
            if (bn_is_one(&x)) return 0;
        }
        if (i >= s) return 0;
    }
    return 1;
}

/* rounds for an error below 2^-100 after trial division (FIPS 186-5 C.1) */
static int mr_rounds(int bits) { return bits >= 1536 ? 4 : bits >= 1024 ? 5 : bits >= 512 ? 8 : bits >= 256 ? 16 : 40; }

int bn_random_prime(pk_bn *p, int bits, const pk_bn *e, pk_rnd_fn rnd, void *ctx) {
    uint8_t b[PK_LIMBS * 4];
    uint32_t len = (uint32_t)(bits + 7) / 8u, rems[N_SMALL];
    int tries, i, top = (bits - 1) % 8;
    if (bits < 16 || bits > PK_MAX_BITS) return 0;
    for (tries = 0; tries < 200; tries++) {
        int step;
        rnd(ctx, b, len);
        /* exactly bits bits with the top two set (p q has 2 bits bits), odd */
        b[0] &= (uint8_t)((2u << top) - 1u);
        b[0] |= (uint8_t)(1u << top);
        if (top) b[0] |= (uint8_t)(1u << (top - 1));
        else b[1] |= 0x80;
        b[len - 1] |= 1;
        bn_from_be(p, b, len);
        for (i = 0; i < N_SMALL; i++) rems[i] = bn_mod_u32(p, k_small_primes[i]);
        /* walk p, p+2, p+4, ... with the residues kept by addition */
        for (step = 0; step < 4096; step += 2) {
            int ok = 1;
            for (i = 0; i < N_SMALL; i++)
                if ((rems[i] + (uint32_t)step) % k_small_primes[i] == 0) { ok = 0; break; }
            if (ok) {
                pk_bn c, g, pm1;
                bn_add_u32(&c, p, (uint32_t)step);
                if (bn_bits(&c) != bits) break;
                bn_sub_u32(&pm1, &c, 1);
                bn_gcd(&g, &pm1, e);
                if (bn_is_one(&g) && bn_is_probable_prime(&c, mr_rounds(bits), rnd, ctx)) {
                    bn_copy(p, &c);
                    return 1;
                }
            }
        }
    }
    return 0;
}
