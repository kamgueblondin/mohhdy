/* wf_jssri.h - Lot 156: Subresource Integrity (wf_jssri.c) */
#ifndef WF_JSSRI_H
#define WF_JSSRI_H
#include <stdint.h>

#define JS_SRI_FAIL 0   /* metadata usable, no digest matched */
#define JS_SRI_PASS 1   /* a digest of the strongest algorithm matched */
#define JS_SRI_NONE 2   /* no usable metadata: the body passes */

/* meta[0..mlen): the integrity string; *alg_out: 2 sha256, 3 sha384, 4 sha512, 0 none */
int js_sri_check(const char *meta, int mlen, const uint8_t *body, uint32_t blen, int *alg_out);
int js_sri_b64(const char *s, int n, uint8_t *out, int max);   /* bytes, -1 malformed */
int js_sri_alg(const char *s, int n);                         /* 2..4, 0 unknown */
const char *js_sri_alg_name(int alg);
#endif
