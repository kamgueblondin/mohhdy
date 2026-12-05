/* wf_jsec.c - Lot 152 (US-031): ECDSA and ECDH on the NIST prime curves
 * P-256, P-384 and P-521 (FIPS 186-5, SEC 1) for SubtleCrypto.
 *
 * The field arithmetic is Montgomery multiplication modulo p (wf_jsbn.c)
 * on Jacobian coordinates with the a = -3 doubling formula; scalars go
 * through a Montgomery ladder (the same operations for every bit). The
 * scalar arithmetic modulo the group order uses division, the inverses
 * Fermat's little theorem (the orders are prime). Points are checked on
 * the curve when decoded, compressed points (02/03 X) are lifted with
 * the square root a^((p+1)/4) (p = 3 mod 4 for the three curves).
 *
 * The working points live in static storage: the guest's user stack is
 * 64 KiB and the JavaScript engine is single-threaded. Freestanding C. */
#include "wf_jspk.h"

typedef struct { const char *p, *b, *gx, *gy, *n; int size, bits; } curve_def_t;

static const curve_def_t k_curves[4] = {
    { 0, 0, 0, 0, 0, 0, 0 },
    { "ffffffff00000001000000000000000000000000ffffffffffffffffffffffff",
      "5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b",
      "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296",
      "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5",
      "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551", 32, 256 },
    { "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffeffffffff0000000000000000ffffffff",
      "b3312fa7e23ee7e4988e056be3f82d19181d9c6efe8141120314088f5013875ac656398d8a2ed19d2a85c8edd3ec2aef",
      "aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7",
      "3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f",
      "ffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973", 48, 384 },
    { "1ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
      "51953eb9618e1c9a1f929a21a0b68540eea2da725b99b315f3b8b489918ef109e156193951ec7e937b1652c0bd3bb1bf073573df883d2c34f1ef451fd46b503f00",
      "c6858e06b70404e9cd9e3ecb662395b4429c648139053fb521f828af606b4d3dbaa14b5e77efe75928fe1dc127a2ffa8de3348b3c1856a429bf97e7e31c2e5bd66",
      "11839296a789a3bc0045c8a5fb42c7d1bd998f54449579b446817afbd17273e662c97ee72995ef42640c550b9013fad0761353c7086a272c24088be94769fd16650",
      "1fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffa51868783bf2f966b7fcc0148f709a5d03bb5c9b8899c47aebb6fb71e91386409", 66, 521 },
};

/* a curve ready for use: the Montgomery context of p, b and G in that form */
typedef struct { pk_mont f; pk_bn b, gx, gy, n, p, three; int ready; } curve_t;
static curve_t g_curve[4];

typedef struct { pk_bn x, y, z; int inf; } jpt;        /* Jacobian, Montgomery form */

static const curve_t *curve(int id) {
    curve_t *c;
    pk_bn t;
    if (id < PK_P256 || id > PK_P521) return 0;
    c = &g_curve[id];
    if (c->ready) return c;
    bn_from_hex(&c->p, k_curves[id].p);
    bn_from_hex(&c->n, k_curves[id].n);
    mont_init(&c->f, &c->p);
    bn_from_hex(&t, k_curves[id].b);
    mont_to(&c->f, &c->b, &t);
    bn_from_hex(&t, k_curves[id].gx);
    mont_to(&c->f, &c->gx, &t);
    bn_from_hex(&t, k_curves[id].gy);
    mont_to(&c->f, &c->gy, &t);
    bn_set(&t, 3);
    mont_to(&c->f, &c->three, &t);
    c->ready = 1;
    return c;
}

int ec_size(int id) { return id >= PK_P256 && id <= PK_P521 ? k_curves[id].size : 0; }
int ec_order_bits(int id) { return id >= PK_P256 && id <= PK_P521 ? k_curves[id].bits : 0; }

#define FMUL(c, r, a, b) mont_mul(&(c)->f, (r), (a), (b))
#define FADD(c, r, a, b) bn_addmod((r), (a), (b), &(c)->p)
#define FSUB(c, r, a, b) bn_submod((r), (a), (b), &(c)->p)

/* r = 2 p (dbl-2001-b, a = -3) */
static void jdbl(const curve_t *c, jpt *r, const jpt *p) {
    pk_bn delta, gamma, beta, alpha, t1, t2;
    if (p->inf || bn_is_zero(&p->y)) { r->inf = 1; return; }
    FMUL(c, &delta, &p->z, &p->z);
    FMUL(c, &gamma, &p->y, &p->y);
    FMUL(c, &beta, &p->x, &gamma);
    FSUB(c, &t1, &p->x, &delta);
    FADD(c, &t2, &p->x, &delta);
    FMUL(c, &alpha, &t1, &t2);
    FMUL(c, &alpha, &alpha, &c->three);
    /* z3 = (y + z)^2 - gamma - delta */
    FADD(c, &t1, &p->y, &p->z);
    FMUL(c, &t1, &t1, &t1);
    FSUB(c, &t1, &t1, &gamma);
    FSUB(c, &r->z, &t1, &delta);
    /* x3 = alpha^2 - 8 beta */
    FADD(c, &t2, &beta, &beta);
    FADD(c, &t2, &t2, &t2);              /* 4 beta */
    FMUL(c, &t1, &alpha, &alpha);
    FSUB(c, &r->x, &t1, &t2);
    FADD(c, &t2, &t2, &t2);              /* 8 beta */
    FSUB(c, &r->x, &t1, &t2);
    /* y3 = alpha (4 beta - x3) - 8 gamma^2 */
    FADD(c, &t2, &beta, &beta);
    FADD(c, &t2, &t2, &t2);
    FSUB(c, &t2, &t2, &r->x);
    FMUL(c, &t1, &alpha, &t2);
    FMUL(c, &gamma, &gamma, &gamma);
    FADD(c, &gamma, &gamma, &gamma);
    FADD(c, &gamma, &gamma, &gamma);
    FADD(c, &gamma, &gamma, &gamma);
    FSUB(c, &r->y, &t1, &gamma);
    r->inf = 0;
}

/* r = p + q (add-2007-bl); r may be p or q */
static void jadd(const curve_t *c, jpt *r, const jpt *p, const jpt *q) {
    pk_bn z1z1, z2z2, u1, u2, s1, s2, h, rr, t;
    if (p->inf) { *r = *q; return; }
    if (q->inf) { *r = *p; return; }
    FMUL(c, &z1z1, &p->z, &p->z);
    FMUL(c, &z2z2, &q->z, &q->z);
    FMUL(c, &u1, &p->x, &z2z2);
    FMUL(c, &u2, &q->x, &z1z1);
    FMUL(c, &s1, &p->y, &q->z);
    FMUL(c, &s1, &s1, &z2z2);
    FMUL(c, &s2, &q->y, &p->z);
    FMUL(c, &s2, &s2, &z1z1);
    if (bn_cmp(&u1, &u2) == 0) {
        if (bn_cmp(&s1, &s2) == 0) { jpt d = *p; jdbl(c, r, &d); return; }
        r->inf = 1;
        return;
    }
    FSUB(c, &h, &u2, &u1);
    FSUB(c, &rr, &s2, &s1);
    {
        pk_bn h2, h3, v, x3, y3, z3;
        FMUL(c, &h2, &h, &h);
        FMUL(c, &h3, &h2, &h);
        FMUL(c, &v, &u1, &h2);
        FMUL(c, &x3, &rr, &rr);
        FSUB(c, &x3, &x3, &h3);
        FSUB(c, &x3, &x3, &v);
        FSUB(c, &x3, &x3, &v);
        FSUB(c, &t, &v, &x3);
        FMUL(c, &y3, &rr, &t);
        FMUL(c, &t, &s1, &h3);
        FSUB(c, &y3, &y3, &t);
        FMUL(c, &z3, &p->z, &q->z);
        FMUL(c, &z3, &z3, &h);
        bn_copy(&r->x, &x3);
        bn_copy(&r->y, &y3);
        bn_copy(&r->z, &z3);
        r->inf = 0;
    }
}

static jpt g_r0, g_r1, g_tp;

/* r = k p (Montgomery ladder over the order's bit length) */
static void jmul(const curve_t *c, jpt *r, const pk_bn *k, const jpt *p) {
    int i, bits = bn_bits(&c->n);
    g_r0.inf = 1;
    g_r1 = *p;
    for (i = bits; i >= 0; i--) {
        if (bn_bit(k, i)) {
            jadd(c, &g_r0, &g_r0, &g_r1);
            g_tp = g_r1;
            jdbl(c, &g_r1, &g_tp);
        } else {
            jadd(c, &g_r1, &g_r0, &g_r1);
            g_tp = g_r0;
            jdbl(c, &g_r0, &g_tp);
        }
    }
    *r = g_r0;
}

/* affine x, y (plain integers) of a Jacobian point; 0 at infinity */
static int affine(const curve_t *c, const jpt *p, pk_bn *x, pk_bn *y) {
    pk_bn zi, z2, z3, t, e;
    if (p->inf) return 0;
    mont_from(&c->f, &t, &p->z);
    bn_sub_u32(&e, &c->p, 2);
    bn_modexp(&t, &t, &e, &c->p);
    mont_to(&c->f, &zi, &t);
    FMUL(c, &z2, &zi, &zi);
    FMUL(c, &z3, &z2, &zi);
    FMUL(c, &t, &p->x, &z2);
    mont_from(&c->f, x, &t);
    FMUL(c, &t, &p->y, &z3);
    mont_from(&c->f, y, &t);
    return 1;
}

static void base_point(const curve_t *c, jpt *g) {
    bn_copy(&g->x, &c->gx);
    bn_copy(&g->y, &c->gy);
    bn_copy(&g->z, &c->f.one);
    g->inf = 0;
}

/* y^2 = x^3 - 3x + b for plain x, y < p */
static int on_curve(const curve_t *c, const pk_bn *x, const pk_bn *y) {
    pk_bn mx, my, l, r, t;
    if (bn_cmp(x, &c->p) >= 0 || bn_cmp(y, &c->p) >= 0) return 0;
    mont_to(&c->f, &mx, x);
    mont_to(&c->f, &my, y);
    FMUL(c, &l, &my, &my);
    FMUL(c, &r, &mx, &mx);
    FMUL(c, &r, &r, &mx);
    FMUL(c, &t, &mx, &c->three);
    FSUB(c, &r, &r, &t);
    FADD(c, &r, &r, &c->b);
    return bn_cmp(&l, &r) == 0;
}

static int load_xy(const curve_t *c, int id, const uint8_t *xy, jpt *p) {
    pk_bn x, y;
    int sz = k_curves[id].size;
    bn_from_be(&x, xy, (uint32_t)sz);
    bn_from_be(&y, xy + sz, (uint32_t)sz);
    if (!on_curve(c, &x, &y)) return 0;
    mont_to(&c->f, &p->x, &x);
    mont_to(&c->f, &p->y, &y);
    bn_copy(&p->z, &c->f.one);
    p->inf = 0;
    return 1;
}

static void store_xy(int id, const pk_bn *x, const pk_bn *y, uint8_t *xy) {
    int sz = k_curves[id].size;
    bn_to_be(x, xy, (uint32_t)sz);
    bn_to_be(y, xy + sz, (uint32_t)sz);
}

int ec_point_valid(int id, const uint8_t *xy) {
    const curve_t *c = curve(id);
    jpt p;
    return c && load_xy(c, id, xy, &p);
}

static jpt g_pt, g_q;

int ec_public(int id, const uint8_t *d, uint8_t *xy) {
    const curve_t *c = curve(id);
    pk_bn k, x, y;
    if (!c) return 0;
    bn_from_be(&k, d, (uint32_t)k_curves[id].size);
    if (bn_is_zero(&k) || bn_cmp(&k, &c->n) >= 0) return 0;
    base_point(c, &g_pt);
    jmul(c, &g_q, &k, &g_pt);
    if (!affine(c, &g_q, &x, &y)) return 0;
    store_xy(id, &x, &y, xy);
    return 1;
}

int ec_generate(int id, uint8_t *d, uint8_t *xy, pk_rnd_fn rnd, void *ctx) {
    const curve_t *c = curve(id);
    pk_bn k;
    if (!c) return 0;
    bn_random_below(&k, &c->n, rnd, ctx);
    bn_to_be(&k, d, (uint32_t)k_curves[id].size);
    return ec_public(id, d, xy);
}

int ec_decode_point(int id, const uint8_t *in, uint32_t n, uint8_t *xy) {
    const curve_t *c = curve(id);
    uint32_t sz = (uint32_t)ec_size(id), i;
    if (!c || n == 0) return 0;
    if (in[0] == 4 && n == 1 + 2 * sz) {
        for (i = 0; i < 2 * sz; i++) xy[i] = in[1 + i];
        return ec_point_valid(id, xy);
    }
    if ((in[0] == 2 || in[0] == 3) && n == 1 + sz) {
        pk_bn x, mx, r, t, e, y;
        bn_from_be(&x, in + 1, sz);
        if (bn_cmp(&x, &c->p) >= 0) return 0;
        mont_to(&c->f, &mx, &x);
        FMUL(c, &r, &mx, &mx);
        FMUL(c, &r, &r, &mx);
        FMUL(c, &t, &mx, &c->three);
        FSUB(c, &r, &r, &t);
        FADD(c, &r, &r, &c->b);
        mont_from(&c->f, &t, &r);              /* x^3 - 3x + b */
        bn_add_u32(&e, &c->p, 1);
        bn_shr(&e, &e, 2);
        bn_modexp(&y, &t, &e, &c->p);
        if (bn_is_odd(&y) != (in[0] == 3)) {
            if (bn_is_zero(&y)) return 0;
            bn_sub(&y, &c->p, &y);
        }
        store_xy(id, &x, &y, xy);
        return ec_point_valid(id, xy);
    }
    return 0;
}

/* the digest as an integer, cut to the order's bit length (SEC 1 4.1.3) */
static void digest_int(const curve_t *c, int id, const uint8_t *dig, uint32_t dl, pk_bn *e) {
    int bits = k_curves[id].bits;
    if (dl > (uint32_t)(bits + 7) / 8u) dl = (uint32_t)(bits + 7) / 8u;
    bn_from_be(e, dig, dl);
    if ((int)dl * 8 > bits) bn_shr(e, e, (int)dl * 8 - bits);
    (void)c;
}

int ecdsa_sign(int id, const uint8_t *d, const uint8_t *dig, uint32_t dl, uint8_t *sig, pk_rnd_fn rnd, void *ctx) {
    const curve_t *c = curve(id);
    pk_bn k, e, priv, r, s, x, y, ki, nm2;
    int guard, sz = ec_size(id);
    if (!c) return 0;
    bn_from_be(&priv, d, (uint32_t)sz);
    if (bn_is_zero(&priv) || bn_cmp(&priv, &c->n) >= 0) return 0;
    digest_int(c, id, dig, dl, &e);
    bn_mod(&e, &e, &c->n);
    bn_sub_u32(&nm2, &c->n, 2);
    for (guard = 0; guard < 64; guard++) {
        bn_random_below(&k, &c->n, rnd, ctx);
        base_point(c, &g_pt);
        jmul(c, &g_q, &k, &g_pt);
        if (!affine(c, &g_q, &x, &y)) continue;
        bn_mod(&r, &x, &c->n);
        if (bn_is_zero(&r)) continue;
        bn_modexp(&ki, &k, &nm2, &c->n);
        bn_mulmod(&s, &r, &priv, &c->n);
        bn_addmod(&s, &s, &e, &c->n);
        bn_mulmod(&s, &s, &ki, &c->n);
        if (bn_is_zero(&s)) continue;
        bn_to_be(&r, sig, (uint32_t)sz);
        bn_to_be(&s, sig + sz, (uint32_t)sz);
        return 1;
    }
    return 0;
}

int ecdsa_verify(int id, const uint8_t *xy, const uint8_t *dig, uint32_t dl, const uint8_t *sig, uint32_t sl) {
    const curve_t *c = curve(id);
    pk_bn r, s, e, w, u1, u2, x, y, nm2;
    int sz = ec_size(id);
    if (!c || sl != (uint32_t)(2 * sz)) return 0;
    bn_from_be(&r, sig, (uint32_t)sz);
    bn_from_be(&s, sig + sz, (uint32_t)sz);
    if (bn_is_zero(&r) || bn_is_zero(&s) || bn_cmp(&r, &c->n) >= 0 || bn_cmp(&s, &c->n) >= 0) return 0;
    if (!load_xy(c, id, xy, &g_q)) return 0;
    digest_int(c, id, dig, dl, &e);
    bn_mod(&e, &e, &c->n);
    bn_sub_u32(&nm2, &c->n, 2);
    bn_modexp(&w, &s, &nm2, &c->n);
    bn_mulmod(&u1, &e, &w, &c->n);
    bn_mulmod(&u2, &r, &w, &c->n);
    {
        static jpt a, b;
        base_point(c, &g_pt);
        jmul(c, &a, &u1, &g_pt);
        jmul(c, &b, &u2, &g_q);
        jadd(c, &a, &a, &b);
        if (!affine(c, &a, &x, &y)) return 0;
    }
    bn_mod(&x, &x, &c->n);
    return bn_cmp(&x, &r) == 0;
}

int ecdh_shared(int id, const uint8_t *d, const uint8_t *peer_xy, uint8_t *out) {
    const curve_t *c = curve(id);
    pk_bn k, x, y;
    int sz = ec_size(id);
    if (!c) return 0;
    bn_from_be(&k, d, (uint32_t)sz);
    if (bn_is_zero(&k) || bn_cmp(&k, &c->n) >= 0) return 0;
    if (!load_xy(c, id, peer_xy, &g_pt)) return 0;
    jmul(c, &g_q, &k, &g_pt);
    if (!affine(c, &g_q, &x, &y)) return 0;
    bn_to_be(&x, out, (uint32_t)sz);
    return 1;
}
