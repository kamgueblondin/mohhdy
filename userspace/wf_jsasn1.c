/* wf_jsasn1.c - Lot 152 (US-031): the DER forms of public and private
 * keys for SubtleCrypto importKey / exportKey:
 *   SubjectPublicKeyInfo (RFC 5280 4.1, RFC 5480, RFC 8410),
 *   PKCS #8 PrivateKeyInfo / OneAsymmetricKey (RFC 5208, RFC 5958),
 *   RSAPublicKey and RSAPrivateKey (RFC 8017 A.1),
 *   ECPrivateKey (RFC 5915).
 * The parser accepts definite lengths only (DER), checks every length
 * against its container and refuses trailing bytes; the writer emits the
 * forms node 24 / OpenSSL 3 emit (an EC PKCS #8 carries the public point
 * in [1] and no [0] parameters, Ed25519 and X25519 private keys are an
 * OCTET STRING in the OCTET STRING). Freestanding C, no allocation: the
 * nested parts are built in static buffers (single-threaded guest). */
#include "wf_jspk.h"

static const uint8_t k_oid_rsa[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x01 };
static const uint8_t k_oid_ec[] = { 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x02, 0x01 };
static const uint8_t k_oid_p256[] = { 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x03, 0x01, 0x07 };
static const uint8_t k_oid_p384[] = { 0x2b, 0x81, 0x04, 0x00, 0x22 };
static const uint8_t k_oid_p521[] = { 0x2b, 0x81, 0x04, 0x00, 0x23 };
static const uint8_t k_oid_ed25519[] = { 0x2b, 0x65, 0x70 };
static const uint8_t k_oid_x25519[] = { 0x2b, 0x65, 0x6e };

/* ---- reading ---- */

typedef struct { const uint8_t *p; uint32_t n; } rd_t;

/* the next element of tag into *c; 0 when absent or malformed */
static int rd_get(rd_t *r, uint8_t tag, rd_t *c) {
    uint32_t len, i, hl = 2;
    if (r->n < 2 || r->p[0] != tag) return 0;
    len = r->p[1];
    if (len & 0x80) {
        uint32_t nb = len & 0x7f;
        if (nb == 0 || nb > 3 || r->n < 2 + nb) return 0;
        len = 0;
        for (i = 0; i < nb; i++) len = (len << 8) | r->p[2 + i];
        if (len < 0x80 || (nb > 1 && len < (1u << (8 * (nb - 1))))) return 0;   /* not minimal */
        hl = 2 + nb;
    }
    if (len > r->n - hl) return 0;
    c->p = r->p + hl;
    c->n = len;
    r->p += hl + len;
    r->n -= hl + len;
    return 1;
}

static int rd_peek(const rd_t *r, uint8_t tag) { return r->n >= 2 && r->p[0] == tag; }

static int oid_is(const rd_t *o, const uint8_t *oid, uint32_t n) {
    uint32_t i;
    if (o->n != n) return 0;
    for (i = 0; i < n; i++) if (o->p[i] != oid[i]) return 0;
    return 1;
}

/* a non-negative INTEGER into a big number */
static int rd_int(rd_t *r, pk_bn *v) {
    rd_t c;
    if (!rd_get(r, 0x02, &c) || c.n == 0) return 0;
    if (c.p[0] & 0x80) return 0;
    if (c.n > 1 && c.p[0] == 0 && !(c.p[1] & 0x80)) return 0;              /* not minimal */
    while (c.n > 1 && c.p[0] == 0) { c.p++; c.n--; }
    return bn_from_be(v, c.p, c.n);
}

static int rd_small(rd_t *r, uint32_t *v) {
    rd_t c;
    if (!rd_get(r, 0x02, &c) || c.n != 1 || (c.p[0] & 0x80)) return 0;
    *v = c.p[0];
    return 1;
}

static void zcpy(uint8_t *d, const uint8_t *s, uint32_t n) { uint32_t i; for (i = 0; i < n; i++) d[i] = s[i]; }

int der_parse_rsa(const uint8_t *in, uint32_t n, pk_rsa *k) {
    rd_t r = { in, n }, s;
    uint32_t ver;
    if (!rd_get(&r, 0x30, &s) || r.n) return 0;
    k->priv = 0;
    if (rd_peek(&s, 0x02) && s.p[1] == 1 && s.p[2] == 0 && s.n > 3 && s.p[3] == 0x02) {
        /* RSAPrivateKey: version 0, then eight integers (two-prime only) */
        rd_t t = s;
        if (rd_small(&t, &ver) && ver == 0 && rd_int(&t, &k->n) && rd_int(&t, &k->e) && rd_int(&t, &k->d) &&
            rd_int(&t, &k->p) && rd_int(&t, &k->q) && rd_int(&t, &k->dp) && rd_int(&t, &k->dq) && rd_int(&t, &k->qi) &&
            t.n == 0) {
            k->priv = 1;
            k->bits = bn_bits(&k->n);
            return rsa_check(k);
        }
    }
    if (!rd_int(&s, &k->n) || !rd_int(&s, &k->e) || s.n) return 0;
    k->bits = bn_bits(&k->n);
    return rsa_check(k);
}

/* AlgorithmIdentifier: the key type and the curve */
static int rd_algid(rd_t *r, pk_key *k) {
    rd_t a, oid, prm;
    if (!rd_get(r, 0x30, &a) || !rd_get(&a, 0x06, &oid)) return 0;
    k->curve = 0;
    if (oid_is(&oid, k_oid_rsa, sizeof(k_oid_rsa))) {
        k->type = PKT_RSA;
        if (a.n && (!rd_get(&a, 0x05, &prm) || prm.n)) return 0;     /* NULL or absent */
    } else if (oid_is(&oid, k_oid_ec, sizeof(k_oid_ec))) {
        k->type = PKT_EC;
        if (!rd_get(&a, 0x06, &prm)) return 0;
        if (oid_is(&prm, k_oid_p256, sizeof(k_oid_p256))) k->curve = PK_P256;
        else if (oid_is(&prm, k_oid_p384, sizeof(k_oid_p384))) k->curve = PK_P384;
        else if (oid_is(&prm, k_oid_p521, sizeof(k_oid_p521))) k->curve = PK_P521;
        else return 0;
    } else if (oid_is(&oid, k_oid_ed25519, sizeof(k_oid_ed25519))) {
        k->type = PKT_ED25519;
    } else if (oid_is(&oid, k_oid_x25519, sizeof(k_oid_x25519))) {
        k->type = PKT_X25519;
    } else return 0;
    return a.n == 0;
}

/* the public key bits of a key type into k->pub */
static int set_public(pk_key *k, const uint8_t *b, uint32_t n) {
    if (k->type == PKT_RSA) return k->rsa && der_parse_rsa(b, n, k->rsa) && !k->rsa->priv;
    if (k->type == PKT_EC) {
        int sz = ec_size(k->curve);
        if (!ec_decode_point(k->curve, b, n, k->pub)) return 0;
        k->publen = (uint32_t)(2 * sz);
        return 1;
    }
    if (n != 32) return 0;
    zcpy(k->pub, b, 32);
    k->publen = 32;
    return 1;
}

int der_parse_spki(const uint8_t *in, uint32_t n, pk_key *k) {
    rd_t r = { in, n }, s, bits;
    k->priv = 0;
    k->publen = k->dlen = 0;
    if (!rd_get(&r, 0x30, &s) || r.n) return 0;
    if (!rd_algid(&s, k)) return 0;
    if (!rd_get(&s, 0x03, &bits) || s.n || bits.n < 1 || bits.p[0] != 0) return 0;
    return set_public(k, bits.p + 1, bits.n - 1);
}

int der_parse_pkcs8(const uint8_t *in, uint32_t n, pk_key *k) {
    rd_t r = { in, n }, s, oct, inner;
    uint32_t ver;
    k->priv = 1;
    k->publen = k->dlen = 0;
    if (!rd_get(&r, 0x30, &s) || r.n) return 0;
    if (!rd_small(&s, &ver) || ver > 1) return 0;
    if (!rd_algid(&s, k)) return 0;
    if (!rd_get(&s, 0x04, &oct)) return 0;
    if (rd_peek(&s, 0xa0)) { rd_t attrs; if (!rd_get(&s, 0xa0, &attrs)) return 0; }
    if (ver == 1 && rd_peek(&s, 0x81)) {
        rd_t pub;                                               /* [1] IMPLICIT BIT STRING */
        if (!rd_get(&s, 0x81, &pub) || pub.n < 1 || pub.p[0] != 0) return 0;
        if (k->type == PKT_ED25519 || k->type == PKT_X25519) {
            if (!set_public(k, pub.p + 1, pub.n - 1)) return 0;
        }
    }
    if (s.n) return 0;
    if (k->type == PKT_RSA) {
        if (!k->rsa || !der_parse_rsa(oct.p, oct.n, k->rsa) || !k->rsa->priv) return 0;
        return 1;
    }
    if (k->type == PKT_EC) {
        rd_t ecp = oct, seq, d;
        int sz = ec_size(k->curve);
        if (!rd_get(&ecp, 0x30, &seq) || ecp.n) return 0;
        if (!rd_small(&seq, &ver) || ver != 1) return 0;
        if (!rd_get(&seq, 0x04, &d) || d.n != (uint32_t)sz) return 0;
        zcpy(k->d, d.p, d.n);
        k->dlen = d.n;
        if (rd_peek(&seq, 0xa0)) {
            rd_t prm, oid;
            int cv = 0;
            if (!rd_get(&seq, 0xa0, &prm) || !rd_get(&prm, 0x06, &oid) || prm.n) return 0;
            if (oid_is(&oid, k_oid_p256, sizeof(k_oid_p256))) cv = PK_P256;
            else if (oid_is(&oid, k_oid_p384, sizeof(k_oid_p384))) cv = PK_P384;
            else if (oid_is(&oid, k_oid_p521, sizeof(k_oid_p521))) cv = PK_P521;
            if (cv != k->curve) return 0;
        }
        if (rd_peek(&seq, 0xa1)) {
            rd_t pw, bits;
            if (!rd_get(&seq, 0xa1, &pw) || !rd_get(&pw, 0x03, &bits) || pw.n || bits.n < 1 || bits.p[0]) return 0;
            if (!set_public(k, bits.p + 1, bits.n - 1)) return 0;
        }
        if (seq.n) return 0;
        /* the public point from d; it must match a carried one */
        {
            uint8_t xy[132];
            uint32_t i;
            if (!ec_public(k->curve, k->d, xy)) return 0;
            if (k->publen) {
                for (i = 0; i < k->publen; i++) if (xy[i] != k->pub[i]) return 0;
            } else {
                zcpy(k->pub, xy, (uint32_t)(2 * sz));
                k->publen = (uint32_t)(2 * sz);
            }
        }
        return 1;
    }
    /* CurvePrivateKey ::= OCTET STRING */
    if (!rd_get(&oct, 0x04, &inner) || oct.n || inner.n != 32) return 0;
    zcpy(k->d, inner.p, 32);
    k->dlen = 32;
    {
        uint8_t pub[32];
        uint32_t i;
        if (k->type == PKT_ED25519) ed25519_public(pub, k->d);
        else x25519_base(pub, k->d);
        if (k->publen) {
            for (i = 0; i < 32; i++) if (pub[i] != k->pub[i]) return 0;
        }
        zcpy(k->pub, pub, 32);
        k->publen = 32;
    }
    return 1;
}

/* ---- writing ---- */

typedef struct { uint8_t *p; uint32_t n, cap; int bad; } wr_t;

static void wr_bytes(wr_t *w, const uint8_t *b, uint32_t n) {
    if (w->bad || n > w->cap - w->n) { w->bad = 1; return; }
    zcpy(w->p + w->n, b, n);
    w->n += n;
}

static void wr_byte(wr_t *w, uint8_t b) { wr_bytes(w, &b, 1); }

static void wr_head(wr_t *w, uint8_t tag, uint32_t len) {
    wr_byte(w, tag);
    if (len < 0x80) wr_byte(w, (uint8_t)len);
    else if (len < 0x100) { wr_byte(w, 0x81); wr_byte(w, (uint8_t)len); }
    else if (len < 0x10000) { wr_byte(w, 0x82); wr_byte(w, (uint8_t)(len >> 8)); wr_byte(w, (uint8_t)len); }
    else { wr_byte(w, 0x83); wr_byte(w, (uint8_t)(len >> 16)); wr_byte(w, (uint8_t)(len >> 8)); wr_byte(w, (uint8_t)len); }
}

static void wr_tlv(wr_t *w, uint8_t tag, const uint8_t *b, uint32_t n) {
    wr_head(w, tag, n);
    wr_bytes(w, b, n);
}

static void wr_int(wr_t *w, const pk_bn *v) {
    uint8_t b[PK_MAX_BITS / 8 + 8];
    uint32_t n = bn_bytes(v);
    if (n == 0) { wr_byte(w, 2); wr_byte(w, 1); wr_byte(w, 0); return; }
    if (n > sizeof(b) - 1) { w->bad = 1; return; }
    b[0] = 0;
    bn_to_be(v, b + 1, n);
    if (b[1] & 0x80) wr_tlv(w, 0x02, b, n + 1);
    else wr_tlv(w, 0x02, b + 1, n);
}

static void wr_small(wr_t *w, uint8_t v) { wr_byte(w, 2); wr_byte(w, 1); wr_byte(w, v); }

static uint8_t g_body[2600], g_inner[2700];

uint32_t der_write_rsa(const pk_rsa *k, uint8_t *out, uint32_t cap) {
    wr_t b = { g_body, 0, sizeof(g_body), 0 }, w = { out, 0, cap, 0 };
    if (k->priv) {
        wr_small(&b, 0);
        wr_int(&b, &k->n);
        wr_int(&b, &k->e);
        wr_int(&b, &k->d);
        wr_int(&b, &k->p);
        wr_int(&b, &k->q);
        wr_int(&b, &k->dp);
        wr_int(&b, &k->dq);
        wr_int(&b, &k->qi);
    } else {
        wr_int(&b, &k->n);
        wr_int(&b, &k->e);
    }
    if (b.bad) return 0;
    wr_tlv(&w, 0x30, g_body, b.n);
    return w.bad ? 0 : w.n;
}

static void wr_algid(wr_t *w, const pk_key *k) {
    uint8_t a[32];
    wr_t t = { a, 0, sizeof(a), 0 };
    switch (k->type) {
    case PKT_RSA:
        wr_tlv(&t, 0x06, k_oid_rsa, sizeof(k_oid_rsa));
        wr_byte(&t, 0x05);
        wr_byte(&t, 0x00);
        break;
    case PKT_EC:
        wr_tlv(&t, 0x06, k_oid_ec, sizeof(k_oid_ec));
        if (k->curve == PK_P256) wr_tlv(&t, 0x06, k_oid_p256, sizeof(k_oid_p256));
        else if (k->curve == PK_P384) wr_tlv(&t, 0x06, k_oid_p384, sizeof(k_oid_p384));
        else if (k->curve == PK_P521) wr_tlv(&t, 0x06, k_oid_p521, sizeof(k_oid_p521));
        else t.bad = 1;
        break;
    case PKT_ED25519: wr_tlv(&t, 0x06, k_oid_ed25519, sizeof(k_oid_ed25519)); break;
    case PKT_X25519: wr_tlv(&t, 0x06, k_oid_x25519, sizeof(k_oid_x25519)); break;
    default: t.bad = 1;
    }
    if (t.bad) { w->bad = 1; return; }
    wr_tlv(w, 0x30, a, t.n);
}

/* the uncompressed point 04 X Y, or the raw 25519 key */
static uint32_t public_bits(const pk_key *k, uint8_t *b, uint32_t cap) {
    if (k->type == PKT_EC) {
        if (k->publen + 1 > cap) return 0;
        b[0] = 4;
        zcpy(b + 1, k->pub, k->publen);
        return k->publen + 1;
    }
    if (k->publen != 32 || cap < 32) return 0;
    zcpy(b, k->pub, 32);
    return 32;
}

uint32_t der_write_spki(const pk_key *k, uint8_t *out, uint32_t cap) {
    wr_t b = { g_inner, 0, sizeof(g_inner), 0 }, w = { out, 0, cap, 0 };
    uint32_t kl;
    static uint8_t key[2600];
    wr_algid(&b, k);
    if (k->type == PKT_RSA) {
        static pk_rsa pub;
        if (!k->rsa) return 0;
        bn_copy(&pub.n, &k->rsa->n);
        bn_copy(&pub.e, &k->rsa->e);
        pub.priv = 0;
        kl = der_write_rsa(&pub, key, sizeof(key));
    } else kl = public_bits(k, key, sizeof(key));
    if (!kl) return 0;
    wr_head(&b, 0x03, kl + 1);
    wr_byte(&b, 0);
    wr_bytes(&b, key, kl);
    if (b.bad) return 0;
    wr_tlv(&w, 0x30, g_inner, b.n);
    return w.bad ? 0 : w.n;
}

uint32_t der_write_pkcs8(const pk_key *k, uint8_t *out, uint32_t cap) {
    wr_t b = { g_inner, 0, sizeof(g_inner), 0 }, w = { out, 0, cap, 0 };
    static uint8_t key[2700];
    uint32_t kl = 0;
    if (!k->priv) return 0;
    wr_small(&b, 0);
    wr_algid(&b, k);
    if (k->type == PKT_RSA) {
        if (!k->rsa || !k->rsa->priv) return 0;
        kl = der_write_rsa(k->rsa, key, sizeof(key));
    } else if (k->type == PKT_EC) {
        uint8_t pt[134], seq[260];
        wr_t e = { seq, 0, sizeof(seq), 0 }, o = { key, 0, sizeof(key), 0 };
        uint32_t pl = public_bits(k, pt, sizeof(pt));
        if (!pl || k->dlen != (uint32_t)ec_size(k->curve)) return 0;
        wr_small(&e, 1);
        wr_tlv(&e, 0x04, k->d, k->dlen);
        wr_head(&e, 0xa1, pl + 1 + 2 + (pl + 1 >= 0x80 ? 1 : 0));
        wr_head(&e, 0x03, pl + 1);
        wr_byte(&e, 0);
        wr_bytes(&e, pt, pl);
        if (e.bad) return 0;
        wr_tlv(&o, 0x30, seq, e.n);
        kl = o.bad ? 0 : o.n;
    } else {
        if (k->dlen != 32) return 0;
        key[0] = 0x04;
        key[1] = 0x20;
        zcpy(key + 2, k->d, 32);
        kl = 34;
    }
    if (!kl) return 0;
    wr_tlv(&b, 0x04, key, kl);
    if (b.bad) return 0;
    wr_tlv(&w, 0x30, g_inner, b.n);
    return w.bad ? 0 : w.n;
}
