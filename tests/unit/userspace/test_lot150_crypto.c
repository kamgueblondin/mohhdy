/* Lot 150 (US-031): crypto.getRandomValues, crypto.randomUUID and
 * crypto.subtle.digest in the JavaScript subset (wf_jscrypto.c), on the
 * host. The digest cases compare the console lines joined with '|' with
 * what node v24 (its Web Crypto) prints for the same source, on the
 * FIPS 180 vectors ("abc", the 448-bit message, the empty message) and
 * on longer inputs that cross block boundaries, views and offsets. The
 * random cases check shape and errors (node too); the C tests pin the
 * ChaCha20 block on the RFC 8439 section 2.3.2 vector, the rekeying
 * (two requests never repeat, a seed changes the stream), the UUID
 * version and variant bits over many draws and the byte balance of the
 * generator.
 *
 * A browser difference kept on purpose: getRandomValues on a plain
 * array is a TypeError here (WebIDL, as Chrome and Firefox); node says
 * TypeMismatchError. The page realm's DOMException class is checked in
 * test_lot150_mo.c. */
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
    js_set_budget(&g_vm, 20000000u);
    rc = js_eval(&g_vm, src, (int)strlen(src), 0);
    if (rc == JS_OK) {
        js_set_budget(&g_vm, 20000000u);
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

static const acase_t k_cases[] = {
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');const e = new T"
      "extEncoder(); Promise.all(['SHA-1', 'sha-256', 'Sha-384', 'SHA-512'].map(a => crypto.subtle.digest(a, e.encod"
      "e('abc')))).then(r => console.log(r.map(hex).join(' ')))",
      "a9993e364706816aba3e25717850c26c9cd0d89d ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad cb0"
      "0753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed8086072ba1e7cc2358baeca134c825a7 ddaf35a193617ab"
      "acc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54c"
      "a49f" },
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');const e = new T"
      "extEncoder(), m = 'abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq'; Promise.all([crypto.subtle.dige"
      "st('SHA-1', e.encode(m)), crypto.subtle.digest({ name: 'SHA-256' }, e.encode(m).buffer), crypto.subtle.digest"
      "('SHA-256', new Uint8Array(0)), crypto.subtle.digest('SHA-256', new DataView(e.encode('xabcx').buffer, 1, 3))"
      "]).then(r => console.log(r.map(hex).join(' ')))",
      "84983e441c3bd26ebaae4aa1f95129e5e54670f1 248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1 e3b"
      "0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855 ba7816bf8f01cfea414140de5dae2223b00361a396177a9"
      "cb410ff61f20015ad" },
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');const d = new U"
      "int8Array(1000).fill(97); crypto.subtle.digest('SHA-256', d).then(b => console.log(b instanceof ArrayBuffer, "
      "b.byteLength, hex(b)))",
      "true 32 41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3" },
    { "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');const d = new U"
      "int8Array(200); for (let i = 0; i < 200; i++) d[i] = i; Promise.all([crypto.subtle.digest('SHA-1', d), crypto"
      ".subtle.digest('SHA-512', d.subarray(55, 120))]).then(r => console.log(r.map(hex).join(' ')))",
      "54d11e99127d159799dbce10f51a75e697780478 fef61a487b1af4e6e79584882cec8f3823774da356f23276b43fb11868b7c38ecdbf"
      "031c121385ebee9160e4a6798f43cb004a7a39b059ef62d5caab798689ec" },
    { "crypto.subtle.digest('MD5', new Uint8Array(1)).then(() => console.log('no'), e => console.log(e.name, e.messa"
      "ge))",
      "NotSupportedError Unrecognized algorithm name" },
    { "crypto.subtle.digest('SHA-256', 'abc').then(() => console.log('no'), e => console.log(e.name)); crypto.subtle"
      ".digest({}, new Uint8Array(1)).then(() => console.log('no'), e => console.log(e.name))",
      "TypeError|TypeError" },
    { "const p = crypto.subtle.digest('SHA-256', new Uint8Array(1)); console.log(p instanceof Promise, typeof crypto"
      ".getRandomValues, typeof crypto.randomUUID, Object.prototype.toString.call(crypto), Object.prototype.toString"
      ".call(crypto.subtle), crypto.subtle === crypto.subtle)",
      "true function function [object Crypto] [object SubtleCrypto] true" },
    { "const a = new Uint8Array(16), r = crypto.getRandomValues(a); console.log(r === a, a.length, [Int8Array, Uint8"
      "Array, Uint8ClampedArray, Int16Array, Uint16Array, Int32Array, Uint32Array].map(T => crypto.getRandomValues(n"
      "ew T(4)).length).join())",
      "true 16 4,4,4,4,4,4,4" },
    { "const u = crypto.randomUUID(); console.log(u.length, /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}"
      "-[0-9a-f]{12}$/.test(u), u !== crypto.randomUUID())",
      "36 true true" },
    { "try { crypto.getRandomValues(new Float64Array(2)); } catch (e) { console.log(e.name, e.code); } try { crypto."
      "getRandomValues(new Float32Array(2)); } catch (e) { console.log(e.name); } try { crypto.getRandomValues(new D"
      "ataView(new ArrayBuffer(4))); } catch (e) { console.log(e.name); }",
      "TypeMismatchError 17|TypeMismatchError|TypeMismatchError" },
    { "try { crypto.getRandomValues(new Uint8Array(65537)); } catch (e) { console.log(e.name, e.code); } console.log"
      "(crypto.getRandomValues(new Uint8Array(65536)).length, crypto.getRandomValues(new Uint32Array(16384)).length)",
      "QuotaExceededError 22|65536 16384" },
    { "try { crypto.getRandomValues(); } catch (e) { console.log(e.name); } try { new Crypto(); } catch (e) { consol"
      "e.log(e.name); } try { crypto.getRandomValues.call({}, new Uint8Array(1)); } catch (e) { console.log(e.name);"
      " }",
      "TypeError|TypeError|TypeError" },
    { 0, 0 }
};

static void test_against_node(void) {
    int i;
    for (i = 0; k_cases[i].src; i++) {
        const char *got;
        fresh();
        got = run(k_cases[i].src);
        if (strcmp(got, k_cases[i].want) != 0) printf("  case %d: %s\n    got  %s\n    want %s\n", i, k_cases[i].src, got, k_cases[i].want);
        TEST_ASSERT_EQUAL_STRING(k_cases[i].want, got);
    }
}

static void test_plain_array_is_a_type_error(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("TypeError Failed to execute 'getRandomValues' on 'Crypto': parameter 1 is not of type "
                             "'ArrayBufferView'.",
                             run("try { crypto.getRandomValues([1, 2]); } catch (e) { console.log(e.name, e.message); }"));
}

/* RFC 8439 section 2.3.2 */
static void test_chacha20_block_vector(void) {
    static const uint8_t want[64] = {
        0x10, 0xf1, 0xe7, 0xe4, 0xd1, 0x3b, 0x59, 0x15, 0x50, 0x0f, 0xdd, 0x1f, 0xa3, 0x20, 0x71, 0xc4,
        0xc7, 0xd1, 0xf4, 0xc7, 0x33, 0xc0, 0x68, 0x03, 0x04, 0x22, 0xaa, 0x9a, 0xc3, 0xd4, 0x6c, 0x4e,
        0xd2, 0x82, 0x64, 0x46, 0x07, 0x9f, 0xaa, 0x09, 0x14, 0xc2, 0xd7, 0x05, 0xd9, 0x8b, 0x02, 0xa2,
        0xb5, 0x12, 0x9c, 0xd1, 0xde, 0x16, 0x4e, 0xb9, 0xcb, 0xd0, 0x83, 0xe8, 0xa2, 0x50, 0x3c, 0x4e
    };
    static const uint8_t nonce[12] = { 0, 0, 0, 0x09, 0, 0, 0, 0x4a, 0, 0, 0, 0 };
    uint8_t key[32], out[64];
    int i;
    for (i = 0; i < 32; i++) key[i] = (uint8_t)i;
    js_chacha20_block(key, 1, nonce, out);
    TEST_ASSERT_EQUAL(0, memcmp(out, want, 64));
}

static void test_hash_lengths_and_unknown(void) {
    uint8_t out[64];
    TEST_ASSERT_EQUAL(20, js_crypto_hash(1, (const uint8_t *)"", 0, out));
    TEST_ASSERT_EQUAL(0xda, out[0]);      /* SHA-1("") = da39a3ee... */
    TEST_ASSERT_EQUAL(0x39, out[1]);
    TEST_ASSERT_EQUAL(32, js_crypto_hash(2, (const uint8_t *)"", 0, out));
    TEST_ASSERT_EQUAL(48, js_crypto_hash(3, (const uint8_t *)"", 0, out));
    TEST_ASSERT_EQUAL(64, js_crypto_hash(4, (const uint8_t *)"", 0, out));
    TEST_ASSERT_EQUAL(-1, js_crypto_hash(5, (const uint8_t *)"", 0, out));
}

/* every request rekeys: two draws differ, and a seed changes the stream */
static void test_generator_rekeys_and_seeds(void) {
    uint8_t a[64], b[64], c[64];
    static const uint8_t seed[32] = { 1, 2, 3, 4, 5 };
    fresh();
    js_crypto_random(&g_vm, a, 64);
    js_crypto_random(&g_vm, b, 64);
    TEST_ASSERT_TRUE(memcmp(a, b, 64) != 0);
    js_crypto_entropy(seed, 32);
    TEST_ASSERT_TRUE(js_crypto_seeded());
    js_crypto_random(&g_vm, c, 64);
    TEST_ASSERT_TRUE(memcmp(c, a, 64) != 0 && memcmp(c, b, 64) != 0);
}

/* the bits are balanced over 64 KiB (each bit position near half) and
 * no byte value is missing */
static void test_generator_balance(void) {
    static uint8_t buf[65536];
    uint32_t ones[8] = { 0 }, seen[256] = { 0 };
    int i, b;
    fresh();
    js_crypto_random(&g_vm, buf, sizeof(buf));
    for (i = 0; i < (int)sizeof(buf); i++) {
        seen[buf[i]]++;
        for (b = 0; b < 8; b++) ones[b] += (buf[i] >> b) & 1u;
    }
    for (b = 0; b < 8; b++) TEST_ASSERT_TRUE(ones[b] > 32768u - 600u && ones[b] < 32768u + 600u);
    for (i = 0; i < 256; i++) TEST_ASSERT_TRUE(seen[i] > 150u && seen[i] < 370u);
}

static void test_uuid_bits_over_many_draws(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("200 200 200",
                             run("const s = new Set(); let v = 0, w = 0; for (let i = 0; i < 200; i++) { const u = "
                                 "crypto.randomUUID(); s.add(u); if (u[14] === '4') v++; if ('89ab'.includes(u[19])) w++; }"
                                 " console.log(s.size, v, w)"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_against_node);
    RUN_TEST(test_plain_array_is_a_type_error);
    RUN_TEST(test_chacha20_block_vector);
    RUN_TEST(test_hash_lengths_and_unknown);
    RUN_TEST(test_generator_rekeys_and_seeds);
    RUN_TEST(test_generator_balance);
    RUN_TEST(test_uuid_bits_over_many_draws);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
