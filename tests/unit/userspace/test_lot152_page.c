/* Lot 152 (US-031): the page the guest opens in tests/scripts/
 * test_qemu_lot152.py (tests/fixtures/lot152/app.html, served by
 * scripts/lot67_web_server.py) run through wf_jspage_run on the host: the
 * Intl zone rule history and generic zone names, Ed25519 (RFC 8032
 * test 1), ECDSA and ECDH P-256, Blob.stream() by part and a BYOB read
 * in one page script. Node v24 prints the
 * same line for the script with a stub document. Also byte streams in a
 * page (Response bodies). */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsdom.h"

#define ARENA (6u * 1024u * 1024u)
static unsigned char g_arena[ARENA] __attribute__((aligned(16)));
static char g_out[128 * 1024];
static char g_log[16 * 1024];
static char g_page[16 * 1024];
static wf_jspage_stats_t g_st;

/* the page's console log (lines joined with '|'), without the trailing newline */
static const char *run(const char *html) {
    int ln, i, rc;
    const char *log;
    rc = wf_jspage_run(g_arena, ARENA, html, (int)strlen(html), "http://10.0.2.2:8067/lot152/app.html", g_out,
                       (int)sizeof(g_out), &g_st);
    if (rc < 0) { g_log[0] = 0; return "(page run failed)"; }
    log = wf_jspage_log(&ln);
    if (ln > (int)sizeof(g_log) - 1) ln = (int)sizeof(g_log) - 1;
    memcpy(g_log, log, (size_t)ln);
    while (ln > 0 && g_log[ln - 1] == '\n') ln--;
    g_log[ln] = 0;
    for (i = 0; i < ln; i++) if (g_log[i] == '\n') g_log[i] = '|';
    return g_log;
}

#define EXPECT(html, want) do { \
    const char *got_ = run(html); \
    if (strcmp(got_, (want))) printf("  lot152 page:\n    want %s\n    got  %s\n", (want), got_); \
    TEST_ASSERT_EQUAL_STRING((want), got_); \
} while (0)

static int load_fixture(void) {
    static const char *const pre[] = { "tests/fixtures/lot152/", "fixtures/lot152/", "../fixtures/lot152/",
                                       "../../fixtures/lot152/", "../../../tests/fixtures/lot152/", 0 };
    char path[256];
    int i, n = -1;
    for (i = 0; pre[i] && n < 0; i++) {
        FILE *f;
        snprintf(path, sizeof(path), "%sapp.html", pre[i]);
        f = fopen(path, "rb");
        if (!f) continue;
        n = (int)fread(g_page, 1, sizeof(g_page) - 1, f);
        fclose(f);
        g_page[n] = 0;
    }
    return n;
}

#define WANT152 "js152 tz 1 PM GMT+1 / 8 AM EDT / 12/31/2025, PT / Central European Time " \
                "ed25519 e5564300 true ecdsa 64 true public false ecdh 32 true bytes 2,3 hel"

/* byte streams in a page: a byte stream as a Response body,
 * Response.body by blob part and read with a BYOB reader (node v24
 * prints the same lines; test_lot152_stream.c has the rest) */
typedef struct { const char *src, *want; } acase_t;

static const acase_t k_page_page[] = {
    { "const s = new ReadableStream({ type: 'bytes', start(c) { c.enqueue(new TextEncoder().encode('h\\u00e9')); "
      "c.close(); } }); new Response(s).text().then(t => console.log(t, t.length))",
      "h\303\251 2" },
    { "(async () => { const r = new Response('abc').body.getReader({ mode: 'byob' }); const x = await r.read(new "
      "Uint8Array(2)); console.log(x.value.join(), x.done); })()",
      "97,98 false" },
    { 0, 0 }
};

static char g_src[16 * 1024];

static void test_byte_streams_in_page(void) {
    int i;
    for (i = 0; k_page_page[i].src; i++) {
        snprintf(g_src, sizeof(g_src), "<script>%s</script>", k_page_page[i].src);
        EXPECT(g_src, k_page_page[i].want);
    }
}

/* kept difference: a Response keeps its body as one byte string, so
 * Response(blob).body is one chunk (node: one per blob part, "1,1") */
static void test_response_blob_one_chunk(void) {
    EXPECT("<script>(async () => { const r = new Response(new Blob(['a', 'b'])).body.getReader(); const o = [];"
           " for (;;) { const x = await r.read(); if (x.done) break; o.push(x.value.length); } console.log(o.join(',')); })()</script>",
           "2");
}

static void test_guest_fixture_page(void) {
    TEST_ASSERT_TRUE(load_fixture() > 0);
    EXPECT(g_page, WANT152);
}

/* the same page twice in one arena (the generated keys differ, the line
 * does not) */
static void test_fixture_page_again(void) {
    TEST_ASSERT_TRUE(load_fixture() > 0);
    EXPECT(g_page, WANT152);
    EXPECT(g_page, WANT152);
}

/* a page script error in a key operation reaches the console as the page
 * reports it (node gives the same error names) */
static void test_key_error_in_page(void) {
    EXPECT("<script>crypto.subtle.importKey('raw', new Uint8Array(31), 'Ed25519', true, ['verify'])"
           ".then(function(){console.log('no');}, function(e){console.log(e.name);});</script>",
           "DataError");
    EXPECT("<script>crypto.subtle.generateKey({name:'ECDSA', namedCurve:'P-192'}, true, ['sign'])"
           ".then(function(){console.log('no');}, function(e){console.log(e.name);});</script>",
           "NotSupportedError");
}

int main(void) {
    unity_init();
    RUN_TEST(test_guest_fixture_page);
    RUN_TEST(test_fixture_page_again);
    RUN_TEST(test_key_error_in_page);
    RUN_TEST(test_byte_streams_in_page);
    RUN_TEST(test_response_blob_one_chunk);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
