/* wf_jspk.h - Lot 152 (US-031): the public-key arithmetic behind
 * SubtleCrypto (wf_jssubtle.c): big integers (wf_jsbn.c), the NIST prime
 * curves and Curve25519 (wf_jsec.c), RSA (wf_jsrsa.c) and the DER forms
 * of the keys (wf_jsasn1.c). Freestanding C, no allocation: every number
 * is a fixed array of 32-bit limbs on the caller's side. */
#ifndef WF_JSPK_H
#define WF_JSPK_H

#include <stdint.h>

/* ---- big integers (wf_jsbn.c) ---- */

#define PK_MAX_BITS 4096
#define PK_LIMBS (PK_MAX_BITS / 32 + 4)       /* room for a carry and the curves' 521 bits */

/* an unsigned integer: limbs little end first, n used (no high zero limb) */
typedef struct { int n; uint32_t d[PK_LIMBS]; } pk_bn;

void bn_zero(pk_bn *a);
void bn_set(pk_bn *a, uint32_t v);
void bn_copy(pk_bn *r, const pk_bn *a);
int bn_from_be(pk_bn *a, const uint8_t *b, uint32_t len);      /* 0 when it does not fit */
int bn_to_be(const pk_bn *a, uint8_t *b, uint32_t len);        /* 0 when it does not fit len bytes */
uint32_t bn_bytes(const pk_bn *a);                             /* minimal big-endian length (0 for 0) */
int bn_from_hex(pk_bn *a, const char *hex);
int bn_bits(const pk_bn *a);
int bn_bit(const pk_bn *a, int i);
int bn_cmp(const pk_bn *a, const pk_bn *b);
int bn_is_zero(const pk_bn *a);
int bn_is_one(const pk_bn *a);
int bn_is_odd(const pk_bn *a);
void bn_add(pk_bn *r, const pk_bn *a, const pk_bn *b);
void bn_sub(pk_bn *r, const pk_bn *a, const pk_bn *b);         /* a >= b */
void bn_add_u32(pk_bn *r, const pk_bn *a, uint32_t v);
void bn_sub_u32(pk_bn *r, const pk_bn *a, uint32_t v);         /* a >= v */
void bn_shr(pk_bn *r, const pk_bn *a, int bits);
void bn_shl(pk_bn *r, const pk_bn *a, int bits);               /* the result must fit */
uint32_t bn_mod_u32(const pk_bn *a, uint32_t m);
int bn_mul(pk_bn *r, const pk_bn *a, const pk_bn *b);          /* 0 when the product does not fit */
/* r = (the integer of limbs a[0..an-1]) mod m, m > 0; a may be twice as long */
void bn_mod_raw(pk_bn *r, const uint32_t *a, int an, const pk_bn *m);
void bn_mod(pk_bn *r, const pk_bn *a, const pk_bn *m);
void bn_divmod(pk_bn *q, pk_bn *r, const pk_bn *a, const pk_bn *m);   /* q or r may be 0 */
void bn_mulmod(pk_bn *r, const pk_bn *a, const pk_bn *b, const pk_bn *m);
void bn_addmod(pk_bn *r, const pk_bn *a, const pk_bn *b, const pk_bn *m);   /* a, b < m */
void bn_submod(pk_bn *r, const pk_bn *a, const pk_bn *b, const pk_bn *m);   /* a, b < m */
int bn_modinv(pk_bn *r, const pk_bn *a, const pk_bn *m);       /* 0 when gcd(a, m) != 1 */
void bn_gcd(pk_bn *r, const pk_bn *a, const pk_bn *b);

/* Montgomery arithmetic modulo an odd m */
typedef struct { pk_bn m, rr, one; uint32_t minv; int n; } pk_mont;
int mont_init(pk_mont *c, const pk_bn *m);                     /* 0 when m is even or 1 */
void mont_mul(const pk_mont *c, pk_bn *r, const pk_bn *a, const pk_bn *b);
void mont_to(const pk_mont *c, pk_bn *r, const pk_bn *a);      /* a < m */
void mont_from(const pk_mont *c, pk_bn *r, const pk_bn *a);
void bn_modexp(pk_bn *r, const pk_bn *a, const pk_bn *e, const pk_bn *m);   /* m odd; a any */

/* a random integer in [1, m-1] (rnd fills bytes) */
typedef void (*pk_rnd_fn)(void *ctx, uint8_t *out, uint32_t n);
void bn_random_below(pk_bn *r, const pk_bn *m, pk_rnd_fn rnd, void *ctx);
int bn_is_probable_prime(const pk_bn *a, int rounds, pk_rnd_fn rnd, void *ctx);
/* a random prime of exactly bits bits (top two bits set) with gcd(p-1, e)
 * = 1; 0 when the work bound was reached */
int bn_random_prime(pk_bn *p, int bits, const pk_bn *e, pk_rnd_fn rnd, void *ctx);

/* ---- elliptic curves (wf_jsec.c) ---- */

enum { PK_P256 = 1, PK_P384 = 2, PK_P521 = 3 };
int ec_size(int curve);                                        /* field bytes: 32, 48, 66 */
int ec_order_bits(int curve);
/* the public point (X||Y, 2 * size bytes) of a private scalar d (size bytes);
 * 0 when d is 0 or not below the order */
int ec_public(int curve, const uint8_t *d, uint8_t *xy);
/* a new private scalar and its point */
int ec_generate(int curve, uint8_t *d, uint8_t *xy, pk_rnd_fn rnd, void *ctx);
/* decode an uncompressed (04 X Y) or compressed (02/03 X) point into X||Y,
 * checked on the curve; 0 otherwise */
int ec_decode_point(int curve, const uint8_t *in, uint32_t n, uint8_t *xy);
int ec_point_valid(int curve, const uint8_t *xy);
/* ECDSA over a digest (any length; the leftmost order bits are used):
 * sig is r||s, 2 * size bytes */
int ecdsa_sign(int curve, const uint8_t *d, const uint8_t *dig, uint32_t dl, uint8_t *sig, pk_rnd_fn rnd, void *ctx);
int ecdsa_verify(int curve, const uint8_t *xy, const uint8_t *dig, uint32_t dl, const uint8_t *sig, uint32_t sl);
/* ECDH: the X coordinate of d * peer; 0 for the point at infinity */
int ecdh_shared(int curve, const uint8_t *d, const uint8_t *peer_xy, uint8_t *x);

/* Curve25519 (RFC 7748) and Ed25519 (RFC 8032) */
void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]);
void x25519_base(uint8_t out[32], const uint8_t scalar[32]);
void ed25519_public(uint8_t pub[32], const uint8_t seed[32]);
void ed25519_sign(uint8_t sig[64], const uint8_t *m, uint32_t n, const uint8_t seed[32], const uint8_t pub[32]);
int ed25519_verify(const uint8_t sig[64], const uint8_t *m, uint32_t n, const uint8_t pub[32]);
int ed25519_point_valid(const uint8_t pub[32]);

/* ---- RSA (wf_jsrsa.c) ---- */

typedef struct { pk_bn n, e, d, p, q, dp, dq, qi; int bits, priv; } pk_rsa;
/* hash ids are those of js_hash_init: 1 SHA-1, 2 SHA-256, 3 SHA-384, 4 SHA-512 */
int rsa_generate(pk_rsa *k, int bits, const pk_bn *e, pk_rnd_fn rnd, void *ctx);
int rsa_check(const pk_rsa *k);                                /* sizes and the public exponent */
int rsa_complete(pk_rsa *k);                                   /* dp, dq, qi from p, q, d */
int rsa_pkcs1_sign(const pk_rsa *k, int hash, const uint8_t *dig, uint8_t *sig);
int rsa_pkcs1_verify(const pk_rsa *k, int hash, const uint8_t *dig, const uint8_t *sig, uint32_t sl);
int rsa_pss_sign(const pk_rsa *k, int hash, const uint8_t *dig, uint32_t salt, uint8_t *sig, pk_rnd_fn rnd, void *ctx);
int rsa_pss_verify(const pk_rsa *k, int hash, const uint8_t *dig, uint32_t salt, const uint8_t *sig, uint32_t sl);
/* OAEP: out is k bytes; the encryption gives k (0 when the message is too
 * long), the decryption the message length, or -1 */
int rsa_oaep_encrypt(const pk_rsa *k, int hash, const uint8_t *label, uint32_t ll, const uint8_t *m, uint32_t ml,
                     uint8_t *out, pk_rnd_fn rnd, void *ctx);
int rsa_oaep_decrypt(const pk_rsa *k, int hash, const uint8_t *label, uint32_t ll, const uint8_t *c, uint32_t cl,
                     uint8_t *out);
int rsa_bytes(const pk_rsa *k);

/* ---- DER (wf_jsasn1.c) ---- */

enum { PKT_RSA = 1, PKT_EC, PKT_ED25519, PKT_X25519 };
/* a decoded key: the type, the curve (EC), the public part, the private
 * part; for RSA the numbers are in rsa */
typedef struct {
    int type, curve, priv;
    uint8_t pub[133], d[66];
    uint32_t publen, dlen;
    pk_rsa *rsa;
} pk_key;
/* SubjectPublicKeyInfo / PKCS #8; 0 when malformed; the RSA numbers go to k->rsa */
int der_parse_spki(const uint8_t *in, uint32_t n, pk_key *k);
int der_parse_pkcs8(const uint8_t *in, uint32_t n, pk_key *k);
/* the encodings; the length written, 0 when cap is too small */
uint32_t der_write_spki(const pk_key *k, uint8_t *out, uint32_t cap);
uint32_t der_write_pkcs8(const pk_key *k, uint8_t *out, uint32_t cap);
/* the PKCS #1 RSAPrivateKey / RSAPublicKey forms (the CryptoKey store) */
uint32_t der_write_rsa(const pk_rsa *k, uint8_t *out, uint32_t cap);
int der_parse_rsa(const uint8_t *in, uint32_t n, pk_rsa *k);

#endif
