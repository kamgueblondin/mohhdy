/* wf_jssri.c - Lot 156 (US-031): Subresource Integrity for fetch().
 *
 * fetch(url, { integrity }) checks the answer's body against the
 * integrity metadata as the SRI specification says (W3C Subresource
 * Integrity, "Does response match metadataList"):
 *  - the metadata is split on ASCII whitespace; each token is
 *    "alg-base64[?options]" with alg one of sha256, sha384, sha512 (an
 *    unknown or malformed token is ignored; options are ignored);
 *  - no usable token: the body passes (the spec's "no metadata");
 *  - otherwise only the tokens of the strongest algorithm present count,
 *    and the body passes when its digest equals one of them.
 * The base64 value may use the standard or the URL-safe alphabet, with
 * or without padding (as browsers accept). The digests are the SubtleCrypto
 * ones (wf_jscrypto.c js_crypto_hash).
 *
 * Bounds: 64 tokens, digests of 64 bytes, no allocation. Freestanding C. */
#include "wf_jsi.h"
#include "wf_jssri.h"

static int is_ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }

static int b64_val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}

int js_sri_b64(const char *s, int n, uint8_t *out, int max) {
    uint32_t acc = 0;
    int bits = 0, k = 0, i, pad = 0;
    for (i = 0; i < n; i++) {
        int v;
        if (s[i] == '=') { pad++; continue; }
        if (pad) return -1;                      /* data after padding */
        v = b64_val(s[i]);
        if (v < 0) return -1;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (k >= max) return -1;
            out[k++] = (uint8_t)(acc >> bits);
        }
    }
    if (pad > 2) return -1;
    if (bits >= 6) return -1;                    /* a lone sextet is not a byte */
    return k;
}

int js_sri_alg(const char *s, int n) {
    if (n == 6 && s[0] == 's' && s[1] == 'h' && s[2] == 'a' && s[3] == '2' && s[4] == '5' && s[5] == '6') return 2;
    if (n == 6 && s[0] == 's' && s[1] == 'h' && s[2] == 'a' && s[3] == '3' && s[4] == '8' && s[5] == '4') return 3;
    if (n == 6 && s[0] == 's' && s[1] == 'h' && s[2] == 'a' && s[3] == '5' && s[4] == '1' && s[5] == '2') return 4;
    return 0;
}

typedef struct { int alg; int at, len; } tok_t;

/* the usable tokens of meta: their algorithm and the base64 span */
static int tokens(const char *m, int n, tok_t *t, int max) {
    int i = 0, k = 0;
    while (i < n && k < max) {
        int s, e, d, q;
        while (i < n && is_ws(m[i])) i++;
        s = i;
        while (i < n && !is_ws(m[i])) i++;
        e = i;
        if (e == s) break;
        for (d = s; d < e && m[d] != '-'; d++) {}
        if (d == e) continue;
        t[k].alg = js_sri_alg(m + s, d - s);
        if (!t[k].alg) continue;
        for (q = d + 1; q < e && m[q] != '?'; q++) {}
        if (q == d + 1) continue;
        t[k].at = d + 1;
        t[k].len = q - d - 1;
        k++;
    }
    return k;
}

int js_sri_check(const char *meta, int mlen, const uint8_t *body, uint32_t blen, int *alg_out) {
    tok_t t[64];
    uint8_t dig[64], want[66];
    int n = tokens(meta, mlen, t, 64), best = 0, i, have = 0;
    if (alg_out) *alg_out = 0;
    for (i = 0; i < n; i++) if (t[i].alg > best) best = t[i].alg;
    if (!best) return JS_SRI_NONE;
    if (alg_out) *alg_out = best;
    if (js_crypto_hash(best, body, blen, dig) <= 0) return JS_SRI_FAIL;
    for (i = 0; i < n; i++) {
        int k, j, same = 1;
        if (t[i].alg != best) continue;
        k = js_sri_b64(meta + t[i].at, t[i].len, want, (int)sizeof(want));
        if (k != js_hash_size(best)) continue;
        have = 1;
        for (j = 0; j < k; j++) if (want[j] != dig[j]) same = 0;
        if (same) return JS_SRI_PASS;
    }
    (void)have;
    return JS_SRI_FAIL;
}

const char *js_sri_alg_name(int alg) {
    return alg == 2 ? "sha256" : alg == 3 ? "sha384" : alg == 4 ? "sha512" : "none";
}
