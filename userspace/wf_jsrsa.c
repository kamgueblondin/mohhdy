/* wf_jsrsa.c - Lot 152 (US-031): RSA for SubtleCrypto (RFC 8017):
 * RSASSA-PKCS1-v1_5, RSASSA-PSS and RSAES-OAEP with SHA-1, SHA-256,
 * SHA-384 and SHA-512 (js_hash_* of wf_jscrypto.c), and key generation.
 *
 * Private operations use the Chinese remainder theorem (dp, dq, qi) and
 * check the result with the public exponent before it leaves (a fault
 * gives no signature). Key generation draws two primes of half the
 * modulus length with the top two bits set, so n has exactly the
 * requested length, and d = e^-1 mod lcm(p-1, q-1) as in FIPS 186-5.
 * Moduli from 512 to 4096 bits (a guest bound; browsers refuse less
 * than 1024 for generation in some engines, node does not), public
 * exponents odd and at least 3. Freestanding C. */
#include "wf_jspk.h"
#include "wf_jsi.h"

static void zcpy(uint8_t *d, const uint8_t *s, uint32_t n) { uint32_t i; for (i = 0; i < n; i++) d[i] = s[i]; }
static void zset(uint8_t *d, uint8_t v, uint32_t n) { uint32_t i; for (i = 0; i < n; i++) d[i] = v; }

int rsa_bytes(const pk_rsa *k) { return (bn_bits(&k->n) + 7) / 8; }

int rsa_check(const pk_rsa *k) {
    int bits = bn_bits(&k->n);
    if (bits < 256 || bits > PK_MAX_BITS) return 0;
    if (!bn_is_odd(&k->n) || !bn_is_odd(&k->e) || bn_bits(&k->e) < 2 || bn_cmp(&k->e, &k->n) >= 0) return 0;
    return 1;
}

int rsa_complete(pk_rsa *k) {
    pk_bn pm1, qm1, t;
    if (bn_is_zero(&k->p) || bn_is_zero(&k->q)) return 0;
    if (!bn_mul(&t, &k->p, &k->q) || bn_cmp(&t, &k->n) != 0) return 0;
    bn_sub_u32(&pm1, &k->p, 1);
    bn_sub_u32(&qm1, &k->q, 1);
    bn_mod(&k->dp, &k->d, &pm1);
    bn_mod(&k->dq, &k->d, &qm1);
    if (!bn_modinv(&k->qi, &k->q, &k->p)) return 0;
    k->bits = bn_bits(&k->n);
    k->priv = 1;
    return 1;
}

int rsa_generate(pk_rsa *k, int bits, const pk_bn *e, pk_rnd_fn rnd, void *ctx) {
    pk_bn pm1, qm1, g, lam, t;
    int tries;
    if (bits < 512 || bits > PK_MAX_BITS || bits % 16) return 0;
    if (!bn_is_odd(e) || bn_bits(e) < 2) return 0;
    for (tries = 0; tries < 16; tries++) {
        if (!bn_random_prime(&k->p, bits / 2, e, rnd, ctx)) return 0;
        if (!bn_random_prime(&k->q, bits / 2, e, rnd, ctx)) return 0;
        if (bn_cmp(&k->p, &k->q) == 0) continue;
        if (bn_cmp(&k->p, &k->q) < 0) { bn_copy(&t, &k->p); bn_copy(&k->p, &k->q); bn_copy(&k->q, &t); }
        /* |p - q| > 2^(bits/2 - 100) (FIPS 186-5 A.1.3) */
        bn_sub(&t, &k->p, &k->q);
        if (bn_bits(&t) <= bits / 2 - 100) continue;
        bn_mul(&k->n, &k->p, &k->q);
        if (bn_bits(&k->n) != bits) continue;
        bn_sub_u32(&pm1, &k->p, 1);
        bn_sub_u32(&qm1, &k->q, 1);
        bn_gcd(&g, &pm1, &qm1);
        bn_mul(&t, &pm1, &qm1);
        bn_divmod(&lam, 0, &t, &g);
        if (!bn_modinv(&k->d, e, &lam)) continue;
        if (bn_bits(&k->d) <= bits / 2) continue;
        bn_copy(&k->e, e);
        return rsa_complete(k);
    }
    return 0;
}

/* m^e mod n */
static void rsa_public_op(const pk_rsa *k, pk_bn *r, const pk_bn *m) { bn_modexp(r, m, &k->e, &k->n); }

/* c^d mod n by the CRT, checked with the public exponent; 0 on a fault */
static int rsa_private_op(const pk_rsa *k, pk_bn *r, const pk_bn *c) {
    pk_bn m1, m2, h, chk;
    if (!k->priv) return 0;
    if (!bn_is_zero(&k->p) && !bn_is_zero(&k->dp)) {
        bn_modexp(&m1, c, &k->dp, &k->p);
        bn_modexp(&m2, c, &k->dq, &k->q);
        bn_mod(&h, &m2, &k->p);
        bn_submod(&h, &m1, &h, &k->p);
        bn_mulmod(&h, &h, &k->qi, &k->p);
        bn_mul(&h, &h, &k->q);
        bn_add(r, &h, &m2);
    } else bn_modexp(r, c, &k->d, &k->n);
    rsa_public_op(k, &chk, r);
    return bn_cmp(&chk, c) == 0;
}

/* ---- hashes and MGF1 ---- */

static int hash_buf(int alg, const uint8_t *a, uint32_t an, const uint8_t *b, uint32_t bn, const uint8_t *c, uint32_t cn,
                    uint8_t *out) {
    js_hash_t h;
    js_hash_init(&h, alg);
    if (an) js_hash_update(&h, a, an);
    if (bn) js_hash_update(&h, b, bn);
    if (cn) js_hash_update(&h, c, cn);
    return js_hash_final(&h, out);
}

/* mask ^= MGF1(seed) over n bytes */
static void mgf1_xor(int alg, const uint8_t *seed, uint32_t sl, uint8_t *mask, uint32_t n) {
    uint8_t ctr[4], h[64];
    uint32_t done = 0, c = 0, i;
    int hl = js_hash_size(alg);
    while (done < n) {
        ctr[0] = (uint8_t)(c >> 24);
        ctr[1] = (uint8_t)(c >> 16);
        ctr[2] = (uint8_t)(c >> 8);
        ctr[3] = (uint8_t)c;
        hash_buf(alg, seed, sl, ctr, 4, 0, 0, h);
        for (i = 0; i < (uint32_t)hl && done < n; i++) mask[done++] ^= h[i];
        c++;
    }
}

/* ---- EMSA-PKCS1-v1_5 (RFC 8017 9.2) ---- */

static const uint8_t k_di_sha1[] = { 0x30, 0x21, 0x30, 0x09, 0x06, 0x05, 0x2b, 0x0e, 0x03, 0x02, 0x1a, 0x05, 0x00, 0x04, 0x14 };
static const uint8_t k_di_sha256[] = { 0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20 };
static const uint8_t k_di_sha384[] = { 0x30, 0x41, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x02, 0x05, 0x00, 0x04, 0x30 };
static const uint8_t k_di_sha512[] = { 0x30, 0x51, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x03, 0x05, 0x00, 0x04, 0x40 };

static int pkcs1_encode(int hash, const uint8_t *dig, uint8_t *em, uint32_t emlen) {
    const uint8_t *di;
    uint32_t dil, hl = (uint32_t)js_hash_size(hash), t;
    switch (hash) {
    case 1: di = k_di_sha1; dil = sizeof(k_di_sha1); break;
    case 2: di = k_di_sha256; dil = sizeof(k_di_sha256); break;
    case 3: di = k_di_sha384; dil = sizeof(k_di_sha384); break;
    case 4: di = k_di_sha512; dil = sizeof(k_di_sha512); break;
    default: return 0;
    }
    t = dil + hl;
    if (emlen < t + 11) return 0;
    em[0] = 0;
    em[1] = 1;
    zset(em + 2, 0xff, emlen - t - 3);
    em[emlen - t - 1] = 0;
    zcpy(em + emlen - t, di, dil);
    zcpy(em + emlen - hl, dig, hl);
    return 1;
}

static uint8_t g_em[PK_MAX_BITS / 8], g_em2[PK_MAX_BITS / 8];

int rsa_pkcs1_sign(const pk_rsa *k, int hash, const uint8_t *dig, uint8_t *sig) {
    uint32_t kl = (uint32_t)rsa_bytes(k);
    pk_bn m, s;
    if (!pkcs1_encode(hash, dig, g_em, kl)) return 0;
    bn_from_be(&m, g_em, kl);
    if (!rsa_private_op(k, &s, &m)) return 0;
    return bn_to_be(&s, sig, kl);
}

int rsa_pkcs1_verify(const pk_rsa *k, int hash, const uint8_t *dig, const uint8_t *sig, uint32_t sl) {
    uint32_t kl = (uint32_t)rsa_bytes(k), i;
    uint8_t diff = 0;
    pk_bn s, m;
    if (sl != kl) return 0;
    bn_from_be(&s, sig, sl);
    if (bn_cmp(&s, &k->n) >= 0) return 0;
    rsa_public_op(k, &m, &s);
    if (!bn_to_be(&m, g_em2, kl)) return 0;
    if (!pkcs1_encode(hash, dig, g_em, kl)) return 0;
    for (i = 0; i < kl; i++) diff |= (uint8_t)(g_em[i] ^ g_em2[i]);
    return diff == 0;
}

/* ---- EMSA-PSS (RFC 8017 9.1) ---- */

int rsa_pss_sign(const pk_rsa *k, int hash, const uint8_t *dig, uint32_t salt, uint8_t *sig, pk_rnd_fn rnd, void *ctx) {
    uint32_t kl = (uint32_t)rsa_bytes(k), embits = (uint32_t)bn_bits(&k->n) - 1, emlen = (embits + 7) / 8;
    uint32_t hl = (uint32_t)js_hash_size(hash), dbl, i;
    uint8_t salt_b[512], h[64], zeros[8];
    pk_bn m, s;
    if (emlen < hl + salt + 2 || emlen > sizeof(g_em) || salt > sizeof(salt_b)) return 0;
    rnd(ctx, salt_b, salt);
    zset(zeros, 0, 8);
    {
        js_hash_t hh;
        js_hash_init(&hh, hash);
        js_hash_update(&hh, zeros, 8);
        js_hash_update(&hh, dig, hl);
        if (salt) js_hash_update(&hh, salt_b, salt);
        js_hash_final(&hh, h);
    }
    dbl = emlen - hl - 1;
    if (dbl < salt + 1 || dbl > sizeof(g_em)) return 0;
    zset(g_em, 0, dbl);
    g_em[dbl - salt - 1] = 1;
    zcpy(g_em + dbl - salt, salt_b, salt);
    mgf1_xor(hash, h, hl, g_em, dbl);
    g_em[0] &= (uint8_t)(0xffu >> (8 * emlen - embits));
    zcpy(g_em + dbl, h, hl);
    g_em[emlen - 1] = 0xbc;
    bn_from_be(&m, g_em, emlen);
    if (!rsa_private_op(k, &s, &m)) return 0;
    i = bn_to_be(&s, sig, kl);
    return (int)i;
}

int rsa_pss_verify(const pk_rsa *k, int hash, const uint8_t *dig, uint32_t salt, const uint8_t *sig, uint32_t sl) {
    uint32_t kl = (uint32_t)rsa_bytes(k), embits = (uint32_t)bn_bits(&k->n) - 1, emlen = (embits + 7) / 8;
    uint32_t hl = (uint32_t)js_hash_size(hash), dbl, i;
    uint8_t h2[64], zeros[8];
    pk_bn s, m;
    if (sl != kl) return 0;
    bn_from_be(&s, sig, sl);
    if (bn_cmp(&s, &k->n) >= 0) return 0;
    rsa_public_op(k, &m, &s);
    if (!bn_to_be(&m, g_em, emlen)) return 0;
    if (emlen < hl + salt + 2 || g_em[emlen - 1] != 0xbc) return 0;
    dbl = emlen - hl - 1;
    if (g_em[0] & (uint8_t)~(0xffu >> (8 * emlen - embits))) return 0;
    zcpy(g_em2, g_em + dbl, hl);                /* H */
    mgf1_xor(hash, g_em2, hl, g_em, dbl);
    g_em[0] &= (uint8_t)(0xffu >> (8 * emlen - embits));
    for (i = 0; i < dbl - salt - 1; i++) if (g_em[i]) return 0;
    if (g_em[dbl - salt - 1] != 1) return 0;
    zset(zeros, 0, 8);
    {
        js_hash_t hh;
        js_hash_init(&hh, hash);
        js_hash_update(&hh, zeros, 8);
        js_hash_update(&hh, dig, hl);
        if (salt) js_hash_update(&hh, g_em + dbl - salt, salt);
        js_hash_final(&hh, h2);
    }
    {
        uint8_t diff = 0;
        for (i = 0; i < hl; i++) diff |= (uint8_t)(h2[i] ^ g_em2[i]);
        return diff == 0;
    }
}

/* ---- RSAES-OAEP (RFC 8017 7.1) ---- */

int rsa_oaep_encrypt(const pk_rsa *k, int hash, const uint8_t *label, uint32_t ll, const uint8_t *msg, uint32_t ml,
                     uint8_t *out, pk_rnd_fn rnd, void *ctx) {
    uint32_t kl = (uint32_t)rsa_bytes(k), hl = (uint32_t)js_hash_size(hash), dbl;
    pk_bn m, c;
    if (kl < 2 * hl + 2 || ml > kl - 2 * hl - 2) return 0;
    dbl = kl - hl - 1;
    g_em[0] = 0;
    hash_buf(hash, label, ll, 0, 0, 0, 0, g_em + 1 + hl);         /* lHash */
    zset(g_em + 1 + 2 * hl, 0, dbl - hl - ml - 1);
    g_em[kl - ml - 1] = 1;
    zcpy(g_em + kl - ml, msg, ml);
    rnd(ctx, g_em + 1, hl);                                      /* seed */
    mgf1_xor(hash, g_em + 1, hl, g_em + 1 + hl, dbl);
    mgf1_xor(hash, g_em + 1 + hl, dbl, g_em + 1, hl);
    bn_from_be(&m, g_em, kl);
    rsa_public_op(k, &c, &m);
    return bn_to_be(&c, out, kl) ? (int)kl : 0;
}

int rsa_oaep_decrypt(const pk_rsa *k, int hash, const uint8_t *label, uint32_t ll, const uint8_t *ct, uint32_t cl,
                     uint8_t *out) {
    uint32_t kl = (uint32_t)rsa_bytes(k), hl = (uint32_t)js_hash_size(hash), dbl, i, idx = 0, found = 0;
    uint8_t lh[64], bad = 0;
    pk_bn c, m;
    if (cl != kl || kl < 2 * hl + 2) return -1;
    bn_from_be(&c, ct, cl);
    if (bn_cmp(&c, &k->n) >= 0) return -1;
    if (!rsa_private_op(k, &m, &c)) return -1;
    if (!bn_to_be(&m, g_em, kl)) return -1;
    dbl = kl - hl - 1;
    mgf1_xor(hash, g_em + 1 + hl, dbl, g_em + 1, hl);
    mgf1_xor(hash, g_em + 1, hl, g_em + 1 + hl, dbl);
    hash_buf(hash, label, ll, 0, 0, 0, 0, lh);
    bad |= g_em[0];
    for (i = 0; i < hl; i++) bad |= (uint8_t)(lh[i] ^ g_em[1 + hl + i]);
    /* the 01 separator after the zero padding, scanned to the end */
    for (i = 1 + 2 * hl; i < kl; i++) {
        uint8_t b = g_em[i];
        if (!found) {
            if (b == 1) { found = 1; idx = i + 1; }
            else if (b != 0) bad = 1;
        }
    }
    if (bad || !found) return -1;
    zcpy(out, g_em + idx, kl - idx);
    return (int)(kl - idx);
}
