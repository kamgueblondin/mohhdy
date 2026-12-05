/* Lot 152 (US-031): the public-key part of SubtleCrypto on the host:
 * ECDSA and ECDH on P-256, P-384 and P-521, Ed25519, X25519,
 * RSASSA-PKCS1-v1_5, RSA-PSS and RSA-OAEP, with the raw, spki, pkcs8
 * and jwk formats (wf_jssubtle.c over wf_jsbn.c, wf_jsec.c, wf_jsed.c,
 * wf_jsrsa.c and wf_jsasn1.c).
 *
 * The case tables compare the console lines joined with '|' with what
 * node 24 prints for the same source: fixed keys imported in each format
 * and exported back byte for byte, signatures made by node verified (and
 * refused once a byte changes), the deterministic signatures (Ed25519,
 * RSASSA-PKCS1-v1_5) equal to node's, the ECDH and X25519 secrets of
 * fixed keys, round trips of generated keys (the random ones print only
 * lengths and booleans), wrapKey and unwrapKey of private keys, and the
 * error names and messages in node's order of checks.
 *
 * The C tests run the arithmetic under the JavaScript layer against the
 * RFC 8032 (Ed25519) and RFC 7748 (X25519, including the 1000-iteration
 * ladder) vectors, the node vectors of lot152_pk_vectors.h (public points,
 * ECDSA and RSA signatures, ECDH secrets, OAEP ciphertexts), the DER
 * forms node writes, malformed DER, and the bounds of the big integers. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsi.h"
#include "wf_jspk.h"
#include "lot152_pk_vectors.h"

#define ARENA (3u * 1024u * 1024u)
static unsigned char g_mem[ARENA];
static js_vm_t g_vm;
static char g_out[8192];

static void fresh(void) { TEST_ASSERT_EQUAL(0, js_init(&g_vm, g_mem, ARENA)); }

static const char *run(const char *src) {
    int rc, n, i, k = 0;
    const char *log;
    js_log_clear(&g_vm);
    js_set_budget(&g_vm, 80000000u);
    rc = js_eval(&g_vm, src, (int)strlen(src), 0);
    if (rc == JS_OK) {
        js_set_budget(&g_vm, 80000000u);
        rc = js_run_jobs(&g_vm);
    }
    log = js_log_text(&g_vm, &n);
    while (n > 0 && log[n - 1] == '\n') n--;
    for (i = 0; i < n && k < (int)sizeof(g_out) - 1; i++) g_out[k++] = log[i] == '\n' ? '|' : log[i];
    g_out[k] = 0;
    if (rc != JS_OK) snprintf(g_out + k, sizeof(g_out) - (size_t)k, "!%s", js_last_error(&g_vm));
    return g_out;
}

typedef struct { const char *src, *want; } acase_t;

static void run_cases(const acase_t *c) {
    int i;
    for (i = 0; c[i].src; i++) {
        const char *got;
        fresh();
        got = run(c[i].src);
        if (strcmp(got, c[i].want) != 0) printf("  case %d: %.300s\n    got  %s\n    want %s\n", i, c[i].src, got, c[i].want);
        TEST_ASSERT_EQUAL_STRING(c[i].want, got);
    }
}

static const acase_t k_pk_ec[] = {
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = { name: 'ECDSA', namedCurve: 'P-256' }; const pub = await s.importKey('sp"
      "ki', h('3059301306072a8648ce3d020106082a8648ce3d03010703420004898d676be3531eef4db7e0188513e7e7afe7bec1b6f5e0666f"
      "0e5953237a2d078b3794fa8da6795a5e1652d09bf6544b93f3cf3b9ac46cd2c1f8b03712d0ce9a'), a, true, ['verify']); "
      "const sig = h('1713f5e7f1ddaace5c713cca054102f4543c42b836fd1af2d4919660accbc52481e309adde58d2c2b1fa31d88dff4c630"
      "02920dd01ab6b1f9758cc5fdcecc3db'); const e = { name: 'ECDSA', hash: 'SHA-256' }; console.log(await s.verify(e, "
      "pub, sig, m), await s.verify(e, pub, sig, m.subarray(1))); sig[3] ^= 1; console.log(await s.verify(e, pub, "
      "sig, m), await s.verify(e, pub, sig.subarray(1), m)); console.log(pub.type, JSON.stringify(pub.algorithm), "
      "pub.usages.join(), pub.extractable); const raw = await s.exportKey('raw', pub); console.log(raw.byteLength, "
      "x(raw).slice(0, 10)); console.log(x(await s.exportKey('spki', pub)) === '3059301306072a8648ce3d020106082a8648ce3"
      "d03010703420004898d676be3531eef4db7e0188513e7e7afe7bec1b6f5e0666f0e5953237a2d078b3794fa8da6795a5e1652d09bf6544b9"
      "3f3cf3b9ac46cd2c1f8b03712d0ce9a') })().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "true false|false false|public {\"name\":\"ECDSA\",\"namedCurve\":\"P-256\"} verify true|65 04898d676b|true" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = { name: 'ECDSA', namedCurve: 'P-256' }; const pk = await s.importKey('pkc"
      "s8', h('308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b02010104209500295681404a924e881d96bc392f59"
      "e95bb70a100648ae2adfd6f6d15c7002a14403420004898d676be3531eef4db7e0188513e7e7afe7bec1b6f5e0666f0e5953237a2d078b37"
      "94fa8da6795a5e1652d09bf6544b93f3cf3b9ac46cd2c1f8b03712d0ce9a'), a, true, ['sign']); console.log(pk.type, "
      "pk.usages.join()); const j = await s.exportKey('jwk', pk); console.log(Object.keys(j).join(), j.crv, j.d.length,"
      " j.x.length); console.log(x(await s.exportKey('pkcs8', pk)) === '308187020100301306072a8648ce3d020106082a8648ce3"
      "d030107046d306b02010104209500295681404a924e881d96bc392f59e95bb70a100648ae2adfd6f6d15c7002a14403420004898d676be35"
      "31eef4db7e0188513e7e7afe7bec1b6f5e0666f0e5953237a2d078b3794fa8da6795a5e1652d09bf6544b93f3cf3b9ac46cd2c1f8b03712d"
      "0ce9a'); const pub = await s.importKey('jwk', { kty: j.kty, crv: j.crv, x: j.x, y: j.y }, a, true, ['verify']); "
      "const sig = await s.sign({ name: 'ECDSA', hash: 'SHA-256' }, pk, m); console.log(sig.byteLength, await s.verify("
      "{ name: 'ECDSA', hash: 'SHA-256' }, pub, sig, m)); const k2 = await s.importKey('jwk', j, a, false, ['sign']); "
      "console.log(k2.extractable, (await s.sign({ name: 'ECDSA', hash: 'SHA-384' }, k2, m)).byteLength) })().catch(e "
      "=> console.log('E ' + e.name + ': ' + e.message))",
      "private sign|key_ops,ext,kty,x,y,crv,d P-256 43 43|true|64 true|false 64" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = { name: 'ECDSA', namedCurve: 'P-384' }; const pub = await s.importKey('sp"
      "ki', h('3076301006072a8648ce3d020106052b8104002203620004c4042ffe4e55bc7dc64c696eee351fd16aa267a9e179c69d3d6d0299"
      "87fc37d56f38512731dee37318696461290bbacd510fecf4b975be8e22f17a574bcff0293a51031680fff001253ca25fed593d13f5938714"
      "0e2e3fa2bf3cb51d1ea1d69d'), a, true, ['verify']); const sig = h('0d6e0f848319e5dc0447fe29edc14ac0dc168a55c6b9683"
      "0c4cce3ac1ce002be94e48746dbe390f648d2997d222f40a6aa8f8c62d64e2010daf1d8735da05082900a90b072ff68a3c8ac7686fad4703"
      "c129060d9beac671312e733e2cb5df23a'); const e = { name: 'ECDSA', hash: 'SHA-384' }; console.log(await s.verify(e,"
      " pub, sig, m), await s.verify(e, pub, sig, m.subarray(1))); sig[3] ^= 1; console.log(await s.verify(e, pub, "
      "sig, m), await s.verify(e, pub, sig.subarray(1), m)); console.log(pub.type, JSON.stringify(pub.algorithm), "
      "pub.usages.join(), pub.extractable); const raw = await s.exportKey('raw', pub); console.log(raw.byteLength, "
      "x(raw).slice(0, 10)); console.log(x(await s.exportKey('spki', pub)) === '3076301006072a8648ce3d020106052b8104002"
      "203620004c4042ffe4e55bc7dc64c696eee351fd16aa267a9e179c69d3d6d029987fc37d56f38512731dee37318696461290bbacd510fecf"
      "4b975be8e22f17a574bcff0293a51031680fff001253ca25fed593d13f59387140e2e3fa2bf3cb51d1ea1d69d') })().catch(e "
      "=> console.log('E ' + e.name + ': ' + e.message))",
      "true false|false false|public {\"name\":\"ECDSA\",\"namedCurve\":\"P-384\"} verify true|97 04c4042ffe|true" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = { name: 'ECDSA', namedCurve: 'P-384' }; const pk = await s.importKey('pkc"
      "s8', h('3081b6020100301006072a8648ce3d020106052b8104002204819e30819b02010104307439805d4fb73135ef9a0f1251c8c209d1"
      "9f356e1db834cb34303aadf5b92a8e4b13245e44a96c0213d5f92f5c82afe7a16403620004c4042ffe4e55bc7dc64c696eee351fd16aa267"
      "a9e179c69d3d6d029987fc37d56f38512731dee37318696461290bbacd510fecf4b975be8e22f17a574bcff0293a51031680fff001253ca2"
      "5fed593d13f59387140e2e3fa2bf3cb51d1ea1d69d'), a, true, ['sign']); console.log(pk.type, pk.usages.join()); "
      "const j = await s.exportKey('jwk', pk); console.log(Object.keys(j).join(), j.crv, j.d.length, j.x.length); "
      "console.log(x(await s.exportKey('pkcs8', pk)) === '3081b6020100301006072a8648ce3d020106052b8104002204819e30819b0"
      "2010104307439805d4fb73135ef9a0f1251c8c209d19f356e1db834cb34303aadf5b92a8e4b13245e44a96c0213d5f92f5c82afe7a164036"
      "20004c4042ffe4e55bc7dc64c696eee351fd16aa267a9e179c69d3d6d029987fc37d56f38512731dee37318696461290bbacd510fecf4b97"
      "5be8e22f17a574bcff0293a51031680fff001253ca25fed593d13f59387140e2e3fa2bf3cb51d1ea1d69d'); const pub = await "
      "s.importKey('jwk', { kty: j.kty, crv: j.crv, x: j.x, y: j.y }, a, true, ['verify']); const sig = await s.sign({ "
      "name: 'ECDSA', hash: 'SHA-256' }, pk, m); console.log(sig.byteLength, await s.verify({ name: 'ECDSA', hash: "
      "'SHA-256' }, pub, sig, m)); const k2 = await s.importKey('jwk', j, a, false, ['sign']); console.log(k2.extractab"
      "le, (await s.sign({ name: 'ECDSA', hash: 'SHA-384' }, k2, m)).byteLength) })().catch(e => console.log('E "
      "' + e.name + ': ' + e.message))",
      "private sign|key_ops,ext,kty,x,y,crv,d P-384 64 64|true|96 true|false 96" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = { name: 'ECDSA', namedCurve: 'P-521' }; const pub = await s.importKey('sp"
      "ki', h('30819b301006072a8648ce3d020106052b810400230381860004015cacb737bf8ee68f13e180d2d15fb77cbd7304f03951588433"
      "6f59cdbd694e6f2a9bd9ffec5e2ef45d7036b2c88c17bf26a1da1ceabb2d1a8071dd10fb88bc555401387027c2c5f6d4dacfa3fab1f4ceb0"
      "712d6e9e46aa7c21d22d860b1c0a8ef045235aac53af778f47821d3cf21335f4fd61231ce46c8935e6d2f84ed710662be1b1'), "
      "a, true, ['verify']); const sig = h('00b1106c20e98b415fbe9a714c5573fa1172a67de95cad87113d4a7998753d3cbf1b07baf13"
      "2f9b15c2b447331003f2b7ff555b67a0b16f1d296f51dd8a1b71622e8005356fce4b9eb922e5c79503a5c2236d702f553eaaf60bf83ad366"
      "22c5d299668b3f4cf0589f93ac779f194aaef2d54aeb19f6cbcf77cc94cdb05071b37dc5f1786'); const e = { name: 'ECDSA', "
      "hash: 'SHA-512' }; console.log(await s.verify(e, pub, sig, m), await s.verify(e, pub, sig, m.subarray(1))); "
      "sig[3] ^= 1; console.log(await s.verify(e, pub, sig, m), await s.verify(e, pub, sig.subarray(1), m)); console.lo"
      "g(pub.type, JSON.stringify(pub.algorithm), pub.usages.join(), pub.extractable); const raw = await s.exportKey('r"
      "aw', pub); console.log(raw.byteLength, x(raw).slice(0, 10)); console.log(x(await s.exportKey('spki', pub)) "
      "=== '30819b301006072a8648ce3d020106052b810400230381860004015cacb737bf8ee68f13e180d2d15fb77cbd7304f039515884336f5"
      "9cdbd694e6f2a9bd9ffec5e2ef45d7036b2c88c17bf26a1da1ceabb2d1a8071dd10fb88bc555401387027c2c5f6d4dacfa3fab1f4ceb0712"
      "d6e9e46aa7c21d22d860b1c0a8ef045235aac53af778f47821d3cf21335f4fd61231ce46c8935e6d2f84ed710662be1b1') })().catch(e"
      " => console.log('E ' + e.name + ': ' + e.message))",
      "true false|false false|public {\"name\":\"ECDSA\",\"namedCurve\":\"P-521\"} verify true|133 04015cacb7|true" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = { name: 'ECDSA', namedCurve: 'P-521' }; const pk = await s.importKey('pkc"
      "s8', h('3081ee020100301006072a8648ce3d020106052b810400230481d63081d3020101044200c5c64b5b4370404dba63c316da2d63ba"
      "8b05985c81e7d4a5ff74a0bf6dfd5324f394d040dceecc2eedce880c477d1bab20f1ab25515deef1e97682a8f057822611a1818903818600"
      "04015cacb737bf8ee68f13e180d2d15fb77cbd7304f039515884336f59cdbd694e6f2a9bd9ffec5e2ef45d7036b2c88c17bf26a1da1ceabb"
      "2d1a8071dd10fb88bc555401387027c2c5f6d4dacfa3fab1f4ceb0712d6e9e46aa7c21d22d860b1c0a8ef045235aac53af778f47821d3cf2"
      "1335f4fd61231ce46c8935e6d2f84ed710662be1b1'), a, true, ['sign']); console.log(pk.type, pk.usages.join()); "
      "const j = await s.exportKey('jwk', pk); console.log(Object.keys(j).join(), j.crv, j.d.length, j.x.length); "
      "console.log(x(await s.exportKey('pkcs8', pk)) === '3081ee020100301006072a8648ce3d020106052b810400230481d63081d30"
      "20101044200c5c64b5b4370404dba63c316da2d63ba8b05985c81e7d4a5ff74a0bf6dfd5324f394d040dceecc2eedce880c477d1bab20f1a"
      "b25515deef1e97682a8f057822611a181890381860004015cacb737bf8ee68f13e180d2d15fb77cbd7304f039515884336f59cdbd694e6f2"
      "a9bd9ffec5e2ef45d7036b2c88c17bf26a1da1ceabb2d1a8071dd10fb88bc555401387027c2c5f6d4dacfa3fab1f4ceb0712d6e9e46aa7c2"
      "1d22d860b1c0a8ef045235aac53af778f47821d3cf21335f4fd61231ce46c8935e6d2f84ed710662be1b1'); const pub = await "
      "s.importKey('jwk', { kty: j.kty, crv: j.crv, x: j.x, y: j.y }, a, true, ['verify']); const sig = await s.sign({ "
      "name: 'ECDSA', hash: 'SHA-256' }, pk, m); console.log(sig.byteLength, await s.verify({ name: 'ECDSA', hash: "
      "'SHA-256' }, pub, sig, m)); const k2 = await s.importKey('jwk', j, a, false, ['sign']); console.log(k2.extractab"
      "le, (await s.sign({ name: 'ECDSA', hash: 'SHA-384' }, k2, m)).byteLength) })().catch(e => console.log('E "
      "' + e.name + ': ' + e.message))",
      "private sign|key_ops,ext,kty,x,y,crv,d P-521 88 88|true|132 true|false 132" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = { name: 'ECDSA', namedCurve: 'P-256' }; const k = await s.importKey('raw'"
      ", h('02898d676be3531eef4db7e0188513e7e7afe7bec1b6f5e0666f0e5953237a2d07'), a, true, ['verify']); console.log(x(a"
      "wait s.exportKey('raw', k)) === '04898d676be3531eef4db7e0188513e7e7afe7bec1b6f5e0666f0e5953237a2d078b3794fa8da67"
      "95a5e1652d09bf6544b93f3cf3b9ac46cd2c1f8b03712d0ce9a'); const j = await s.exportKey('jwk', k); console.log(JSON.s"
      "tringify(j)) })().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "true|{\"key_ops\":[\"verify\"],\"ext\":true,\"kty\":\"EC\",\"x\":\"iY1na-NTHu9Nt-AYhRPn56_nvsG29eBmbw5ZUyN6LQc\""
      ",\"y\":\"izeU-o2meVpeFlLQm_ZUS5PzzzuaxGzSwfiwNxLQzpo\",\"crv\":\"P-256\"}" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = { name: 'ECDH', namedCurve: 'P-256' }; const p1 = await s.importKey('pkcs"
      "8', h('308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b02010104209500295681404a924e881d96bc392f59e"
      "95bb70a100648ae2adfd6f6d15c7002a14403420004898d676be3531eef4db7e0188513e7e7afe7bec1b6f5e0666f0e5953237a2d078b379"
      "4fa8da6795a5e1652d09bf6544b93f3cf3b9ac46cd2c1f8b03712d0ce9a'), a, false, ['deriveBits', 'deriveKey']); const "
      "q2 = await s.importKey('spki', h('3059301306072a8648ce3d020106082a8648ce3d030107034200049a93c28f3042a7ce142e0bd4"
      "c801950ebd30b7f99674be0e1063b1312cc7fb6af46d8585242e80dd8ecdf5712db9ff9644ebb6c7a2877d2c6e97470e89898388'), "
      "a, true, []); console.log(p1.usages.join(), q2.usages.length, JSON.stringify(q2.algorithm)); console.log(x(await"
      " s.deriveBits({ name: 'ECDH', public: q2 }, p1, null))); console.log(x(await s.deriveBits({ name: 'ECDH', "
      "public: q2 }, p1, 128)), x(await s.deriveBits({ name: 'ECDH', public: q2 }, p1, 12))); const k = await s.deriveK"
      "ey({ name: 'ECDH', public: q2 }, p1, { name: 'HMAC', hash: 'SHA-256', length: 256 }, true, ['sign']); console.lo"
      "g(JSON.stringify(k.algorithm), x(await s.exportKey('raw', k))) })().catch(e => console.log('E ' + e.name "
      "+ ': ' + e.message))",
      "deriveKey,deriveBits 0 {\"name\":\"ECDH\",\"namedCurve\":\"P-256\"}|82709a8bb41bc610a739b3e1c8beaabaea705da6e244"
      "d8d69bd55d721e16565b|82709a8bb41bc610a739b3e1c8beaaba 8270|{\"name\":\"HMAC\",\"length\":256,\"hash\":{\"name\":"
      "\"SHA-256\"}} 82709a8bb41bc610a739b3e1c8beaabaea705da6e244d8d69bd55d721e16565b" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = { name: 'ECDH', namedCurve: 'P-384' }; const k1 = await s.generateKey(a, "
      "true, ['deriveBits']); const k2 = await s.generateKey(a, true, ['deriveBits']); const b1 = await s.deriveBits({ "
      "name: 'ECDH', public: k2.publicKey }, k1.privateKey, 384); const b2 = await s.deriveBits({ name: 'ECDH', "
      "public: k1.publicKey }, k2.privateKey, 384); console.log(b1.byteLength, x(b1) === x(b2), k1.publicKey.usages.len"
      "gth, k1.privateKey.usages.join(), Object.keys(k1).join()) })().catch(e => console.log('E ' + e.name + ': "
      "' + e.message))",
      "48 true 0 deriveBits publicKey,privateKey" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { for (const c of ['P-256', 'P-384', 'P-521']) { const k = await s.generateKey({ "
      "name: 'ECDSA', namedCurve: c }, false, ['sign', 'verify']); const sig = await s.sign({ name: 'ECDSA', hash: "
      "'SHA-512' }, k.privateKey, m); console.log(c, sig.byteLength, await s.verify({ name: 'ECDSA', hash: 'SHA-512' "
      "}, k.publicKey, sig, m), k.publicKey.extractable, k.privateKey.extractable, (await s.exportKey('spki', k.publicK"
      "ey)).byteLength) } })().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "P-256 64 true true false 91|P-384 96 true true false 120|P-521 132 true true false 158" },
    { 0, 0 }
};

static const acase_t k_pk_okp[] = {
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const k = await s.importKey('pkcs8', h('302e020100300506032b6570042204209d61b19deff"
      "d5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60'), 'Ed25519', true, ['sign']); console.log(x(await "
      "s.sign('Ed25519', k, new Uint8Array(0)))); const k2 = await s.importKey('pkcs8', h('302e020100300506032b65700422"
      "04204ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb'), { name: 'Ed25519' }, true, ['sign']); "
      "console.log(x(await s.sign('Ed25519', k2, h('72')))); const j = await s.exportKey('jwk', k); console.log(JSON.st"
      "ringify(j)); const pub = await s.importKey('jwk', { kty: 'OKP', crv: 'Ed25519', x: j.x }, 'Ed25519', true, "
      "['verify']); console.log(x(await s.exportKey('raw', pub)), x(await s.exportKey('spki', pub))) })().catch(e "
      "=> console.log('E ' + e.name + ': ' + e.message))",
      "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24"
      "655141438e7a100b|92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8"
      "c387b2eaeb4302aeeb00d291612bb0c00|{\"key_ops\":[\"sign\"],\"ext\":true,\"alg\":\"Ed25519\",\"kty\":\"OKP\",\"crv"
      "\":\"Ed25519\",\"x\":\"11qYAYKxCrfVS_7TyWQHOg7hcvPapiMlrwIaaPcHURo\",\"d\":\"nWGxne_9WmC6hEr0kuwsxERJxWl7MmkZcDu"
      "sAxyuf2A\"}|d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a 302a300506032b6570032100d75a980182b"
      "10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const pub = await s.importKey('raw', h('3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec"
      "4968cc0cd55f12af4660c'), 'Ed25519', true, ['verify']); const sig = h('92a009a9f0d4cab8720e820b5f642540a2b27b5416"
      "503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00'); console.log(await "
      "s.verify('Ed25519', pub, sig, h('72')), await s.verify('Ed25519', pub, sig, h('73'))); sig[63] ^= 0x10; "
      "console.log(await s.verify('Ed25519', pub, sig, h('72')), await s.verify('Ed25519', pub, sig.subarray(1), "
      "h('72'))); console.log(pub.type, JSON.stringify(pub.algorithm), pub.usages.join()) })().catch(e => console.log('"
      "E ' + e.name + ': ' + e.message))",
      "true false|false false|public {\"name\":\"Ed25519\"} verify" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = await s.importKey('pkcs8', h('302e020100300506032b656e0422042077076d0a731"
      "8a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a'), 'X25519', true, ['deriveBits']); const b = await "
      "s.importKey('raw', h('de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f'), 'X25519', true, "
      "[]); console.log(x(await s.deriveBits({ name: 'X25519', public: b }, a, 256))); console.log(x(await s.deriveBits"
      "({ name: 'X25519', public: b }, a, 100))); const j = await s.exportKey('jwk', a); console.log(JSON.stringify(j))"
      "; console.log(x(await s.exportKey('spki', b))) })().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742|4a5d9d5ba4ce2de1728e3bf480|{\"key_ops\":[\"deri"
      "veBits\"],\"ext\":true,\"kty\":\"OKP\",\"crv\":\"X25519\",\"x\":\"hSDwCYkwp1R0i33ctD73Wg2_Og0mOBr066SpjqqbTmo\","
      "\"d\":\"dwdtCnMYpX08FsFyUbJmRd9ML4frwJkqsXf7pR25LCo\"}|302a300506032b656e032100de9edb7d7b7dc1b4d35b61c2ece435373"
      "f8343c85b78674dadfc7e146f882b4f" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const e = await s.generateKey('Ed25519', true, ['sign', 'verify']); const sig "
      "= await s.sign('Ed25519', e.privateKey, m); console.log(sig.byteLength, await s.verify('Ed25519', e.publicKey, "
      "sig, m), JSON.stringify(e.privateKey.algorithm), e.privateKey.usages.join(), e.publicKey.usages.join()); "
      "const xk = await s.generateKey({ name: 'X25519' }, false, ['deriveKey', 'deriveBits']); console.log(xk.publicKey"
      ".usages.length, xk.privateKey.usages.join(), xk.privateKey.extractable, (await s.exportKey('raw', xk.publicKey))"
      ".byteLength); const k = await s.deriveKey({ name: 'X25519', public: xk.publicKey }, xk.privateKey, { name: "
      "'AES-GCM', length: 128 }, true, ['encrypt']); console.log(JSON.stringify(k.algorithm), k.usages.join()) "
      "})().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "64 true {\"name\":\"Ed25519\"} sign verify|0 deriveKey,deriveBits false 32|{\"name\":\"AES-GCM\",\"length\":128}"
      " encrypt" },
    { 0, 0 }
};

static const acase_t k_pk_rsa[] = {
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const k = await s.importKey('pkcs8', h('30820275020100300d06092a864886f70d010101050"
      "00482025f3082025b02010002818100bb7f17cb60290c52fe40814fd879857cadb00f73ed4db0f5ff10b0467bdd2f57c05a81783a3d30fb1"
      "84f2598b40ca5f18d13028367174a9e914f8dd0cad1e6552ec52f93b83212269cad5b6a4efaba2ed88bb24ea6d7821286ea81ff164afe292"
      "543c675ef9e8e86129dcdf844e348f09cf068ccae8a300f237b02243e8effa502030100010281806cbfde913b891378dfb792493989e27ed"
      "a4f0fe771706a7f841dade073df6aa23f133f9cf84a9daa4603420f3bff4a10bc7e962a9914cd5703795d0c09578d7c42fbc4a6d518424bb"
      "692b26c35dc500853fada0e45a0b5acc0287abc969e6982141648bc67f47e20c4992c3f689ad20646d4554a239eba9e7af9c9dafd93e7510"
      "24100f5c93e5208661645b881d42b695428069a23f396af39fb07842ae5afbde2b69a6cecc25db9691c354305d3a6004c252af4780545ddb"
      "acba3a29bce91e83cbe07024100c349be8a4671ee6fa951bf72905bd46c2814160bfddf3c708107925cc073b363f515a822560b6186365a3"
      "3891c1615bac4df89709ca690976e11162d13eca9f302400ed52538a81f190afe167faa5b01e42479dadf916163bb5d79c168f9111984718"
      "f4f3e6f8f87e356e7838b814215564ce051f9e77c79105f00aa2c6e2bb8b6b3024006afcbba68571656f4713c20ec1878d98b35c4db7c41d"
      "c8bed9f18bfdc4719e95e46f38ed96b62577a1cf48ec94b684b10daa69618870b8463dc69e9f938ad49024023b4a85d4c428872befa136e7"
      "71008a92e9e123d17f7a802c22fdc8936a5193c6b6daf88af427fd6c43a7b873b4158f5dcfbcd490ab0b2ee1d8ec8ce34483f19'), "
      "{ name: 'RSASSA-PKCS1-v1_5', hash: 'SHA-256' }, true, ['sign']); const sig = await s.sign('RSASSA-PKCS1-v1_5', "
      "k, m); console.log(x(sig).slice(0, 128)); console.log(x(sig).slice(128)); console.log(k.type, JSON.stringify(k.a"
      "lgorithm)); const pub = await s.importKey('spki', h('30819f300d06092a864886f70d010101050003818d0030818902818100b"
      "b7f17cb60290c52fe40814fd879857cadb00f73ed4db0f5ff10b0467bdd2f57c05a81783a3d30fb184f2598b40ca5f18d13028367174a9e9"
      "14f8dd0cad1e6552ec52f93b83212269cad5b6a4efaba2ed88bb24ea6d7821286ea81ff164afe292543c675ef9e8e86129dcdf844e348f09"
      "cf068ccae8a300f237b02243e8effa50203010001'), { name: 'RSASSA-PKCS1-v1_5', hash: 'SHA-256' }, true, ['verify']); "
      "console.log(await s.verify('RSASSA-PKCS1-v1_5', pub, sig, m), await s.verify('RSASSA-PKCS1-v1_5', pub, sig, "
      "m.subarray(2))) })().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "20e4a7c44515959b346e9aacd148cb645a3ca61d05c148afc19fd2aaf3c553c3566c6c9d3d0d92b006703d56d73a5769a77d48a585b08115"
      "e73de9225effd08d|b18eed46a2f67ec0d7744b639bd7cb474b375cfc6d1c716330dd7d442cc970173387d03cdd97cd342edba4a1f6f709b"
      "be1fde39e6ecda4b043685acb4aec43c8|private {\"name\":\"RSASSA-PKCS1-v1_5\",\"modulusLength\":1024,\"publicExponen"
      "t\":{\"0\":1,\"1\":0,\"2\":1},\"hash\":{\"name\":\"SHA-256\"}}|true false" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const k = await s.importKey('pkcs8', h('30820275020100300d06092a864886f70d010101050"
      "00482025f3082025b02010002818100bb7f17cb60290c52fe40814fd879857cadb00f73ed4db0f5ff10b0467bdd2f57c05a81783a3d30fb1"
      "84f2598b40ca5f18d13028367174a9e914f8dd0cad1e6552ec52f93b83212269cad5b6a4efaba2ed88bb24ea6d7821286ea81ff164afe292"
      "543c675ef9e8e86129dcdf844e348f09cf068ccae8a300f237b02243e8effa502030100010281806cbfde913b891378dfb792493989e27ed"
      "a4f0fe771706a7f841dade073df6aa23f133f9cf84a9daa4603420f3bff4a10bc7e962a9914cd5703795d0c09578d7c42fbc4a6d518424bb"
      "692b26c35dc500853fada0e45a0b5acc0287abc969e6982141648bc67f47e20c4992c3f689ad20646d4554a239eba9e7af9c9dafd93e7510"
      "24100f5c93e5208661645b881d42b695428069a23f396af39fb07842ae5afbde2b69a6cecc25db9691c354305d3a6004c252af4780545ddb"
      "acba3a29bce91e83cbe07024100c349be8a4671ee6fa951bf72905bd46c2814160bfddf3c708107925cc073b363f515a822560b6186365a3"
      "3891c1615bac4df89709ca690976e11162d13eca9f302400ed52538a81f190afe167faa5b01e42479dadf916163bb5d79c168f9111984718"
      "f4f3e6f8f87e356e7838b814215564ce051f9e77c79105f00aa2c6e2bb8b6b3024006afcbba68571656f4713c20ec1878d98b35c4db7c41d"
      "c8bed9f18bfdc4719e95e46f38ed96b62577a1cf48ec94b684b10daa69618870b8463dc69e9f938ad49024023b4a85d4c428872befa136e7"
      "71008a92e9e123d17f7a802c22fdc8936a5193c6b6daf88af427fd6c43a7b873b4158f5dcfbcd490ab0b2ee1d8ec8ce34483f19'), "
      "{ name: 'RSASSA-PKCS1-v1_5', hash: 'SHA-1' }, true, ['sign']); const j = await s.exportKey('jwk', k); console.lo"
      "g(Object.keys(j).join(), j.alg, j.e, j.n.length, j.d.length); console.log(x(await s.exportKey('pkcs8', k)) "
      "=== '30820275020100300d06092a864886f70d01010105000482025f3082025b02010002818100bb7f17cb60290c52fe40814fd879857ca"
      "db00f73ed4db0f5ff10b0467bdd2f57c05a81783a3d30fb184f2598b40ca5f18d13028367174a9e914f8dd0cad1e6552ec52f93b83212269"
      "cad5b6a4efaba2ed88bb24ea6d7821286ea81ff164afe292543c675ef9e8e86129dcdf844e348f09cf068ccae8a300f237b02243e8effa50"
      "2030100010281806cbfde913b891378dfb792493989e27eda4f0fe771706a7f841dade073df6aa23f133f9cf84a9daa4603420f3bff4a10b"
      "c7e962a9914cd5703795d0c09578d7c42fbc4a6d518424bb692b26c35dc500853fada0e45a0b5acc0287abc969e6982141648bc67f47e20c"
      "4992c3f689ad20646d4554a239eba9e7af9c9dafd93e751024100f5c93e5208661645b881d42b695428069a23f396af39fb07842ae5afbde"
      "2b69a6cecc25db9691c354305d3a6004c252af4780545ddbacba3a29bce91e83cbe07024100c349be8a4671ee6fa951bf72905bd46c28141"
      "60bfddf3c708107925cc073b363f515a822560b6186365a33891c1615bac4df89709ca690976e11162d13eca9f302400ed52538a81f190af"
      "e167faa5b01e42479dadf916163bb5d79c168f9111984718f4f3e6f8f87e356e7838b814215564ce051f9e77c79105f00aa2c6e2bb8b6b30"
      "24006afcbba68571656f4713c20ec1878d98b35c4db7c41dc8bed9f18bfdc4719e95e46f38ed96b62577a1cf48ec94b684b10daa69618870"
      "b8463dc69e9f938ad49024023b4a85d4c428872befa136e771008a92e9e123d17f7a802c22fdc8936a5193c6b6daf88af427fd6c43a7b873"
      "b4158f5dcfbcd490ab0b2ee1d8ec8ce34483f19'); const pj = { kty: 'RSA', n: j.n, e: j.e, alg: 'RS1' }; const "
      "pub = await s.importKey('jwk', pj, { name: 'RSASSA-PKCS1-v1_5', hash: 'SHA-1' }, true, ['verify']); console.log("
      "x(await s.exportKey('spki', pub)) === '30819f300d06092a864886f70d010101050003818d0030818902818100bb7f17cb60290c5"
      "2fe40814fd879857cadb00f73ed4db0f5ff10b0467bdd2f57c05a81783a3d30fb184f2598b40ca5f18d13028367174a9e914f8dd0cad1e65"
      "52ec52f93b83212269cad5b6a4efaba2ed88bb24ea6d7821286ea81ff164afe292543c675ef9e8e86129dcdf844e348f09cf068ccae8a300"
      "f237b02243e8effa50203010001', JSON.stringify(Object.keys(await s.exportKey('jwk', pub)))); const k2 = await "
      "s.importKey('jwk', j, { name: 'RSASSA-PKCS1-v1_5', hash: 'SHA-1' }, true, ['sign']); console.log(x(await "
      "s.sign('RSASSA-PKCS1-v1_5', k2, m)).slice(0, 64)) })().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "key_ops,ext,alg,kty,n,e,d,p,q,dp,dq,qi RS1 AQAB 171 171|true|true [\"key_ops\",\"ext\",\"alg\",\"kty\",\"n\",\"e"
      "\"]|3439f4d3e8f1ddca88906e9c748d7035df09cbec122a4fc7252f8bef36328820" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = { name: 'RSA-PSS', hash: 'SHA-256' }; const pub = await s.importKey('spki"
      "', h('30819f300d06092a864886f70d010101050003818d0030818902818100bb7f17cb60290c52fe40814fd879857cadb00f73ed4db0f5"
      "ff10b0467bdd2f57c05a81783a3d30fb184f2598b40ca5f18d13028367174a9e914f8dd0cad1e6552ec52f93b83212269cad5b6a4efaba2e"
      "d88bb24ea6d7821286ea81ff164afe292543c675ef9e8e86129dcdf844e348f09cf068ccae8a300f237b02243e8effa50203010001'), "
      "a, false, ['verify']); const sig = h('6d0804f5888d903931a5ffa38e2c07d1c37992001836de308eef8d6f1ab0659de17a7d4a03"
      "c94eb6cca8a5c406247e3195136a18dca6cf710cf9d6d2070683684224f686340a40ba7b841157251a3f8f715e68611db4f365a0af15368f"
      "1c0adc8f9447e96cf545738734eba0d4ff8801ee97fc945645b1c836af5822135e22d0'); console.log(await s.verify({ name: "
      "'RSA-PSS', saltLength: 32 }, pub, sig, m), await s.verify({ name: 'RSA-PSS', saltLength: 20 }, pub, sig, "
      "m), await s.verify({ name: 'RSA-PSS', saltLength: 32 }, pub, sig, m.subarray(1))); const k = await s.importKey('"
      "pkcs8', h('30820275020100300d06092a864886f70d01010105000482025f3082025b02010002818100bb7f17cb60290c52fe40814fd87"
      "9857cadb00f73ed4db0f5ff10b0467bdd2f57c05a81783a3d30fb184f2598b40ca5f18d13028367174a9e914f8dd0cad1e6552ec52f93b83"
      "212269cad5b6a4efaba2ed88bb24ea6d7821286ea81ff164afe292543c675ef9e8e86129dcdf844e348f09cf068ccae8a300f237b02243e8"
      "effa502030100010281806cbfde913b891378dfb792493989e27eda4f0fe771706a7f841dade073df6aa23f133f9cf84a9daa4603420f3bf"
      "f4a10bc7e962a9914cd5703795d0c09578d7c42fbc4a6d518424bb692b26c35dc500853fada0e45a0b5acc0287abc969e6982141648bc67f"
      "47e20c4992c3f689ad20646d4554a239eba9e7af9c9dafd93e751024100f5c93e5208661645b881d42b695428069a23f396af39fb07842ae"
      "5afbde2b69a6cecc25db9691c354305d3a6004c252af4780545ddbacba3a29bce91e83cbe07024100c349be8a4671ee6fa951bf72905bd46"
      "c2814160bfddf3c708107925cc073b363f515a822560b6186365a33891c1615bac4df89709ca690976e11162d13eca9f302400ed52538a81"
      "f190afe167faa5b01e42479dadf916163bb5d79c168f9111984718f4f3e6f8f87e356e7838b814215564ce051f9e77c79105f00aa2c6e2bb"
      "8b6b3024006afcbba68571656f4713c20ec1878d98b35c4db7c41dc8bed9f18bfdc4719e95e46f38ed96b62577a1cf48ec94b684b10daa69"
      "618870b8463dc69e9f938ad49024023b4a85d4c428872befa136e771008a92e9e123d17f7a802c22fdc8936a5193c6b6daf88af427fd6c43"
      "a7b873b4158f5dcfbcd490ab0b2ee1d8ec8ce34483f19'), a, false, ['sign']); for (const sl of [0, 20, 32, 62]) "
      "{ const g = await s.sign({ name: 'RSA-PSS', saltLength: sl }, k, m); console.log(sl, g.byteLength, await "
      "s.verify({ name: 'RSA-PSS', saltLength: sl }, pub, g, m)) } console.log(pub.extractable, JSON.stringify(pub.algo"
      "rithm.hash)) })().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "true false false|0 128 true|20 128 true|32 128 true|62 128 true|false {\"name\":\"SHA-256\"}" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = { name: 'RSA-OAEP', hash: 'SHA-256' }; const k = await s.importKey('pkcs8"
      "', h('30820275020100300d06092a864886f70d01010105000482025f3082025b02010002818100bb7f17cb60290c52fe40814fd879857c"
      "adb00f73ed4db0f5ff10b0467bdd2f57c05a81783a3d30fb184f2598b40ca5f18d13028367174a9e914f8dd0cad1e6552ec52f93b8321226"
      "9cad5b6a4efaba2ed88bb24ea6d7821286ea81ff164afe292543c675ef9e8e86129dcdf844e348f09cf068ccae8a300f237b02243e8effa5"
      "02030100010281806cbfde913b891378dfb792493989e27eda4f0fe771706a7f841dade073df6aa23f133f9cf84a9daa4603420f3bff4a10"
      "bc7e962a9914cd5703795d0c09578d7c42fbc4a6d518424bb692b26c35dc500853fada0e45a0b5acc0287abc969e6982141648bc67f47e20"
      "c4992c3f689ad20646d4554a239eba9e7af9c9dafd93e751024100f5c93e5208661645b881d42b695428069a23f396af39fb07842ae5afbd"
      "e2b69a6cecc25db9691c354305d3a6004c252af4780545ddbacba3a29bce91e83cbe07024100c349be8a4671ee6fa951bf72905bd46c2814"
      "160bfddf3c708107925cc073b363f515a822560b6186365a33891c1615bac4df89709ca690976e11162d13eca9f302400ed52538a81f190a"
      "fe167faa5b01e42479dadf916163bb5d79c168f9111984718f4f3e6f8f87e356e7838b814215564ce051f9e77c79105f00aa2c6e2bb8b6b3"
      "024006afcbba68571656f4713c20ec1878d98b35c4db7c41dc8bed9f18bfdc4719e95e46f38ed96b62577a1cf48ec94b684b10daa6961887"
      "0b8463dc69e9f938ad49024023b4a85d4c428872befa136e771008a92e9e123d17f7a802c22fdc8936a5193c6b6daf88af427fd6c43a7b87"
      "3b4158f5dcfbcd490ab0b2ee1d8ec8ce34483f19'), a, false, ['decrypt', 'unwrapKey']); const ct = h('794bd91bbc784e213"
      "5da1296c4285912d837e938db0baa84874d6a6b0224be1a4b7678e0a018ce97d5708f57876ea9ca25c1fa8b9edc1382e4d03ee2746aacd26"
      "047d0ef84377107e9e3254d34779f885a4aba7294969c0c8c35057e3bfc429af198ab2d1814bf29369bffab8070e31bdd63e45c9af4048e6"
      "ef22cc88b74f549'); const td = new TextDecoder(); console.log(td.decode(await s.decrypt({ name: 'RSA-OAEP', "
      "label: new TextEncoder().encode('L') }, k, ct))); try { await s.decrypt({ name: 'RSA-OAEP' }, k, ct) } catch "
      "(e) { console.log(e.name) } const pub = await s.importKey('spki', h('30819f300d06092a864886f70d010101050003818d0"
      "030818902818100bb7f17cb60290c52fe40814fd879857cadb00f73ed4db0f5ff10b0467bdd2f57c05a81783a3d30fb184f2598b40ca5f18"
      "d13028367174a9e914f8dd0cad1e6552ec52f93b83212269cad5b6a4efaba2ed88bb24ea6d7821286ea81ff164afe292543c675ef9e8e861"
      "29dcdf844e348f09cf068ccae8a300f237b02243e8effa50203010001'), a, true, ['encrypt', 'wrapKey']); const c2 "
      "= await s.encrypt({ name: 'RSA-OAEP' }, pub, m); console.log(c2.byteLength, td.decode(await s.decrypt({ "
      "name: 'RSA-OAEP' }, k, c2))); try { await s.encrypt({ name: 'RSA-OAEP' }, pub, new Uint8Array(63)) } catch "
      "(e) { console.log(e.name, e.message) } console.log((await s.encrypt({ name: 'RSA-OAEP' }, pub, new Uint8Array(62"
      "))).byteLength) })().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "lot 152|OperationError|128 lot 152|OperationError The operation failed for an operation-specific reason|128" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = { name: 'RSA-OAEP', hash: 'SHA-256' }; const k = await s.importKey('pkcs8"
      "', h('30820275020100300d06092a864886f70d01010105000482025f3082025b02010002818100bb7f17cb60290c52fe40814fd879857c"
      "adb00f73ed4db0f5ff10b0467bdd2f57c05a81783a3d30fb184f2598b40ca5f18d13028367174a9e914f8dd0cad1e6552ec52f93b8321226"
      "9cad5b6a4efaba2ed88bb24ea6d7821286ea81ff164afe292543c675ef9e8e86129dcdf844e348f09cf068ccae8a300f237b02243e8effa5"
      "02030100010281806cbfde913b891378dfb792493989e27eda4f0fe771706a7f841dade073df6aa23f133f9cf84a9daa4603420f3bff4a10"
      "bc7e962a9914cd5703795d0c09578d7c42fbc4a6d518424bb692b26c35dc500853fada0e45a0b5acc0287abc969e6982141648bc67f47e20"
      "c4992c3f689ad20646d4554a239eba9e7af9c9dafd93e751024100f5c93e5208661645b881d42b695428069a23f396af39fb07842ae5afbd"
      "e2b69a6cecc25db9691c354305d3a6004c252af4780545ddbacba3a29bce91e83cbe07024100c349be8a4671ee6fa951bf72905bd46c2814"
      "160bfddf3c708107925cc073b363f515a822560b6186365a33891c1615bac4df89709ca690976e11162d13eca9f302400ed52538a81f190a"
      "fe167faa5b01e42479dadf916163bb5d79c168f9111984718f4f3e6f8f87e356e7838b814215564ce051f9e77c79105f00aa2c6e2bb8b6b3"
      "024006afcbba68571656f4713c20ec1878d98b35c4db7c41dc8bed9f18bfdc4719e95e46f38ed96b62577a1cf48ec94b684b10daa6961887"
      "0b8463dc69e9f938ad49024023b4a85d4c428872befa136e771008a92e9e123d17f7a802c22fdc8936a5193c6b6daf88af427fd6c43a7b87"
      "3b4158f5dcfbcd490ab0b2ee1d8ec8ce34483f19'), a, false, ['unwrapKey']); const pub = await s.importKey('spki', "
      "h('30819f300d06092a864886f70d010101050003818d0030818902818100bb7f17cb60290c52fe40814fd879857cadb00f73ed4db0f5ff1"
      "0b0467bdd2f57c05a81783a3d30fb184f2598b40ca5f18d13028367174a9e914f8dd0cad1e6552ec52f93b83212269cad5b6a4efaba2ed88"
      "bb24ea6d7821286ea81ff164afe292543c675ef9e8e86129dcdf844e348f09cf068ccae8a300f237b02243e8effa50203010001'), "
      "a, true, ['wrapKey']); const aes = await s.importKey('raw', h('000102030405060708090a0b0c0d0e0f'), 'AES-GCM', "
      "true, ['encrypt']); const w = await s.wrapKey('raw', aes, pub, { name: 'RSA-OAEP' }); const u = await s.unwrapKe"
      "y('raw', w, k, { name: 'RSA-OAEP' }, 'AES-GCM', true, ['encrypt']); console.log(w.byteLength, x(await s.exportKe"
      "y('raw', u)), JSON.stringify(u.algorithm)); const wj = await s.wrapKey('jwk', aes, pub, 'RSA-OAEP'); const "
      "uj = await s.unwrapKey('jwk', wj, k, 'RSA-OAEP', { name: 'AES-GCM' }, false, ['encrypt']); console.log(uj.extrac"
      "table, uj.usages.join()) })().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "128 000102030405060708090a0b0c0d0e0f {\"name\":\"AES-GCM\",\"length\":128}|E OperationError: The operation "
      "failed for an operation-specific reason" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const k = await s.generateKey({ name: 'RSASSA-PKCS1-v1_5', modulusLength: 1024, "
      "publicExponent: new Uint8Array([1, 0, 1]), hash: 'SHA-384' }, true, ['sign', 'verify']); console.log(JSON.string"
      "ify(k.publicKey.algorithm), k.publicKey.usages.join(), k.privateKey.usages.join()); const sig = await s.sign('RS"
      "ASSA-PKCS1-v1_5', k.privateKey, m); console.log(sig.byteLength, await s.verify('RSASSA-PKCS1-v1_5', k.publicKey,"
      " sig, m)); const j = await s.exportKey('jwk', k.privateKey); console.log(j.alg, j.e, j.n.length); const "
      "p8 = await s.exportKey('pkcs8', k.privateKey); const k2 = await s.importKey('pkcs8', p8, { name: 'RSASSA-PKCS1-v"
      "1_5', hash: 'SHA-384' }, true, ['sign']); console.log(x(await s.sign('RSASSA-PKCS1-v1_5', k2, m)) === x(sig)) "
      "})().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "{\"name\":\"RSASSA-PKCS1-v1_5\",\"modulusLength\":1024,\"publicExponent\":{\"0\":1,\"1\":0,\"2\":1},\"hash\":{\""
      "name\":\"SHA-384\"}} verify sign|128 true|RS384 AQAB 171|true" },
    { 0, 0 }
};

static const acase_t k_pk_wrap[] = {
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const a = { name: 'ECDSA', namedCurve: 'P-256' }; const pk = await s.importKey('pkc"
      "s8', h('308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b02010104209500295681404a924e881d96bc392f59"
      "e95bb70a100648ae2adfd6f6d15c7002a14403420004898d676be3531eef4db7e0188513e7e7afe7bec1b6f5e0666f0e5953237a2d078b37"
      "94fa8da6795a5e1652d09bf6544b93f3cf3b9ac46cd2c1f8b03712d0ce9a'), a, true, ['sign']); const aes = await s.importKe"
      "y('raw', h('000102030405060708090a0b0c0d0e0f'), 'AES-GCM', false, ['wrapKey', 'unwrapKey']); const iv = "
      "new Uint8Array(12); const w = await s.wrapKey('pkcs8', pk, aes, { name: 'AES-GCM', iv }); console.log(w.byteLeng"
      "th); const u = await s.unwrapKey('pkcs8', w, aes, { name: 'AES-GCM', iv }, a, true, ['sign']); console.log(u.typ"
      "e, x(await s.exportKey('pkcs8', u)) === '308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b020101042"
      "09500295681404a924e881d96bc392f59e95bb70a100648ae2adfd6f6d15c7002a14403420004898d676be3531eef4db7e0188513e7e7afe"
      "7bec1b6f5e0666f0e5953237a2d078b3794fa8da6795a5e1652d09bf6544b93f3cf3b9ac46cd2c1f8b03712d0ce9a'); const wj "
      "= await s.wrapKey('jwk', pk, aes, { name: 'AES-GCM', iv }); const uj = await s.unwrapKey('jwk', wj, aes, "
      "{ name: 'AES-GCM', iv }, a, false, ['sign']); console.log(uj.type, uj.extractable, uj.usages.join()); const "
      "kw = await s.importKey('raw', h('000102030405060708090a0b0c0d0e0f'), 'AES-KW', false, ['wrapKey']); try "
      "{ await s.wrapKey('pkcs8', pk, kw, 'AES-KW') } catch (e) { console.log(e.name) } })().catch(e => console.log('E "
      "' + e.name + ': ' + e.message))",
      "154|private true|private false sign|OperationError" },
    { 0, 0 }
};

static const acase_t k_pk_err[] = {
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const t = async (f) => { try { await f(); console.log('ok') } catch (e) { console.l"
      "og(e.name + ': ' + e.message) } }; await t(() => s.generateKey({ name: 'ECDSA' }, true, ['sign'])); await "
      "t(() => s.generateKey({ name: 'ECDSA', namedCurve: 'P-999' }, true, ['sign'])); await t(() => s.generateKey({ "
      "name: 'ECDSA', namedCurve: 'P-256' }, true, ['encrypt'])); await t(() => s.generateKey({ name: 'ECDSA', "
      "namedCurve: 'P-256' }, true, ['verify'])); await t(() => s.generateKey({ name: 'ECDH', namedCurve: 'P-256' "
      "}, true, [])); await t(() => s.generateKey('X25519', true, ['sign'])) })().catch(e => console.log('E ' + "
      "e.name + ': ' + e.message))",
      "TypeError: Failed to normalize algorithm: passed algorithm cannot be converted to 'EcKeyGenParams' because "
      "'namedCurve' is required in 'EcKeyGenParams'.|NotSupportedError: Unrecognized namedCurve|SyntaxError: Unsupporte"
      "d key usage for ECDSA key|SyntaxError: Usages cannot be empty when creating a key.|SyntaxError: Usages cannot "
      "be empty when creating a key.|SyntaxError: Unsupported key usage for X25519 key" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const t = async (f) => { try { await f(); console.log('ok') } catch (e) { console.l"
      "og(e.name + ': ' + e.message) } }; const r = (o) => Object.assign({ name: 'RSA-PSS', modulusLength: 1024, "
      "publicExponent: new Uint8Array([1, 0, 1]), hash: 'SHA-256' }, o); await t(() => s.generateKey(r({ hash: "
      "undefined }), true, ['sign'])); await t(() => s.generateKey(r({ modulusLength: undefined }), true, ['sign'])); "
      "await t(() => s.generateKey(r({ modulusLength: 256 }), true, ['sign'])); await t(() => s.generateKey(r({ "
      "publicExponent: new Uint8Array([2]) }), true, ['sign'])); await t(() => s.generateKey(r({ publicExponent: "
      "undefined }), true, ['sign'])) })().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "TypeError: Failed to normalize algorithm: passed algorithm cannot be converted to 'RsaHashedKeyGenParams' "
      "because 'hash' is required in 'RsaHashedKeyGenParams'.|TypeError: Failed to normalize algorithm: passed "
      "algorithm cannot be converted to 'RsaHashedKeyGenParams' because 'modulusLength' is required in 'RsaHashedKeyGen"
      "Params'.|OperationError: algorithm.modulusLength must be at least 512|OperationError: algorithm.publicExponent "
      "must be at least 3|TypeError: Failed to normalize algorithm: passed algorithm cannot be converted to 'RsaHashedK"
      "eyGenParams' because 'publicExponent' is required in 'RsaHashedKeyGenParams'." },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const t = async (f) => { try { await f(); console.log('ok') } catch (e) { console.l"
      "og(e.name + ': ' + e.message) } }; const kp = await s.generateKey({ name: 'ECDSA', namedCurve: 'P-256' }, "
      "false, ['sign', 'verify']); await t(() => s.exportKey('pkcs8', kp.privateKey)); await t(() => s.exportKey('pkcs8"
      "', kp.publicKey)); await t(() => s.exportKey('spki', kp.privateKey)); await t(() => s.exportKey('raw', kp.privat"
      "eKey)); await t(() => s.sign({ name: 'ECDSA', hash: 'SHA-256' }, kp.publicKey, m)); await t(() => s.sign({ "
      "name: 'ECDSA' }, kp.privateKey, m)); await t(() => s.sign({ name: 'Ed25519' }, kp.privateKey, m)) })().catch(e "
      "=> console.log('E ' + e.name + ': ' + e.message))",
      "InvalidAccessError: key is not extractable|InvalidAccessError: Key must be a private key|InvalidAccessError: "
      "key is not extractable|InvalidAccessError: key is not extractable|InvalidAccessError: Unable to use this "
      "key to sign|TypeError: Failed to normalize algorithm: passed algorithm cannot be converted to 'EcdsaParams' "
      "because 'hash' is required in 'EcdsaParams'.|InvalidAccessError: Key algorithm mismatch" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const t = async (f) => { try { await f(); console.log('ok') } catch (e) { console.l"
      "og(e.name + ': ' + e.message) } }; const a = { name: 'ECDSA', namedCurve: 'P-256' }; await t(() => s.importKey('"
      "raw', new Uint8Array(32), a, true, ['sign'])); await t(() => s.importKey('raw', new Uint8Array(65), a, true, "
      "['verify'])); await t(() => s.importKey('spki', new Uint8Array(10), a, true, ['verify'])); await t(() => "
      "s.importKey('pkcs8', h('308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b02010104209500295681404a92"
      "4e881d96bc392f59e95bb70a100648ae2adfd6f6d15c7002a14403420004898d676be3531eef4db7e0188513e7e7afe7bec1b6f5e0666f0e"
      "5953237a2d078b3794fa8da6795a5e1652d09bf6544b93f3cf3b9ac46cd2c1f8b03712d0ce9a'), a, true, [])); await t(() "
      "=> s.importKey('pkcs8', h('308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b02010104209500295681404"
      "a924e881d96bc392f59e95bb70a100648ae2adfd6f6d15c7002a14403420004898d676be3531eef4db7e0188513e7e7afe7bec1b6f5e0666"
      "f0e5953237a2d078b3794fa8da6795a5e1652d09bf6544b93f3cf3b9ac46cd2c1f8b03712d0ce9a'), { name: 'ECDSA', namedCurve: "
      "'P-384' }, true, ['sign'])); await t(() => s.importKey('spki', h('30819f300d06092a864886f70d010101050003818d0030"
      "818902818100bb7f17cb60290c52fe40814fd879857cadb00f73ed4db0f5ff10b0467bdd2f57c05a81783a3d30fb184f2598b40ca5f18d13"
      "028367174a9e914f8dd0cad1e6552ec52f93b83212269cad5b6a4efaba2ed88bb24ea6d7821286ea81ff164afe292543c675ef9e8e86129d"
      "cdf844e348f09cf068ccae8a300f237b02243e8effa50203010001'), a, true, ['verify'])); await t(() => s.importKey('raw'"
      ", new Uint8Array(32), { name: 'RSA-OAEP', hash: 'SHA-256' }, true, ['encrypt'])); await t(() => s.importKey('raw"
      "', new Uint8Array(31), 'Ed25519', true, ['verify'])) })().catch(e => console.log('E ' + e.name + ': ' + "
      "e.message))",
      "SyntaxError: Unsupported key usage for ECDSA key|DataError: Invalid keyData|DataError: Invalid keyData|SyntaxErr"
      "or: Usages cannot be empty when importing a private key.|DataError: Named curve mismatch|DataError: Invalid "
      "key type|NotSupportedError: Unable to import RSA-OAEP using raw format|DataError: Invalid keyData" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const t = async (f) => { try { await f(); console.log('ok') } catch (e) { console.l"
      "og(e.name + ': ' + e.message) } }; const a = { name: 'ECDSA', namedCurve: 'P-256' }; const kp = await s.generate"
      "Key(a, true, ['sign', 'verify']); const j = await s.exportKey('jwk', kp.publicKey); await t(() => s.importKey('j"
      "wk', j, { name: 'ECDSA', namedCurve: 'P-384' }, true, ['verify'])); await t(() => s.importKey('jwk', Object.assi"
      "gn({}, j, { kty: 'OKP' }), a, true, ['verify'])); const d = await s.exportKey('jwk', kp.privateKey); await "
      "t(() => s.importKey('jwk', d, a, true, [])); await t(() => s.importKey('jwk', { kty: 'EC', crv: 'P-256', "
      "x: j.x, y: j.y }, a, true, ['sign'])); await t(() => s.importKey('jwk', Object.assign({}, j, { key_ops: "
      "['sign'] }), a, true, ['verify'])); await t(() => s.importKey('jwk', Object.assign({}, j, { ext: false }), "
      "a, true, ['verify'])) })().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "DataError: JWK \"crv\" does not match the requested algorithm|DataError: Invalid JWK \"kty\" Parameter|SyntaxErr"
      "or: Usages cannot be empty when importing a private key.|SyntaxError: Unsupported key usage for ECDSA key|DataEr"
      "ror: Key operations and usage mismatch|DataError: JWK \"ext\" Parameter and extractable mismatch" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const t = async (f) => { try { await f(); console.log('ok') } catch (e) { console.l"
      "og(e.name + ': ' + e.message) } }; const a = { name: 'ECDH', namedCurve: 'P-256' }; const k1 = await s.generateK"
      "ey(a, true, ['deriveBits']); const k2 = await s.generateKey({ name: 'ECDH', namedCurve: 'P-384' }, true, "
      "['deriveBits']); const x1 = await s.generateKey('X25519', true, ['deriveBits']); await t(() => s.deriveBits({ "
      "name: 'ECDH', public: k1.publicKey }, k1.privateKey, 264)); await t(() => s.deriveBits({ name: 'ECDH' }, "
      "k1.privateKey, 128)); await t(() => s.deriveBits({ name: 'ECDH', public: k2.publicKey }, k1.privateKey, "
      "128)); await t(() => s.deriveBits({ name: 'ECDH', public: k1.privateKey }, k1.privateKey, 128)); await t(() "
      "=> s.deriveBits({ name: 'ECDH', public: 5 }, k1.privateKey, 128)); await t(() => s.deriveBits({ name: 'X25519', "
      "public: k1.publicKey }, x1.privateKey, 128)); await t(() => s.deriveBits({ name: 'ECDH', public: k1.publicKey "
      "}, k1.publicKey, 128)) })().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "OperationError: derived bit length is too small|TypeError: Failed to normalize algorithm: passed algorithm "
      "cannot be converted to 'EcdhKeyDeriveParams' because 'public' is required in 'EcdhKeyDeriveParams'.|InvalidAcces"
      "sError: Named curve mismatch|InvalidAccessError: algorithm.public must be a public key|TypeError: Failed "
      "to normalize algorithm: public in passed algorithm is not of type CryptoKey.|InvalidAccessError: key algorithm "
      "mismatch|InvalidAccessError: baseKey does not have deriveBits usage" },
    { "const h = s => new Uint8Array(s.match(/../g).map(x => parseInt(x, 16))); const x = b => Array.from(new Uint8Arra"
      "y(b), v => v.toString(16).padStart(2, '0')).join(''); const s = crypto.subtle; const m = new TextEncoder().encod"
      "e('lot 152'); (async () => { const t = async (f) => { try { await f(); console.log('ok') } catch (e) { console.l"
      "og(e.name + ': ' + e.message) } }; const a = { name: 'RSA-PSS', hash: 'SHA-256' }; const k = await s.importKey('"
      "pkcs8', h('30820275020100300d06092a864886f70d01010105000482025f3082025b02010002818100bb7f17cb60290c52fe40814fd87"
      "9857cadb00f73ed4db0f5ff10b0467bdd2f57c05a81783a3d30fb184f2598b40ca5f18d13028367174a9e914f8dd0cad1e6552ec52f93b83"
      "212269cad5b6a4efaba2ed88bb24ea6d7821286ea81ff164afe292543c675ef9e8e86129dcdf844e348f09cf068ccae8a300f237b02243e8"
      "effa502030100010281806cbfde913b891378dfb792493989e27eda4f0fe771706a7f841dade073df6aa23f133f9cf84a9daa4603420f3bf"
      "f4a10bc7e962a9914cd5703795d0c09578d7c42fbc4a6d518424bb692b26c35dc500853fada0e45a0b5acc0287abc969e6982141648bc67f"
      "47e20c4992c3f689ad20646d4554a239eba9e7af9c9dafd93e751024100f5c93e5208661645b881d42b695428069a23f396af39fb07842ae"
      "5afbde2b69a6cecc25db9691c354305d3a6004c252af4780545ddbacba3a29bce91e83cbe07024100c349be8a4671ee6fa951bf72905bd46"
      "c2814160bfddf3c708107925cc073b363f515a822560b6186365a33891c1615bac4df89709ca690976e11162d13eca9f302400ed52538a81"
      "f190afe167faa5b01e42479dadf916163bb5d79c168f9111984718f4f3e6f8f87e356e7838b814215564ce051f9e77c79105f00aa2c6e2bb"
      "8b6b3024006afcbba68571656f4713c20ec1878d98b35c4db7c41dc8bed9f18bfdc4719e95e46f38ed96b62577a1cf48ec94b684b10daa69"
      "618870b8463dc69e9f938ad49024023b4a85d4c428872befa136e771008a92e9e123d17f7a802c22fdc8936a5193c6b6daf88af427fd6c43"
      "a7b873b4158f5dcfbcd490ab0b2ee1d8ec8ce34483f19'), a, true, ['sign']); await t(() => s.sign({ name: 'RSA-PSS' "
      "}, k, m)); await t(() => s.sign({ name: 'RSA-PSS', saltLength: 100 }, k, m)); await t(() => s.exportKey('raw', "
      "k)); const j = await s.exportKey('jwk', k); await t(() => s.importKey('jwk', j, { name: 'RSA-PSS', hash: "
      "'SHA-1' }, true, ['sign'])); await t(() => s.importKey('jwk', Object.assign({}, j, { alg: undefined, use: "
      "'enc' }), a, true, ['sign'])); await t(() => s.importKey('pkcs8', h('30820275020100300d06092a864886f70d010101050"
      "00482025f3082025b02010002818100bb7f17cb60290c52fe40814fd879857cadb00f73ed4db0f5ff10b0467bdd2f57c05a81783a3d30fb1"
      "84f2598b40ca5f18d13028367174a9e914f8dd0cad1e6552ec52f93b83212269cad5b6a4efaba2ed88bb24ea6d7821286ea81ff164afe292"
      "543c675ef9e8e86129dcdf844e348f09cf068ccae8a300f237b02243e8effa502030100010281806cbfde913b891378dfb792493989e27ed"
      "a4f0fe771706a7f841dade073df6aa23f133f9cf84a9daa4603420f3bff4a10bc7e962a9914cd5703795d0c09578d7c42fbc4a6d518424bb"
      "692b26c35dc500853fada0e45a0b5acc0287abc969e6982141648bc67f47e20c4992c3f689ad20646d4554a239eba9e7af9c9dafd93e7510"
      "24100f5c93e5208661645b881d42b695428069a23f396af39fb07842ae5afbde2b69a6cecc25db9691c354305d3a6004c252af4780545ddb"
      "acba3a29bce91e83cbe07024100c349be8a4671ee6fa951bf72905bd46c2814160bfddf3c708107925cc073b363f515a822560b6186365a3"
      "3891c1615bac4df89709ca690976e11162d13eca9f302400ed52538a81f190afe167faa5b01e42479dadf916163bb5d79c168f9111984718"
      "f4f3e6f8f87e356e7838b814215564ce051f9e77c79105f00aa2c6e2bb8b6b3024006afcbba68571656f4713c20ec1878d98b35c4db7c41d"
      "c8bed9f18bfdc4719e95e46f38ed96b62577a1cf48ec94b684b10daa69618870b8463dc69e9f938ad49024023b4a85d4c428872befa136e7"
      "71008a92e9e123d17f7a802c22fdc8936a5193c6b6daf88af427fd6c43a7b873b4158f5dcfbcd490ab0b2ee1d8ec8ce34483f19'), "
      "a, true, ['encrypt'])) })().catch(e => console.log('E ' + e.name + ': ' + e.message))",
      "TypeError: Failed to normalize algorithm: passed algorithm cannot be converted to 'RsaPssParams' because "
      "'saltLength' is required in 'RsaPssParams'.|OperationError: The operation failed for an operation-specific "
      "reason|NotSupportedError: Unable to export RSA-PSS private key using raw format|DataError: JWK \"alg\" does "
      "not match the requested algorithm|DataError: Invalid JWK \"use\" Parameter|SyntaxError: Unsupported key "
      "usage for RSA-PSS key" },
    { 0, 0 }
};

static void test_ec_against_node(void) { run_cases(k_pk_ec); }
static void test_okp_against_node(void) { run_cases(k_pk_okp); }
static void test_rsa_against_node(void) { run_cases(k_pk_rsa); }
static void test_wrap_against_node(void) { run_cases(k_pk_wrap); }
static void test_errors_against_node(void) { run_cases(k_pk_err); }

/* ---- the arithmetic ---- */

static int hexv(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static uint32_t unhex(const char *s, uint32_t n, uint8_t *o) {
    uint32_t i;
    for (i = 0; i + 1 < n + 1 && 2 * i + 1 < n; i++) o[i] = (uint8_t)(hexv(s[2 * i]) * 16 + hexv(s[2 * i + 1]));
    return n / 2;
}

static uint32_t unhexz(const char *s, uint8_t *o) { return unhex(s, (uint32_t)strlen(s), o); }

/* fields of a vector line */
static int split(const char *line, const char **f, uint32_t *len, int max) {
    int n = 0;
    while (*line && n < max) {
        const char *e = line;
        while (*e && *e != ' ') e++;
        f[n] = line;
        len[n] = (uint32_t)(e - line);
        n++;
        line = *e ? e + 1 : e;
    }
    return n;
}

static void test_rng(void *ctx, uint8_t *out, uint32_t n) {
    uint32_t *st = (uint32_t *)ctx, i;
    for (i = 0; i < n; i++) {
        *st = *st * 1103515245u + 12345u;
        out[i] = (uint8_t)(*st >> 16);
    }
}

static uint8_t g_a[700], g_b[700], g_c[700], g_d[700], g_e[700], g_f[700], g_g[700], g_t[700];
static pk_rsa g_rsa;

static void test_ed25519_rfc8032(void) {
    static const char *const v[3][4] = {
        { "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
          "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
          "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b" },
        { "4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
          "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
          "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00" },
        { "c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7",
          "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", "af82",
          "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a" },
    };
    int i;
    for (i = 0; i < 3; i++) {
        uint8_t seed[32], pub[32], want[64], sig[64], msg[8], p2[32];
        uint32_t ml = unhexz(v[i][2], msg);
        unhexz(v[i][0], seed);
        unhexz(v[i][1], pub);
        unhexz(v[i][3], want);
        ed25519_public(p2, seed);
        TEST_ASSERT_EQUAL_MEMORY(pub, p2, 32);
        ed25519_sign(sig, msg, ml, seed, pub);
        TEST_ASSERT_EQUAL_MEMORY(want, sig, 64);
        TEST_ASSERT_TRUE(ed25519_verify(sig, msg, ml, pub));
        TEST_ASSERT_TRUE(ed25519_point_valid(pub));
        msg[0] ^= 1;
        TEST_ASSERT_FALSE(ed25519_verify(sig, msg, ml ? ml : 1, pub));
        msg[0] ^= 1;
        sig[40] ^= 4;
        TEST_ASSERT_FALSE(ed25519_verify(sig, msg, ml, pub));
    }
}

/* s >= L is refused (RFC 8032 5.1.7: the malleable form) */
static void test_ed25519_rejects_s_above_order(void) {
    static const uint8_t L[32] = { 0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
                                   0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10 };
    uint8_t seed[32], pub[32], sig[64], msg[3] = { 1, 2, 3 };
    int i, carry = 0;
    memset(seed, 7, 32);
    ed25519_public(pub, seed);
    ed25519_sign(sig, msg, 3, seed, pub);
    TEST_ASSERT_TRUE(ed25519_verify(sig, msg, 3, pub));
    for (i = 0; i < 32; i++) {          /* s + L */
        int t = sig[32 + i] + L[i] + carry;
        sig[32 + i] = (uint8_t)t;
        carry = t >> 8;
    }
    TEST_ASSERT_FALSE(ed25519_verify(sig, msg, 3, pub));
}

static void test_x25519_rfc7748(void) {
    uint8_t k[32], u[32], out[32], want[32], t[32];
    int i;
    unhexz("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4", k);
    unhexz("e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c", u);
    unhexz("c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552", want);
    x25519(out, k, u);
    TEST_ASSERT_EQUAL_MEMORY(want, out, 32);
    unhexz("4b66e9d4d1b4673c5ad22691957d6af5c11b6421e0ea01d42ca4169e7918ba0d", k);
    unhexz("e5210f12786811d3f4b7959d0538ae2c31dbe7106fc03c3efc4cd549c715a493", u);
    unhexz("95cbde9476e8907d7aade45cb4b873f88b595a68799fa152e6f8f7647aac7957", want);
    x25519(out, k, u);
    TEST_ASSERT_EQUAL_MEMORY(want, out, 32);
    /* 6.1: Alice and Bob */
    unhexz("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a", k);
    x25519_base(out, k);
    unhexz("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a", want);
    TEST_ASSERT_EQUAL_MEMORY(want, out, 32);
    unhexz("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f", u);
    x25519(out, k, u);
    unhexz("4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742", want);
    TEST_ASSERT_EQUAL_MEMORY(want, out, 32);
    /* 5.2: the iterated ladder, k = u = 9 */
    memset(k, 0, 32);
    k[0] = 9;
    memcpy(u, k, 32);
    for (i = 0; i < 1000; i++) {
        x25519(t, k, u);
        memcpy(u, k, 32);
        memcpy(k, t, 32);
        if (i == 0) {
            unhexz("422c8e7a6227d7bca1350b3e2bb7279f7897b87bb6854b783c60e80311ae3079", want);
            TEST_ASSERT_EQUAL_MEMORY(want, k, 32);
        }
    }
    unhexz("684cf59ba83309552800ef566f2f4d3c1c3887c49360e3875f2eb94d99532c51", want);
    TEST_ASSERT_EQUAL_MEMORY(want, k, 32);
}

static int curve_of(const char *f, uint32_t n) {
    if (n == 5 && !memcmp(f, "P-256", 5)) return PK_P256;
    if (n == 5 && !memcmp(f, "P-384", 5)) return PK_P384;
    return PK_P521;
}

static void test_node_vectors(void) {
    int i, ec = 0, ed = 0, xx = 0, rs = 0;
    uint32_t seed = 152;
    for (i = 0; k_pk_vec[i]; i++) {
        const char *f[12];
        uint32_t l[12];
        int n = split(k_pk_vec[i], f, l, 12);
        if (!memcmp(f[0], "EC", 2) && l[0] == 2) {
            int cv = curve_of(f[1], l[1]), sz = ec_size(cv);
            uint32_t gl, sl, cl;
            TEST_ASSERT_EQUAL(9, n);
            unhex(f[2], l[2], g_a);
            unhex(f[3], l[3], g_b);
            gl = unhex(f[4], l[4], g_c);
            sl = unhex(f[5], l[5], g_d);
            unhex(f[6], l[6], g_e);
            unhex(f[7], l[7], g_f);
            cl = unhex(f[8], l[8], g_g);
            TEST_ASSERT_TRUE(ec_public(cv, g_a, g_t));
            TEST_ASSERT_EQUAL_MEMORY(g_b, g_t, 2 * sz);
            TEST_ASSERT_TRUE(ec_point_valid(cv, g_b));
            TEST_ASSERT_TRUE(ecdsa_verify(cv, g_b, g_c, gl, g_d, sl));
            g_d[sl - 1] ^= 1;
            TEST_ASSERT_FALSE(ecdsa_verify(cv, g_b, g_c, gl, g_d, sl));
            TEST_ASSERT_TRUE(ecdh_shared(cv, g_a, g_e, g_t));
            TEST_ASSERT_EQUAL_MEMORY(g_f, g_t, sz);
            TEST_ASSERT_TRUE(ec_decode_point(cv, g_g, cl, g_t));
            TEST_ASSERT_EQUAL_MEMORY(g_b, g_t, 2 * sz);
            TEST_ASSERT_TRUE(ecdsa_sign(cv, g_a, g_c, gl, g_t, test_rng, &seed));
            TEST_ASSERT_TRUE(ecdsa_verify(cv, g_b, g_c, gl, g_t, (uint32_t)(2 * sz)));
            g_b[5] ^= 1;
            TEST_ASSERT_FALSE(ec_point_valid(cv, g_b));
            ec++;
        } else if (!memcmp(f[0], "ED", 2)) {
            uint32_t ml;
            TEST_ASSERT_EQUAL(5, n);
            unhex(f[1], l[1], g_a);
            unhex(f[2], l[2], g_b);
            ml = unhex(f[3], l[3], g_c);
            unhex(f[4], l[4], g_d);
            ed25519_public(g_t, g_a);
            TEST_ASSERT_EQUAL_MEMORY(g_b, g_t, 32);
            ed25519_sign(g_t, g_c, ml, g_a, g_b);
            TEST_ASSERT_EQUAL_MEMORY(g_d, g_t, 64);
            TEST_ASSERT_TRUE(ed25519_verify(g_d, g_c, ml, g_b));
            ed++;
        } else if (f[0][0] == 'X') {
            TEST_ASSERT_EQUAL(5, n);
            unhex(f[1], l[1], g_a);
            unhex(f[2], l[2], g_b);
            unhex(f[3], l[3], g_c);
            unhex(f[4], l[4], g_d);
            x25519_base(g_t, g_a);
            TEST_ASSERT_EQUAL_MEMORY(g_b, g_t, 32);
            x25519(g_t, g_a, g_c);
            TEST_ASSERT_EQUAL_MEMORY(g_d, g_t, 32);
            xx++;
        } else if (!memcmp(f[0], "RSA", 3)) {
            int hid = f[1][0] - '0', ml;
            uint32_t s1, s2 = 0, cl, nl;
            TEST_ASSERT_EQUAL(11, n);
            memset(&g_rsa, 0, sizeof(g_rsa));
            nl = unhex(f[2], l[2], g_a); TEST_ASSERT_TRUE(bn_from_be(&g_rsa.n, g_a, nl));
            nl = unhex(f[3], l[3], g_a); bn_from_be(&g_rsa.e, g_a, nl);
            nl = unhex(f[4], l[4], g_a); bn_from_be(&g_rsa.d, g_a, nl);
            nl = unhex(f[5], l[5], g_a); bn_from_be(&g_rsa.p, g_a, nl);
            nl = unhex(f[6], l[6], g_a); bn_from_be(&g_rsa.q, g_a, nl);
            TEST_ASSERT_TRUE(rsa_complete(&g_rsa));
            TEST_ASSERT_TRUE(rsa_check(&g_rsa));
            unhex(f[7], l[7], g_c);
            s1 = unhex(f[8], l[8], g_d);
            if (f[9][0] != '-') s2 = unhex(f[9], l[9], g_e);
            cl = unhex(f[10], l[10], g_f);
            TEST_ASSERT_TRUE(rsa_pkcs1_verify(&g_rsa, hid, g_c, g_d, s1));
            TEST_ASSERT_TRUE(rsa_pkcs1_sign(&g_rsa, hid, g_c, g_t));
            TEST_ASSERT_EQUAL_MEMORY(g_d, g_t, s1);
            g_d[7] ^= 0x80;
            TEST_ASSERT_FALSE(rsa_pkcs1_verify(&g_rsa, hid, g_c, g_d, s1));
            if (s2) {
                uint32_t salt = (uint32_t)js_hash_size(hid);
                TEST_ASSERT_TRUE(rsa_pss_verify(&g_rsa, hid, g_c, salt, g_e, s2));
                TEST_ASSERT_FALSE(rsa_pss_verify(&g_rsa, hid, g_c, salt - 1, g_e, s2));
                TEST_ASSERT_TRUE(rsa_pss_sign(&g_rsa, hid, g_c, salt, g_t, test_rng, &seed));
                TEST_ASSERT_TRUE(rsa_pss_verify(&g_rsa, hid, g_c, salt, g_t, s1));
            }
            ml = rsa_oaep_decrypt(&g_rsa, hid, (const uint8_t *)"lbl", 3, g_f, cl, g_t);
            TEST_ASSERT_EQUAL(13, ml);
            TEST_ASSERT_EQUAL_MEMORY("hello lot 152", g_t, 13);
            TEST_ASSERT_EQUAL(-1, rsa_oaep_decrypt(&g_rsa, hid, (const uint8_t *)"lbm", 3, g_f, cl, g_t));
            g_f[cl / 2] ^= 1;
            TEST_ASSERT_EQUAL(-1, rsa_oaep_decrypt(&g_rsa, hid, (const uint8_t *)"lbl", 3, g_f, cl, g_t));
            rs++;
        }
    }
    TEST_ASSERT_EQUAL(9, ec);
    TEST_ASSERT_EQUAL(3, ed);
    TEST_ASSERT_EQUAL(3, xx);
    TEST_ASSERT_EQUAL(6, rs);
}

static pk_rsa g_r1, g_r2;

static void test_der_node_forms(void) {
    int i;
    for (i = 0; k_pk_der[i]; i++) {
        const char *f[3];
        uint32_t l[3], al, bl, w;
        pk_key k1, k2;
        TEST_ASSERT_EQUAL(3, split(k_pk_der[i], f, l, 3));
        al = unhex(f[1], l[1], g_a);
        bl = l[2] / 2;
        TEST_ASSERT_TRUE(bl <= sizeof(g_t) * 4);
        memset(&k1, 0, sizeof(k1));
        memset(&k2, 0, sizeof(k2));
        k1.rsa = &g_r1;
        k2.rsa = &g_r2;
        TEST_ASSERT_TRUE(der_parse_spki(g_a, al, &k1));
        w = der_write_spki(&k1, g_b, sizeof(g_b));
        TEST_ASSERT_EQUAL(al, w);
        TEST_ASSERT_EQUAL_MEMORY(g_a, g_b, al);
        TEST_ASSERT_FALSE(der_parse_spki(g_a, al - 1, &k1));
        g_a[al] = 0;
        TEST_ASSERT_FALSE(der_parse_spki(g_a, al + 1, &k1));            /* a trailing byte */
        if (bl <= sizeof(g_c)) {
            unhex(f[2], l[2], g_c);
            TEST_ASSERT_TRUE(der_parse_pkcs8(g_c, bl, &k2));
            w = der_write_pkcs8(&k2, g_d, sizeof(g_d));
            TEST_ASSERT_EQUAL(bl, w);
            TEST_ASSERT_EQUAL_MEMORY(g_c, g_d, bl);
            if (k1.type == PKT_RSA) TEST_ASSERT_EQUAL(0, bn_cmp(&g_r1.n, &g_r2.n));
            else TEST_ASSERT_EQUAL_MEMORY(k1.pub, k2.pub, k1.publen);
            TEST_ASSERT_FALSE(der_parse_spki(g_c, bl, &k1));             /* a private key is no SPKI */
        }
    }
}

static void test_der_malformed(void) {
    /* an Ed25519 SPKI and its mutations */
    static const char *const spki = "302a300506032b6570032100d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a";
    uint8_t b[64], c[64];
    uint32_t n = unhexz(spki, b);
    pk_key k;
    memset(&k, 0, sizeof(k));
    TEST_ASSERT_TRUE(der_parse_spki(b, n, &k));
    TEST_ASSERT_EQUAL(PKT_ED25519, k.type);
    memcpy(c, b, n); c[1] = 0x2b;                       /* a length past the end */
    TEST_ASSERT_FALSE(der_parse_spki(c, n, &k));
    memcpy(c, b, n); c[8] = 0x71;                       /* an unknown OID */
    TEST_ASSERT_FALSE(der_parse_spki(c, n, &k));
    memcpy(c, b, n); c[11] = 0x01;                      /* unused bits in the BIT STRING */
    TEST_ASSERT_FALSE(der_parse_spki(c, n, &k));
    memcpy(c, b, n); c[10] = 0x20;                      /* a 31-byte key */
    TEST_ASSERT_FALSE(der_parse_spki(c, n, &k));
    /* a non-minimal long length: 30 81 2a */
    c[0] = 0x30; c[1] = 0x81; c[2] = 0x2a;
    memcpy(c + 3, b + 2, n - 2);
    TEST_ASSERT_FALSE(der_parse_spki(c, n + 1, &k));
    TEST_ASSERT_FALSE(der_parse_pkcs8(b, n, &k));
    TEST_ASSERT_FALSE(der_parse_spki(b, 0, &k));
}

static void test_bignum_bounds(void) {
    pk_bn a, b, r, e;
    uint8_t buf[600];
    uint32_t seed = 7;
    /* 2^127 - 1 is prime, 2^128 + 1 is not (59649589127497217 * 5704689200685129054721) */
    TEST_ASSERT_TRUE(bn_from_hex(&a, "7fffffffffffffffffffffffffffffff"));
    TEST_ASSERT_TRUE(bn_is_probable_prime(&a, 20, test_rng, &seed));
    TEST_ASSERT_TRUE(bn_from_hex(&a, "100000000000000000000000000000001"));
    TEST_ASSERT_FALSE(bn_is_probable_prime(&a, 20, test_rng, &seed));
    /* the Carmichael number 561 */
    bn_set(&a, 561);
    TEST_ASSERT_FALSE(bn_is_probable_prime(&a, 20, test_rng, &seed));
    /* 3^-1 mod 7 = 5, no inverse of 6 mod 9 */
    bn_set(&a, 3); bn_set(&b, 7);
    TEST_ASSERT_TRUE(bn_modinv(&r, &a, &b));
    TEST_ASSERT_EQUAL(5, r.d[0]);
    bn_set(&a, 6); bn_set(&b, 9);
    TEST_ASSERT_FALSE(bn_modinv(&r, &a, &b));
    /* Fermat: 2^(p-1) = 1 mod p for the P-256 prime */
    bn_from_hex(&b, "ffffffff00000001000000000000000000000000ffffffffffffffffffffffff");
    bn_sub_u32(&e, &b, 1);
    bn_set(&a, 2);
    bn_modexp(&r, &a, &e, &b);
    TEST_ASSERT_TRUE(bn_is_one(&r));
    /* 4096-bit numbers fit, 4097-bit products do not */
    memset(buf, 0xff, 512);
    TEST_ASSERT_TRUE(bn_from_be(&a, buf, 512));
    TEST_ASSERT_EQUAL(4096, bn_bits(&a));
    TEST_ASSERT_TRUE(bn_to_be(&a, buf, 512));
    TEST_ASSERT_FALSE(bn_to_be(&a, buf, 511));
    TEST_ASSERT_FALSE(bn_from_be(&b, buf, 600));
    /* a random 256-bit prime has its exact length */
    bn_set(&e, 65537);
    TEST_ASSERT_TRUE(bn_random_prime(&r, 256, &e, test_rng, &seed));
    TEST_ASSERT_EQUAL(256, bn_bits(&r));
    TEST_ASSERT_TRUE(bn_is_probable_prime(&r, 20, test_rng, &seed));
}

static void test_rsa_generate_and_bounds(void) {
    pk_bn e;
    uint32_t seed = 2026;
    uint8_t dig[32], sig[128], ct[128], pt[128];
    int i;
    for (i = 0; i < 32; i++) dig[i] = (uint8_t)i;
    bn_set(&e, 65537);
    memset(&g_rsa, 0, sizeof(g_rsa));
    TEST_ASSERT_TRUE(rsa_generate(&g_rsa, 1024, &e, test_rng, &seed));
    TEST_ASSERT_EQUAL(1024, bn_bits(&g_rsa.n));
    TEST_ASSERT_TRUE(rsa_pkcs1_sign(&g_rsa, 2, dig, sig));
    TEST_ASSERT_TRUE(rsa_pkcs1_verify(&g_rsa, 2, dig, sig, 128));
    TEST_ASSERT_EQUAL(128, rsa_oaep_encrypt(&g_rsa, 2, 0, 0, dig, 32, ct, test_rng, &seed));
    TEST_ASSERT_EQUAL(32, rsa_oaep_decrypt(&g_rsa, 2, 0, 0, ct, 128, pt));
    TEST_ASSERT_EQUAL_MEMORY(dig, pt, 32);
    /* the OAEP message bound: k - 2 hLen - 2 = 62 bytes with SHA-256 */
    TEST_ASSERT_EQUAL(0, rsa_oaep_encrypt(&g_rsa, 2, 0, 0, pt, 63, ct, test_rng, &seed));
    TEST_ASSERT_EQUAL(128, rsa_oaep_encrypt(&g_rsa, 2, 0, 0, pt, 62, ct, test_rng, &seed));
    /* a signature not below n is refused */
    memset(sig, 0xff, 128);
    TEST_ASSERT_FALSE(rsa_pkcs1_verify(&g_rsa, 2, dig, sig, 128));
    /* the DER store round trip */
    {
        uint32_t n = der_write_rsa(&g_rsa, g_a, sizeof(g_a));
        TEST_ASSERT_TRUE(n > 600);
        memset(&g_r1, 0, sizeof(g_r1));
        TEST_ASSERT_TRUE(der_parse_rsa(g_a, n, &g_r1));
        TEST_ASSERT_TRUE(g_r1.priv);
        TEST_ASSERT_EQUAL(0, bn_cmp(&g_r1.qi, &g_rsa.qi));
    }
    /* sizes outside the guest bounds */
    TEST_ASSERT_FALSE(rsa_generate(&g_rsa, 256, &e, test_rng, &seed));
    TEST_ASSERT_FALSE(rsa_generate(&g_rsa, 8192, &e, test_rng, &seed));
    bn_set(&e, 4);
    TEST_ASSERT_FALSE(rsa_generate(&g_rsa, 1024, &e, test_rng, &seed));
}

static void test_ecdsa_edges(void) {
    uint8_t d[66], xy[132], sig[132], dig[32];
    uint32_t seed = 3;
    int cv;
    memset(dig, 0x5a, 32);
    for (cv = PK_P256; cv <= PK_P521; cv++) {
        int sz = ec_size(cv);
        TEST_ASSERT_TRUE(ec_generate(cv, d, xy, test_rng, &seed));
        TEST_ASSERT_TRUE(ecdsa_sign(cv, d, dig, 32, sig, test_rng, &seed));
        TEST_ASSERT_TRUE(ecdsa_verify(cv, xy, dig, 32, sig, (uint32_t)(2 * sz)));
        memset(sig, 0, (size_t)sz);                                 /* r = 0 */
        TEST_ASSERT_FALSE(ecdsa_verify(cv, xy, dig, 32, sig, (uint32_t)(2 * sz)));
        memset(sig, 0xff, (size_t)(2 * sz));                        /* r, s >= n */
        TEST_ASSERT_FALSE(ecdsa_verify(cv, xy, dig, 32, sig, (uint32_t)(2 * sz)));
        memset(d, 0, (size_t)sz);                                   /* d = 0 */
        TEST_ASSERT_FALSE(ec_public(cv, d, xy));
        memset(d, 0xff, (size_t)sz);                                /* d >= n */
        TEST_ASSERT_FALSE(ec_public(cv, d, xy));
    }
    /* a compressed point of x = 1 is not on P-256 (1 - 3 + b is not a square) */
    memset(d, 0, 33);
    d[0] = 2;
    d[32] = 1;
    TEST_ASSERT_FALSE(ec_decode_point(PK_P256, d, 33, xy));
    TEST_ASSERT_FALSE(ec_decode_point(PK_P256, d, 32, xy));
}

int main(void) {
    unity_init();
    RUN_TEST(test_ec_against_node);
    RUN_TEST(test_okp_against_node);
    RUN_TEST(test_rsa_against_node);
    RUN_TEST(test_wrap_against_node);
    RUN_TEST(test_errors_against_node);
    RUN_TEST(test_ed25519_rfc8032);
    RUN_TEST(test_ed25519_rejects_s_above_order);
    RUN_TEST(test_x25519_rfc7748);
    RUN_TEST(test_node_vectors);
    RUN_TEST(test_der_node_forms);
    RUN_TEST(test_der_malformed);
    RUN_TEST(test_bignum_bounds);
    RUN_TEST(test_rsa_generate_and_bounds);
    RUN_TEST(test_ecdsa_edges);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
