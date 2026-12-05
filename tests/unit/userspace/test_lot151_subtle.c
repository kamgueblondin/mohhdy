/* Lot 151 (US-031): SubtleCrypto beyond digest (wf_jssubtle.c), on the
 * host. The tables compare the console lines joined with '|' with what
 * node v24 (its Web Crypto) prints for the same source: HMAC with the
 * four hashes (the RFC 4231 style "quick brown fox" vectors, long keys
 * hashed first, verify on a cut signature or message), AES-CBC on the
 * FIPS 197 / SP 800-38A key with every padding length and the three key
 * sizes, AES-GCM with 12, 13, 16 and 60 byte IVs, additional data and
 * the shorter tags (a flipped bit or other additional data is an
 * OperationError), AES-CTR with counter lengths 128 down to 1 and the
 * wrap refusal, PBKDF2 on the RFC 6070 vectors and longer outputs,
 * HKDF on the RFC 5869 case 1 inputs, deriveKey to AES-GCM and HMAC,
 * AES-KW on the RFC 3394 4.1 and 4.6 vectors, JWK wrapping with
 * AES-GCM, and the error names of the specification checks.
 *
 * Kept difference: node (OpenSSL) refuses an AES-GCM IV shorter than 12
 * bytes; the Web Crypto specification and Chrome take any non-empty IV,
 * and so does the guest (pinned below on the SP 800-38D GHASH path). */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsi.h"

#define ARENA (3u * 1024u * 1024u)
static unsigned char g_mem[ARENA];
static js_vm_t g_vm;
static char g_out[8192];

static void fresh(void) { TEST_ASSERT_EQUAL(0, js_init(&g_vm, g_mem, ARENA)); }

static const char *run(const char *src) {
    int rc, n, i, k = 0;
    const char *log;
    js_log_clear(&g_vm);
    js_set_budget(&g_vm, 40000000u);
    rc = js_eval(&g_vm, src, (int)strlen(src), 0);
    if (rc == JS_OK) {
        js_set_budget(&g_vm, 40000000u);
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
        if (strcmp(got, c[i].want) != 0) printf("  case %d: %s\n    got  %s\n    want %s\n", i, c[i].src, got, c[i].want);
        TEST_ASSERT_EQUAL_STRING(c[i].want, got);
    }
}

/* run, then collect (the collector only runs between runs); a broken
 * heap walk shows in the output */
static const char *run_gc(const char *src) {
    const char *r = run(src);
    int ck;
    js_gc(&g_vm);
    ck = js_gc_check(&g_vm);
    if (ck != 0) snprintf(g_out + strlen(g_out), sizeof(g_out) - strlen(g_out), "!heap %d", ck);
    return r;
}

static const acase_t k_subtle_hmac[] = {
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');const e = "
      "new TextEncoder(); Promise.all(['SHA-1','SHA-256','SHA-384','SHA-512'].map(h => crypto.subtle.importKey('raw', "
      "e.encode('key'), {name:'HMAC',hash:h}, false, ['sign']).then(k => crypto.subtle.sign('HMAC', k, e.encode('The "
      "quick brown fox jumps over the lazy dog'))))).then(r => console.log(r.map(hex).join(' ')))",
      "de7c9b85b8b78aa6bc8a7a36f70a90701c9db4d9 f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8 "
      "d7f4727e2c0b39ae0f1e40cc96f60242d5b7801841cea6fc592c5d3e1ae50700582a96cf35e1e554995fe4e03381c237 b42af09057bac1e"
      "2d41708e48a902e09b5ff7f12ab428a4fe86653c73dd248fb82f948a549f7b791a5b41915ee4d1ec3935357e4e2317250d0372afa2ebeeb3"
      "a" },
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');const k = "
      "new Uint8Array(200); for (let i = 0; i < 200; i++) k[i] = i * 7; crypto.subtle.importKey('raw', k, {name:'hmac',"
      "hash:{name:'sha-512'}}, true, ['sign','verify']).then(async key => { const d = new Uint8Array(300).fill(1); "
      "const s = await crypto.subtle.sign({name:'HMAC'}, key, d); console.log(hex(s).slice(0, 32), await crypto.subtle."
      "verify('HMAC', key, s, d), await crypto.subtle.verify('HMAC', key, s.slice(1), d), await crypto.subtle.verify('H"
      "MAC', key, s, d.subarray(1))); console.log(key.algorithm.length, key.usages.join(), key.type, key.extractable) "
      "})",
      "3180cd2fcec5ae8ce656cb5f25b7ea32 true false false|1600 sign,verify secret true" },
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');crypto.subtle.gene"
      "rateKey({name:'HMAC',hash:'SHA-384'}, true, ['verify','sign','verify']).then(async k => { const raw = await "
      "crypto.subtle.exportKey('raw', k); const j = await crypto.subtle.exportKey('jwk', k); console.log(k.algorithm.na"
      "me, k.algorithm.length, k.algorithm.hash.name, k.usages, raw.byteLength, j.alg, j.kty, j.ext, j.key_ops, "
      "j.k.length, Object.keys(j).join()) })",
      "HMAC 1024 SHA-384 [ 'sign', 'verify' ] 128 HS384 oct true [ 'sign', 'verify' ] 171 key_ops,ext,alg,kty,k" },
    { "crypto.subtle.generateKey({name:'HMAC',hash:'SHA-1',length:7}, true, ['sign']).then(k => crypto.subtle.exportKey"
      "('raw', k).then(b => console.log(k.algorithm.length, b.byteLength, new Uint8Array(b)[0] & 1)))",
      "7 1 0" },
    { "const e = new TextEncoder(); crypto.subtle.importKey('jwk', {kty:'oct', k:'AQIDBAUGBwg', alg:'HS256'}, {name:'HM"
      "AC',hash:'SHA-256'}, true, ['sign']).then(async k => { const s = await crypto.subtle.sign('HMAC', k, e.encode('x"
      "')); console.log(k.algorithm.length, new Uint8Array(s)[0], (await crypto.subtle.exportKey('jwk', k)).k) "
      "})",
      "64 185 AQIDBAUGBwg" },
    { "crypto.subtle.importKey('raw', new Uint8Array(16), {name:'HMAC',hash:'SHA-256',length:121}, true, ['sign']).then"
      "(k => console.log(k.algorithm))",
      "{ name: 'HMAC', length: 121, hash: { name: 'SHA-256' } }" },
    { "(async () => { const k = await crypto.subtle.importKey('raw', new Uint8Array(4), {name:'HMAC',hash:'SHA-256'}, "
      "false, ['sign']); console.log(k.algorithm === k.algorithm, k.usages === k.usages, Object.prototype.toString.call"
      "(k), k instanceof CryptoKey, typeof CryptoKey) })()",
      "true true [object CryptoKey] true function" },
    { 0, 0 }
};

static const acase_t k_subtle_aes[] = {
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');const k = "
      "Uint8Array.from([0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c]); const "
      "iv = Uint8Array.from({length:16}, (_, i) => i); crypto.subtle.importKey('raw', k, 'AES-CBC', false, ['encrypt','"
      "decrypt']).then(async key => { const p = Uint8Array.from([0x6b,0xc1,0xbe,0xe2,0x2e,0x40,0x9f,0x96,0xe9,0x3d,0x7e"
      ",0x11,0x73,0x93,0x17,0x2a]); const c = await crypto.subtle.encrypt({name:'AES-CBC', iv}, key, p); console.log(he"
      "x(c)); const d = await crypto.subtle.decrypt({name:'AES-CBC', iv}, key, c); console.log(hex(d)) })",
      "7649abac8119b246cee98e9b12e9197d8964e0b149c10b7b682e6e39aaeb731c|6bc1bee22e409f96e93d7e117393172a" },
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');const iv = "
      "new Uint8Array(16).fill(9); Promise.all([16, 24, 32].map(async n => { const key = await crypto.subtle.importKey("
      "'raw', Uint8Array.from({length:n}, (_, i) => i * 3), 'AES-CBC', false, ['encrypt','decrypt']); const r = "
      "[]; for (const len of [0, 1, 15, 16, 17, 33, 100]) { const p = Uint8Array.from({length:len}, (_, i) => (i "
      "* 31) & 255); const c = await crypto.subtle.encrypt({name:'AES-CBC', iv}, key, p); const d = await crypto.subtle"
      ".decrypt({name:'AES-CBC', iv}, key, c); r.push(c.byteLength + ':' + hex(c).slice(-8) + ':' + (hex(d) === "
      "hex(p))); } return r.join(' '); })).then(r => console.log(r.join('|')))",
      "16:4df359ef:true 16:c9014774:true 16:e13c370c:true 32:baad5abf:true 32:8611e22c:true 48:43973088:true 112:74c486"
      "91:true|16:2bdb1c59:true 16:d6597c70:true 16:53fe6d91:true 32:979b9a7f:true 32:b4b05ffd:true 48:bf688f3a:true "
      "112:ae784a28:true|16:56163691:true 16:a171583e:true 16:a62209c8:true 32:183ae2b9:true 32:4220b0d3:true 48:ec2fdd"
      "72:true 112:d0db990c:true" },
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');Promise.all([16, "
      "24, 32].map(async n => { const key = await crypto.subtle.importKey('raw', Uint8Array.from({length:n}, (_, "
      "i) => 255 - i), 'AES-GCM', true, ['encrypt','decrypt']); const r = []; for (const [ivl, len, aad, tl] of "
      "[[12, 0, 0, 128], [12, 16, 0, 128], [12, 37, 5, 96], [13, 20, 0, 128], [16, 64, 20, 32], [60, 3, 17, 104]]) "
      "{ const iv = Uint8Array.from({length:ivl}, (_, i) => i + 1); const p = Uint8Array.from({length:len}, (_, "
      "i) => i ^ 0x5a); const params = {name:'AES-GCM', iv, tagLength: tl}; if (aad) params.additionalData = new "
      "Uint8Array(aad).fill(3); const c = await crypto.subtle.encrypt(params, key, p); const d = await crypto.subtle.de"
      "crypt(params, key, c); r.push(hex(c).slice(-16) + ':' + (hex(d) === hex(p))); } return r.join(' '); })).then(r "
      "=> console.log(r.join('|')))",
      "fc2b5e641cae1faf:true f08877eb5eaca874:true 46155fd506dd4a2b:true 68d77049ae145d59:true 1c1cca7161ff836a:true "
      "afcb6123273ba939:true|00dc6dc237a8e307:true d3b214ed9f9fa653:true 01d998145f5b147f:true 1754b9a2e66cfba9:true "
      "14b44df47425d860:true a39c70fc4e16fc4f:true|c502c334343fae63:true e8da1dc134e2cbe3:true 7a7954b5fa196520:true "
      "97b5eb2d07621f32:true b921eebe4af0f976:true 40f2f8d84bb90db8:true" },
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');crypto.subtle.impo"
      "rtKey('raw', new Uint8Array(16), 'AES-GCM', false, ['encrypt','decrypt']).then(async key => { const iv = "
      "new Uint8Array(12); const c = await crypto.subtle.encrypt({name:'AES-GCM', iv}, key, new Uint8Array(16)); "
      "console.log(hex(c)); const bad = new Uint8Array(c); bad[3] ^= 1; try { await crypto.subtle.decrypt({name:'AES-GC"
      "M', iv}, key, bad); } catch (e) { console.log(e.name); } try { await crypto.subtle.decrypt({name:'AES-GCM', "
      "iv, additionalData: new Uint8Array(1)}, key, c); } catch (e) { console.log(e.name); } })",
      "0388dace60b6a392f328c2b971b2fe78ab6e47d42cec13bdf53a67b21257bddf|OperationError|OperationError" },
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');crypto.subtle.impo"
      "rtKey('raw', Uint8Array.from({length:16}, (_, i) => i), 'AES-CTR', false, ['encrypt','decrypt']).then(async "
      "key => { const r = []; for (const [len, start] of [[128, 0], [64, 255], [8, 250], [4, 14], [1, 0]]) { const "
      "counter = new Uint8Array(16).fill(0xf0); counter[15] = start; const p = new Uint8Array(len === 1 ? 32 : "
      "70).fill(0x11); try { const c = await crypto.subtle.encrypt({name:'AES-CTR', counter, length: len}, key, "
      "p); const d = await crypto.subtle.decrypt({name:'AES-CTR', counter, length: len}, key, c); r.push(hex(c).slice(-"
      "12) + ':' + (hex(d) === hex(p))); } catch (e) { r.push(e.name); } } console.log(r.join(' ')) })",
      "e4cad02a46a0:true 40acc68ff6fd:true f88e1307dbdb:true e89a58a1ee2d:true 1f60ed5341c6:true" },
    { "crypto.subtle.importKey('raw', new Uint8Array(16), 'AES-CTR', false, ['encrypt']).then(async key => { for "
      "(const len of [1, 2, 3]) { try { await crypto.subtle.encrypt({name:'AES-CTR', counter:new Uint8Array(16), "
      "length: len}, key, new Uint8Array(16 * 4 + 1)); console.log('ok', len); } catch (e) { console.log(e.name, "
      "len); } } })",
      "OperationError 1|OperationError 2|ok 3" },
    { 0, 0 }
};

static const acase_t k_subtle_kdf[] = {
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');const e = "
      "new TextEncoder(); crypto.subtle.importKey('raw', e.encode('password'), 'PBKDF2', false, ['deriveBits']).then(as"
      "ync k => { for (const [h, it, len] of [['SHA-1', 1, 160], ['SHA-1', 2, 160], ['SHA-1', 4096, 160], ['SHA-256', "
      "1, 256], ['SHA-256', 4096, 640], ['SHA-512', 3, 1024], ['SHA-384', 2, 8]]) console.log(h, it, hex(await "
      "crypto.subtle.deriveBits({name:'PBKDF2', salt:e.encode('salt'), iterations:it, hash:h}, k, len))); })",
      "SHA-1 1 0c60c80f961f0e71f3a9b524af6012062fe037a6|SHA-1 2 ea6c014dc72d6f8ccd1ed92ace1d41f0d8de8957|SHA-1 "
      "4096 4b007901b765489abead49d926f721d065a429c1|SHA-256 1 120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987c"
      "b70be17b|SHA-256 4096 c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134af7ad98c1b458ce3fd74ca35beb"
      "a3cda7b8d1038d6a87071b918f837405f3fe7728ffe7f0976fc35dd82fc0e5e46ce9ce|SHA-512 3 b6b07cb2cebf4ad84468391a543824f"
      "ccffe0e0769dbe6bddf10a65673c4b648e612d44918f9ce9a19a1294cf5140628084ba994c3b21a4ef4741220b811c633cfc0641fccbcc41"
      "64f1bbfcb1f33f595ae9aa4a33ddcce570157775980362c0ee28aa340c842a3ae84710167aea2f9ba34833cbf66a8922e5f165d886868fd3"
      "f|SHA-384 2 54" },
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');const ikm "
      "= new Uint8Array(22).fill(0x0b), salt = Uint8Array.from({length:13}, (_, i) => i), info = Uint8Array.from({lengt"
      "h:10}, (_, i) => 0xf0 + i); crypto.subtle.importKey('raw', ikm, 'HKDF', false, ['deriveBits']).then(async "
      "k => { console.log(hex(await crypto.subtle.deriveBits({name:'HKDF', hash:'SHA-256', salt, info}, k, 42 * "
      "8))); console.log(hex(await crypto.subtle.deriveBits({name:'HKDF', hash:'SHA-256', salt:new Uint8Array(0), "
      "info:new Uint8Array(0)}, k, 42 * 8))); console.log(hex(await crypto.subtle.deriveBits({name:'HKDF', hash:'SHA-1'"
      ", salt, info}, k, 100 * 8)).slice(-20)); console.log(hex(await crypto.subtle.deriveBits({name:'HKDF', hash:'SHA-"
      "512', salt, info}, k, 8))); })",
      "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865|8da4e775a563c18f715f802a063"
      "c5a31b8a11f5c5ee1879ec3454e5f3c738d2d9d201395faa4b61a96c8|0cef55b1adbfa0aa9a0b|83" },
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');const e = "
      "new TextEncoder(); crypto.subtle.importKey('raw', e.encode('pass phrase'), {name:'PBKDF2'}, false, ['deriveKey']"
      ").then(async base => { const key = await crypto.subtle.deriveKey({name:'PBKDF2', salt:e.encode('NaCl'), "
      "iterations:100, hash:'SHA-256'}, base, {name:'AES-GCM', length:256}, true, ['encrypt','decrypt']); console.log(k"
      "ey.algorithm.name, key.algorithm.length, key.usages.join(), hex(await crypto.subtle.exportKey('raw', key))); "
      "const h = await crypto.subtle.deriveKey({name:'PBKDF2', salt:e.encode('NaCl'), iterations:2, hash:'SHA-1'}, "
      "base, {name:'HMAC', hash:'SHA-256'}, true, ['sign']); console.log(h.algorithm.length, (await crypto.subtle.expor"
      "tKey('raw', h)).byteLength); const c = await crypto.subtle.encrypt({name:'AES-GCM', iv:new Uint8Array(12)}, "
      "key, e.encode('secret')); console.log(new TextDecoder().decode(await crypto.subtle.decrypt({name:'AES-GCM', "
      "iv:new Uint8Array(12)}, key, c))) })",
      "AES-GCM 256 encrypt,decrypt d4f374e6b2e40e7eb867e5dacae1b94aa2c7481eec27b2cb28b8fef30f1a343d|512 64|secret" },
    { 0, 0 }
};

static const acase_t k_subtle_wrap[] = {
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');Promise.all([crypt"
      "o.subtle.importKey('raw', Uint8Array.from({length:16}, (_, i) => i), 'AES-KW', false, ['wrapKey','unwrapKey']), "
      "crypto.subtle.importKey('raw', Uint8Array.from({length:16}, (_, i) => i * 17), 'AES-GCM', true, ['encrypt'])]).t"
      "hen(async ([kek, key]) => { const w = await crypto.subtle.wrapKey('raw', key, kek, 'AES-KW'); console.log(hex(w)"
      "); const u = await crypto.subtle.unwrapKey('raw', w, kek, 'AES-KW', 'AES-GCM', true, ['decrypt']); console.log(u"
      ".algorithm.name, u.usages.join(), hex(await crypto.subtle.exportKey('raw', u))); const bad = new Uint8Array(w); "
      "bad[0] ^= 1; try { await crypto.subtle.unwrapKey('raw', bad, kek, 'AES-KW', 'AES-GCM', true, ['decrypt']); "
      "} catch (e) { console.log(e.name); } })",
      "1fa68b0a8112b447aef34bd8fb5a7b829d3e862371d2cfe5|AES-GCM decrypt 00112233445566778899aabbccddeeff|OperationError" },
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');Promise.all([crypt"
      "o.subtle.importKey('raw', Uint8Array.from({length:32}, (_, i) => i), 'AES-KW', false, ['wrapKey','unwrapKey']), "
      "crypto.subtle.importKey('raw', Uint8Array.from({length:32}, (_, i) => 0x11 * (i & 15)), 'AES-CBC', true, "
      "['encrypt'])]).then(async ([kek, key]) => { const w = await crypto.subtle.wrapKey('raw', key, kek, {name:'AES-KW"
      "'}); console.log(hex(w)) })",
      "6490ae369d92eb93f03ce0fd32e69269c8c7b5457dd1ba121e610ccc7dcdaea384feec9a6fca35f4" },
    { "crypto.subtle.generateKey({name:'AES-GCM', length:128}, false, ['wrapKey','unwrapKey']).then(async kek => "
      "{ const key = await crypto.subtle.generateKey({name:'HMAC', hash:'SHA-256'}, true, ['sign','verify']); const "
      "iv = new Uint8Array(12).fill(4); const w = await crypto.subtle.wrapKey('jwk', key, kek, {name:'AES-GCM', "
      "iv}); const u = await crypto.subtle.unwrapKey('jwk', w, kek, {name:'AES-GCM', iv}, {name:'HMAC', hash:'SHA-256'}"
      ", false, ['verify']); const a = new Uint8Array(await crypto.subtle.exportKey('raw', key)); console.log(u.algorit"
      "hm.name, u.algorithm.length, u.usages.join(), u.extractable); const s = await crypto.subtle.sign('HMAC', "
      "key, a); console.log(await crypto.subtle.verify('HMAC', u, s, a)) })",
      "HMAC 512 verify false|true" },
    { 0, 0 }
};

static const acase_t k_subtle_errors[] = {
    { "(async () => { const s = crypto.subtle; const k = await s.importKey('raw', new Uint8Array(16), 'AES-GCM', "
      "true, ['decrypt','encrypt','decrypt']); const h = await s.importKey('raw', new Uint8Array(5), {name:'HMAC',hash:"
      "{name:'sha-1'}}, false, ['sign']); const p = await s.importKey('raw', new Uint8Array(4), 'PBKDF2', false, "
      "['deriveBits']); for (const f of [() => s.importKey('raw', new Uint8Array(15), 'AES-GCM', true, ['encrypt']), "
      "() => s.importKey('raw', new Uint8Array(16), 'AES-GCM', true, ['sign']), () => s.importKey('raw', new Uint8Array"
      "(16), 'AES-GCM', true, []), () => s.generateKey({name:'AES-GCM', length:100}, true, ['encrypt']), () => "
      "s.importKey('raw', new Uint8Array(16), 'PBKDF2', true, ['deriveBits']), () => s.importKey('raw', new Uint8Array("
      "16), 'FOO', true, ['deriveBits']), () => s.exportKey('raw', h), () => s.sign('HMAC', k, new Uint8Array(1)), "
      "() => s.encrypt({name:'AES-GCM',iv:new Uint8Array(12)}, h, new Uint8Array(1)), () => s.decrypt({name:'AES-GCM',i"
      "v:new Uint8Array(12)}, k, new Uint8Array(3)), () => s.importKey('raw', new Uint8Array(16), 'AES-CBC', false, "
      "['encrypt']).then(c => s.encrypt({name:'AES-CBC',iv:new Uint8Array(12)}, c, new Uint8Array(3))), () => s.exportK"
      "ey('raw', p), () => s.deriveBits({name:'PBKDF2',salt:new Uint8Array(4),iterations:1,hash:'SHA-256'}, p, "
      "null), () => s.deriveBits({name:'PBKDF2',salt:new Uint8Array(4),iterations:1,hash:'SHA-256'}, p, 12), () "
      "=> s.deriveBits({name:'PBKDF2',salt:new Uint8Array(4),iterations:0,hash:'SHA-256'}, p, 16), () => s.deriveBits({"
      "name:'HKDF',salt:new Uint8Array(4),info:new Uint8Array(0),hash:'SHA-256'}, p, 16), () => s.generateKey({name:'AE"
      "S-KW',length:256}, true, ['encrypt']), () => s.importKey('raw', new Uint8Array(16), 'AES-KW', true, ['wrapKey'])"
      ".then(w => s.encrypt('AES-KW', w, new Uint8Array(16))), () => s.generateKey({name:'AES-GCM',length:128}, "
      "true, []), () => s.generateKey('HKDF', false, ['deriveBits']), () => s.encrypt({name:'AES-GCM', iv:new Uint8Arra"
      "y(12)}, null, new Uint8Array(1)), () => s.encrypt({name:'AES-GCM', iv:new Uint8Array(12), tagLength:100}, "
      "k, new Uint8Array(1)), () => s.generateKey({name:'HMAC',hash:'SHA-1',length:0}, true, ['sign'])]) { try "
      "{ await f(); console.log('ok'); } catch (e) { console.log(e.name); } } })()",
      "DataError|SyntaxError|SyntaxError|OperationError|SyntaxError|NotSupportedError|InvalidAccessError|InvalidAccessE"
      "rror|InvalidAccessError|OperationError|OperationError|NotSupportedError|OperationError|OperationError|OperationE"
      "rror|InvalidAccessError|SyntaxError|NotSupportedError|SyntaxError|NotSupportedError|TypeError|OperationError|Ope"
      "rationError" },
    { "(async () => { const s = crypto.subtle; for (const f of [() => s.importKey('jwk', {kty:'oct',k:'AAAAAAAAAAAAAAAA"
      "AAAAAA',alg:'A256GCM'}, 'AES-GCM', true, ['encrypt']), () => s.importKey('jwk', {kty:'RSA',k:'AAAAAAAAAAAAAAAAAA"
      "AAAA'}, 'AES-GCM', true, ['encrypt']), () => s.importKey('jwk', {kty:'oct',k:'AAAAAAAAAAAAAAAAAAAAAA',ext:false}"
      ", 'AES-GCM', true, ['encrypt']), () => s.importKey('jwk', {kty:'oct',k:'AAAAAAAAAAAAAAAAAAAAAA',key_ops:['decryp"
      "t']}, 'AES-GCM', true, ['encrypt']), () => s.importKey('jwk', {kty:'oct',k:'AAAAAAAAAAAAAAAAAAAAAA',use:'sig'}, "
      "'AES-GCM', true, ['encrypt']), () => s.importKey('raw', new Uint8Array(16), {name:'HMAC',hash:'SHA-256',length:1"
      "20}, true, ['sign']), () => s.importKey('raw', new Uint8Array(0), {name:'HMAC',hash:'SHA-256'}, true, ['sign']),"
      " () => s.importKey('raw', new Uint8Array(16), {name:'HMAC'}, true, ['sign']), () => s.importKey('raw', new "
      "Uint8Array(16), {name:'HMAC',hash:'MD5'}, true, ['sign']), () => s.exportKey('foo', null), () => s.importKey('ra"
      "w', new Uint8Array(16), 'AES-GCM', true, ['encrypt','foo']), () => s.importKey('jwk', {kty:'oct',k:'AAAAAAAAAAAA"
      "AAAAAAAAAA'}, 'AES-CBC', true, ['encrypt']).then(k => k.algorithm.length)]) { try { console.log('ok', await "
      "f()); } catch (e) { console.log(e.name); } } })()",
      "DataError|DataError|DataError|DataError|DataError|DataError|DataError|TypeError|NotSupportedError|TypeError|Type"
      "Error|ok 128" },
    { "(async () => { const s = crypto.subtle; const k = await s.importKey('raw', new Uint8Array(16), 'AES-GCM', "
      "true, ['encrypt']); console.log(JSON.stringify(await s.exportKey('jwk', k))); const c = await s.importKey('raw',"
      " new Uint8Array(24), 'aes-ctr', true, ['decrypt']); console.log(JSON.stringify(await s.exportKey('jwk', "
      "c))); const w = await s.importKey('raw', new Uint8Array(32), 'AES-kw', true, ['unwrapKey','wrapKey']); console.l"
      "og(JSON.stringify(await s.exportKey('jwk', w))); const h = await s.importKey('raw', new Uint8Array(3), {name:'HM"
      "AC', hash:'SHA-512'}, true, ['verify']); console.log(JSON.stringify(await s.exportKey('jwk', h))) })()",
      "{\"key_ops\":[\"encrypt\"],\"ext\":true,\"alg\":\"A128GCM\",\"kty\":\"oct\",\"k\":\"AAAAAAAAAAAAAAAAAAAAAA\"}|{\""
      "key_ops\":[\"decrypt\"],\"ext\":true,\"alg\":\"A192CTR\",\"kty\":\"oct\",\"k\":\"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
      "A\"}|{\"key_ops\":[\"wrapKey\",\"unwrapKey\"],\"ext\":true,\"alg\":\"A256KW\",\"kty\":\"oct\",\"k\":\"AAAAAAAAAA"
      "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\"}|{\"key_ops\":[\"verify\"],\"ext\":true,\"alg\":\"HS512\",\"kty\":\"oct\",\""
      "k\":\"AAAA\"}" },
    { 0, 0 }
};

static void test_against_node(void) {
    run_cases(k_subtle_hmac);
    run_cases(k_subtle_aes);
    run_cases(k_subtle_kdf);
    run_cases(k_subtle_wrap);
    run_cases(k_subtle_errors);
}

#define HEX "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');"

/* SP 800-38D: a non-96-bit IV goes through GHASH; the guest accepts a
 * one-byte IV (the specification does), and the result round-trips */
static void test_gcm_short_iv(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("28 true OperationError",
        run(HEX "crypto.subtle.importKey('raw', new Uint8Array(16), 'AES-GCM', false, ['encrypt','decrypt']).then(async k => {"
            " const c = await crypto.subtle.encrypt({name:'AES-GCM', iv:new Uint8Array(1)}, k, new Uint8Array(12));"
            " const d = await crypto.subtle.decrypt({name:'AES-GCM', iv:new Uint8Array(1)}, k, c);"
            " let e = 'none'; try { await crypto.subtle.encrypt({name:'AES-GCM', iv:new Uint8Array(0)}, k, new Uint8Array(1)); } catch (x) { e = x.name; }"
            " console.log(c.byteLength, hex(d) === '000000000000000000000000', e) })"));
}

/* the results of a resolved operation come in a later job, as promises */
static void test_async_order(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("sync|key",
        run("crypto.subtle.generateKey({name:'AES-GCM', length:128}, false, ['encrypt']).then(() => console.log('key')); console.log('sync')"));
    fresh();
    TEST_ASSERT_EQUAL_STRING("TypeError Illegal invocation|TypeError Illegal constructor",
        run("try { crypto.subtle.sign.call({}, 'HMAC', null, new Uint8Array(1)); } catch (e) { console.log(e.name, e.message); }"
            " try { new CryptoKey(); } catch (e) { console.log(e.name, e.message); }"));
}

/* a key's bytes are not reachable from script: no own property, no
 * enumerable data, and a non-extractable key refuses export */
static void test_key_is_opaque(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("0|type,extractable,algorithm,usages|InvalidAccessError",
        run("crypto.subtle.importKey('raw', new Uint8Array(16).fill(7), 'AES-CBC', false, ['encrypt']).then(async k => {"
            " console.log(Object.getOwnPropertyNames(k).length); const n = []; for (const p in k) n.push(p); console.log(n.join());"
            " try { await crypto.subtle.exportKey('raw', k); } catch (e) { console.log(e.name); } })"));
}

/* the guest bound on PBKDF2 iterations; HKDF stops at 255 blocks */
static void test_bounds(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("OperationError|5100 OperationError",
        run("crypto.subtle.importKey('raw', new Uint8Array(1), 'PBKDF2', false, ['deriveBits']).then(async k => {"
            " try { await crypto.subtle.deriveBits({name:'PBKDF2', salt:new Uint8Array(1), iterations:1000001, hash:'SHA-1'}, k, 8); } catch (e) { console.log(e.name); }"
            " const h = await crypto.subtle.importKey('raw', new Uint8Array(1), 'HKDF', false, ['deriveBits']);"
            " const p = {name:'HKDF', salt:new Uint8Array(1), info:new Uint8Array(1), hash:'SHA-1'};"
            " const a = await crypto.subtle.deriveBits(p, h, 5100 * 8); const b = await crypto.subtle.deriveBits(p, h, 5101 * 8).catch(e => e.name);"
            " console.log(a.byteLength, b) })"));
}

/* a GC pass between runs keeps keys and their algorithm objects */
static void test_gc_keeps_keys(void) {
    fresh();
    run_gc("globalThis.k = null; crypto.subtle.importKey('raw', new Uint8Array(32).fill(1), {name:'HMAC', hash:'SHA-256'}, true, ['sign']).then(x => { globalThis.k = x; })");
    TEST_ASSERT_EQUAL_STRING("HMAC 256 sign", run_gc("console.log(k.algorithm.name, k.algorithm.length, k.usages.join())"));
    TEST_ASSERT_EQUAL_STRING("32", run_gc("crypto.subtle.exportKey('raw', k).then(b => console.log(b.byteLength))"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_against_node);
    RUN_TEST(test_gcm_short_iv);
    RUN_TEST(test_async_order);
    RUN_TEST(test_key_is_opaque);
    RUN_TEST(test_bounds);
    RUN_TEST(test_gc_keeps_keys);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
