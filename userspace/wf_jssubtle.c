/* wf_jssubtle.c - Lots 151-152 (US-031): SubtleCrypto (secret and public keys)
 * for the JavaScript subset, next to digest() (wf_jscrypto.c).
 *
 * Why: pages sign API requests (HMAC), keep local data encrypted
 * (AES-GCM with a key from PBKDF2 over a pass phrase), derive session
 * keys (HKDF) and wrap keys (AES-KW). Lot 150 had digest() only and the
 * other methods were missing (a TypeError on the call).
 *
 * Methods: encrypt, decrypt, sign, verify, generateKey, importKey,
 * exportKey, deriveBits, deriveKey, wrapKey and unwrapKey, each
 * returning a promise (an error is a rejection, never a throw), with the
 * Web Crypto algorithm normalization (a name or a dictionary with name,
 * case-insensitive; an algorithm an operation does not have is a
 * NotSupportedError) and the checks of each step in the order of the
 * specification (usages, key data, empty usages).
 *
 * Algorithms: HMAC (SHA-1, SHA-256, SHA-384, SHA-512; sign, verify,
 * generateKey, importKey raw and jwk, exportKey), AES-GCM (any IV length,
 * additionalData, tagLength 32..128), AES-CBC (PKCS#7 padding), AES-CTR
 * (counter and length, the counter wrap is refused), AES-KW (RFC 3394,
 * wrapKey and unwrapKey only), PBKDF2 and HKDF (importKey raw, never
 * extractable; deriveBits, deriveKey). AES is FIPS 197 with the S-box
 * computed at first use from the GF(2^8) inverse and the affine map.
 *
 * CryptoKey: an object of class JS_CLASS_CKEY with the getters type
 * ("secret"), extractable, algorithm and usages (the same objects on each
 * read, as in browsers); usages in the canonical order without
 * duplicates. Its key bytes live in an ArrayBuffer of the arena (x0) that
 * no script can reach.
 *
 * Lot 152: the public-key algorithms RSASSA-PKCS1-v1_5, RSA-PSS and
 * RSA-OAEP (SHA-1 to SHA-512, 512 to 4096 bits), ECDSA and ECDH (P-256,
 * P-384, P-521), Ed25519 and X25519, with generateKey (a CryptoKeyPair),
 * importKey and exportKey in raw (public EC and OKP keys, compressed
 * points accepted), spki, pkcs8 and jwk, sign/verify, encrypt/decrypt
 * (OAEP with a label), deriveBits/deriveKey (ECDH, X25519) and
 * wrapKey/unwrapKey of any of these keys. CryptoKey type is "public" or
 * "private" for them. The arithmetic is in wf_jsbn.c, wf_jsec.c,
 * wf_jsed.c, wf_jsrsa.c, the DER in wf_jsasn1.c.
 *
 * Not done: the secure-context gate, Ed448 and X448, RSA keys with more
 * than two primes, the ECDSA and RSA private operations are not
 * constant-time (a guest page has no timer fine enough to see them, but
 * they are not hardened). The operations run at once (a browser runs
 * them on a worker: a promise that settles here in the same job can
 * settle later there).
 *
 * Bounds: data up to the ArrayBuffer cap (1 MiB), PBKDF2 iterations up
 * to 10^6 per derived block (OperationError beyond, a guest bound), HKDF
 * up to 255 hash blocks as in RFC 5869. Freestanding C, no libc. */
#include "wf_jsi.h"
#include "wf_jspk.h"

static int cslen(const char *s) { int n = 0; while (s[n]) n++; return n; }
#define KEY(vm, s) js_intern((vm), (s), cslen(s))

enum { A_NONE = 0, A_HMAC, A_GCM, A_CBC, A_CTR, A_KW, A_PBKDF2, A_HKDF,
       A_RSASSA, A_RSAPSS, A_RSAOAEP, A_ECDSA, A_ECDH, A_ED25519, A_X25519, A_COUNT };
static const char *const k_alg_names[A_COUNT] = { "", "HMAC", "AES-GCM", "AES-CBC", "AES-CTR", "AES-KW", "PBKDF2", "HKDF",
    "RSASSA-PKCS1-v1_5", "RSA-PSS", "RSA-OAEP", "ECDSA", "ECDH", "Ed25519", "X25519" };
static const char *const k_hash_names[5] = { "", "SHA-1", "SHA-256", "SHA-384", "SHA-512" };

enum { SOP_ENC = 0, SOP_DEC, SOP_SIGN, SOP_VERIFY, SOP_GEN, SOP_IMPORT, SOP_BITS, SOP_LEN, SOP_WRAP, SOP_UNWRAP };
/* the operations each algorithm has (bit per OP_) */
static const uint16_t k_ops[A_COUNT] = {
    0,
    (1u << SOP_SIGN) | (1u << SOP_VERIFY) | (1u << SOP_GEN) | (1u << SOP_IMPORT) | (1u << SOP_LEN),
    0x3u | (1u << SOP_GEN) | (1u << SOP_IMPORT) | (1u << SOP_LEN),
    0x3u | (1u << SOP_GEN) | (1u << SOP_IMPORT) | (1u << SOP_LEN),
    0x3u | (1u << SOP_GEN) | (1u << SOP_IMPORT) | (1u << SOP_LEN),
    (1u << SOP_GEN) | (1u << SOP_IMPORT) | (1u << SOP_LEN) | (1u << SOP_WRAP) | (1u << SOP_UNWRAP),
    (1u << SOP_IMPORT) | (1u << SOP_BITS),
    (1u << SOP_IMPORT) | (1u << SOP_BITS),
    /* Lot 152: RSASSA-PKCS1-v1_5, RSA-PSS, RSA-OAEP, ECDSA, ECDH, Ed25519, X25519 */
    (1u << SOP_SIGN) | (1u << SOP_VERIFY) | (1u << SOP_GEN) | (1u << SOP_IMPORT),
    (1u << SOP_SIGN) | (1u << SOP_VERIFY) | (1u << SOP_GEN) | (1u << SOP_IMPORT),
    0x3u | (1u << SOP_GEN) | (1u << SOP_IMPORT) | (1u << SOP_WRAP) | (1u << SOP_UNWRAP),
    (1u << SOP_SIGN) | (1u << SOP_VERIFY) | (1u << SOP_GEN) | (1u << SOP_IMPORT),
    (1u << SOP_GEN) | (1u << SOP_IMPORT) | (1u << SOP_BITS),
    (1u << SOP_SIGN) | (1u << SOP_VERIFY) | (1u << SOP_GEN) | (1u << SOP_IMPORT),
    (1u << SOP_GEN) | (1u << SOP_IMPORT) | (1u << SOP_BITS),
};

enum { U_ENCRYPT = 1, U_DECRYPT = 2, U_SIGN = 4, U_VERIFY = 8, U_DERIVEKEY = 16, U_DERIVEBITS = 32, U_WRAP = 64, U_UNWRAP = 128 };
static const char *const k_usage_names[8] = { "encrypt", "decrypt", "sign", "verify", "deriveKey", "deriveBits", "wrapKey", "unwrapKey" };
static const uint8_t k_allowed[A_COUNT] = {
    0, U_SIGN | U_VERIFY, 0xC3, 0xC3, 0xC3, U_WRAP | U_UNWRAP, U_DERIVEKEY | U_DERIVEBITS, U_DERIVEKEY | U_DERIVEBITS,
    U_SIGN | U_VERIFY, U_SIGN | U_VERIFY, 0xC3, U_SIGN | U_VERIFY, U_DERIVEKEY | U_DERIVEBITS, U_SIGN | U_VERIFY, U_DERIVEKEY | U_DERIVEBITS
};

/* x2 of a CryptoKey */
#define K_ALG(x)    ((int)((x) & 0xFFu))
#define K_HASH(x)   ((int)(((x) >> 8) & 0xFu))
#define K_EXT       0x1000u
#define K_USAGES(x) ((int)(((x) >> 16) & 0xFFu))
/* Lot 152: the key type (secret, public, private) in bits 13-14 */
#define K_TYPE(x)   ((int)(((x) >> 13) & 3u))
enum { KT_SECRET = 0, KT_PUBLIC = 1, KT_PRIVATE = 2 };
static int pk_alg(int a) { return a >= A_RSASSA && a < A_COUNT; }
static jv pk_export(js_vm_t *vm, int fmt, jv key);

/* ---- small helpers ---- */

static int lower_eq(const char *a, int n, const char *b) {
    int i;
    if (n != cslen(b)) return 0;
    for (i = 0; i < n; i++) {
        char c = a[i], d = b[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if (d >= 'A' && d <= 'Z') d = (char)(d + 32);
        if (c != d) return 0;
    }
    return 1;
}

static int c_eq(const char *a, int n, const char *b) {
    int i;
    if (n != cslen(b)) return 0;
    for (i = 0; i < n; i++) if (a[i] != b[i]) return 0;
    return 1;
}

static void mcpy(uint8_t *d, const uint8_t *s, uint32_t n) { uint32_t i; for (i = 0; i < n; i++) d[i] = s[i]; }
static void mset(uint8_t *d, uint8_t v, uint32_t n) { uint32_t i; for (i = 0; i < n; i++) d[i] = v; }

static jv dom(js_vm_t *vm, const char *name, const char *msg) {
    static const struct { const char *n; int c; } codes[] = {
        { "NotSupportedError", 9 }, { "InvalidAccessError", 15 }, { "SyntaxError", 12 }, { "DataError", 0 },
        { "OperationError", 0 }, { "InvalidStateError", 11 }
    };
    int i, code = 0;
    for (i = 0; i < (int)(sizeof(codes) / sizeof(codes[0])); i++) if (c_eq(name, cslen(name), codes[i].n)) code = codes[i].c;
    return js_throw_dom(vm, msg, name, code);
}

static jv rejected(js_vm_t *vm, uint32_t p) {
    jv e = vm->exc;
    vm->ctl = 0;
    js_promise_reject(vm, p, e);
    return jv_obj(p);
}

static jv resolved(js_vm_t *vm, uint32_t p, jv v) {
    if (vm->ctl) return rejected(vm, p);
    js_promise_resolve(vm, p, v);
    return jv_obj(p);
}

/* a new ArrayBuffer with n bytes copied from d (d may be 0: zeros) */
static uint32_t abuf_of(js_vm_t *vm, const uint8_t *d, uint32_t n) {
    uint32_t b = js_abuf_new(vm, n), l;
    uint8_t *q;
    if (!b) return 0;
    q = js_buffer_bytes(vm, jv_obj(b), &l);
    if (d && q) mcpy(q, d, n);
    return b;
}

static uint8_t *abuf_ptr(js_vm_t *vm, uint32_t b) {
    uint32_t l;
    return js_buffer_bytes(vm, jv_obj(b), &l);
}

/* "Failed to execute 'op' on 'SubtleCrypto': " + tail */
static jv type_err(js_vm_t *vm, const char *op, const char *tail) {
    char m[200];
    int k = 0, j;
    const char *a = "Failed to execute '";
    for (j = 0; a[j] && k < 190; j++) m[k++] = a[j];
    for (j = 0; op[j] && k < 190; j++) m[k++] = op[j];
    for (a = "' on 'SubtleCrypto': "; *a && k < 190; a++) m[k++] = *a;
    for (j = 0; tail[j] && k < 199; j++) m[k++] = tail[j];
    m[k] = 0;
    return js_throw_err(vm, JE_TYPE, m);
}

/* ---- AES (FIPS 197) ---- */

static uint8_t g_sbox[256], g_inv[256];
static int g_sbox_ready;

static uint8_t gmul(uint8_t a, uint8_t b) {
    uint8_t r = 0;
    while (b) {
        if (b & 1) r ^= a;
        a = (uint8_t)((a << 1) ^ ((a & 0x80) ? 0x1B : 0));
        b >>= 1;
    }
    return r;
}

static void sbox_init(void) {
    int x;
    if (g_sbox_ready) return;
    for (x = 0; x < 256; x++) {
        uint8_t inv = 0, s;
        int y;
        if (x) for (y = 1; y < 256; y++) if (gmul((uint8_t)x, (uint8_t)y) == 1) { inv = (uint8_t)y; break; }
        s = inv;
        s = (uint8_t)(s ^ ((inv << 1) | (inv >> 7)) ^ ((inv << 2) | (inv >> 6)) ^ ((inv << 3) | (inv >> 5)) ^
                      ((inv << 4) | (inv >> 4)) ^ 0x63);
        g_sbox[x] = s;
        g_inv[s] = (uint8_t)x;
    }
    g_sbox_ready = 1;
}

typedef struct { int nr; uint8_t rk[240]; } aes_t;

static int aes_setkey(aes_t *a, const uint8_t *key, int kl) {
    int nk = kl / 4, i, total;
    uint8_t rcon = 1;
    if (kl != 16 && kl != 24 && kl != 32) return -1;
    sbox_init();
    a->nr = nk + 6;
    total = 16 * (a->nr + 1);
    mcpy(a->rk, key, (uint32_t)kl);
    for (i = kl; i < total; i += 4) {
        uint8_t t[4];
        int k;
        for (k = 0; k < 4; k++) t[k] = a->rk[i - 4 + k];
        if ((i / 4) % nk == 0) {
            uint8_t u = t[0];
            t[0] = (uint8_t)(g_sbox[t[1]] ^ rcon); t[1] = g_sbox[t[2]]; t[2] = g_sbox[t[3]]; t[3] = g_sbox[u];
            rcon = gmul(rcon, 2);
        } else if (nk > 6 && (i / 4) % nk == 4) {
            for (k = 0; k < 4; k++) t[k] = g_sbox[t[k]];
        }
        for (k = 0; k < 4; k++) a->rk[i + k] = (uint8_t)(a->rk[i - kl + k] ^ t[k]);
    }
    return 0;
}

static void add_rk(uint8_t *s, const uint8_t *rk) { int i; for (i = 0; i < 16; i++) s[i] ^= rk[i]; }

static void aes_enc(const aes_t *a, const uint8_t in[16], uint8_t out[16]) {
    uint8_t s[16], t[16];
    int r, c, i;
    mcpy(s, in, 16);
    add_rk(s, a->rk);
    for (r = 1; r <= a->nr; r++) {
        for (i = 0; i < 16; i++) s[i] = g_sbox[s[i]];
        /* ShiftRows: row i of column c comes from column c + i */
        for (c = 0; c < 4; c++) for (i = 0; i < 4; i++) t[4 * c + i] = s[4 * ((c + i) & 3) + i];
        if (r != a->nr) {
            for (c = 0; c < 4; c++) {
                uint8_t *q = t + 4 * c, a0 = q[0], a1 = q[1], a2 = q[2], a3 = q[3];
                s[4 * c + 0] = (uint8_t)(gmul(a0, 2) ^ gmul(a1, 3) ^ a2 ^ a3);
                s[4 * c + 1] = (uint8_t)(a0 ^ gmul(a1, 2) ^ gmul(a2, 3) ^ a3);
                s[4 * c + 2] = (uint8_t)(a0 ^ a1 ^ gmul(a2, 2) ^ gmul(a3, 3));
                s[4 * c + 3] = (uint8_t)(gmul(a0, 3) ^ a1 ^ a2 ^ gmul(a3, 2));
            }
        } else mcpy(s, t, 16);
        add_rk(s, a->rk + 16 * r);
    }
    mcpy(out, s, 16);
}

static void aes_dec(const aes_t *a, const uint8_t in[16], uint8_t out[16]) {
    uint8_t s[16], t[16];
    int r, c, i;
    mcpy(s, in, 16);
    add_rk(s, a->rk + 16 * a->nr);
    for (r = a->nr - 1; r >= 0; r--) {
        /* InvShiftRows then InvSubBytes */
        for (c = 0; c < 4; c++) for (i = 0; i < 4; i++) t[4 * ((c + i) & 3) + i] = s[4 * c + i];
        for (i = 0; i < 16; i++) t[i] = g_inv[t[i]];
        add_rk(t, a->rk + 16 * r);
        if (r) {
            for (c = 0; c < 4; c++) {
                uint8_t *q = t + 4 * c, a0 = q[0], a1 = q[1], a2 = q[2], a3 = q[3];
                s[4 * c + 0] = (uint8_t)(gmul(a0, 14) ^ gmul(a1, 11) ^ gmul(a2, 13) ^ gmul(a3, 9));
                s[4 * c + 1] = (uint8_t)(gmul(a0, 9) ^ gmul(a1, 14) ^ gmul(a2, 11) ^ gmul(a3, 13));
                s[4 * c + 2] = (uint8_t)(gmul(a0, 13) ^ gmul(a1, 9) ^ gmul(a2, 14) ^ gmul(a3, 11));
                s[4 * c + 3] = (uint8_t)(gmul(a0, 11) ^ gmul(a1, 13) ^ gmul(a2, 9) ^ gmul(a3, 14));
            }
        } else mcpy(s, t, 16);
    }
    mcpy(out, s, 16);
}

/* ---- GCM (NIST SP 800-38D) ---- */

static void gf_mul(uint8_t x[16], const uint8_t h[16]) {
    uint8_t z[16], v[16];
    int i, b, k;
    mset(z, 0, 16);
    mcpy(v, h, 16);
    for (i = 0; i < 16; i++) {
        for (b = 7; b >= 0; b--) {
            int lsb;
            if ((x[i] >> b) & 1) for (k = 0; k < 16; k++) z[k] ^= v[k];
            lsb = v[15] & 1;
            for (k = 15; k > 0; k--) v[k] = (uint8_t)((v[k] >> 1) | (v[k - 1] << 7));
            v[0] >>= 1;
            if (lsb) v[0] ^= 0xE1;
        }
    }
    mcpy(x, z, 16);
}

static void ghash_put(uint8_t y[16], const uint8_t h[16], const uint8_t *d, uint32_t n) {
    uint32_t i, k;
    for (i = 0; i < n; i += 16) {
        for (k = 0; k < 16 && i + k < n; k++) y[k] ^= d[i + k];
        gf_mul(y, h);
    }
}

static void put_be64(uint8_t *p, uint64_t v) { int i; for (i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (56 - 8 * i)); }

static void inc32(uint8_t c[16]) {
    int i;
    for (i = 15; i >= 12; i--) if (++c[i]) break;
}

static void gcm_j0(const aes_t *a, const uint8_t h[16], const uint8_t *iv, uint32_t ivl, uint8_t j0[16]) {
    (void)a;
    mset(j0, 0, 16);
    if (ivl == 12) {
        mcpy(j0, iv, 12);
        j0[15] = 1;
    } else {
        uint8_t lb[16];
        ghash_put(j0, h, iv, ivl);
        mset(lb, 0, 8);
        put_be64(lb + 8, (uint64_t)ivl * 8u);
        ghash_put(j0, h, lb, 16);
    }
}

static void gcm_ctr(const aes_t *a, const uint8_t j0[16], const uint8_t *in, uint8_t *out, uint32_t n) {
    uint8_t c[16], ks[16];
    uint32_t i, k;
    mcpy(c, j0, 16);
    for (i = 0; i < n; i += 16) {
        inc32(c);
        aes_enc(a, c, ks);
        for (k = 0; k < 16 && i + k < n; k++) out[i + k] = (uint8_t)(in[i + k] ^ ks[k]);
    }
}

static void gcm_tag(const aes_t *a, const uint8_t h[16], const uint8_t j0[16], const uint8_t *aad, uint32_t al,
                    const uint8_t *c, uint32_t cl, uint8_t tag[16]) {
    uint8_t y[16], lb[16], ek[16];
    int k;
    mset(y, 0, 16);
    ghash_put(y, h, aad, al);
    ghash_put(y, h, c, cl);
    put_be64(lb, (uint64_t)al * 8u);
    put_be64(lb + 8, (uint64_t)cl * 8u);
    ghash_put(y, h, lb, 16);
    aes_enc(a, j0, ek);
    for (k = 0; k < 16; k++) tag[k] = (uint8_t)(y[k] ^ ek[k]);
}

/* ---- HMAC (RFC 2104), PBKDF2 (RFC 8018), HKDF (RFC 5869) ---- */

typedef struct { js_hash_t in, out; int alg; } hmac_t;

static void hmac_init(hmac_t *m, int alg, const uint8_t *k, uint32_t kl) {
    uint8_t kb[128], pad[128];
    int bs = js_hash_block(alg), i;
    mset(kb, 0, 128);
    if ((int)kl > bs) {
        js_hash_t h;
        js_hash_init(&h, alg);
        js_hash_update(&h, k, kl);
        js_hash_final(&h, kb);
    } else mcpy(kb, k, kl);
    m->alg = alg;
    for (i = 0; i < bs; i++) pad[i] = (uint8_t)(kb[i] ^ 0x36);
    js_hash_init(&m->in, alg);
    js_hash_update(&m->in, pad, (uint32_t)bs);
    for (i = 0; i < bs; i++) pad[i] = (uint8_t)(kb[i] ^ 0x5C);
    js_hash_init(&m->out, alg);
    js_hash_update(&m->out, pad, (uint32_t)bs);
}

/* the MAC of d under the prepared key (m is not changed) */
static int hmac_run(const hmac_t *m, const uint8_t *d, uint32_t n, const uint8_t *d2, uint32_t n2, uint8_t *out) {
    js_hash_t h = m->in;
    uint8_t ih[64];
    int hl;
    js_hash_update(&h, d, n);
    if (d2) js_hash_update(&h, d2, n2);
    hl = js_hash_final(&h, ih);
    h = m->out;
    js_hash_update(&h, ih, (uint32_t)hl);
    return js_hash_final(&h, out);
}

#define PBKDF2_MAX_ITER 1000000u

static void pbkdf2(int alg, const uint8_t *pw, uint32_t pl, const uint8_t *salt, uint32_t sl, uint32_t iter,
                   uint8_t *out, uint32_t n) {
    hmac_t m;
    uint32_t blk = 1, at = 0;
    int hl = js_hash_size(alg);
    hmac_init(&m, alg, pw, pl);
    while (at < n) {
        uint8_t u[64], t[64], ctr[4];
        uint32_t it, k;
        ctr[0] = (uint8_t)(blk >> 24); ctr[1] = (uint8_t)(blk >> 16); ctr[2] = (uint8_t)(blk >> 8); ctr[3] = (uint8_t)blk;
        hmac_run(&m, salt, sl, ctr, 4, u);
        mcpy(t, u, (uint32_t)hl);
        for (it = 1; it < iter; it++) {
            hmac_run(&m, u, (uint32_t)hl, 0, 0, u);
            for (k = 0; k < (uint32_t)hl; k++) t[k] ^= u[k];
        }
        for (k = 0; k < (uint32_t)hl && at < n; k++) out[at++] = t[k];
        blk++;
    }
}

static void hkdf(int alg, const uint8_t *ikm, uint32_t il, const uint8_t *salt, uint32_t sl, const uint8_t *info,
                 uint32_t nl, uint8_t *out, uint32_t n) {
    hmac_t m;
    uint8_t prk[64], zero[64], t[64];
    int hl = js_hash_size(alg);
    uint32_t at = 0, tl = 0;
    uint8_t c = 1;
    mset(zero, 0, 64);
    if (!sl) { salt = zero; sl = (uint32_t)hl; }
    hmac_init(&m, alg, salt, sl);
    hmac_run(&m, ikm, il, 0, 0, prk);
    hmac_init(&m, alg, prk, (uint32_t)hl);
    while (at < n) {
        js_hash_t h = m.in;
        uint8_t ih[64];
        uint32_t k;
        int l;
        js_hash_update(&h, t, tl);
        js_hash_update(&h, info, nl);
        js_hash_update(&h, &c, 1);
        l = js_hash_final(&h, ih);
        h = m.out;
        js_hash_update(&h, ih, (uint32_t)l);
        js_hash_final(&h, t);
        tl = (uint32_t)hl;
        for (k = 0; k < tl && at < n; k++) out[at++] = t[k];
        c++;
    }
}

/* ---- AES-KW (RFC 3394) ---- */

static void kw_wrap(const aes_t *a, const uint8_t *p, uint32_t n, uint8_t *out) {
    uint8_t A[8], b[16], *r = out + 8;
    uint32_t nb = n / 8, i, j;
    mset(A, 0xA6, 8);
    mcpy(r, p, n);
    for (j = 0; j < 6; j++) {
        for (i = 0; i < nb; i++) {
            uint64_t t = (uint64_t)nb * j + i + 1;
            int k;
            mcpy(b, A, 8);
            mcpy(b + 8, r + 8 * i, 8);
            aes_enc(a, b, b);
            for (k = 0; k < 8; k++) A[k] = (uint8_t)(b[k] ^ (uint8_t)(t >> (56 - 8 * k)));
            mcpy(r + 8 * i, b + 8, 8);
        }
    }
    mcpy(out, A, 8);
}

/* 0 when the integrity check passes */
static int kw_unwrap(const aes_t *a, const uint8_t *c, uint32_t n, uint8_t *out) {
    uint8_t A[8], b[16];
    uint32_t nb = n / 8 - 1, i;
    int j, k, bad = 0;
    mcpy(A, c, 8);
    mcpy(out, c + 8, n - 8);
    for (j = 5; j >= 0; j--) {
        for (i = nb; i >= 1; i--) {
            uint64_t t = (uint64_t)nb * (uint32_t)j + i;
            for (k = 0; k < 8; k++) b[k] = (uint8_t)(A[k] ^ (uint8_t)(t >> (56 - 8 * k)));
            mcpy(b + 8, out + 8 * (i - 1), 8);
            aes_dec(a, b, b);
            mcpy(A, b, 8);
            mcpy(out + 8 * (i - 1), b + 8, 8);
        }
    }
    for (k = 0; k < 8; k++) bad |= A[k] ^ 0xA6;
    return bad;
}

/* ---- argument parsing ---- */

/* the algorithm of an operation: *dict is the dictionary (or undefined);
 * 0 after a throw */
static int norm_alg(js_vm_t *vm, jv alg, int op, jv *dict) {
    uint32_t name;
    int a;
    *dict = jv_undef();
    if (alg.t == JT_OBJ) {
        jv nv = js_get_c(vm, alg, "name");
        if (vm->ctl) return 0;
        if (nv.t == JT_UNDEF) {
            js_throw_err(vm, JE_TYPE, "Algorithm: name: Missing or not a string");
            return 0;
        }
        *dict = alg;
        alg = nv;
    }
    name = js_to_string(vm, alg);
    if (vm->ctl) return 0;
    for (a = 1; a < A_COUNT; a++)
        if (lower_eq(JSTR(vm, name)->s, (int)JSTR(vm, name)->len, k_alg_names[a])) break;
    if (a == A_COUNT || !(k_ops[a] & (1u << op))) {
        dom(vm, "NotSupportedError", "Unrecognized algorithm name");
        return 0;
    }
    return a;
}

static const char *const k_params[A_COUNT] = { "", "HmacImportParams", "AesGcmParams", "AesCbcParams", "AesCtrParams", "", "Pbkdf2Params", "HkdfParams",
    "RsaHashedImportParams", "RsaHashedImportParams", "RsaHashedImportParams", "EcKeyImportParams", "EcKeyImportParams", "", "" };

static jv missing(js_vm_t *vm, const char *dict, const char *member) {
    char m[200];
    int k = 0;
    const char *a;
    for (a = "Failed to normalize algorithm: passed algorithm cannot be converted to '"; *a; a++) m[k++] = *a;
    for (a = dict; *a; a++) m[k++] = *a;
    for (a = "' because '"; *a; a++) m[k++] = *a;
    for (a = member; *a; a++) m[k++] = *a;
    for (a = "' is required in '"; *a; a++) m[k++] = *a;
    for (a = dict; *a; a++) m[k++] = *a;
    for (a = "'."; *a; a++) m[k++] = *a;
    m[k] = 0;
    return js_throw_err(vm, JE_TYPE, m);
}

/* a required member of the dictionary (undefined: a TypeError) */
static jv member(js_vm_t *vm, jv dict, const char *name, const char *dname) {
    jv v;
    if (dict.t != JT_OBJ) { missing(vm, dname, name); return jv_undef(); }
    v = js_get_c(vm, dict, name);
    if (vm->ctl) return jv_undef();
    if (v.t == JT_UNDEF) missing(vm, dname, name);
    return v;
}

static jv opt_member(js_vm_t *vm, jv dict, const char *name) {
    if (dict.t != JT_OBJ) return jv_undef();
    return js_get_c(vm, dict, name);
}

/* a hash member: a name or a dictionary; 1..4, 0 after a throw */
static int hash_of(js_vm_t *vm, jv dict, const char *dname) {
    jv h = member(vm, dict, "hash", dname);
    uint32_t s;
    int a;
    if (vm->ctl) return 0;
    if (h.t == JT_OBJ) {
        h = js_get_c(vm, h, "name");
        if (vm->ctl) return 0;
        if (h.t == JT_UNDEF) { js_throw_err(vm, JE_TYPE, "Algorithm: name: Missing or not a string"); return 0; }
    }
    s = js_to_string(vm, h);
    if (vm->ctl) return 0;
    a = js_crypto_alg_of(JSTR(vm, s)->s, (int)JSTR(vm, s)->len);
    if (!a) dom(vm, "NotSupportedError", "Unrecognized algorithm name");
    return a;
}

/* a BufferSource member: its bytes (never 0 when no throw) */
static const uint8_t *bytes_member(js_vm_t *vm, jv dict, const char *name, const char *dname, int required, uint32_t *len) {
    jv v = required ? member(vm, dict, name, dname) : opt_member(vm, dict, name);
    uint8_t *d;
    *len = 0;
    if (vm->ctl) return 0;
    if (v.t == JT_UNDEF && !required) return (const uint8_t *)"";
    if (!js_is_buffer_source(vm, v)) {
        char m[120];
        int k = 0;
        const char *a;
        for (a = dname; *a; a++) m[k++] = *a;
        m[k++] = '.';
        for (a = name; *a; a++) m[k++] = *a;
        for (a = " is not a BufferSource"; *a; a++) m[k++] = *a;
        m[k] = 0;
        js_throw_err(vm, JE_TYPE, m);
        return 0;
    }
    d = js_buffer_bytes(vm, v, len);
    return d ? d : (const uint8_t *)"";
}

static const uint8_t *data_arg(js_vm_t *vm, jv v, const char *op, const char *nth, uint32_t *len) {
    uint8_t *d;
    *len = 0;
    if (!js_is_buffer_source(vm, v)) {
        char t[120];
        int k = 0;
        const char *a;
        for (a = nth; *a; a++) t[k++] = *a;
        for (a = " argument is not instance of ArrayBuffer, Buffer, TypedArray, or DataView."; *a; a++) t[k++] = *a;
        t[k] = 0;
        type_err(vm, op, t);
        return 0;
    }
    d = js_buffer_bytes(vm, v, len);
    return d ? d : (const uint8_t *)"";
}

/* the usages argument: a mask, -1 after a throw */
static int usages_of(js_vm_t *vm, jv v, const char *op, const char *nth) {
    uint32_t arr = 0, n, i;
    int mask = 0;
    if (v.t != JT_OBJ) {
        char t[100];
        int k = 0;
        const char *a;
        for (a = nth; *a; a++) t[k++] = *a;
        for (a = " argument is not a sequence."; *a; a++) t[k++] = *a;
        t[k] = 0;
        type_err(vm, op, t);
        return -1;
    }
    js_iter_values(vm, v, &arr);
    if (vm->ctl || !arr) return -1;
    n = JOBJ(vm, arr)->alen;
    for (i = 0; i < n; i++) {
        jv u = js_array_get(vm, arr, i);
        uint32_t s = js_to_string(vm, u);
        int k;
        if (vm->ctl) return -1;
        for (k = 0; k < 8; k++) if (c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, k_usage_names[k])) break;
        if (k == 8) {
            char t[200];
            int q = 0, j;
            const char *a;
            for (a = nth; *a; a++) t[q++] = *a;
            t[q++] = '[';
            if (i >= 10) t[q++] = (char)('0' + (i / 10) % 10);
            t[q++] = (char)('0' + i % 10);
            for (a = "] '"; *a; a++) t[q++] = *a;
            for (j = 0; j < (int)JSTR(vm, s)->len && j < 40; j++) t[q++] = JSTR(vm, s)->s[j];
            for (a = "' is not a valid enum value of type KeyUsage."; *a; a++) t[q++] = *a;
            t[q] = 0;
            type_err(vm, op, t);
            return -1;
        }
        mask |= 1 << k;
    }
    return mask;
}

static int is_key(js_vm_t *vm, jv v) { return v.t == JT_OBJ && JOBJ(vm, v.a)->cls == JS_CLASS_CKEY; }

static jv key_arg_err(js_vm_t *vm, const char *op, const char *nth) {
    char t[80];
    int k = 0;
    const char *a;
    for (a = nth; *a; a++) t[k++] = *a;
    for (a = " argument is not of type CryptoKey."; *a; a++) t[k++] = *a;
    t[k] = 0;
    return type_err(vm, op, t);
}

static uint8_t *key_bytes(js_vm_t *vm, jv key, uint32_t *len) { return js_buffer_bytes(vm, jv_obj(JOBJ(vm, key.a)->x0), len); }

/* the key fits the operation: same algorithm and the usage; 0 after a throw */
static int key_ok(js_vm_t *vm, jv key, int alg, int usage) {
    uint32_t x = JOBJ(vm, key.a)->x2;
    if (K_ALG(x) != alg) { dom(vm, "InvalidAccessError", "Key algorithm mismatch"); return 0; }
    if (!(K_USAGES(x) & usage)) {
        /* node's messages: "Unable to use this key to <usage>", and
         * "baseKey does not have <usage> usage" for the derivations */
        char m[64];
        int k = 0, i;
        const char *t, *u = "";
        for (i = 0; i < 8; i++) if (usage == (1 << i)) u = k_usage_names[i];
        if (usage == U_DERIVEBITS || usage == U_DERIVEKEY) {
            for (t = "baseKey does not have "; *t; t++) m[k++] = *t;
            for (t = u; *t; t++) m[k++] = *t;
            for (t = " usage"; *t; t++) m[k++] = *t;
        } else {
            for (t = "Unable to use this key to "; *t; t++) m[k++] = *t;
            for (t = u; *t; t++) m[k++] = *t;
        }
        m[k] = 0;
        dom(vm, "InvalidAccessError", m);
        return 0;
    }
    return 1;
}

/* ---- CryptoKey ---- */

static uint32_t alg_object(js_vm_t *vm, int alg, int hash, uint32_t bits) {
    uint32_t o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    if (!o) return 0;
    js_define(vm, o, KEY(vm, "name"), jv_str(KEY(vm, k_alg_names[alg])), P_DEFAULT);
    if (alg >= A_GCM && alg <= A_KW) js_define(vm, o, KEY(vm, "length"), jv_int((int32_t)bits), P_DEFAULT);
    if (alg == A_HMAC) {
        uint32_t h = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
        if (!h) return 0;
        js_define(vm, h, KEY(vm, "name"), jv_str(KEY(vm, k_hash_names[hash])), P_DEFAULT);
        js_define(vm, o, KEY(vm, "length"), jv_int((int32_t)bits), P_DEFAULT);
        js_define(vm, o, KEY(vm, "hash"), jv_obj(h), P_DEFAULT);
    }
    return o;
}

/* bits: the algorithm length (AES, HMAC); 0 after a throw */
static uint32_t key_new(js_vm_t *vm, int alg, int hash, uint32_t bits, int ext, int usages, const uint8_t *d, uint32_t n) {
    uint32_t k = js_obj_new(vm, JS_CLASS_CKEY, vm->p_ckey), rec, ao, ua, b;
    int i;
    if (!k) return 0;
    b = abuf_of(vm, d, n);
    rec = js_obj_new(vm, JS_CLASS_OBJECT, 0);
    ao = alg_object(vm, alg, hash, bits);
    ua = js_array_new(vm, 8);
    if (!b || !rec || !ao || !ua) return 0;
    for (i = 0; i < 8; i++) if (usages & (1 << i)) js_array_push(vm, ua, jv_str(KEY(vm, k_usage_names[i])));
    js_define(vm, rec, KEY(vm, "algorithm"), jv_obj(ao), P_DEFAULT);
    js_define(vm, rec, KEY(vm, "usages"), jv_obj(ua), P_DEFAULT);
    JOBJ(vm, k)->x0 = b;
    JOBJ(vm, k)->x1 = rec;
    JOBJ(vm, k)->x2 = (uint32_t)alg | ((uint32_t)hash << 8) | (ext ? K_EXT : 0u) | ((uint32_t)usages << 16);
    return k;
}

/* type 0, extractable 1, algorithm 2, usages 3 */
static jv key_get(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)argv; (void)argc;
    if (!is_key(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    if (m == 0) {
        static const char *const types[3] = { "secret", "public", "private" };
        int t = K_TYPE(JOBJ(vm, thisv.a)->x2);
        return jv_str(KEY(vm, types[t < 3 ? t : 0]));
    }
    if (m == 1) return jv_bool((JOBJ(vm, thisv.a)->x2 & K_EXT) != 0);
    return js_get_c(vm, jv_obj(JOBJ(vm, thisv.a)->x1), m == 2 ? "algorithm" : "usages");
}

/* ---- key lengths and imports ---- */

static int aes_alg(int a) { return a >= A_GCM && a <= A_KW; }

/* the length in bits of a key for alg/dict (SOP_LEN); 0 after a throw */
static uint32_t key_length(js_vm_t *vm, int alg, jv dict, int *hash_out) {
    jv l;
    *hash_out = 0;
    if (aes_alg(alg)) {
        jf64 f;
        uint32_t v;
        l = member(vm, dict, "length", "AesDerivedKeyParams");
        if (vm->ctl) return 0;
        f = js_to_integer(vm, l);
        if (vm->ctl) return 0;
        v = js_to_uint32(vm, jv_num(f));
        if (vm->ctl) return 0;
        if (v != 128 && v != 192 && v != 256) {
            dom(vm, "OperationError", "AES key length must be 128, 192, or 256 bits");
            return 0;
        }
        return v;
    }
    /* HMAC: the given length, else the block size of the hash */
    *hash_out = hash_of(vm, dict, "HmacImportParams");
    if (vm->ctl) return 0;
    l = opt_member(vm, dict, "length");
    if (vm->ctl) return 0;
    if (l.t != JT_UNDEF) {
        uint32_t v = js_to_uint32(vm, l);
        if (vm->ctl) return 0;
        if (!v) { dom(vm, "OperationError", "HmacKeyGenParams.length cannot be 0"); return 0; }
        return v;
    }
    return (uint32_t)js_hash_block(*hash_out) * 8u;
}

static const uint8_t k_b64u_ok[1] = { 0 };

static int b64u_val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '-') return 62;
    if (c == '_') return 63;
    return -1;
}

/* base64url without padding into out (cap bytes): the length, -1 when bad */
static int b64u_decode(const char *s, int n, uint8_t *out, int cap) {
    uint32_t acc = 0;
    int bits = 0, o = 0, i;
    (void)k_b64u_ok;
    while (n > 0 && s[n - 1] == '=') n--;
    if (n % 4 == 1) return -1;
    for (i = 0; i < n; i++) {
        int v = b64u_val(s[i]);
        if (v < 0) return -1;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (o >= cap) return -1;
            out[o++] = (uint8_t)(acc >> bits);
        }
    }
    return o;
}

static uint32_t b64u_encode(js_vm_t *vm, const uint8_t *d, uint32_t n) {
    static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    js_sb_t b;
    uint32_t i;
    js_sb_init(vm, &b);
    for (i = 0; i + 2 < n; i += 3) {
        uint32_t v = ((uint32_t)d[i] << 16) | ((uint32_t)d[i + 1] << 8) | d[i + 2];
        js_sb_ch(vm, &b, t[v >> 18]); js_sb_ch(vm, &b, t[(v >> 12) & 63u]);
        js_sb_ch(vm, &b, t[(v >> 6) & 63u]); js_sb_ch(vm, &b, t[v & 63u]);
    }
    if (n - i == 1) {
        uint32_t v = (uint32_t)d[i] << 16;
        js_sb_ch(vm, &b, t[v >> 18]); js_sb_ch(vm, &b, t[(v >> 12) & 63u]);
    } else if (n - i == 2) {
        uint32_t v = ((uint32_t)d[i] << 16) | ((uint32_t)d[i + 1] << 8);
        js_sb_ch(vm, &b, t[v >> 18]); js_sb_ch(vm, &b, t[(v >> 12) & 63u]); js_sb_ch(vm, &b, t[(v >> 6) & 63u]);
    }
    return js_sb_finish(vm, &b);
}

/* the JWK "alg" of a key */
static int jwk_alg_name(int alg, int hash, uint32_t bits, char *o) {
    int k = 0;
    const char *s;
    if (alg == A_HMAC) {
        o[k++] = 'H'; o[k++] = 'S';
        if (hash == 1) o[k++] = '1';
        else { s = hash == 2 ? "256" : hash == 3 ? "384" : "512"; while (*s) o[k++] = *s++; }
    } else {
        o[k++] = 'A';
        s = bits == 128 ? "128" : bits == 192 ? "192" : "256";
        while (*s) o[k++] = *s++;
        s = alg == A_GCM ? "GCM" : alg == A_CBC ? "CBC" : alg == A_CTR ? "CTR" : "KW";
        while (*s) o[k++] = *s++;
    }
    o[k] = 0;
    return k;
}

static int str_member(js_vm_t *vm, jv o, const char *name, uint32_t *s) {
    jv v = js_get_c(vm, o, name);
    *s = 0;
    if (vm->ctl) return -1;
    if (v.t == JT_UNDEF) return 0;
    *s = js_to_string(vm, v);
    return vm->ctl ? -1 : 1;
}

#define KEY_MAX 512

/* the common end of importKey: a key or 0 after a throw. raw holds the
 * bytes (n), dict the normalized dictionary */
static uint32_t import_raw(js_vm_t *vm, int alg, jv dict, int ext, int usages, const uint8_t *raw, uint32_t n, int from_jwk) {
    int hash = 0;
    uint32_t bits = n * 8u;
    if (usages & ~k_allowed[alg]) {
        char m[64];
        int k = 0;
        const char *a;
        for (a = "Unsupported key usage for "; *a; a++) m[k++] = *a;
        for (a = k_alg_names[alg]; *a; a++) m[k++] = *a;
        for (a = " key"; *a; a++) m[k++] = *a;
        m[k] = 0;
        dom(vm, "SyntaxError", m);
        return 0;
    }
    if (aes_alg(alg)) {
        if (n != 16 && n != 24 && n != 32) { dom(vm, "DataError", "Invalid key length"); return 0; }
    } else if (alg == A_HMAC) {
        jv l;
        hash = hash_of(vm, dict, "HmacImportParams");
        if (vm->ctl) return 0;
        if (!n) { dom(vm, "DataError", "Zero-length key is not supported"); return 0; }
        l = opt_member(vm, dict, "length");
        if (vm->ctl) return 0;
        if (l.t != JT_UNDEF) {
            uint32_t v = js_to_uint32(vm, l);
            if (vm->ctl) return 0;
            if (v > n * 8u || v <= (n - 1) * 8u) { dom(vm, "DataError", "Invalid key length"); return 0; }
            bits = v;
        }
    } else {
        /* PBKDF2, HKDF */
        if (from_jwk) { dom(vm, "NotSupportedError", "Unable to import key with format jwk"); return 0; }
        if (ext) {
            dom(vm, "SyntaxError", alg == A_PBKDF2 ? "PBKDF2 keys are not extractable" : "HKDF keys are not extractable");
            return 0;
        }
        bits = 0;
    }
    if (!usages) { dom(vm, "SyntaxError", "Usages cannot be empty when importing a secret key."); return 0; }
    return key_new(vm, alg, hash, bits, ext, usages, raw, n);
}

static uint32_t import_jwk(js_vm_t *vm, int alg, jv dict, int ext, int usages, jv jwk) {
    uint32_t s, ks = 0;
    uint8_t raw[KEY_MAX];
    int n, r;
    if (jwk.t != JT_OBJ) { js_throw_err(vm, JE_TYPE, "The \"keyData\" argument must be of type object."); return 0; }
    if (alg == A_PBKDF2 || alg == A_HKDF) { dom(vm, "NotSupportedError", "Unable to import key with format jwk"); return 0; }
    if (usages & ~k_allowed[alg]) return import_raw(vm, alg, dict, ext, usages, (const uint8_t *)"", 0, 1);
    r = str_member(vm, jwk, "kty", &s);
    if (r < 0) return 0;
    if (r == 0 || !c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, "oct")) { dom(vm, "DataError", "Invalid JWK \"kty\" Parameter"); return 0; }
    r = str_member(vm, jwk, "k", &ks);
    if (r < 0) return 0;
    if (r == 0) { dom(vm, "DataError", "Invalid JWK \"k\" Parameter"); return 0; }
    n = b64u_decode(JSTR(vm, ks)->s, (int)JSTR(vm, ks)->len, raw, KEY_MAX);
    if (n < 0) { dom(vm, "DataError", "Invalid keyData"); return 0; }
    r = str_member(vm, jwk, "use", &s);
    if (r < 0) return 0;
    if (r == 1 && usages && !c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, alg == A_HMAC ? "sig" : "enc")) {
        dom(vm, "DataError", "Invalid JWK \"use\" Parameter");
        return 0;
    }
    {   /* key_ops must hold every requested usage */
        jv ops = js_get_c(vm, jwk, "key_ops");
        if (vm->ctl) return 0;
        if (ops.t != JT_UNDEF) {
            int have = usages_of(vm, ops, "importKey", "jwk.key_ops");
            if (have < 0) return 0;
            if ((usages & have) != usages) { dom(vm, "DataError", "Key operations and usage mismatch"); return 0; }
        }
    }
    {
        jv e = js_get_c(vm, jwk, "ext");
        if (vm->ctl) return 0;
        if (e.t != JT_UNDEF && !js_truthy(vm, e) && ext) { dom(vm, "DataError", "JWK \"ext\" Parameter and extractable mismatch"); return 0; }
    }
    r = str_member(vm, jwk, "alg", &s);
    if (r < 0) return 0;
    if (r == 1) {
        char want[16];
        int wl, hash = 0;
        uint32_t bits = (uint32_t)n * 8u;
        if (alg == A_HMAC) {
            hash = hash_of(vm, dict, "HmacImportParams");
            if (vm->ctl) return 0;
        }
        wl = jwk_alg_name(alg, hash, bits, want);
        if (aes_alg(alg) && n != 16 && n != 24 && n != 32) { dom(vm, "DataError", "Invalid key length"); return 0; }
        if (!c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, want) || wl == 0) {
            dom(vm, "DataError", "JWK \"alg\" does not match the requested algorithm");
            return 0;
        }
    }
    return import_raw(vm, alg, dict, ext, usages, raw, (uint32_t)n, 1);
}

/* format: 1 raw, 2 jwk, 3 spki, 4 pkcs8; 0 after a throw (a TypeError for a bad enum) */
static int format_of(js_vm_t *vm, jv v, const char *op) {
    uint32_t s = js_to_string(vm, v);
    char t[120];
    int k = 0, j;
    const char *a;
    if (vm->ctl) return 0;
    if (c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, "raw")) return 1;
    if (c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, "jwk")) return 2;
    if (c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, "spki")) return 3;
    if (c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, "pkcs8")) return 4;
    for (a = "1st argument '"; *a; a++) t[k++] = *a;
    for (j = 0; j < (int)JSTR(vm, s)->len && j < 40; j++) t[k++] = JSTR(vm, s)->s[j];
    for (a = "' is not a valid enum value of type KeyFormat."; *a; a++) t[k++] = *a;
    t[k] = 0;
    type_err(vm, op, t);
    return 0;
}

/* the exported form of a key: an ArrayBuffer (raw) or a JWK object */
static jv export_key(js_vm_t *vm, int fmt, jv key) {
    uint32_t x = JOBJ(vm, key.a)->x2, len, o, ops;
    uint8_t *d;
    int alg = K_ALG(x), i;
    if (pk_alg(alg)) return pk_export(vm, fmt, key);
    if (alg == A_PBKDF2 || alg == A_HKDF) {
        return dom(vm, "NotSupportedError", alg == A_PBKDF2 ? "PBKDF2 key export is not supported" : "HKDF key export is not supported");
    }
    if (fmt >= 3) return dom(vm, "NotSupportedError", "Unable to export a raw secret key in this format");
    if (!(x & K_EXT)) return dom(vm, "InvalidAccessError", "key is not extractable");
    d = key_bytes(vm, key, &len);
    if (fmt == 1) {
        o = abuf_of(vm, d, len);
        return o ? jv_obj(o) : jv_undef();
    }
    {
        char an[16];
        jv algv = js_get_c(vm, jv_obj(JOBJ(vm, key.a)->x1), "algorithm"), lv;
        uint32_t bits, ks;
        lv = js_get_c(vm, algv, "length");
        bits = (uint32_t)js_to_int32(vm, lv);
        jwk_alg_name(alg, K_HASH(x), aes_alg(alg) ? len * 8u : bits, an);
        o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
        ops = js_array_new(vm, 8);
        if (!o || !ops) return jv_undef();
        for (i = 0; i < 8; i++) if (K_USAGES(x) & (1 << i)) js_array_push(vm, ops, jv_str(KEY(vm, k_usage_names[i])));
        d = key_bytes(vm, key, &len);
        ks = b64u_encode(vm, d, len);
        if (!ks) return jv_undef();
        js_define(vm, o, KEY(vm, "key_ops"), jv_obj(ops), P_DEFAULT);
        js_define(vm, o, KEY(vm, "ext"), jv_bool(1), P_DEFAULT);
        js_define(vm, o, KEY(vm, "alg"), jv_str(js_str_c(vm, an)), P_DEFAULT);
        js_define(vm, o, KEY(vm, "kty"), jv_str(KEY(vm, "oct")), P_DEFAULT);
        js_define(vm, o, KEY(vm, "k"), jv_str(ks), P_DEFAULT);
        return jv_obj(o);
    }
}

/* ---- the cipher operations ---- */

/* encrypt (dir 0) or decrypt (dir 1) d with an AES key: an ArrayBuffer */
static jv aes_crypt(js_vm_t *vm, int alg, jv dict, jv key, const uint8_t *d, uint32_t n, int dir) {
    aes_t a;
    uint32_t kl, o;
    uint8_t *kd = key_bytes(vm, key, &kl), *q;
    if (!kd || aes_setkey(&a, kd, (int)kl) != 0) return dom(vm, "OperationError", "The operation failed for an operation-specific reason");
    if (alg == A_GCM) {
        uint32_t ivl, al, tl = 128, tb;
        const uint8_t *iv, *aad;
        uint8_t h[16], j0[16], tag[16], z[16];
        jv tv;
        iv = bytes_member(vm, dict, "iv", "AesGcmParams", 1, &ivl);
        if (vm->ctl) return jv_undef();
        aad = bytes_member(vm, dict, "additionalData", "AesGcmParams", 0, &al);
        if (vm->ctl) return jv_undef();
        tv = opt_member(vm, dict, "tagLength");
        if (vm->ctl) return jv_undef();
        if (tv.t != JT_UNDEF) {
            tl = js_to_uint32(vm, tv);
            if (vm->ctl) return jv_undef();
        }
        if (tl != 32 && tl != 64 && tl != 96 && tl != 104 && tl != 112 && tl != 120 && tl != 128)
            return dom(vm, "OperationError", "is not a valid AES-GCM tag length");
        if (!ivl) return dom(vm, "OperationError", "Invalid initialization vector");
        tb = tl / 8u;
        mset(z, 0, 16);
        aes_enc(&a, z, h);
        gcm_j0(&a, h, iv, ivl, j0);
        if (dir == 0) {
            o = js_abuf_new(vm, n + tb);
            if (!o) return jv_undef();
            q = abuf_ptr(vm, o);
            gcm_ctr(&a, j0, d, q, n);
            gcm_tag(&a, h, j0, aad, al, q, n, tag);
            mcpy(q + n, tag, tb);
        } else {
            uint32_t k, diff = 0;
            if (n < tb) return dom(vm, "OperationError", "The provided data is too small.");
            gcm_tag(&a, h, j0, aad, al, d, n - tb, tag);
            for (k = 0; k < tb; k++) diff |= (uint32_t)(tag[k] ^ d[n - tb + k]);
            if (diff) return dom(vm, "OperationError", "The operation failed for an operation-specific reason");
            o = js_abuf_new(vm, n - tb);
            if (!o) return jv_undef();
            q = abuf_ptr(vm, o);
            gcm_ctr(&a, j0, d, q, n - tb);
        }
        return jv_obj(o);
    }
    if (alg == A_CBC) {
        uint32_t ivl, i, k;
        const uint8_t *iv = bytes_member(vm, dict, "iv", "AesCbcParams", 1, &ivl);
        uint8_t prev[16], blk[16];
        if (vm->ctl) return jv_undef();
        if (ivl != 16) return dom(vm, "OperationError", "algorithm.iv must contain exactly 16 bytes");
        mcpy(prev, iv, 16);
        if (dir == 0) {
            uint32_t total = (n / 16u + 1u) * 16u;
            uint8_t pad = (uint8_t)(total - n);
            o = js_abuf_new(vm, total);
            if (!o) return jv_undef();
            q = abuf_ptr(vm, o);
            for (i = 0; i < total; i += 16) {
                for (k = 0; k < 16; k++) blk[k] = (uint8_t)((i + k < n ? d[i + k] : pad) ^ prev[k]);
                aes_enc(&a, blk, prev);
                mcpy(q + i, prev, 16);
            }
            return jv_obj(o);
        }
        if (!n || n % 16u) return dom(vm, "OperationError", "The operation failed for an operation-specific reason");
        {
            uint8_t last[16], p;
            uint32_t bad = 0;
            /* the padding is in the last block: check it before allocating */
            mcpy(blk, d + n - 16, 16);
            aes_dec(&a, blk, last);
            for (k = 0; k < 16; k++) last[k] ^= n >= 32 ? d[n - 32 + k] : iv[k];
            p = last[15];
            if (p == 0 || p > 16) bad = 1;
            for (k = 0; k < p && k < 16 && !bad; k++) if (last[15 - k] != p) bad = 1;
            if (bad) return dom(vm, "OperationError", "The operation failed for an operation-specific reason");
            o = js_abuf_new(vm, n - p);
            if (!o) return jv_undef();
            q = abuf_ptr(vm, o);
            for (i = 0; i < n; i += 16) {
                aes_dec(&a, d + i, blk);
                for (k = 0; k < 16; k++) {
                    uint8_t v = (uint8_t)(blk[k] ^ prev[k]);
                    if (i + k < n - p) q[i + k] = v;
                }
                mcpy(prev, d + i, 16);
            }
            return jv_obj(o);
        }
    }
    {   /* AES-CTR: the rightmost `length` bits of the counter block count */
        uint32_t cl, len, i, k, blocks;
        const uint8_t *cb = bytes_member(vm, dict, "counter", "AesCtrParams", 1, &cl);
        uint8_t ctr[16], ks[16];
        jv lv;
        if (vm->ctl) return jv_undef();
        lv = member(vm, dict, "length", "AesCtrParams");
        if (vm->ctl) return jv_undef();
        len = js_to_uint32(vm, lv);
        if (vm->ctl) return jv_undef();
        if (cl != 16) return dom(vm, "OperationError", "algorithm.counter must contain exactly 16 bytes");
        if (len == 0 || len > 128) return dom(vm, "OperationError", "AES-CTR algorithm.length must be between 1 and 128");
        blocks = (n + 15u) / 16u;
        if (len < 32 && blocks > (1u << len)) return dom(vm, "OperationError", "The operation failed for an operation-specific reason");
        mcpy(ctr, cb, 16);
        o = js_abuf_new(vm, n);
        if (!o) return jv_undef();
        q = abuf_ptr(vm, o);
        for (i = 0; i < n; i += 16) {
            uint32_t bit;
            aes_enc(&a, ctr, ks);
            for (k = 0; k < 16 && i + k < n; k++) q[i + k] = (uint8_t)(d[i + k] ^ ks[k]);
            /* add one to the low len bits, carrying inside them only */
            for (bit = 0; bit < len; bit += 8) {
                int byte = 15 - (int)(bit / 8u);
                uint32_t width = len - bit >= 8 ? 8u : len - bit;
                uint8_t mask = (uint8_t)((1u << width) - 1u), low = (uint8_t)(ctr[byte] & mask);
                low = (uint8_t)((low + 1u) & mask);
                ctr[byte] = (uint8_t)((ctr[byte] & (uint8_t)~mask) | low);
                if (low) break;
            }
        }
        return jv_obj(o);
    }
}

/* ---- the public-key algorithms (Lot 152) ----
 *
 * Key store (x0): ECDSA/ECDH private d || X || Y, public X || Y; Ed25519
 * and X25519 private seed || public, public the 32 bytes; RSA the PKCS #1
 * DER (RSAPrivateKey or RSAPublicKey). x2 keeps the curve (EC) or the
 * hash (RSA) in the hash field and the key type in bits 13-14. The
 * arithmetic is wf_jsbn.c, wf_jsec.c, wf_jsed.c, wf_jsrsa.c and the DER
 * forms wf_jsasn1.c. Messages follow node 24. */

static const char *const k_curve_names[4] = { "", "P-256", "P-384", "P-521" };
static const uint8_t k_pub_usages[A_COUNT] = { 0, 0, 0, 0, 0, 0, 0, 0,
    U_VERIFY, U_VERIFY, U_ENCRYPT | U_WRAP, U_VERIFY, 0, U_VERIFY, 0 };
static const uint8_t k_priv_usages[A_COUNT] = { 0, 0, 0, 0, 0, 0, 0, 0,
    U_SIGN, U_SIGN, U_DECRYPT | U_UNWRAP, U_SIGN, U_DERIVEKEY | U_DERIVEBITS, U_SIGN, U_DERIVEKEY | U_DERIVEBITS };

static int rsa_family(int a) { return a >= A_RSASSA && a <= A_RSAOAEP; }
static int ec_family(int a) { return a == A_ECDSA || a == A_ECDH; }

static pk_rsa g_rsa;
static pk_key g_pk;
static uint8_t g_der[2800], g_store[2800];

static void pk_rnd(void *ctx, uint8_t *out, uint32_t n) { js_crypto_random((js_vm_t *)ctx, out, n); }

static jv op_error(js_vm_t *vm) { return dom(vm, "OperationError", "The operation failed for an operation-specific reason"); }

/* "Unsupported key usage for <alg> key" */
static jv usage_error(js_vm_t *vm, int alg) {
    char m[80];
    int k = 0;
    const char *a;
    for (a = "Unsupported key usage for "; *a; a++) m[k++] = *a;
    for (a = k_alg_names[alg]; *a; a++) m[k++] = *a;
    for (a = " key"; *a; a++) m[k++] = *a;
    m[k] = 0;
    return dom(vm, "SyntaxError", m);
}

/* the namedCurve member: 1..3, 0 after a throw */
static int named_curve(js_vm_t *vm, jv dict, const char *dname) {
    jv v = member(vm, dict, "namedCurve", dname);
    uint32_t s;
    int c;
    if (vm->ctl) return 0;
    s = js_to_string(vm, v);
    if (vm->ctl) return 0;
    for (c = 1; c <= 3; c++) if (c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, k_curve_names[c])) return c;
    dom(vm, "NotSupportedError", "Unrecognized namedCurve");
    return 0;
}

/* a new public-key CryptoKey; the algorithm object gets the curve or the
 * RSA members */
static uint32_t pk_key_new(js_vm_t *vm, int alg, int aux, int type, int ext, int usages, const uint8_t *d, uint32_t n, const pk_rsa *rsa) {
    uint32_t k = key_new(vm, alg, aux, 0, ext, usages, d, n), ao;
    jv av;
    if (!k) return 0;
    JOBJ(vm, k)->x2 |= (uint32_t)type << 13;
    av = js_get_c(vm, jv_obj(JOBJ(vm, k)->x1), "algorithm");
    if (vm->ctl || av.t != JT_OBJ) return 0;
    ao = av.a;
    if (ec_family(alg)) js_define(vm, ao, KEY(vm, "namedCurve"), jv_str(KEY(vm, k_curve_names[aux])), P_DEFAULT);
    if (rsa_family(alg) && rsa) {
        uint32_t e = js_typed_new(vm, 1, bn_bytes(&rsa->e)), h = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object), l;
        uint8_t *q;
        if (!e || !h) return 0;
        q = js_buffer_bytes(vm, jv_obj(e), &l);
        if (q) bn_to_be(&rsa->e, q, l);
        js_define(vm, h, KEY(vm, "name"), jv_str(KEY(vm, k_hash_names[aux])), P_DEFAULT);
        js_define(vm, ao, KEY(vm, "modulusLength"), jv_int(bn_bits(&rsa->n)), P_DEFAULT);
        js_define(vm, ao, KEY(vm, "publicExponent"), jv_obj(e), P_DEFAULT);
        js_define(vm, ao, KEY(vm, "hash"), jv_obj(h), P_DEFAULT);
    }
    return k;
}

static uint32_t rsa_key_new(js_vm_t *vm, int alg, int hash, int ext, int usages, pk_rsa *r) {
    uint32_t n = der_write_rsa(r, g_store, sizeof(g_store));
    if (!n) { op_error(vm); return 0; }
    return pk_key_new(vm, alg, hash, r->priv ? KT_PRIVATE : KT_PUBLIC, ext, usages, g_store, n, r);
}

static uint32_t pair_of(js_vm_t *vm, uint32_t pub, uint32_t priv) {
    uint32_t o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    if (!o || !pub || !priv) return 0;
    js_define(vm, o, KEY(vm, "publicKey"), jv_obj(pub), P_DEFAULT);
    js_define(vm, o, KEY(vm, "privateKey"), jv_obj(priv), P_DEFAULT);
    return o;
}

/* generateKey for the public-key algorithms: a CryptoKeyPair */
static jv pk_generate(js_vm_t *vm, int alg, jv dict, int ext, int usages) {
    int curve = 0, hash = 0, pu, qu;
    uint32_t bits = 0, pub, priv, o;
    pk_bn e;
    if (ec_family(alg)) {
        curve = named_curve(vm, dict, "EcKeyGenParams");
        if (!curve) return jv_undef();
    } else if (rsa_family(alg)) {
        jv l = member(vm, dict, "modulusLength", "RsaHashedKeyGenParams");
        const uint8_t *eb;
        uint32_t el;
        if (vm->ctl) return jv_undef();
        bits = js_to_uint32(vm, l);
        if (vm->ctl) return jv_undef();
        eb = bytes_member(vm, dict, "publicExponent", "RsaHashedKeyGenParams", 1, &el);
        if (!eb) return jv_undef();
        hash = hash_of(vm, dict, "RsaHashedKeyGenParams");
        if (!hash) return jv_undef();
        if (el > 8 || !bn_from_be(&e, eb, el)) return op_error(vm);
    }
    if (usages & ~(k_pub_usages[alg] | k_priv_usages[alg])) return usage_error(vm, alg);
    pu = usages & k_pub_usages[alg];
    qu = usages & k_priv_usages[alg];
    if (!qu) return dom(vm, "SyntaxError", "Usages cannot be empty when creating a key.");
    if (ec_family(alg)) {
        int sz = ec_size(curve);
        uint8_t st[200];
        if (!ec_generate(curve, st, st + sz, pk_rnd, vm)) return op_error(vm);
        pub = pk_key_new(vm, alg, curve, KT_PUBLIC, 1, pu, st + sz, (uint32_t)(2 * sz), 0);
        priv = pk_key_new(vm, alg, curve, KT_PRIVATE, ext, qu, st, (uint32_t)(3 * sz), 0);
        mset(st, 0, sizeof(st));
    } else if (alg == A_ED25519 || alg == A_X25519) {
        uint8_t st[64];
        js_crypto_random(vm, st, 32);
        if (alg == A_ED25519) ed25519_public(st + 32, st);
        else x25519_base(st + 32, st);
        pub = pk_key_new(vm, alg, 0, KT_PUBLIC, 1, pu, st + 32, 32, 0);
        priv = pk_key_new(vm, alg, 0, KT_PRIVATE, ext, qu, st, 64, 0);
        mset(st, 0, sizeof(st));
    } else {
        if (bits < 512) return dom(vm, "OperationError", "algorithm.modulusLength must be at least 512");
        if (bits > PK_MAX_BITS || (bits & 1u)) return dom(vm, "OperationError", "algorithm.modulusLength must be even and at most 4096 (a guest bound)");
        if (bn_bits(&e) < 2 || (bn_bits(&e) == 2 && e.d[0] < 3)) return dom(vm, "OperationError", "algorithm.publicExponent must be at least 3");
        if (!bn_is_odd(&e)) return op_error(vm);
        if (!rsa_generate(&g_rsa, (int)bits, &e, pk_rnd, vm)) return op_error(vm);
        priv = rsa_key_new(vm, alg, hash, ext, qu, &g_rsa);
        g_rsa.priv = 0;
        pub = rsa_key_new(vm, alg, hash, 1, pu, &g_rsa);
        mset((uint8_t *)&g_rsa, 0, sizeof(g_rsa));
    }
    o = pair_of(vm, pub, priv);
    return o ? jv_obj(o) : jv_undef();
}

/* the JWK members of a key: a base64url member into out, its length or -1
 * after a throw (0 when absent and not required) */
static int jwk_bytes(js_vm_t *vm, jv jwk, const char *name, uint8_t *out, int cap, int required) {
    uint32_t s;
    int r = str_member(vm, jwk, name, &s), n;
    if (r < 0) return -1;
    if (r == 0) {
        if (!required) return 0;
        {
            char m[48];
            int k = 0;
            const char *a;
            for (a = "Invalid JWK \""; *a; a++) m[k++] = *a;
            for (a = name; *a; a++) m[k++] = *a;
            for (a = "\" Parameter"; *a; a++) m[k++] = *a;
            m[k] = 0;
            dom(vm, "DataError", m);
        }
        return -1;
    }
    n = b64u_decode(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, out, cap);
    if (n < 0) { dom(vm, "DataError", "Invalid keyData"); return -1; }
    return n;
}

static int jwk_bn(js_vm_t *vm, jv jwk, const char *name, pk_bn *v) {
    static uint8_t b[PK_MAX_BITS / 8 + 8];
    int n = jwk_bytes(vm, jwk, name, b, (int)sizeof(b), 1);
    if (n < 0) return 0;
    if (!bn_from_be(v, b, (uint32_t)n)) { dom(vm, "DataError", "Invalid keyData"); return 0; }
    return 1;
}

/* the JWK "alg" of an RSA key (and Ed25519) */
static const char *rsa_jwk_alg(int alg, int hash) {
    static const char *const rs[5] = { "", "RS1", "RS256", "RS384", "RS512" };
    static const char *const ps[5] = { "", "PS1", "PS256", "PS384", "PS512" };
    static const char *const oa[5] = { "", "RSA-OAEP", "RSA-OAEP-256", "RSA-OAEP-384", "RSA-OAEP-512" };
    if (alg == A_RSASSA) return rs[hash];
    if (alg == A_RSAPSS) return ps[hash];
    return oa[hash];
}

/* the common checks of a JWK (use, key_ops, ext); 0 after a throw */
static int jwk_common(js_vm_t *vm, int alg, int ext, int usages, jv jwk) {
    uint32_t s;
    int r = str_member(vm, jwk, "use", &s);
    if (r < 0) return 0;
    if (r == 1 && usages) {
        const char *want = (alg == A_RSAOAEP || alg == A_ECDH || alg == A_X25519) ? "enc" : "sig";
        if (!c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, want)) { dom(vm, "DataError", "Invalid JWK \"use\" Parameter"); return 0; }
    }
    {
        jv ops = js_get_c(vm, jwk, "key_ops");
        if (vm->ctl) return 0;
        if (ops.t != JT_UNDEF) {
            int have = usages_of(vm, ops, "importKey", "jwk.key_ops");
            if (have < 0) return 0;
            if ((usages & have) != usages) { dom(vm, "DataError", "Key operations and usage mismatch"); return 0; }
        }
    }
    {
        jv e = js_get_c(vm, jwk, "ext");
        if (vm->ctl) return 0;
        if (e.t != JT_UNDEF && !js_truthy(vm, e) && ext) { dom(vm, "DataError", "JWK \"ext\" Parameter and extractable mismatch"); return 0; }
    }
    return 1;
}

/* the usages of an import against the key type; 0 after a throw */
static int import_usages(js_vm_t *vm, int alg, int type, int usages) {
    if (usages & ~(type == KT_PRIVATE ? k_priv_usages[alg] : k_pub_usages[alg])) { usage_error(vm, alg); return 0; }
    if (type == KT_PRIVATE && !usages) { dom(vm, "SyntaxError", "Usages cannot be empty when importing a private key."); return 0; }
    return 1;
}

static uint32_t import_pk_jwk(js_vm_t *vm, int alg, int aux, int ext, int usages, jv jwk) {
    uint32_t s;
    int r, priv;
    const char *kty = rsa_family(alg) ? "RSA" : ec_family(alg) ? "EC" : "OKP";
    if (jwk.t != JT_OBJ) { js_throw_err(vm, JE_TYPE, "The \"keyData\" argument must be of type object."); return 0; }
    r = str_member(vm, jwk, "kty", &s);
    if (r < 0) return 0;
    if (r == 0 || !c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, kty)) { dom(vm, "DataError", "Invalid JWK \"kty\" Parameter"); return 0; }
    {
        jv dv = js_get_c(vm, jwk, "d");
        if (vm->ctl) return 0;
        priv = dv.t != JT_UNDEF;
    }
    if (!import_usages(vm, alg, priv ? KT_PRIVATE : KT_PUBLIC, usages)) return 0;
    if (!jwk_common(vm, alg, ext, usages, jwk)) return 0;
    if (!rsa_family(alg)) {
        r = str_member(vm, jwk, "crv", &s);
        if (r < 0) return 0;
        if (r == 0 || !c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, ec_family(alg) ? k_curve_names[aux] : k_alg_names[alg])) {
            dom(vm, "DataError", "JWK \"crv\" does not match the requested algorithm");
            return 0;
        }
    }
    if (ec_family(alg)) {
        int sz = ec_size(aux);
        uint8_t st[200], xy[132];
        if (jwk_bytes(vm, jwk, "x", st + sz, sz + 1, 1) != sz) { if (!vm->ctl) dom(vm, "DataError", "Invalid keyData"); return 0; }
        if (jwk_bytes(vm, jwk, "y", st + 2 * sz, sz + 1, 1) != sz) { if (!vm->ctl) dom(vm, "DataError", "Invalid keyData"); return 0; }
        if (!ec_point_valid(aux, st + sz)) { dom(vm, "DataError", "Invalid keyData"); return 0; }
        if (priv) {
            uint32_t k;
            int i, diff = 0;
            if (jwk_bytes(vm, jwk, "d", st, sz + 1, 1) != sz) { if (!vm->ctl) dom(vm, "DataError", "Invalid keyData"); return 0; }
            if (!ec_public(aux, st, xy)) { dom(vm, "DataError", "Invalid keyData"); return 0; }
            for (i = 0; i < 2 * sz; i++) diff |= xy[i] ^ st[sz + i];
            if (diff) { dom(vm, "DataError", "Invalid keyData"); return 0; }
            k = pk_key_new(vm, alg, aux, KT_PRIVATE, ext, usages, st, (uint32_t)(3 * sz), 0);
            mset(st, 0, sizeof(st));
            return k;
        }
        return pk_key_new(vm, alg, aux, KT_PUBLIC, ext, usages, st + sz, (uint32_t)(2 * sz), 0);
    }
    if (!rsa_family(alg)) {
        uint8_t st[64], pub[32];
        int i, diff = 0;
        uint32_t k;
        if (alg == A_ED25519) {
            r = str_member(vm, jwk, "alg", &s);
            if (r < 0) return 0;
            if (r == 1 && !c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, "Ed25519") && !c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, "EdDSA")) {
                dom(vm, "DataError", "JWK \"alg\" does not match the requested algorithm");
                return 0;
            }
        }
        if (jwk_bytes(vm, jwk, "x", st + 32, 33, 1) != 32) { if (!vm->ctl) dom(vm, "DataError", "Invalid keyData"); return 0; }
        if (!priv) return pk_key_new(vm, alg, 0, KT_PUBLIC, ext, usages, st + 32, 32, 0);
        if (jwk_bytes(vm, jwk, "d", st, 33, 1) != 32) { if (!vm->ctl) dom(vm, "DataError", "Invalid keyData"); return 0; }
        if (alg == A_ED25519) ed25519_public(pub, st);
        else x25519_base(pub, st);
        for (i = 0; i < 32; i++) diff |= pub[i] ^ st[32 + i];
        if (diff) { dom(vm, "DataError", "Invalid keyData"); return 0; }
        k = pk_key_new(vm, alg, 0, KT_PRIVATE, ext, usages, st, 64, 0);
        mset(st, 0, sizeof(st));
        return k;
    }
    /* RSA */
    r = str_member(vm, jwk, "alg", &s);
    if (r < 0) return 0;
    if (r == 1 && !c_eq(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, rsa_jwk_alg(alg, aux))) {
        dom(vm, "DataError", "JWK \"alg\" does not match the requested algorithm");
        return 0;
    }
    mset((uint8_t *)&g_rsa, 0, sizeof(g_rsa));
    if (!jwk_bn(vm, jwk, "n", &g_rsa.n) || !jwk_bn(vm, jwk, "e", &g_rsa.e)) return 0;
    if (!rsa_check(&g_rsa)) { dom(vm, "DataError", "Invalid keyData"); return 0; }
    if (priv) {
        jv oth = js_get_c(vm, jwk, "oth");
        if (vm->ctl) return 0;
        if (oth.t != JT_UNDEF) { dom(vm, "NotSupportedError", "Multi-prime RSA keys are not supported"); return 0; }
        if (!jwk_bn(vm, jwk, "d", &g_rsa.d) || !jwk_bn(vm, jwk, "p", &g_rsa.p) || !jwk_bn(vm, jwk, "q", &g_rsa.q)) return 0;
        if (!rsa_complete(&g_rsa)) { dom(vm, "DataError", "Invalid keyData"); return 0; }
    }
    {
        uint32_t k = rsa_key_new(vm, alg, aux, ext, usages, &g_rsa);
        mset((uint8_t *)&g_rsa, 0, sizeof(g_rsa));
        return k;
    }
}

/* importKey for the public-key algorithms: fmt 1 raw, 2 jwk, 3 spki, 4 pkcs8 */
static uint32_t pk_import(js_vm_t *vm, int fmt, int alg, jv dict, int ext, int usages, jv data) {
    int aux = 0, type = fmt == 4 ? KT_PRIVATE : KT_PUBLIC, want;
    const uint8_t *d;
    uint32_t n;
    if (ec_family(alg)) {
        aux = named_curve(vm, dict, "EcKeyImportParams");
        if (!aux) return 0;
    } else if (rsa_family(alg)) {
        aux = hash_of(vm, dict, "RsaHashedImportParams");
        if (!aux) return 0;
    }
    if (fmt == 2) return import_pk_jwk(vm, alg, aux, ext, usages, data);
    if (fmt == 1 && rsa_family(alg)) {
        char m[64];
        int k = 0;
        const char *a;
        for (a = "Unable to import "; *a; a++) m[k++] = *a;
        for (a = k_alg_names[alg]; *a; a++) m[k++] = *a;
        for (a = " using raw format"; *a; a++) m[k++] = *a;
        m[k] = 0;
        dom(vm, "NotSupportedError", m);
        return 0;
    }
    if (!import_usages(vm, alg, type, usages)) return 0;
    d = data_arg(vm, data, "importKey", "2nd", &n);
    if (!d) return 0;
    if (fmt == 1) {
        uint8_t xy[132];
        if (ec_family(alg)) {
            if (!ec_decode_point(aux, d, n, xy)) { dom(vm, "DataError", "Invalid keyData"); return 0; }
            return pk_key_new(vm, alg, aux, KT_PUBLIC, ext, usages, xy, (uint32_t)(2 * ec_size(aux)), 0);
        }
        if (n != 32) { dom(vm, "DataError", "Invalid keyData"); return 0; }
        return pk_key_new(vm, alg, 0, KT_PUBLIC, ext, usages, d, 32, 0);
    }
    mset((uint8_t *)&g_pk, 0, sizeof(g_pk));
    g_pk.rsa = &g_rsa;
    if (n > sizeof(g_der)) { dom(vm, "DataError", "Invalid keyData"); return 0; }
    mcpy(g_der, d, n);
    if (!(fmt == 3 ? der_parse_spki(g_der, n, &g_pk) : der_parse_pkcs8(g_der, n, &g_pk))) { dom(vm, "DataError", "Invalid keyData"); return 0; }
    want = rsa_family(alg) ? PKT_RSA : ec_family(alg) ? PKT_EC : alg == A_ED25519 ? PKT_ED25519 : PKT_X25519;
    if (g_pk.type != want) { dom(vm, "DataError", "Invalid key type"); return 0; }
    if (want == PKT_EC && g_pk.curve != aux) { dom(vm, "DataError", "Named curve mismatch"); return 0; }
    if (want == PKT_RSA) {
        uint32_t k = rsa_key_new(vm, alg, aux, ext, usages, &g_rsa);
        mset((uint8_t *)&g_rsa, 0, sizeof(g_rsa));
        return k;
    }
    {
        uint8_t st[200];
        uint32_t k, l = 0;
        if (type == KT_PRIVATE) { mcpy(st, g_pk.d, g_pk.dlen); l = g_pk.dlen; }
        mcpy(st + l, g_pk.pub, g_pk.publen);
        k = pk_key_new(vm, alg, aux, type, ext, usages, st, l + g_pk.publen, 0);
        mset(st, 0, sizeof(st));
        mset((uint8_t *)&g_pk, 0, sizeof(g_pk));
        return k;
    }
}

/* "Unable to export <alg> <type> key using raw format" */
static jv raw_export_error(js_vm_t *vm, int alg, int type) {
    char m[96];
    int k = 0;
    const char *a;
    for (a = "Unable to export "; *a; a++) m[k++] = *a;
    for (a = k_alg_names[alg]; *a; a++) m[k++] = *a;
    for (a = type == KT_PRIVATE ? " private" : " public"; *a; a++) m[k++] = *a;
    for (a = " key using raw format"; *a; a++) m[k++] = *a;
    m[k] = 0;
    return dom(vm, "NotSupportedError", m);
}

static void put_b64(js_vm_t *vm, uint32_t o, const char *name, const uint8_t *d, uint32_t n) {
    uint32_t s = b64u_encode(vm, d, n);
    if (s) js_define(vm, o, KEY(vm, name), jv_str(s), P_DEFAULT);
}

static void put_bn(js_vm_t *vm, uint32_t o, const char *name, const pk_bn *v) {
    static uint8_t b[PK_MAX_BITS / 8 + 8];
    uint32_t n = bn_bytes(v);
    if (!n) { b[0] = 0; n = 1; } else bn_to_be(v, b, n);
    put_b64(vm, o, name, b, n);
}

/* exportKey for the public-key algorithms */
static jv pk_export(js_vm_t *vm, int fmt, jv key) {
    uint32_t x = JOBJ(vm, key.a)->x2, n, o;
    int alg = K_ALG(x), type = K_TYPE(x), aux = K_HASH(x), i;
    uint8_t *d = key_bytes(vm, key, &n);
    if (!(x & K_EXT)) return dom(vm, "InvalidAccessError", "key is not extractable");
    if (!d) return op_error(vm);
    if (fmt == 1) {
        if (type == KT_PRIVATE || rsa_family(alg)) return raw_export_error(vm, alg, type);
        if (ec_family(alg)) {
            uint8_t pt[134];
            pt[0] = 4;
            mcpy(pt + 1, d, n);
            o = abuf_of(vm, pt, n + 1);
        } else o = abuf_of(vm, d, n);
        return o ? jv_obj(o) : jv_undef();
    }
    if (fmt == 3 && type != KT_PUBLIC) return dom(vm, "InvalidAccessError", "Key must be a public key");
    if (fmt == 4 && type != KT_PRIVATE) return dom(vm, "InvalidAccessError", "Key must be a private key");
    if (rsa_family(alg) && !der_parse_rsa(d, n, &g_rsa)) return op_error(vm);
    if (fmt >= 3) {
        uint32_t l;
        mset((uint8_t *)&g_pk, 0, sizeof(g_pk));
        g_pk.priv = type == KT_PRIVATE;
        g_pk.rsa = &g_rsa;
        g_pk.type = rsa_family(alg) ? PKT_RSA : ec_family(alg) ? PKT_EC : alg == A_ED25519 ? PKT_ED25519 : PKT_X25519;
        g_pk.curve = aux;
        if (ec_family(alg)) {
            uint32_t sz = (uint32_t)ec_size(aux), off = g_pk.priv ? sz : 0;
            if (g_pk.priv) { mcpy(g_pk.d, d, sz); g_pk.dlen = sz; }
            mcpy(g_pk.pub, d + off, 2 * sz);
            g_pk.publen = 2 * sz;
        } else if (!rsa_family(alg)) {
            uint32_t off = g_pk.priv ? 32 : 0;
            if (g_pk.priv) { mcpy(g_pk.d, d, 32); g_pk.dlen = 32; }
            mcpy(g_pk.pub, d + off, 32);
            g_pk.publen = 32;
        }
        l = fmt == 3 ? der_write_spki(&g_pk, g_der, sizeof(g_der)) : der_write_pkcs8(&g_pk, g_der, sizeof(g_der));
        mset((uint8_t *)&g_pk, 0, sizeof(g_pk));
        mset((uint8_t *)&g_rsa, 0, sizeof(g_rsa));
        if (!l) return op_error(vm);
        o = abuf_of(vm, g_der, l);
        mset(g_der, 0, l);
        return o ? jv_obj(o) : jv_undef();
    }
    /* jwk, in node's member order */
    {
        uint32_t ops = js_array_new(vm, 8);
        o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
        if (!o || !ops) return jv_undef();
        for (i = 0; i < 8; i++) if (K_USAGES(x) & (1 << i)) js_array_push(vm, ops, jv_str(KEY(vm, k_usage_names[i])));
        js_define(vm, o, KEY(vm, "key_ops"), jv_obj(ops), P_DEFAULT);
        js_define(vm, o, KEY(vm, "ext"), jv_bool(1), P_DEFAULT);
        if (rsa_family(alg)) {
            js_define(vm, o, KEY(vm, "alg"), jv_str(KEY(vm, rsa_jwk_alg(alg, aux))), P_DEFAULT);
            js_define(vm, o, KEY(vm, "kty"), jv_str(KEY(vm, "RSA")), P_DEFAULT);
            put_bn(vm, o, "n", &g_rsa.n);
            put_bn(vm, o, "e", &g_rsa.e);
            if (type == KT_PRIVATE) {
                put_bn(vm, o, "d", &g_rsa.d);
                put_bn(vm, o, "p", &g_rsa.p);
                put_bn(vm, o, "q", &g_rsa.q);
                put_bn(vm, o, "dp", &g_rsa.dp);
                put_bn(vm, o, "dq", &g_rsa.dq);
                put_bn(vm, o, "qi", &g_rsa.qi);
            }
            mset((uint8_t *)&g_rsa, 0, sizeof(g_rsa));
        } else if (ec_family(alg)) {
            uint32_t sz = (uint32_t)ec_size(aux), off = type == KT_PRIVATE ? sz : 0;
            js_define(vm, o, KEY(vm, "kty"), jv_str(KEY(vm, "EC")), P_DEFAULT);
            put_b64(vm, o, "x", d + off, sz);
            put_b64(vm, o, "y", d + off + sz, sz);
            js_define(vm, o, KEY(vm, "crv"), jv_str(KEY(vm, k_curve_names[aux])), P_DEFAULT);
            if (type == KT_PRIVATE) put_b64(vm, o, "d", d, sz);
        } else {
            uint32_t off = type == KT_PRIVATE ? 32 : 0;
            if (alg == A_ED25519) js_define(vm, o, KEY(vm, "alg"), jv_str(KEY(vm, "Ed25519")), P_DEFAULT);
            js_define(vm, o, KEY(vm, "kty"), jv_str(KEY(vm, "OKP")), P_DEFAULT);
            js_define(vm, o, KEY(vm, "crv"), jv_str(KEY(vm, k_alg_names[alg])), P_DEFAULT);
            put_b64(vm, o, "x", d + off, 32);
            if (type == KT_PRIVATE) put_b64(vm, o, "d", d, 32);
        }
        return jv_obj(o);
    }
}

static int digest_of(int hash, const uint8_t *d, uint32_t n, uint8_t *out) {
    js_hash_t h;
    js_hash_init(&h, hash);
    js_hash_update(&h, d, n);
    return js_hash_final(&h, out);
}

/* sign (sig 0) or verify for ECDSA, Ed25519, RSASSA-PKCS1-v1_5, RSA-PSS */
static jv pk_sign(js_vm_t *vm, int alg, jv dict, jv key, const uint8_t *d, uint32_t n, const uint8_t *sig, uint32_t sl, int verify) {
    uint32_t x = JOBJ(vm, key.a)->x2, kl, o;
    uint8_t *kd = key_bytes(vm, key, &kl), dig[64], out[PK_MAX_BITS / 8];
    int aux = K_HASH(x), hash = aux, ok = 0;
    uint32_t salt = 0;
    if (alg == A_ECDSA) {
        hash = hash_of(vm, dict, "EcdsaParams");
        if (!hash) return jv_undef();
    } else if (alg == A_RSAPSS) {
        jv sv = member(vm, dict, "saltLength", "RsaPssParams");
        if (vm->ctl) return jv_undef();
        salt = js_to_uint32(vm, sv);
        if (vm->ctl) return jv_undef();
    }
    if (!kd) return op_error(vm);
    if (alg == A_ED25519) {
        if (verify) return jv_bool(sl == 64 && ed25519_verify(sig, d, n, kd));
        ed25519_sign(out, d, n, kd, kd + 32);
        o = abuf_of(vm, out, 64);
        return o ? jv_obj(o) : jv_undef();
    }
    digest_of(hash, d, n, dig);
    if (alg == A_ECDSA) {
        int sz = ec_size(aux);
        if (verify) return jv_bool(sl == (uint32_t)(2 * sz) && ecdsa_verify(aux, kd, dig, (uint32_t)js_hash_size(hash), sig, sl));
        if (!ecdsa_sign(aux, kd, dig, (uint32_t)js_hash_size(hash), out, pk_rnd, vm)) return op_error(vm);
        o = abuf_of(vm, out, (uint32_t)(2 * sz));
        return o ? jv_obj(o) : jv_undef();
    }
    if (!der_parse_rsa(kd, kl, &g_rsa)) return op_error(vm);
    if (verify) {
        ok = alg == A_RSASSA ? rsa_pkcs1_verify(&g_rsa, hash, dig, sig, sl) : rsa_pss_verify(&g_rsa, hash, dig, salt, sig, sl);
        mset((uint8_t *)&g_rsa, 0, sizeof(g_rsa));
        return jv_bool(ok);
    }
    ok = alg == A_RSASSA ? rsa_pkcs1_sign(&g_rsa, hash, dig, out) : rsa_pss_sign(&g_rsa, hash, dig, salt, out, pk_rnd, vm);
    kl = (uint32_t)rsa_bytes(&g_rsa);
    mset((uint8_t *)&g_rsa, 0, sizeof(g_rsa));
    if (!ok) return op_error(vm);
    o = abuf_of(vm, out, kl);
    return o ? jv_obj(o) : jv_undef();
}

/* RSA-OAEP encrypt (dir 0) or decrypt */
static jv pk_crypt(js_vm_t *vm, jv dict, jv key, const uint8_t *d, uint32_t n, int dir) {
    uint32_t x = JOBJ(vm, key.a)->x2, kl, ll, o;
    uint8_t *kd = key_bytes(vm, key, &kl);
    static uint8_t out[PK_MAX_BITS / 8];
    const uint8_t *label = bytes_member(vm, dict, "label", "RsaOaepParams", 0, &ll);
    int r;
    if (!label) return jv_undef();
    if (!kd || !der_parse_rsa(kd, kl, &g_rsa)) return op_error(vm);
    if (dir == 0) r = rsa_oaep_encrypt(&g_rsa, K_HASH(x), label, ll, d, n, out, pk_rnd, vm) ? rsa_bytes(&g_rsa) : -1;
    else r = rsa_oaep_decrypt(&g_rsa, K_HASH(x), label, ll, d, n, out);
    mset((uint8_t *)&g_rsa, 0, sizeof(g_rsa));
    if (r < 0) return op_error(vm);
    o = abuf_of(vm, out, (uint32_t)r);
    mset(out, 0, sizeof(out));
    return o ? jv_obj(o) : jv_undef();
}

/* ECDH / X25519 deriveBits: the shared secret, cut to lenv bits */
static jv pk_derive(js_vm_t *vm, int alg, jv dict, jv key, jv lenv) {
    jv pubv = member(vm, dict, "public", "EcdhKeyDeriveParams");
    uint32_t x = JOBJ(vm, key.a)->x2, px, kl, pl, full, bits, o;
    uint8_t *kd, *pd, sec[66];
    if (vm->ctl) return jv_undef();
    if (!is_key(vm, pubv)) return js_throw_err(vm, JE_TYPE, "Failed to normalize algorithm: public in passed algorithm is not of type CryptoKey.");
    px = JOBJ(vm, pubv.a)->x2;
    if (K_TYPE(px) != KT_PUBLIC) return dom(vm, "InvalidAccessError", "algorithm.public must be a public key");
    if (K_ALG(px) != alg) return dom(vm, "InvalidAccessError", "key algorithm mismatch");
    if (alg == A_ECDH && K_HASH(px) != K_HASH(x)) return dom(vm, "InvalidAccessError", "Named curve mismatch");
    kd = key_bytes(vm, key, &kl);
    pd = key_bytes(vm, pubv, &pl);
    if (!kd || !pd) return op_error(vm);
    if (alg == A_ECDH) {
        full = (uint32_t)ec_size(K_HASH(x));
        if (!ecdh_shared(K_HASH(x), kd, pd, sec)) return op_error(vm);
    } else {
        int i, z = 0;
        full = 32;
        x25519(sec, kd, pd);
        for (i = 0; i < 32; i++) z |= sec[i];
        if (!z) return op_error(vm);
    }
    if (lenv.t == JT_NULL || lenv.t == JT_UNDEF) bits = full * 8u;
    else {
        bits = js_to_uint32(vm, lenv);
        if (vm->ctl) return jv_undef();
    }
    if (bits > full * 8u) { mset(sec, 0, sizeof(sec)); return dom(vm, "OperationError", "derived bit length is too small"); }
    if (bits & 7u) sec[bits / 8u] &= (uint8_t)(0xFFu << (8u - (bits & 7u)));
    o = abuf_of(vm, sec, (bits + 7u) / 8u);
    mset(sec, 0, sizeof(sec));
    return o ? jv_obj(o) : jv_undef();
}

/* ---- the methods ---- */

static int is_subtle(js_vm_t *vm, jv v) { return v.t == JT_OBJ && JOBJ(vm, v.a)->cls == JS_CLASS_CRYPTO && JOBJ(vm, v.a)->x0 == 1; }

static int need_args(js_vm_t *vm, int argc, int n, const char *op) {
    char t[64];
    int k = 0;
    const char *a;
    if (argc >= n) return 1;
    t[k++] = (char)('0' + n);
    for (a = " arguments required, but only "; *a; a++) t[k++] = *a;
    t[k++] = (char)('0' + argc);
    for (a = " present."; *a; a++) t[k++] = *a;
    t[k] = 0;
    type_err(vm, op, t);
    return 0;
}

/* encrypt 0, decrypt 1 */
static jv m_crypt(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    const char *op = m ? "decrypt" : "encrypt";
    uint32_t p, n;
    const uint8_t *d;
    jv dict, r;
    int alg;
    if (!is_subtle(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    p = js_promise_new(vm);
    if (!p) return jv_undef();
    if (!need_args(vm, argc, 3, op)) return rejected(vm, p);
    alg = norm_alg(vm, argv[0], m ? SOP_DEC : SOP_ENC, &dict);
    if (!alg) return rejected(vm, p);
    if (!is_key(vm, argv[1])) { key_arg_err(vm, op, "2nd"); return rejected(vm, p); }
    d = data_arg(vm, argv[2], op, "3rd", &n);
    if (!d) return rejected(vm, p);
    if (!key_ok(vm, argv[1], alg, m ? U_DECRYPT : U_ENCRYPT)) return rejected(vm, p);
    r = alg == A_RSAOAEP ? pk_crypt(vm, dict, argv[1], d, n, (int)m) : aes_crypt(vm, alg, dict, argv[1], d, n, (int)m);
    return resolved(vm, p, r);
}

/* sign 0, verify 1 */
static jv m_sign(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    const char *op = m ? "verify" : "sign";
    uint32_t p, n, sl = 0, kl, o;
    const uint8_t *d, *sig = 0;
    uint8_t *kd, mac[64];
    jv dict;
    int alg, hl;
    hmac_t h;
    if (!is_subtle(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    p = js_promise_new(vm);
    if (!p) return jv_undef();
    if (!need_args(vm, argc, m ? 4 : 3, op)) return rejected(vm, p);
    alg = norm_alg(vm, argv[0], m ? SOP_VERIFY : SOP_SIGN, &dict);
    if (!alg) return rejected(vm, p);
    if (!is_key(vm, argv[1])) { key_arg_err(vm, op, "2nd"); return rejected(vm, p); }
    if (m) {
        sig = data_arg(vm, argv[2], op, "3rd", &sl);
        if (!sig) return rejected(vm, p);
    }
    d = data_arg(vm, argv[m ? 3 : 2], op, m ? "4th" : "3rd", &n);
    if (!d) return rejected(vm, p);
    if (!key_ok(vm, argv[1], alg, m ? U_VERIFY : U_SIGN)) return rejected(vm, p);
    if (pk_alg(alg)) return resolved(vm, p, pk_sign(vm, alg, dict, argv[1], d, n, sig, sl, (int)m));
    kd = key_bytes(vm, argv[1], &kl);
    hmac_init(&h, K_HASH(JOBJ(vm, argv[1].a)->x2), kd ? kd : (const uint8_t *)"", kd ? kl : 0);
    hl = hmac_run(&h, d, n, 0, 0, mac);
    if (m) {
        uint32_t diff = (uint32_t)(sl != (uint32_t)hl), k;
        for (k = 0; k < (uint32_t)hl && k < sl; k++) diff |= (uint32_t)(mac[k] ^ sig[k]);
        return resolved(vm, p, jv_bool(diff == 0));
    }
    o = abuf_of(vm, mac, (uint32_t)hl);
    return o ? resolved(vm, p, jv_obj(o)) : rejected(vm, p);
}

static int bool_arg(js_vm_t *vm, jv v) { return js_truthy(vm, v); }

static jv m_generate(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t p, bits, k;
    jv dict;
    int alg, usages, hash = 0, ext;
    uint8_t raw[KEY_MAX];
    (void)m;
    if (!is_subtle(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    p = js_promise_new(vm);
    if (!p) return jv_undef();
    if (!need_args(vm, argc, 3, "generateKey")) return rejected(vm, p);
    alg = norm_alg(vm, argv[0], SOP_GEN, &dict);
    if (!alg) return rejected(vm, p);
    ext = bool_arg(vm, argv[1]);
    usages = usages_of(vm, argv[2], "generateKey", "3rd");
    if (usages < 0) return rejected(vm, p);
    if (pk_alg(alg)) return resolved(vm, p, pk_generate(vm, alg, dict, ext, usages));
    if (usages & ~k_allowed[alg]) {
        import_raw(vm, alg, dict, ext, usages, (const uint8_t *)"", 0, 0);
        return rejected(vm, p);
    }
    bits = key_length(vm, alg, dict, &hash);
    if (!bits) return rejected(vm, p);
    if (bits > KEY_MAX * 8u) { dom(vm, "OperationError", "The key is too long for the guest (4096 bits at most)"); return rejected(vm, p); }
    if (!usages) { dom(vm, "SyntaxError", "Usages cannot be empty when creating a key."); return rejected(vm, p); }
    js_crypto_random(vm, raw, (bits + 7u) / 8u);
    if ((bits & 7u) && alg == A_HMAC) raw[(bits + 7u) / 8u - 1u] &= (uint8_t)(0xFFu << (8u - (bits & 7u)));
    k = key_new(vm, alg, hash, bits, ext, usages, raw, (bits + 7u) / 8u);
    mset(raw, 0, sizeof(raw));
    return k ? resolved(vm, p, jv_obj(k)) : rejected(vm, p);
}

static jv m_import(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t p, k = 0, n;
    jv dict;
    int fmt, alg, ext, usages;
    (void)m;
    if (!is_subtle(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    p = js_promise_new(vm);
    if (!p) return jv_undef();
    if (!need_args(vm, argc, 5, "importKey")) return rejected(vm, p);
    fmt = format_of(vm, argv[0], "importKey");
    if (!fmt) return rejected(vm, p);
    alg = norm_alg(vm, argv[2], SOP_IMPORT, &dict);
    if (!alg) return rejected(vm, p);
    ext = bool_arg(vm, argv[3]);
    usages = usages_of(vm, argv[4], "importKey", "5th");
    if (usages < 0) return rejected(vm, p);
    if (pk_alg(alg)) {
        k = pk_import(vm, fmt, alg, dict, ext, usages, argv[1]);
        return k ? resolved(vm, p, jv_obj(k)) : rejected(vm, p);
    }
    if (fmt >= 3) { dom(vm, "NotSupportedError", "Unable to import a secret key in this format"); return rejected(vm, p); }
    if (fmt == 1) {
        const uint8_t *d = data_arg(vm, argv[1], "importKey", "2nd", &n);
        if (!d) return rejected(vm, p);
        if (n > KEY_MAX) { dom(vm, "DataError", "Invalid key length"); return rejected(vm, p); }
        k = import_raw(vm, alg, dict, ext, usages, d, n, 0);
    } else k = import_jwk(vm, alg, dict, ext, usages, argv[1]);
    return k ? resolved(vm, p, jv_obj(k)) : rejected(vm, p);
}

static jv m_export(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t p;
    int fmt;
    jv r;
    (void)m;
    if (!is_subtle(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    p = js_promise_new(vm);
    if (!p) return jv_undef();
    if (!need_args(vm, argc, 2, "exportKey")) return rejected(vm, p);
    fmt = format_of(vm, argv[0], "exportKey");
    if (!fmt) return rejected(vm, p);
    if (!is_key(vm, argv[1])) { key_arg_err(vm, "exportKey", "2nd"); return rejected(vm, p); }
    r = export_key(vm, fmt, argv[1]);
    return resolved(vm, p, r);
}

/* the derived bits of a PBKDF2 or HKDF key into a new ArrayBuffer */
static jv derive(js_vm_t *vm, int alg, jv dict, jv key, jv lenv) {
    uint32_t bits, n, kl, sl, il = 0, iter = 0, o;
    const uint8_t *salt, *info = 0;
    uint8_t *kd;
    int hash;
    if (lenv.t == JT_NULL || lenv.t == JT_UNDEF) return dom(vm, "OperationError", "length cannot be null");
    bits = js_to_uint32(vm, lenv);
    if (vm->ctl) return jv_undef();
    hash = hash_of(vm, dict, alg == A_PBKDF2 ? "Pbkdf2Params" : "HkdfParams");
    if (vm->ctl) return jv_undef();
    salt = bytes_member(vm, dict, "salt", k_params[alg], 1, &sl);
    if (vm->ctl) return jv_undef();
    if (alg == A_PBKDF2) {
        jv iv = member(vm, dict, "iterations", "Pbkdf2Params");
        if (vm->ctl) return jv_undef();
        iter = js_to_uint32(vm, iv);
        if (vm->ctl) return jv_undef();
    } else {
        info = bytes_member(vm, dict, "info", "HkdfParams", 1, &il);
        if (vm->ctl) return jv_undef();
    }
    if (bits % 8u) return dom(vm, "OperationError", "length must be a multiple of 8");
    n = bits / 8u;
    if (alg == A_PBKDF2) {
        if (!iter) return dom(vm, "OperationError", "iterations cannot be zero");
        if (iter > PBKDF2_MAX_ITER) return dom(vm, "OperationError", "iterations above 1000000 are refused (a guest bound)");
    } else if (n > 255u * (uint32_t)js_hash_size(hash)) {
        return dom(vm, "OperationError", "length exceeds the maximum derived bit length");
    }
    o = js_abuf_new(vm, n);
    if (!o) return jv_undef();
    kd = key_bytes(vm, key, &kl);
    if (!kd) { kd = (uint8_t *)""; kl = 0; }
    if (n) {
        if (alg == A_PBKDF2) pbkdf2(hash, kd, kl, salt, sl, iter, abuf_ptr(vm, o), n);
        else hkdf(hash, kd, kl, salt, sl, info, il, abuf_ptr(vm, o), n);
    }
    return jv_obj(o);
}

static jv m_derive_bits(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t p;
    jv dict, r;
    int alg;
    (void)m;
    if (!is_subtle(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    p = js_promise_new(vm);
    if (!p) return jv_undef();
    if (!need_args(vm, argc, 2, "deriveBits")) return rejected(vm, p);
    alg = norm_alg(vm, argv[0], SOP_BITS, &dict);
    if (!alg) return rejected(vm, p);
    if (!is_key(vm, argv[1])) { key_arg_err(vm, "deriveBits", "2nd"); return rejected(vm, p); }
    if (!key_ok(vm, argv[1], alg, U_DERIVEBITS)) return rejected(vm, p);
    if (pk_alg(alg)) r = pk_derive(vm, alg, dict, argv[1], argc > 2 ? argv[2] : jv_null());
    else r = derive(vm, alg, dict, argv[1], argc > 2 ? argv[2] : jv_null());
    return resolved(vm, p, r);
}

static jv m_derive_key(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t p, bits, k;
    jv dict, kdict, r;
    int alg, kalg, hash, ext, usages;
    (void)m;
    if (!is_subtle(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    p = js_promise_new(vm);
    if (!p) return jv_undef();
    if (!need_args(vm, argc, 5, "deriveKey")) return rejected(vm, p);
    alg = norm_alg(vm, argv[0], SOP_BITS, &dict);
    if (!alg) return rejected(vm, p);
    if (!is_key(vm, argv[1])) { key_arg_err(vm, "deriveKey", "2nd"); return rejected(vm, p); }
    kalg = norm_alg(vm, argv[2], SOP_IMPORT, &kdict);
    if (!kalg) return rejected(vm, p);
    if (!(k_ops[kalg] & (1u << SOP_LEN))) { dom(vm, "NotSupportedError", "Unrecognized algorithm name"); return rejected(vm, p); }
    ext = bool_arg(vm, argv[3]);
    usages = usages_of(vm, argv[4], "deriveKey", "5th");
    if (usages < 0) return rejected(vm, p);
    if (!key_ok(vm, argv[1], alg, U_DERIVEKEY)) return rejected(vm, p);
    bits = key_length(vm, kalg, kdict, &hash);
    if (!bits) return rejected(vm, p);
    if (bits > KEY_MAX * 8u) { dom(vm, "OperationError", "The key is too long for the guest (4096 bits at most)"); return rejected(vm, p); }
    if (pk_alg(alg)) r = pk_derive(vm, alg, dict, argv[1], jv_int((int32_t)(((bits + 7u) / 8u) * 8u)));
    else r = derive(vm, alg, dict, argv[1], jv_int((int32_t)(((bits + 7u) / 8u) * 8u)));
    if (vm->ctl) return rejected(vm, p);
    {
        uint32_t len;
        uint8_t *d = js_buffer_bytes(vm, r, &len);
        k = import_raw(vm, kalg, kdict, ext, usages, d ? d : (const uint8_t *)"", len, 0);
    }
    return k ? resolved(vm, p, jv_obj(k)) : rejected(vm, p);
}

/* the JSON text of a JWK through the realm's JSON */
static jv json_call(js_vm_t *vm, const char *fn, jv arg) {
    jv json = js_get_c(vm, jv_obj(vm->global), "JSON"), f;
    if (vm->ctl) return jv_undef();
    f = js_get_c(vm, json, fn);
    if (vm->ctl) return jv_undef();
    return js_call(vm, f, json, &arg, 1);
}

/* key-wrapping: AES-KW, or the encryption of an AES-GCM/CBC/CTR key */
static jv m_wrap(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t p, n, o;
    const uint8_t *d;
    jv dict, ex, r;
    int fmt, alg;
    (void)m;
    if (!is_subtle(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    p = js_promise_new(vm);
    if (!p) return jv_undef();
    if (!need_args(vm, argc, 4, "wrapKey")) return rejected(vm, p);
    fmt = format_of(vm, argv[0], "wrapKey");
    if (!fmt) return rejected(vm, p);
    if (!is_key(vm, argv[1])) { key_arg_err(vm, "wrapKey", "2nd"); return rejected(vm, p); }
    if (!is_key(vm, argv[2])) { key_arg_err(vm, "wrapKey", "3rd"); return rejected(vm, p); }
    alg = norm_alg(vm, argv[3], SOP_ENC, &dict);
    if (!alg) {
        vm->ctl = 0;
        alg = norm_alg(vm, argv[3], SOP_WRAP, &dict);
        if (!alg) return rejected(vm, p);
    }
    if (!key_ok(vm, argv[2], alg, U_WRAP)) return rejected(vm, p);
    ex = export_key(vm, fmt, argv[1]);
    if (vm->ctl) return rejected(vm, p);
    if (fmt == 2) {
        jv s = json_call(vm, "stringify", ex);
        uint32_t len;
        if (vm->ctl) return rejected(vm, p);
        len = js_text_utf8(vm, s.a, 0, 0);
        o = js_abuf_new(vm, len);
        if (!o) return rejected(vm, p);
        js_text_utf8(vm, s.a, abuf_ptr(vm, o), len);
        ex = jv_obj(o);
    }
    d = js_buffer_bytes(vm, ex, &n);
    if (!d) d = (const uint8_t *)"";
    if (alg == A_KW) {
        aes_t a;
        uint32_t kl;
        uint8_t *kd = key_bytes(vm, argv[2], &kl);
        if (n < 16 || n % 8u) { dom(vm, "OperationError", "The operation failed for an operation-specific reason"); return rejected(vm, p); }
        aes_setkey(&a, kd, (int)kl);
        o = js_abuf_new(vm, n + 8);
        if (!o) return rejected(vm, p);
        d = js_buffer_bytes(vm, ex, &n);
        kw_wrap(&a, d, n, abuf_ptr(vm, o));
        return resolved(vm, p, jv_obj(o));
    }
    if (alg == A_RSAOAEP) r = pk_crypt(vm, dict, argv[2], d, n, 0);
    else r = aes_crypt(vm, alg, dict, argv[2], d, n, 0);
    return resolved(vm, p, r);
}

static jv m_unwrap(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t p, n, k = 0;
    const uint8_t *d;
    jv dict, kdict, plain;
    int fmt, alg, kalg, ext, usages;
    (void)m;
    if (!is_subtle(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    p = js_promise_new(vm);
    if (!p) return jv_undef();
    if (!need_args(vm, argc, 7, "unwrapKey")) return rejected(vm, p);
    fmt = format_of(vm, argv[0], "unwrapKey");
    if (!fmt) return rejected(vm, p);
    d = data_arg(vm, argv[1], "unwrapKey", "2nd", &n);
    if (!d) return rejected(vm, p);
    if (!is_key(vm, argv[2])) { key_arg_err(vm, "unwrapKey", "3rd"); return rejected(vm, p); }
    alg = norm_alg(vm, argv[3], SOP_DEC, &dict);
    if (!alg) {
        vm->ctl = 0;
        alg = norm_alg(vm, argv[3], SOP_UNWRAP, &dict);
        if (!alg) return rejected(vm, p);
    }
    kalg = norm_alg(vm, argv[4], SOP_IMPORT, &kdict);
    if (!kalg) return rejected(vm, p);
    ext = bool_arg(vm, argv[5]);
    usages = usages_of(vm, argv[6], "unwrapKey", "7th");
    if (usages < 0) return rejected(vm, p);
    if (!key_ok(vm, argv[2], alg, U_UNWRAP)) return rejected(vm, p);
    if (alg == A_KW) {
        aes_t a;
        uint32_t kl, o;
        uint8_t *kd = key_bytes(vm, argv[2], &kl);
        if (n < 24 || n % 8u) { dom(vm, "OperationError", "The operation failed for an operation-specific reason"); return rejected(vm, p); }
        aes_setkey(&a, kd, (int)kl);
        o = js_abuf_new(vm, n - 8);
        if (!o) return rejected(vm, p);
        d = data_arg(vm, argv[1], "unwrapKey", "2nd", &n);
        if (kw_unwrap(&a, d, n, abuf_ptr(vm, o))) {
            dom(vm, "OperationError", "The operation failed for an operation-specific reason");
            return rejected(vm, p);
        }
        plain = jv_obj(o);
    } else {
        plain = alg == A_RSAOAEP ? pk_crypt(vm, dict, argv[2], d, n, 1) : aes_crypt(vm, alg, dict, argv[2], d, n, 1);
        if (vm->ctl) return rejected(vm, p);
    }
    if (pk_alg(kalg) && fmt != 2) {
        k = pk_import(vm, fmt, kalg, kdict, ext, usages, plain);
        return k ? resolved(vm, p, jv_obj(k)) : rejected(vm, p);
    }
    if (fmt >= 3) { dom(vm, "NotSupportedError", "Unable to import a secret key in this format"); return rejected(vm, p); }
    if (fmt == 1) {
        uint32_t len;
        uint8_t *b = js_buffer_bytes(vm, plain, &len);
        if (len > KEY_MAX) { dom(vm, "DataError", "Invalid key length"); return rejected(vm, p); }
        k = import_raw(vm, kalg, kdict, ext, usages, b ? b : (const uint8_t *)"", len, 0);
    } else {
        uint32_t len, s;
        uint8_t *b = js_buffer_bytes(vm, plain, &len);
        jv jwk;
        s = js_text_decode(vm, b ? b : (const uint8_t *)"", len, 0, 0);
        if (!s) return rejected(vm, p);
        jwk = json_call(vm, "parse", jv_str(s));
        if (vm->ctl) {
            vm->ctl = 0;
            dom(vm, "DataError", "The provided data is not a JSON Web Key");
            return rejected(vm, p);
        }
        k = pk_alg(kalg) ? pk_import(vm, 2, kalg, kdict, ext, usages, jwk) : import_jwk(vm, kalg, kdict, ext, usages, jwk);
    }
    return k ? resolved(vm, p, jv_obj(k)) : rejected(vm, p);
}

static jv illegal_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)thisv; (void)argv; (void)argc; (void)m;
    return js_throw_err(vm, JE_TYPE, "Illegal constructor");
}

int js_subtle_init(js_vm_t *vm, uint32_t ps) {
    static const char *const getters[4] = { "type", "extractable", "algorithm", "usages" };
    uint32_t c;
    int i;
    vm->p_ckey = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    c = js_native_new(vm, "CryptoKey", illegal_ctor, 0, 0);
    if (!vm->p_ckey || !c) return -1;
    js_define(vm, c, vm->s_prototype, jv_obj(vm->p_ckey), 0);
    js_define(vm, vm->p_ckey, vm->s_constructor, jv_obj(c), P_HIDDEN);
    js_define(vm, vm->p_ckey, vm->sym_to_string_tag, jv_str(KEY(vm, "CryptoKey")), P_CONF);
    js_define(vm, vm->global, KEY(vm, "CryptoKey"), jv_obj(c), P_HIDDEN);
    for (i = 0; i < 4; i++) {
        uint32_t g = js_native_new(vm, getters[i], key_get, 0, (uint32_t)i);
        if (!g || !js_define_accessor(vm, vm->p_ckey, KEY(vm, getters[i]), g, 0, P_CONF | P_ENUM)) return -1;
    }
    js_def_native(vm, ps, "encrypt", m_crypt, 3, 0);
    js_def_native(vm, ps, "decrypt", m_crypt, 3, 1);
    js_def_native(vm, ps, "sign", m_sign, 3, 0);
    js_def_native(vm, ps, "verify", m_sign, 4, 1);
    js_def_native(vm, ps, "generateKey", m_generate, 3, 0);
    js_def_native(vm, ps, "importKey", m_import, 5, 0);
    js_def_native(vm, ps, "exportKey", m_export, 2, 0);
    js_def_native(vm, ps, "deriveBits", m_derive_bits, 2, 0);
    js_def_native(vm, ps, "deriveKey", m_derive_key, 5, 0);
    js_def_native(vm, ps, "wrapKey", m_wrap, 4, 0);
    js_def_native(vm, ps, "unwrapKey", m_unwrap, 7, 0);
    return 0;
}
