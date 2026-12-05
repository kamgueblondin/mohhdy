/* Lot 150 (US-031): TextEncoder and TextDecoder in the JavaScript subset
 * (wf_jstext.c), on the host. The encoder writes UTF-8 (a lone surrogate
 * becomes U+FFFD) into a Uint8Array, or into a given one (encodeInto,
 * whole characters only). The decoder reads utf-8 (WHATWG maximal
 * subparts: one U+FFFD per bad sequence), utf-16le/be and windows-1252
 * (with the latin1 and ascii labels), with fatal, ignoreBOM and stream
 * (at most three pending bytes kept between calls). The cases compare
 * the console lines joined with '|' with what node v24 prints for the
 * same source (expectations produced by node). The last tests check the
 * streaming state against a byte-by-byte split of every input and the
 * guest-only limits. */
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
    js_set_budget(&g_vm, 6000000u);
    rc = js_eval(&g_vm, src, (int)strlen(src), 0);
    if (rc == JS_OK) {
        js_set_budget(&g_vm, 6000000u);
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


static const acase_t k_text_encoder[] = {
    { "const e = new TextEncoder(); console.log(e.encoding, e.encode('A\\u00e9\\u20ac\\ud83d\\ude00').join(), e.encode("
      ").length, e.encode('').length, Object.prototype.toString.call(e))",
      "utf-8 65,195,169,226,130,172,240,159,152,128 0 0 [object TextEncoder]" },
    { "const e = new TextEncoder(); console.log(e.encode('\\ud800x'), e.encode('a\\udc00'), e.encode(12), e.encode(null"
      "))",
      "Uint8Array(4) [ 239, 191, 189, 120 ] Uint8Array(4) [ 97, 239, 191, 189 ] Uint8Array(2) [ 49, 50 ] Uint8Array(4) "
      "[ 110, 117, 108, 108 ]" },
    { "const e = new TextEncoder(), d = new Uint8Array(5); const r = e.encodeInto('h\\u00e9\\u20acz', d); console.log(r"
      ".read, r.written, d)",
      "2 3 Uint8Array(5) [ 104, 195, 169, 0, 0 ]" },
    { "const e = new TextEncoder(), d = new Uint8Array(4); const r = e.encodeInto('ab\\ud83d\\ude00', d); console.log(r"
      ".read, r.written, d, e.encodeInto('', new Uint8Array(0)).written)",
      "2 2 Uint8Array(4) [ 97, 98, 0, 0 ] 0" },
    { 0, 0 }
};

static const acase_t k_text_decoder[] = {
    { "const d = new TextDecoder(); console.log(d.encoding, d.fatal, d.ignoreBOM, d.decode(new Uint8Array([0xEF, "
      "0xBB, 0xBF, 0x68, 0x69])), d.decode(), d.decode(new Uint8Array([0xF0, 0x9F, 0x98, 0x80])).length)",
      "utf-8 false false hi  2" },
    { "const d = new TextDecoder(); console.log(JSON.stringify(d.decode(new Uint8Array([0xE2, 0x82, 0x41, 0xC0, "
      "0x80, 0xED, 0xA0, 0x80, 0xF4, 0x90, 0x80, 0x80, 0xFF, 0x41]))))",
      "\"\357\277\275A\357\277\275\357\277\275\357\277\275\357\277\275\357\277\275\357\277\275\357\277\275\357\277\275\357"
      "\277\275\357\277\275A\"" },
    { "const d = new TextDecoder('utf-8', { ignoreBOM: true }); console.log(d.decode(new Uint8Array([0xEF, 0xBB, "
      "0xBF, 0x41])).length, d.ignoreBOM)",
      "2 true" },
    { "const d = new TextDecoder('utf-8', { fatal: true }); try { d.decode(new Uint8Array([0x41, 0xC3])) } catch "
      "(e) { console.log(e.constructor.name, e.message) } console.log(d.decode(new Uint8Array([0xC3, 0xA9])), d.fatal)",
      "TypeError The encoded data was not valid for encoding utf-8|\303\251 true" },
    { "const d = new TextDecoder(); const s = [0xE2, 0x82, 0xAC, 0xF0, 0x9F, 0x98, 0x80].map(b => d.decode(new "
      "Uint8Array([b]), { stream: true })).join('') + d.decode(); console.log(s, s.length)",
      "\342\202\254\360\237\230\200 3" },
    { "const d = new TextDecoder(); console.log(JSON.stringify(d.decode(new Uint8Array([0xE2, 0x82]), { stream: "
      "true })), JSON.stringify(d.decode()), JSON.stringify(d.decode(new Uint8Array([0x41]))))",
      "\"\" \"\357\277\275\" \"A\"" },
    { "console.log(new TextDecoder('utf-16le').decode(new Uint8Array([0x41, 0, 0x3D, 0xD8, 0, 0xDE])), new TextDecoder("
      "'utf-16be').decode(new Uint8Array([0, 0x42, 0x20, 0xAC])), new TextDecoder('UTF-16').encoding)",
      "A\360\237\230\200 B\342\202\254 utf-16le" },
    { "console.log(new TextDecoder('latin1').encoding, new TextDecoder('windows-1252').decode(new Uint8Array([0x80, "
      "0xE9, 0x41, 0x9F])), new TextDecoder(' ascii ').encoding, new TextDecoder('utf8').encoding, new TextDecoder('uni"
      "code-1-1-utf-8').encoding)",
      "windows-1252 \342\202\254\303\251A\305\270 windows-1252 utf-8 utf-8" },
    { "for (const f of [() => new TextDecoder('klingon'), () => TextDecoder(), () => new TextDecoder().decode(5), "
      "() => new TextEncoder().encodeInto('a', [])]) try { f(); console.log('ok') } catch (e) { console.log(e.construct"
      "or.name) }",
      "RangeError|TypeError|TypeError|TypeError" },
    { "const d = new TextDecoder(); console.log(d.decode(new Uint8Array([104, 105]).buffer), d.decode(new DataView(new "
      "Uint8Array([0x6F, 0x6B]).buffer)), d.decode(new Uint16Array([0x6968])))",
      "hi ok hi" },
    { 0, 0 }
};

static const acase_t k_text_roundtrip[] = {
    { "const s = 'Gr\\u00fc\\u00dfe \\u4e16\\u754c \\ud83c\\udf0d'; const b = new TextEncoder().encode(s); console.log("
      "b.length, new TextDecoder().decode(b) === s, Array.from(b.slice(0, 4)).map(x => x.toString(16)).join(' '))",
      "19 true 47 72 c3 bc" },
    { "const bytes = new TextEncoder().encode('{\"a\":[1,2,{\"b\":\"\\u00e9\"}]}'); console.log(JSON.parse(new "
      "TextDecoder().decode(bytes)).a[2].b, bytes.byteLength)",
      "\303\251 22" },
    { "console.log(String(new TextEncoder()), Object.prototype.toString.call(new TextDecoder()), typeof TextEncoder.pro"
      "totype.encode, TextDecoder.name)",
      "[object TextEncoder] [object TextDecoder] function TextDecoder" },
    { 0, 0 }
};

void test_text_encoder(void) { run_cases(k_text_encoder); }
void test_text_decoder(void) { run_cases(k_text_decoder); }
void test_text_roundtrip(void) { run_cases(k_text_roundtrip); }

/* stream: any split of a byte string decodes as the whole one does, also
 * across a broken sequence; fatal streaming throws at the end only */
void test_text_stream_splits(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("0 true",
        run("const bytes = [0x41, 0xC3, 0xA9, 0xE2, 0x82, 0xAC, 0xF0, 0x9F, 0x98, 0x80, 0xE2, 0x82, 0x41, 0xF0, 0x9F, 0xC3, 0xA9, 0xFF];"
            " const whole = new TextDecoder().decode(new Uint8Array(bytes)); let bad = 0;"
            " for (let a = 0; a <= bytes.length; a++) for (let b = a; b <= bytes.length; b++) {"
            " const d = new TextDecoder(); const s = d.decode(new Uint8Array(bytes.slice(0, a)), { stream: true })"
            " + d.decode(new Uint8Array(bytes.slice(a, b)), { stream: true }) + d.decode(new Uint8Array(bytes.slice(b)));"
            " if (s !== whole) bad++ } console.log(bad, whole.length === 10)"));
    fresh();
    TEST_ASSERT_EQUAL_STRING("ok |TypeError",
        run("const d = new TextDecoder('utf-8', { fatal: true }); console.log('ok', d.decode(new Uint8Array([0xE2, 0x82]), { stream: true }));"
            " try { d.decode() } catch (e) { console.log(e.constructor.name) }"));
    fresh();      /* the decoder is reusable after the error */
    TEST_ASSERT_EQUAL_STRING("A",
        run("const d = new TextDecoder('utf-8', { fatal: true }); try { d.decode(new Uint8Array([0xFF])) } catch (e) {}"
            " console.log(d.decode(new Uint8Array([0x41])))"));
}

/* a large string encodes and decodes in one arena block each way */
void test_text_large(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("300000 true 100000",
        run("const s = '\\u20ac'.repeat(100000); const b = new TextEncoder().encode(s); const t = new TextDecoder().decode(b);"
            " console.log(b.length, t === s, t.length)"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_text_encoder);
    RUN_TEST(test_text_decoder);
    RUN_TEST(test_text_roundtrip);
    RUN_TEST(test_text_stream_splits);
    RUN_TEST(test_text_large);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
