/* wf_jscrypto.c - Lot 150 (US-031): the Web Crypto pieces pages use most:
 * crypto.getRandomValues(), crypto.randomUUID() and
 * crypto.subtle.digest() with SHA-1, SHA-256, SHA-384 and SHA-512.
 *
 * Random bytes. A ChaCha20 generator (RFC 8439 block function) keyed by
 * a 32-byte key; every request takes its bytes from fresh blocks and
 * then rekeys from the next block (forward secrecy: the bytes a page got
 * cannot be found again from the state after it). The host seeds it
 * through js_crypto_entropy(): the guest shell gives 32 bytes of the
 * wf_guest entropy (RDRAND, else the TSC-jitter pool) before each page
 * pass and REPL realm (wf_jsweb.c). Unseeded (the host unit tests) the
 * key comes from a fixed label and the realm clock: the values are then
 * well formed but predictable, and js_crypto_seeded() says so.
 *
 * getRandomValues follows WebIDL and the Web Crypto spec: an integer
 * typed array (Int8 .. Uint32, Uint8Clamped) of at most 65536 bytes is
 * filled in place and returned; a float array or a DataView is a
 * TypeMismatchError, more bytes a QuotaExceededError (DOMException when
 * the realm has one, else an Error with that name and code).
 *
 * digest(algorithm, data) normalizes the algorithm (a string or an
 * object with name, case-insensitive), copies the BufferSource and
 * returns a promise of a new ArrayBuffer. An unknown name rejects with
 * NotSupportedError, a non-BufferSource with a TypeError. The four
 * hashes are here (the TLS ones of wf_sha512.c pull the network code
 * in; the JS engine stays standalone).
 *
 * Lot 151: the secret-key methods of SubtleCrypto (encrypt, sign,
 * importKey, deriveBits...) and CryptoKey are in wf_jssubtle.c, which
 * uses the streaming form of these hashes (js_hash_*). Not done: the
 * secure-context gate (crypto.subtle is there on http pages too).
 * Freestanding C, no libc. */
#include "wf_jsi.h"

#define RANDOM_MAX 65536u

static int cslen(const char *s) { int n = 0; while (s[n]) n++; return n; }
#define KEY(vm, s) js_intern((vm), (s), cslen(s))

/* ---- SHA-1 (FIPS 180-4) ---- */

typedef struct { uint32_t h[5]; uint64_t bytes; uint8_t blk[64]; uint32_t used; } sha1_t;

static uint32_t rol(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
static uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static void sha1_block(sha1_t *c, const uint8_t *b) {
    uint32_t w[80], a, bb, cc, d, e, t;
    int i;
    for (i = 0; i < 16; i++) w[i] = be32(b + 4 * i);
    for (; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    a = c->h[0]; bb = c->h[1]; cc = c->h[2]; d = c->h[3]; e = c->h[4];
    for (i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) { f = (bb & cc) | (~bb & d); k = 0x5A827999u; }
        else if (i < 40) { f = bb ^ cc ^ d; k = 0x6ED9EBA1u; }
        else if (i < 60) { f = (bb & cc) | (bb & d) | (cc & d); k = 0x8F1BBCDCu; }
        else { f = bb ^ cc ^ d; k = 0xCA62C1D6u; }
        t = rol(a, 5) + f + e + k + w[i];
        e = d; d = cc; cc = rol(bb, 30); bb = a; a = t;
    }
    c->h[0] += a; c->h[1] += bb; c->h[2] += cc; c->h[3] += d; c->h[4] += e;
}

static void sha1_init(sha1_t *c) {
    c->h[0] = 0x67452301u; c->h[1] = 0xEFCDAB89u; c->h[2] = 0x98BADCFEu; c->h[3] = 0x10325476u; c->h[4] = 0xC3D2E1F0u;
    c->bytes = 0;
    c->used = 0;
}

static void sha1_update(sha1_t *c, const uint8_t *d, uint32_t n) {
    uint32_t i;
    for (i = 0; i < n; i++) {
        c->blk[c->used++] = d[i];
        if (c->used == 64) { sha1_block(c, c->blk); c->used = 0; }
    }
    c->bytes += n;
}

static void sha1_final(sha1_t *c, uint8_t out[20]) {
    uint64_t bits = c->bytes * 8u;
    uint8_t one = 0x80, zero = 0, len[8];
    int i;
    sha1_update(c, &one, 1);
    while (c->used != 56) sha1_update(c, &zero, 1);
    for (i = 0; i < 8; i++) len[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha1_update(c, len, 8);
    for (i = 0; i < 5; i++) put_be32(out + 4 * i, c->h[i]);
}

/* ---- SHA-256 (FIPS 180-4) ---- */

typedef struct { uint32_t h[8]; uint64_t bytes; uint8_t blk[64]; uint32_t used; } sha256_t;

static const uint32_t k_k256[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static void sha256_block(sha256_t *c, const uint8_t *b) {
    uint32_t w[64], s[8];
    int i;
    for (i = 0; i < 16; i++) w[i] = be32(b + 4 * i);
    for (; i < 64; i++) {
        uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    for (i = 0; i < 8; i++) s[i] = c->h[i];
    for (i = 0; i < 64; i++) {
        uint32_t S1 = ror(s[4], 6) ^ ror(s[4], 11) ^ ror(s[4], 25);
        uint32_t ch = (s[4] & s[5]) ^ (~s[4] & s[6]);
        uint32_t t1 = s[7] + S1 + ch + k_k256[i] + w[i];
        uint32_t S0 = ror(s[0], 2) ^ ror(s[0], 13) ^ ror(s[0], 22);
        uint32_t mj = (s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]);
        uint32_t t2 = S0 + mj;
        s[7] = s[6]; s[6] = s[5]; s[5] = s[4]; s[4] = s[3] + t1;
        s[3] = s[2]; s[2] = s[1]; s[1] = s[0]; s[0] = t1 + t2;
    }
    for (i = 0; i < 8; i++) c->h[i] += s[i];
}

static void sha256_init(sha256_t *c) {
    static const uint32_t iv[8] = { 0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                                    0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u };
    int i;
    for (i = 0; i < 8; i++) c->h[i] = iv[i];
    c->bytes = 0;
    c->used = 0;
}

static void sha256_update(sha256_t *c, const uint8_t *d, uint32_t n) {
    uint32_t i;
    for (i = 0; i < n; i++) {
        c->blk[c->used++] = d[i];
        if (c->used == 64) { sha256_block(c, c->blk); c->used = 0; }
    }
    c->bytes += n;
}

static void sha256_final(sha256_t *c, uint8_t out[32]) {
    uint64_t bits = c->bytes * 8u;
    uint8_t one = 0x80, zero = 0, len[8];
    int i;
    sha256_update(c, &one, 1);
    while (c->used != 56) sha256_update(c, &zero, 1);
    for (i = 0; i < 8; i++) len[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha256_update(c, len, 8);
    for (i = 0; i < 8; i++) put_be32(out + 4 * i, c->h[i]);
}

/* ---- SHA-512 and SHA-384 (FIPS 180-4) ---- */

typedef struct { uint64_t h[8]; uint64_t bytes; uint8_t blk[128]; uint32_t used; } sha512_t;

static const uint64_t k_k512[80] = {
    0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL, 0x3956c25bf348b538ULL,
    0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL, 0xd807aa98a3030242ULL, 0x12835b0145706fbeULL,
    0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL, 0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL,
    0xc19bf174cf692694ULL, 0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
    0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL, 0x983e5152ee66dfabULL,
    0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL, 0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL,
    0x06ca6351e003826fULL, 0x142929670a0e6e70ULL, 0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL,
    0x53380d139d95b3dfULL, 0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
    0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL, 0xd192e819d6ef5218ULL,
    0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL, 0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL,
    0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL, 0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL,
    0x682e6ff3d6b2b8a3ULL, 0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
    0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL, 0xca273eceea26619cULL,
    0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL, 0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL,
    0x113f9804bef90daeULL, 0x1b710b35131c471bULL, 0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL,
    0x431d67c49c100d4cULL, 0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL
};

static uint64_t ror64(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }

static void sha512_block(sha512_t *c, const uint8_t *b) {
    uint64_t w[80], s[8];
    int i, k;
    for (i = 0; i < 16; i++) {
        uint64_t v = 0;
        for (k = 0; k < 8; k++) v = (v << 8) | b[8 * i + k];
        w[i] = v;
    }
    for (; i < 80; i++) {
        uint64_t s0 = ror64(w[i - 15], 1) ^ ror64(w[i - 15], 8) ^ (w[i - 15] >> 7);
        uint64_t s1 = ror64(w[i - 2], 19) ^ ror64(w[i - 2], 61) ^ (w[i - 2] >> 6);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    for (i = 0; i < 8; i++) s[i] = c->h[i];
    for (i = 0; i < 80; i++) {
        uint64_t S1 = ror64(s[4], 14) ^ ror64(s[4], 18) ^ ror64(s[4], 41);
        uint64_t ch = (s[4] & s[5]) ^ (~s[4] & s[6]);
        uint64_t t1 = s[7] + S1 + ch + k_k512[i] + w[i];
        uint64_t S0 = ror64(s[0], 28) ^ ror64(s[0], 34) ^ ror64(s[0], 39);
        uint64_t mj = (s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]);
        s[7] = s[6]; s[6] = s[5]; s[5] = s[4]; s[4] = s[3] + t1;
        s[3] = s[2]; s[2] = s[1]; s[1] = s[0]; s[0] = t1 + S0 + mj;
    }
    for (i = 0; i < 8; i++) c->h[i] += s[i];
}

static void sha512_init(sha512_t *c, int is384) {
    static const uint64_t iv512[8] = { 0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL,
                                       0xa54ff53a5f1d36f1ULL, 0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL,
                                       0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL };
    static const uint64_t iv384[8] = { 0xcbbb9d5dc1059ed8ULL, 0x629a292a367cd507ULL, 0x9159015a3070dd17ULL,
                                       0x152fecd8f70e5939ULL, 0x67332667ffc00b31ULL, 0x8eb44a8768581511ULL,
                                       0xdb0c2e0d64f98fa7ULL, 0x47b5481dbefa4fa4ULL };
    int i;
    for (i = 0; i < 8; i++) c->h[i] = is384 ? iv384[i] : iv512[i];
    c->bytes = 0;
    c->used = 0;
}

static void sha512_update(sha512_t *c, const uint8_t *d, uint32_t n) {
    uint32_t i;
    for (i = 0; i < n; i++) {
        c->blk[c->used++] = d[i];
        if (c->used == 128) { sha512_block(c, c->blk); c->used = 0; }
    }
    c->bytes += n;
}

/* the first out_len bytes (48 or 64); the message is below 2^61 bytes */
static void sha512_final(sha512_t *c, uint8_t *out, int out_len) {
    uint64_t bits = c->bytes * 8u;
    uint8_t one = 0x80, zero = 0, len[16];
    int i;
    sha512_update(c, &one, 1);
    while (c->used != 112) sha512_update(c, &zero, 1);
    for (i = 0; i < 8; i++) len[i] = 0;
    for (i = 0; i < 8; i++) len[8 + i] = (uint8_t)(bits >> (56 - 8 * i));
    sha512_update(c, len, 16);
    for (i = 0; i < out_len; i++) out[i] = (uint8_t)(c->h[i / 8] >> (56 - 8 * (i % 8)));
}

/* one-shot digest: 1 SHA-1, 2 SHA-256, 3 SHA-384, 4 SHA-512; the length */
int js_crypto_hash(int alg, const uint8_t *d, uint32_t n, uint8_t *out) {
    if (alg == 1) { sha1_t c; sha1_init(&c); sha1_update(&c, d, n); sha1_final(&c, out); return 20; }
    if (alg == 2) { sha256_t c; sha256_init(&c); sha256_update(&c, d, n); sha256_final(&c, out); return 32; }
    if (alg == 3 || alg == 4) {
        sha512_t c;
        sha512_init(&c, alg == 3);
        sha512_update(&c, d, n);
        sha512_final(&c, out, alg == 3 ? 48 : 64);
        return alg == 3 ? 48 : 64;
    }
    return -1;
}

/* Lot 151: the same hashes as a stream (HMAC, PBKDF2 and HKDF in
 * wf_jssubtle.c); js_hash_t is large enough for each state */
typedef union { sha1_t a; sha256_t b; sha512_t c; } hstate_t;

int js_hash_size(int alg) { return alg == 1 ? 20 : alg == 2 ? 32 : alg == 3 ? 48 : alg == 4 ? 64 : 0; }
int js_hash_block(int alg) { return alg == 3 || alg == 4 ? 128 : 64; }

int js_hash_init(js_hash_t *h, int alg) {
    hstate_t *u = (hstate_t *)(void *)h->st;
    if (sizeof(hstate_t) > sizeof(h->st) || alg < 1 || alg > 4) return -1;
    h->alg = alg;
    if (alg == 1) sha1_init(&u->a);
    else if (alg == 2) sha256_init(&u->b);
    else sha512_init(&u->c, alg == 3);
    return 0;
}

void js_hash_update(js_hash_t *h, const uint8_t *d, uint32_t n) {
    hstate_t *u = (hstate_t *)(void *)h->st;
    if (h->alg == 1) sha1_update(&u->a, d, n);
    else if (h->alg == 2) sha256_update(&u->b, d, n);
    else sha512_update(&u->c, d, n);
}

int js_hash_final(js_hash_t *h, uint8_t *out) {
    hstate_t *u = (hstate_t *)(void *)h->st;
    if (h->alg == 1) sha1_final(&u->a, out);
    else if (h->alg == 2) sha256_final(&u->b, out);
    else sha512_final(&u->c, out, h->alg == 3 ? 48 : 64);
    return js_hash_size(h->alg);
}

/* ---- the ChaCha20 generator ---- */

static uint8_t g_key[32];
static uint32_t g_ctr;
static int g_seeded;          /* the host gave entropy */
static int g_keyed;           /* the key is set (seeded, or the fixed fallback) */

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

#define QR(a, b, c, d) do { a += b; d ^= a; d = rol(d, 16); c += d; b ^= c; b = rol(b, 12); \
                            a += b; d ^= a; d = rol(d, 8); c += d; b ^= c; b = rol(b, 7); } while (0)

/* RFC 8439 section 2.3: one 64-byte block for key, counter, nonce */
void js_chacha20_block(const uint8_t key[32], uint32_t ctr, const uint8_t nonce[12], uint8_t out[64]) {
    uint32_t s[16], x[16];
    int i;
    s[0] = 0x61707865u; s[1] = 0x3320646eu; s[2] = 0x79622d32u; s[3] = 0x6b206574u;
    for (i = 0; i < 8; i++) s[4 + i] = le32(key + 4 * i);
    s[12] = ctr;
    for (i = 0; i < 3; i++) s[13 + i] = le32(nonce + 4 * i);
    for (i = 0; i < 16; i++) x[i] = s[i];
    for (i = 0; i < 10; i++) {
        QR(x[0], x[4], x[8], x[12]); QR(x[1], x[5], x[9], x[13]); QR(x[2], x[6], x[10], x[14]); QR(x[3], x[7], x[11], x[15]);
        QR(x[0], x[5], x[10], x[15]); QR(x[1], x[6], x[11], x[12]); QR(x[2], x[7], x[8], x[13]); QR(x[3], x[4], x[9], x[14]);
    }
    for (i = 0; i < 16; i++) {
        uint32_t v = x[i] + s[i];
        out[4 * i] = (uint8_t)v; out[4 * i + 1] = (uint8_t)(v >> 8);
        out[4 * i + 2] = (uint8_t)(v >> 16); out[4 * i + 3] = (uint8_t)(v >> 24);
    }
}

static void mix_key(const uint8_t *d, int n) {
    sha256_t c;
    sha256_init(&c);
    sha256_update(&c, g_key, 32);
    sha256_update(&c, d, (uint32_t)n);
    sha256_final(&c, g_key);
    g_ctr = 0;
    g_keyed = 1;
}

void js_crypto_entropy(const uint8_t *seed, int n) {
    if (!seed || n <= 0) return;
    mix_key(seed, n);
    g_seeded = 1;
}

int js_crypto_seeded(void) { return g_seeded; }

static void fallback_key(js_vm_t *vm) {
    uint8_t b[24];
    const char *l = "mohhdy-js-crypto-unseeded";
    int i;
    for (i = 0; i < 16; i++) b[i] = (uint8_t)l[i];
    for (i = 0; i < 4; i++) { b[16 + i] = (uint8_t)(vm->date_now_lo >> (8 * i)); b[20 + i] = (uint8_t)(vm->date_now_hi >> (8 * i)); }
    mix_key(b, 24);
}

/* n random bytes into out, then a new key (the old one is gone) */
void js_crypto_random(js_vm_t *vm, uint8_t *out, uint32_t n) {
    static const uint8_t nonce[12] = { 'm', 'o', 'h', 'h', 'd', 'y', '-', 'r', 'n', 'g', 0, 1 };
    uint8_t blk[64];
    uint32_t i = 0, k;
    if (!g_keyed) fallback_key(vm);
    js_chacha20_block(g_key, g_ctr++, nonce, blk);       /* block 0 of a request: the next key */
    for (k = 0; k < 32; k++) g_key[k] = blk[k];
    while (i < n) {
        js_chacha20_block(g_key, g_ctr++, nonce, blk);
        for (k = 0; k < 64 && i < n; k++) out[i++] = blk[k];
    }
    js_chacha20_block(g_key, g_ctr++, nonce, blk);       /* rekey after the request */
    for (k = 0; k < 32; k++) g_key[k] = blk[k];
    g_ctr = 0;
    for (k = 0; k < 64; k++) blk[k] = 0;
}

/* ---- errors ---- */

/* a DOMException (the page realm has the constructor), else an Error
 * with the same name, message and code (shared with wf_jsblob.c) */
uint32_t js_dom_error(js_vm_t *vm, const char *msg, const char *name, int code) {
    jv ctor = js_get_c(vm, jv_obj(vm->global), "DOMException"), proto;
    uint32_t e;
    vm->ctl = 0;
    proto = ctor.t == JT_OBJ ? js_get_c(vm, ctor, "prototype") : jv_undef();
    vm->ctl = 0;
    e = js_obj_new(vm, JS_CLASS_ERROR, proto.t == JT_OBJ ? proto.a : vm->p_err[JE_ERROR]);
    if (!e) return 0;
    js_define(vm, e, vm->s_message, jv_str(js_str_c(vm, msg)), P_HIDDEN);
    js_define(vm, e, vm->s_name, jv_str(js_str_c(vm, name)), P_HIDDEN);
    js_define_c(vm, e, "code", jv_int(code), P_HIDDEN);
    return e;
}

jv js_throw_dom(js_vm_t *vm, const char *msg, const char *name, int code) {
    uint32_t e = js_dom_error(vm, msg, name, code);
    return e ? js_throw(vm, jv_obj(e)) : jv_undef();
}

#define throw_dom js_throw_dom

static int put_dec(char *b, int i, uint32_t v) {
    char t[12];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) b[i++] = t[--n];
    return i;
}

static int put_s(char *b, int i, const char *s) { while (*s) b[i++] = *s++; return i; }

/* ---- Crypto ---- */

enum { CR_CRYPTO = 0, CR_SUBTLE = 1 };

static int is_crypto(js_vm_t *vm, jv v, uint32_t kind) {
    return v.t == JT_OBJ && JOBJ(vm, v.a)->cls == JS_CLASS_CRYPTO && JOBJ(vm, v.a)->x0 == kind;
}

static const char *const k_float_names[2] = { "Float32", "Float64" };

static jv get_random_values(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    jv a = JARG(0);
    uint32_t len;
    uint8_t *p;
    int kind;
    char msg[200];
    (void)m;
    if (!is_crypto(vm, thisv, CR_CRYPTO)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    if (argc < 1)
        return js_throw_err(vm, JE_TYPE, "Failed to execute 'getRandomValues' on 'Crypto': 1 argument required, but only 0 present.");
    if (a.t != JT_OBJ || (JOBJ(vm, a.a)->cls != JS_CLASS_TYPED && JOBJ(vm, a.a)->cls != JS_CLASS_DVIEW))
        return js_throw_err(vm, JE_TYPE, "Failed to execute 'getRandomValues' on 'Crypto': parameter 1 is not of type 'ArrayBufferView'.");
    kind = JOBJ(vm, a.a)->cls == JS_CLASS_DVIEW ? -1 : js_typed_kind(vm, a.a);
    if (kind < 0 || kind == 7 || kind == 8) {
        int i = put_s(msg, 0, "Failed to execute 'getRandomValues' on 'Crypto': The provided ArrayBufferView is of type '");
        i = put_s(msg, i, kind < 0 ? "DataView" : k_float_names[kind - 7]);
        i = put_s(msg, i, "', which is not an integer array type.");
        msg[i] = 0;
        return throw_dom(vm, msg, "TypeMismatchError", 17);
    }
    p = js_buffer_bytes(vm, a, &len);
    if (len > RANDOM_MAX) {
        int i = put_s(msg, 0, "Failed to execute 'getRandomValues' on 'Crypto': The ArrayBufferView's byte length (");
        i = put_dec(msg, i, len);
        i = put_s(msg, i, ") exceeds the number of bytes of entropy available via this API (65536).");
        msg[i] = 0;
        return throw_dom(vm, msg, "QuotaExceededError", 22);
    }
    if (p && len) js_crypto_random(vm, p, len);
    return a;
}

static jv random_uuid(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    static const char hx[] = "0123456789abcdef";
    uint8_t b[16];
    char s[36];
    int i, o = 0;
    (void)argv; (void)argc; (void)m;
    if (!is_crypto(vm, thisv, CR_CRYPTO)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    js_crypto_random(vm, b, 16);
    b[6] = (uint8_t)((b[6] & 0x0F) | 0x40);      /* version 4 */
    b[8] = (uint8_t)((b[8] & 0x3F) | 0x80);      /* variant 10 */
    for (i = 0; i < 16; i++) {
        if (i == 4 || i == 6 || i == 8 || i == 10) s[o++] = '-';
        s[o++] = hx[b[i] >> 4];
        s[o++] = hx[b[i] & 15];
    }
    return jv_str(js_str_new(vm, s, 36));
}

/* the digest algorithm of a name (case-insensitive): 1..4, 0 unknown */
static int alg_of(const js_str_t *s) { return js_crypto_alg_of(s->s, (int)s->len); }

int js_crypto_alg_of(const char *str, int len) {
    static const char *const names[4] = { "sha-1", "sha-256", "sha-384", "sha-512" };
    int a;
    for (a = 0; a < 4; a++) {
        int n = cslen(names[a]), i;
        if (len != n) continue;
        for (i = 0; i < n; i++) {
            char c = str[i];
            if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
            if (c != names[a][i]) break;
        }
        if (i == n) return a + 1;
    }
    return 0;
}

static jv rejected(js_vm_t *vm, uint32_t p) {
    jv e = vm->exc;
    vm->ctl = 0;
    js_promise_reject(vm, p, e);
    return jv_obj(p);
}

static jv digest(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t p, name, len, buf;
    jv alg = JARG(0);
    uint8_t *d, out[64];
    int a, n;
    (void)m;
    if (!is_crypto(vm, thisv, CR_SUBTLE)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    p = js_promise_new(vm);
    if (!p) return jv_undef();
    if (argc < 2) {
        js_throw_err(vm, JE_TYPE, "Failed to execute 'digest' on 'SubtleCrypto': 2 arguments required.");
        return rejected(vm, p);
    }
    if (alg.t == JT_OBJ) {      /* an algorithm dictionary: its name member */
        jv nv = js_get_c(vm, alg, "name");
        if (vm->ctl) return rejected(vm, p);
        if (nv.t == JT_UNDEF) {
            js_throw_err(vm, JE_TYPE, "Failed to execute 'digest' on 'SubtleCrypto': Algorithm: name: Missing or not a string");
            return rejected(vm, p);
        }
        alg = nv;
    }
    name = js_to_string(vm, alg);
    if (vm->ctl) return rejected(vm, p);
    a = alg_of(JSTR(vm, name));
    if (!a) {
        throw_dom(vm, "Unrecognized algorithm name", "NotSupportedError", 9);
        return rejected(vm, p);
    }
    if (!js_is_buffer_source(vm, argv[1])) {
        js_throw_err(vm, JE_TYPE, "Failed to execute 'digest' on 'SubtleCrypto': The provided value is not of type '(ArrayBuffer or ArrayBufferView)'.");
        return rejected(vm, p);
    }
    d = js_buffer_bytes(vm, argv[1], &len);
    n = js_crypto_hash(a, d ? d : (const uint8_t *)"", d ? len : 0, out);
    buf = js_abuf_new(vm, (uint32_t)n);
    if (!buf) return rejected(vm, p);
    {
        uint32_t bl;
        uint8_t *bp = js_buffer_bytes(vm, jv_obj(buf), &bl);
        int i;
        for (i = 0; i < n && bp; i++) bp[i] = out[i];
    }
    js_promise_resolve(vm, p, jv_obj(buf));
    return jv_obj(p);
}

static jv illegal_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)thisv; (void)argv; (void)argc; (void)m;
    return js_throw_err(vm, JE_TYPE, "Illegal constructor");
}

static jv subtle_get(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)argv; (void)argc; (void)m;
    if (!is_crypto(vm, thisv, CR_CRYPTO)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    return jv_obj(JOBJ(vm, thisv.a)->x1);
}

/* a constructor that refuses (Crypto, SubtleCrypto) with its prototype */
static uint32_t iface(js_vm_t *vm, const char *name) {
    uint32_t proto = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object), c;
    if (!proto) return 0;
    c = js_native_new(vm, name, illegal_ctor, 0, 0);
    if (!c) return 0;
    js_define(vm, c, vm->s_prototype, jv_obj(proto), 0);
    js_define(vm, proto, vm->s_constructor, jv_obj(c), P_HIDDEN);
    js_define(vm, proto, vm->sym_to_string_tag, jv_str(KEY(vm, name)), P_CONF);
    js_define(vm, vm->global, KEY(vm, name), jv_obj(c), P_HIDDEN);
    return proto;
}

int js_crypto_init(js_vm_t *vm) {
    uint32_t pc = iface(vm, "Crypto"), ps = iface(vm, "SubtleCrypto"), c, s, g;
    if (!pc || !ps) return -1;
    js_def_native(vm, pc, "getRandomValues", get_random_values, 1, 0);
    js_def_native(vm, pc, "randomUUID", random_uuid, 0, 0);
    js_def_native(vm, ps, "digest", digest, 2, 0);
    if (js_subtle_init(vm, ps) != 0) return -1;       /* Lot 151 */
    s = js_obj_new(vm, JS_CLASS_CRYPTO, ps);
    c = js_obj_new(vm, JS_CLASS_CRYPTO, pc);
    if (!s || !c) return -1;
    JOBJ(vm, s)->x0 = CR_SUBTLE;
    JOBJ(vm, c)->x0 = CR_CRYPTO;
    JOBJ(vm, c)->x1 = s;
    g = js_native_new(vm, "get subtle", subtle_get, 0, 0);
    if (!g) return -1;
    if (!js_define_accessor(vm, pc, KEY(vm, "subtle"), g, 0, P_CONF | P_ENUM)) return -1;      /* 1 on success */
    js_define(vm, vm->global, KEY(vm, "crypto"), jv_obj(c), P_HIDDEN);
    return 0;
}
