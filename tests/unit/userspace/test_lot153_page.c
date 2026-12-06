/* Lot 153 (US-031): the page the guest opens in tests/scripts/
 * test_qemu_lot153.py (tests/fixtures/lot153/app.html, served by
 * scripts/lot67_web_server.py) run through wf_jspage_run on the host,
 * with a fetch hook that answers like the test server: /lot153/echo153
 * echoes the content type and the body, /lot153/data.gz is a gzip file
 * and /lot153/unzip153 gunzips the posted body. The page covers Request,
 * a ReadableStream request body, DecompressionStream on a download,
 * CompressionStream on an upload, iterator helpers, a live
 * URLSearchParams iterator, ArrayBuffer transfer, structuredClone with
 * a transfer list, AbortSignal.timeout and pipeTo with a signal. Node
 * v24 gives the same values for the parts it can run without the
 * server. Also smaller page cases of the same features. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsdom.h"
#include "wf_deflate.h"

#define ARENA (6u * 1024u * 1024u)
static unsigned char g_arena[ARENA] __attribute__((aligned(16)));
static char g_out[128 * 1024];
static char g_log[16 * 1024];
static char g_page[16 * 1024];
static wf_jspage_stats_t g_st;
static int g_calls;
static char g_last[256];

static int ends_with(const char *s, const char *t) {
    size_t a = strlen(s), b = strlen(t);
    return a >= b && strcmp(s + a - b, t) == 0;
}

/* the test server's lot153 routes (scripts/lot67_web_server.py) */
static int hook(void *ctx, wf_jsreq_t *r) {
    static uint8_t plain[4096];
    (void)ctx;
    g_calls++;
    snprintf(g_last, sizeof(g_last), "%s %s %d", r->method, r->url, r->body_len);
    r->status = 200;
    r->truncated = 0;
    snprintf(r->final_url, sizeof(r->final_url), "%s", r->url);
    snprintf(r->ctype_out, sizeof(r->ctype_out), "text/plain");
    if (ends_with(r->url, "/lot153/echo153")) {
        r->len = snprintf(r->out, (size_t)r->out_max, "echo153 %s %.*s", r->ctype ? r->ctype : "None", r->body_len,
                          r->body ? r->body : "");
        return 0;
    }
    if (ends_with(r->url, "/lot153/data.gz")) {
        int i, n = 0;
        for (i = 0; i < 20; i++) n += snprintf((char *)plain + n, sizeof(plain) - (size_t)n, "mohhdy lot 153 ");
        r->len = wf_z_compress(WF_Z_GZIP, plain, n, (uint8_t *)r->out, r->out_max);
        snprintf(r->ctype_out, sizeof(r->ctype_out), "application/gzip");
        return r->len < 0 ? -1 : 0;
    }
    if (ends_with(r->url, "/lot153/unzip153")) {
        int got = 0, rc = wf_z_decompress(WF_Z_GZIP, (const uint8_t *)r->body, r->body_len, plain, (int)sizeof(plain), &got);
        if (rc != WF_Z_OK) { r->status = 400; r->len = snprintf(r->out, (size_t)r->out_max, "bad gzip"); return 0; }
        r->len = snprintf(r->out, (size_t)r->out_max, "unzip153 %d %.6s", got, (const char *)plain);
        return 0;
    }
    r->status = 404;
    r->len = snprintf(r->out, (size_t)r->out_max, "not found");
    return 0;
}

/* the page's console log (lines joined with '|'), without the trailing newline */
static const char *run(const char *html) {
    int ln, i, rc;
    const char *log;
    wf_jspage_set_fetch(hook, 0);
    rc = wf_jspage_run(g_arena, ARENA, html, (int)strlen(html), "http://10.0.2.2:8067/lot153/app.html", g_out,
                       (int)sizeof(g_out), &g_st);
    wf_jspage_set_fetch(0, 0);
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
    if (strcmp(got_, (want))) printf("  lot153 page:\n    want %s\n    got  %s\n", (want), got_); \
    TEST_ASSERT_EQUAL_STRING((want), got_); \
} while (0)

static int load_fixture(void) {
    static const char *const pre[] = { "tests/fixtures/lot153/", "fixtures/lot153/", "../fixtures/lot153/",
                                       "../../fixtures/lot153/", "../../../tests/fixtures/lot153/", 0 };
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

#define WANT153 "js153 req POST 1 xx true true | up echo153 text/plain abcd | gz 300 mohhdy | zip unzip153 100 hello  | " \
                "iter 4,6,8 a,b | tr true 4 0 1,2 | abort TimeoutError stop"

static void test_guest_fixture_page(void) {
    TEST_ASSERT_TRUE(load_fixture() > 0);
    g_calls = 0;
    EXPECT(g_page, WANT153);
    TEST_ASSERT_EQUAL(3, g_calls);       /* echo153, data.gz, unzip153 */
}

static void test_fixture_page_again(void) {
    TEST_ASSERT_TRUE(load_fixture() > 0);
    EXPECT(g_page, WANT153);
    EXPECT(g_page, WANT153);
}

/* a stream body reaches the network as one body; its type comes from
 * the headers only */
static void test_stream_body_upload(void) {
    EXPECT("<script>fetch('echo153', { method: 'POST', duplex: 'half', body: new Blob(['a', 'bc']).stream() })"
           ".then(r => r.text()).then(t => console.log(t))</script>",
           "echo153 None abc");
    TEST_ASSERT_EQUAL_STRING("POST http://10.0.2.2:8067/lot153/echo153 3", g_last);
    EXPECT("<script>fetch('echo153', { method: 'POST', body: new ReadableStream() }).then(() => console.log('no'), e => console.log(e.name, e.message))</script>",
           "TypeError RequestInit: duplex option is required when sending a body.");
}

/* a download through DecompressionStream, read chunk by chunk */
static void test_gzip_download_reader(void) {
    EXPECT("<script>fetch('data.gz').then(async r => { console.log(r.headers.get('content-type')); const rd = r.body.pipeThrough(new DecompressionStream('gzip')).getReader();"
           " let n = 0; for (;;) { const x = await rd.read(); if (x.done) break; n += x.value.length; } console.log(n); })</script>",
           "application/gzip|300");
}

/* a broken gzip download errors the reader with node's code */
static void test_gzip_download_wrong_format(void) {
    EXPECT("<script>fetch('data.gz').then(r => new Response(r.body.pipeThrough(new DecompressionStream('deflate'))).text())"
           ".then(t => console.log('no'), e => console.log(e.name, e.code))</script>",
           "TypeError Z_DATA_ERROR");
}

/* the three formats in a page, with a Blob as the source */
static void test_compression_formats_in_page(void) {
    EXPECT("<script>(async () => { for (const f of ['gzip', 'deflate', 'deflate-raw']) { const c = await new Response(new Blob(['page text']).stream()"
           ".pipeThrough(new CompressionStream(f))).arrayBuffer(); const t = await new Response(new Blob([c]).stream().pipeThrough(new DecompressionStream(f))).text();"
           " console.log(f, t); } })()</script>",
           "gzip page text|deflate page text|deflate-raw page text");
}

/* AbortSignal.timeout fires on the page clock */
static void test_timeout_signal(void) {
    EXPECT("<script>const s = AbortSignal.timeout(10); console.log(s.aborted); setTimeout(() => console.log(s.aborted, s.reason.name, s.reason.message), 20)</script>",
           "false|true TimeoutError signal timed out");
}

static void test_request_errors_in_page(void) {
    EXPECT("<script>try { new Request('echo153', { method: 'GET', body: 'x' }); } catch (e) { console.log(e.name, e.message); }</script>",
           "TypeError Request with GET/HEAD method cannot have body.");
    EXPECT("<script>console.log(new Request('a/b?x#f').url)</script>",
           "http://10.0.2.2:8067/lot153/a/b?x#f");
}

int main(void) {
    unity_init();
    RUN_TEST(test_guest_fixture_page);
    RUN_TEST(test_fixture_page_again);
    RUN_TEST(test_stream_body_upload);
    RUN_TEST(test_gzip_download_reader);
    RUN_TEST(test_gzip_download_wrong_format);
    RUN_TEST(test_compression_formats_in_page);
    RUN_TEST(test_timeout_signal);
    RUN_TEST(test_request_errors_in_page);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
