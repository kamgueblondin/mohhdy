/* Lot 154 (US-031): the page the guest opens in tests/scripts/
 * test_qemu_lot154.py (tests/fixtures/lot154/app.html, served by
 * scripts/lot67_web_server.py) run through wf_jspage_run on the host
 * with the guest's arena size (6 MiB), a fetch hook and an upload hook
 * that answer like the test server:
 *   GET  /lot154/nested.gz   a text of 1 050 000 bytes gzipped four times
 *   POST /lot154/count154    chunked body: "count154 chunked N BYTES SUM"
 *   POST /lot154/gunzip154   chunked gzip body: "gunzip154 chunked N LEN WORD"
 *   POST /lot154/redir307    a 307: the stream body cannot be sent again
 * The page proves the first gap of docs/lot153_plan.md (a string of
 * 100 000 pieces built with s += piece, a long DecompressionStream
 * chain) and the lot153 partials closed here (a stream body sent chunk
 * by chunk while it is read, 1.5 MiB where a whole body is bounded at
 * 1 MiB; CompressionStream output streamed; live typed iterators). The
 * upload hook checks the order of the operations (BEGIN, CHUNK..., END
 * or ABORT) and that no chunk is larger than the stream gave. Also
 * smaller page cases: the fallback without upload hook, the request
 * bound, cross-origin, a failing BEGIN, a stream error, a chunk send
 * error, non-Uint8Array chunks, the page closing during an upload. */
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

static int ends_with(const char *s, const char *t) {
    size_t a = strlen(s), b = strlen(t);
    return a >= b && strcmp(s + a - b, t) == 0;
}

/* ---- the GET routes ---- */
#define NESTED_PLAIN 1050000
static uint8_t g_na[NESTED_PLAIN + 64], g_nb[NESTED_PLAIN + 64];
static uint8_t *g_nested;
static int g_nested_len;
static int g_fetches;

static int make_nested(void) {
    uint8_t *a, *b;
    int i, n = NESTED_PLAIN, layer;
    if (g_nested) return 0;
    a = g_na;
    b = g_nb;
    for (i = 0; i < NESTED_PLAIN; i++) a[i] = (uint8_t)"mohhdy lot 154 chain\n"[i % 21];
    for (layer = 0; layer < 4; layer++) {
        int m = wf_z_compress(WF_Z_GZIP, a, n, b, NESTED_PLAIN + 64);
        uint8_t *t;
        if (m <= 0) return -1;
        n = m;
        t = a; a = b; b = t;
    }
    g_nested = a;
    g_nested_len = n;
    return 0;
}

static int hook(void *ctx, wf_jsreq_t *r) {
    (void)ctx;
    g_fetches++;
    r->status = 200;
    snprintf(r->final_url, sizeof(r->final_url), "%s", r->url);
    snprintf(r->ctype_out, sizeof(r->ctype_out), "text/plain");
    if (ends_with(r->url, "/lot154/nested.gz")) {
        if (make_nested() != 0 || g_nested_len > r->out_max) return -1;
        memcpy(r->out, g_nested, (size_t)g_nested_len);
        r->len = g_nested_len;
        snprintf(r->ctype_out, sizeof(r->ctype_out), "application/gzip");
        return 0;
    }
    if (ends_with(r->url, "/lot154/count154")) {        /* a whole body (no upload hook) */
        long sum = 0;
        int i;
        for (i = 0; i < r->body_len; i++) sum = (sum + (uint8_t)r->body[i]) % 65521;
        r->len = snprintf(r->out, (size_t)r->out_max, "count154 whole 1 %d %ld", r->body_len, sum);
        return 0;
    }
    r->status = 404;
    r->len = snprintf(r->out, (size_t)r->out_max, "not found");
    return 0;
}

/* ---- the upload hook: the server side of a chunked request ---- */
#define ZBUF (1 << 20)
static struct {
    char url[256];
    char ctype[96];
    int begins, chunks, ends, aborts, open, order_err;
    long bytes, sum, max_chunk;
    int zlen;
    int fail_begin, fail_chunk_at;
    char ops[256];              /* B, C, E, A in order (C once per 16 chunks) */
} U;

static void op(char c) {
    size_t n = strlen(U.ops);
    if (n + 1 < sizeof(U.ops)) { U.ops[n] = c; U.ops[n + 1] = 0; }
}

static uint8_t g_z[ZBUF];          /* gunzip154: the compressed body */

static void up_reset(void) { memset(&U, 0, sizeof(U)); }

static int up_hook(void *ctx, int o, wf_jsreq_t *r, const uint8_t *d, int n) {
    static uint8_t plain[2 << 20];
    int i;
    (void)ctx;
    if (o == WF_JSUP_BEGIN) {
        if (U.open) U.order_err++;
        U.begins++;
        op('B');
        if (U.fail_begin) return -1;
        snprintf(U.url, sizeof(U.url), "%s", r->url);
        snprintf(U.ctype, sizeof(U.ctype), "%s", r->ctype ? r->ctype : "None");
        U.open = 1;
        U.chunks = 0; U.bytes = 0; U.sum = 0; U.zlen = 0;
        return 0;
    }
    if (o == WF_JSUP_CHUNK) {
        if (!U.open || n <= 0) U.order_err++;
        if (U.chunks % 16 == 0) op('C');
        U.chunks++;
        if (U.fail_chunk_at && U.chunks == U.fail_chunk_at) return -1;
        U.bytes += n;
        if (n > U.max_chunk) U.max_chunk = n;
        for (i = 0; i < n; i++) U.sum = (U.sum + d[i]) % 65521;
        if (U.zlen + n <= ZBUF) { memcpy(g_z + U.zlen, d, (size_t)n); U.zlen += n; }
        return 0;
    }
    if (o == WF_JSUP_ABORT) {
        U.aborts++;
        op('A');
        U.open = 0;
        return 0;
    }
    /* END */
    if (!U.open) U.order_err++;
    U.open = 0;
    U.ends++;
    op('E');
    r->status = 200;
    snprintf(r->ctype_out, sizeof(r->ctype_out), "text/plain");
    if (ends_with(U.url, "/lot154/count154")) {
        r->len = snprintf(r->out, (size_t)r->out_max, "count154 chunked %d %ld %ld", U.chunks, U.bytes, U.sum);
        return 0;
    }
    if (ends_with(U.url, "/lot154/gunzip154")) {
        int got = 0, rc = wf_z_decompress(WF_Z_GZIP, g_z, U.zlen, plain, (int)sizeof(plain), &got);
        int w = 0;
        if (rc != WF_Z_OK) { r->status = 400; r->len = snprintf(r->out, (size_t)r->out_max, "bad gzip %d", rc); return 0; }
        while (w < got && plain[w] != ' ') w++;
        r->len = snprintf(r->out, (size_t)r->out_max, "gunzip154 chunked %d %d %.*s", U.chunks, got, w, (const char *)plain);
        return 0;
    }
    if (ends_with(U.url, "/lot154/redir307")) return -1;   /* wf_upload_finish refuses a 307 */
    r->status = 404;
    r->len = snprintf(r->out, (size_t)r->out_max, "not found");
    return 0;
}

static const char *run_with(const char *html, int with_upload) {
    int ln, i, rc;
    const char *log;
    wf_jspage_set_fetch(hook, 0);
    wf_jspage_set_upload(with_upload ? up_hook : 0, 0);
    rc = wf_jspage_run(g_arena, ARENA, html, (int)strlen(html), "http://10.0.2.2:8067/lot154/app.html", g_out,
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

static int g_bad;
static void expect(const char *html, int with_upload, const char *want) {
    const char *got = run_with(html, with_upload);
    if (strcmp(got, want)) { printf("  lot154 page:\n    want %s\n    got  %s\n", want, got); g_bad++; }
}
#define EXPECT(html, want) do { g_bad = 0; expect((html), 1, (want)); TEST_ASSERT_EQUAL(0, g_bad); } while (0)
#define EXPECT_NOUP(html, want) do { g_bad = 0; expect((html), 0, (want)); TEST_ASSERT_EQUAL(0, g_bad); } while (0)

static int load_fixture(void) {
    static const char *const pre[] = { "tests/fixtures/lot154/", "fixtures/lot154/", "../fixtures/lot154/",
                                       "../../fixtures/lot154/", "../../../tests/fixtures/lot154/", 0 };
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

#define WANT154 "warn: fetch: network error: http://10.0.2.2:8067/lot154/redir307|" \
                "warn: fetch: the upload was aborted: http://10.0.2.2:8067/lot154/count154|" \
                "js154 cat 200000 p8p9 | chain 4 1050000 true \"chain\\n\" | up3 count154 chunked 24 1572864 true | " \
                "zup gunzip154 chunked true true line | r307 TypeError | abort AbortError | typed 1249925002"

static void test_guest_fixture_page(void) {
    TEST_ASSERT_TRUE(load_fixture() > 0);
    up_reset();
    g_fetches = 0;
    EXPECT(g_page, WANT154);
    TEST_ASSERT_EQUAL(1, g_fetches);          /* nested.gz; the four uploads went through the upload hook */
    TEST_ASSERT_EQUAL(4, U.begins);
    TEST_ASSERT_EQUAL(3, U.ends);             /* count154, gunzip154, redir307 */
    TEST_ASSERT_EQUAL(1, U.aborts);           /* the aborted one: no END, no last chunk */
    TEST_ASSERT_EQUAL(0, U.order_err);
    TEST_ASSERT_EQUAL(0, U.open);
    TEST_ASSERT_TRUE(U.max_chunk <= 65536);
    TEST_ASSERT_EQUAL(4, g_st.net_uploads);
    TEST_ASSERT_TRUE(g_st.net_up_chunks > 24 + 2);
    TEST_ASSERT_EQUAL_STRING("BCCEBCEBCEBCA", U.ops);
}

static void test_fixture_page_twice(void) {
    TEST_ASSERT_TRUE(load_fixture() > 0);
    up_reset();
    EXPECT(g_page, WANT154);
    up_reset();
    EXPECT(g_page, WANT154);
    TEST_ASSERT_EQUAL(0, U.order_err);
}

/* each chunk goes out when the stream gives it, before the next pull */
static void test_chunks_leave_as_read(void) {
    up_reset();
    EXPECT("<script>let k = 0; const seen = []; const s = new ReadableStream({ pull(c) { seen.push(globalThis.__n = k); if (k === 3) c.close(); else c.enqueue(new Uint8Array([k++, 1])); } });"
           "fetch('count154', { method: 'POST', duplex: 'half', body: s }).then(r => r.text()).then(t => console.log(t, seen.join()))</script>",
           "count154 chunked 3 6 6 0,1,2,3");
    TEST_ASSERT_EQUAL_STRING("None", U.ctype);
    TEST_ASSERT_EQUAL_STRING("http://10.0.2.2:8067/lot154/count154", U.url);
    TEST_ASSERT_EQUAL(2, U.max_chunk);
    TEST_ASSERT_EQUAL_STRING("BCE", U.ops);
}

/* an empty chunk sends nothing (it would end the chunked body); the type comes from the headers */
static void test_empty_chunks_and_type(void) {
    up_reset();
    EXPECT("<script>const s = new ReadableStream({ start(c) { c.enqueue(new Uint8Array(0)); c.enqueue(new Uint8Array([7])); c.enqueue(new Uint8Array(0)); c.close(); } });"
           "fetch('count154', { method: 'POST', duplex: 'half', body: s, headers: { 'Content-Type': 'text/x-test' } }).then(r => r.text()).then(t => console.log(t))</script>",
           "count154 chunked 1 1 7");
    TEST_ASSERT_EQUAL_STRING("text/x-test", U.ctype);
}

/* without an upload hook a stream body is read whole first (Lot 153 path, 1 MiB bound) */
static void test_fallback_without_hook(void) {
    up_reset();
    EXPECT_NOUP("<script>fetch('count154', { method: 'POST', duplex: 'half', body: new Blob(['ab', 'c']).stream() }).then(r => r.text()).then(t => console.log(t))</script>",
                "count154 whole 1 3 294");
    TEST_ASSERT_EQUAL(0, U.begins);
    EXPECT_NOUP("<script>let k = 0; const s = new ReadableStream({ pull(c) { if (k++ === 20) c.close(); else c.enqueue(new Uint8Array(65536)); } });"
                "fetch('count154', { method: 'POST', duplex: 'half', body: s }).then(() => console.log('no'), e => console.log(e.name, e.cause.name, e.cause.message))</script>",
                "warn: fetch: the request body stream errored|TypeError RangeError the body is larger than the guest keeps (1 MiB)");
}

/* the same 20 x 64 KiB body goes out with the hook */
static void test_over_whole_bound_with_hook(void) {
    up_reset();
    EXPECT("<script>let k = 0; const s = new ReadableStream({ pull(c) { if (k++ === 20) c.close(); else c.enqueue(new Uint8Array(65536).fill(1)); } });"
           "fetch('count154', { method: 'POST', duplex: 'half', body: s }).then(r => r.text()).then(t => console.log(t))</script>",
           "count154 chunked 20 1310720 300");
    TEST_ASSERT_EQUAL(1310720, (int)U.bytes);
}

/* a stream that errors: the connection closes without the last chunk */
static void test_stream_error_aborts(void) {
    up_reset();
    EXPECT("<script>let k = 0; const s = new ReadableStream({ pull(c) { if (k++ === 2) c.error(new Error('gone')); else c.enqueue(new Uint8Array([1])); } });"
           "fetch('count154', { method: 'POST', duplex: 'half', body: s }).then(() => console.log('no'), e => console.log(e.name, e.message, e.cause.message))</script>",
           "warn: fetch: the streamed request body failed: http://10.0.2.2:8067/lot154/count154|TypeError Failed to fetch gone");
    TEST_ASSERT_EQUAL_STRING("BCA", U.ops);
    TEST_ASSERT_EQUAL(0, U.open);
}

/* a chunk that is not a Uint8Array cancels the stream */
static void test_non_bytes_chunk(void) {
    up_reset();
    EXPECT("<script>let cancelled = ''; const s = new ReadableStream({ start(c) { c.enqueue('text'); }, cancel(r) { cancelled = r.message; } });"
           "fetch('count154', { method: 'POST', duplex: 'half', body: s }).then(() => console.log('no'), e => console.log(e.name, e.cause.message, cancelled))</script>",
           "warn: fetch: the streamed request body failed: http://10.0.2.2:8067/lot154/count154|TypeError Received non-Uint8Array chunk Received non-Uint8Array chunk");
    TEST_ASSERT_EQUAL_STRING("BA", U.ops);
}

/* the network fails in the middle of the body */
static void test_chunk_send_error(void) {
    up_reset();
    U.fail_chunk_at = 2;
    EXPECT("<script>let k = 0, cancelled = 0; const s = new ReadableStream({ pull(c) { c.enqueue(new Uint8Array([k++])); }, cancel() { cancelled = 1; } });"
           "fetch('count154', { method: 'POST', duplex: 'half', body: s }).then(() => console.log('no'), e => console.log(e.name, e.cause.message, cancelled, k < 5))</script>",
           "warn: fetch: the streamed request body failed: http://10.0.2.2:8067/lot154/count154|TypeError network error while sending the body 1 true");
    TEST_ASSERT_EQUAL(1, U.aborts);
    TEST_ASSERT_EQUAL(0, U.ends);
}

/* the hook refuses to open (no server): the fetch fails, the stream is not read */
static void test_begin_fails(void) {
    up_reset();
    U.fail_begin = 1;
    EXPECT("<script>let pulls = 0; const s = new ReadableStream({ pull(c) { pulls++; c.enqueue(new Uint8Array([1])); } });"
           "fetch('count154', { method: 'POST', duplex: 'half', body: s }).then(() => console.log('no'), e => console.log(e.name, e.message, s.locked))</script>",
           "warn: fetch: network error: http://10.0.2.2:8067/lot154/count154|TypeError Failed to fetch false");
    TEST_ASSERT_EQUAL(1, U.begins);
    TEST_ASSERT_EQUAL(0, U.chunks);
}

/* same origin only, as for every guest fetch */
static void test_cross_origin_refused(void) {
    up_reset();
    EXPECT("<script>fetch('http://other.test/x', { method: 'POST', duplex: 'half', body: new Blob(['a']).stream() }).then(() => console.log('no'), e => console.log(e.name))</script>",
           "warn: fetch: cross-origin request refused (no CORS in the guest): http://other.test/x|TypeError");
    TEST_ASSERT_EQUAL(0, U.begins);
}

/* two streamed uploads at once: the second is read whole (one session) */
static void test_second_upload_while_open(void) {
    up_reset();
    EXPECT("<script>let k = 0; const s = new ReadableStream({ pull(c) { if (k++ === 3) c.close(); else c.enqueue(new Uint8Array([2])); } });"
           "const a = fetch('count154', { method: 'POST', duplex: 'half', body: s }).then(r => r.text());"
           "const b = fetch('count154', { method: 'POST', duplex: 'half', body: new Blob(['zz']).stream() }).then(r => r.text());"
           "Promise.all([a, b]).then(v => console.log(v.join(' / ')))</script>",
           "count154 chunked 3 3 6 / count154 whole 1 2 244");
}

/* an abort before the fetch: no request at all */
static void test_abort_before(void) {
    up_reset();
    EXPECT("<script>const c = new AbortController(); c.abort(); fetch('count154', { method: 'POST', duplex: 'half', body: new Blob(['a']).stream(), signal: c.signal })"
           ".then(() => console.log('no'), e => console.log(e.name))</script>",
           "AbortError");
    TEST_ASSERT_EQUAL(0, U.begins);
}

/* the page goes away in the middle of an upload: the hook is told to abort */
static void test_page_close_aborts(void) {
    up_reset();
    EXPECT("<script>const s = new ReadableStream({ start(c) { c.enqueue(new Uint8Array([1])); } });"
           "fetch('count154', { method: 'POST', duplex: 'half', body: s }); console.log('sent')</script>",
           "sent");
    TEST_ASSERT_EQUAL(1, U.open);
    wf_jspage_set_upload(up_hook, 0);       /* the shell sets the hook again for the next page */
    TEST_ASSERT_EQUAL(1, U.aborts);
    TEST_ASSERT_EQUAL(0, U.open);
    up_reset();
    EXPECT("<script>const s = new ReadableStream({ start(c) { c.enqueue(new Uint8Array([1])); } });"
           "fetch('count154', { method: 'POST', duplex: 'half', body: s }); console.log('again')</script>",
           "again");
    wf_jspage_close();
    TEST_ASSERT_EQUAL(1, U.aborts);
    TEST_ASSERT_EQUAL(0, U.open);
}

/* the 16-request bound counts uploads too */
static void test_request_bound(void) {
    up_reset();
    EXPECT("<script>(async () => { let ok = 0, bad = 0; for (let i = 0; i < 18; i++) { try { await (await fetch('count154', { method: 'POST', duplex: 'half', body: new Blob(['q']).stream() })).text(); ok++; } catch (e) { bad++; } }"
           " console.log(ok, bad); })()</script>",
           "warn: fetch: request bound reached: http://10.0.2.2:8067/lot154/count154|"
           "warn: fetch: request bound reached: http://10.0.2.2:8067/lot154/count154|16 2");
    TEST_ASSERT_EQUAL(16, U.begins);
    TEST_ASSERT_EQUAL(1, g_st.truncated);
}

int main(void) {
    unity_init();
    RUN_TEST(test_guest_fixture_page);
    RUN_TEST(test_fixture_page_twice);
    RUN_TEST(test_chunks_leave_as_read);
    RUN_TEST(test_empty_chunks_and_type);
    RUN_TEST(test_fallback_without_hook);
    RUN_TEST(test_over_whole_bound_with_hook);
    RUN_TEST(test_stream_error_aborts);
    RUN_TEST(test_non_bytes_chunk);
    RUN_TEST(test_chunk_send_error);
    RUN_TEST(test_begin_fails);
    RUN_TEST(test_cross_origin_refused);
    RUN_TEST(test_second_upload_while_open);
    RUN_TEST(test_abort_before);
    RUN_TEST(test_page_close_aborts);
    RUN_TEST(test_request_bound);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
