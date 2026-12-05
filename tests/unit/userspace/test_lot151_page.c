/* Lot 151 (US-031): the page side of streams and FormData: Response.body
 * and a ReadableStream as a Response body (wf_jsnet.c), Response.formData
 * and FormData with File values (wf_jsapi.c), run through wf_jspage_run.
 *
 * The tables compare the console lines joined with '|' with what node
 * v24 (undici's Response and FormData) prints for the same script:
 * FormData entries (a Blob becomes a File named "blob" or the filename,
 * a File keeps its name), the iterators, a FormData body read back with
 * formData(), urlencoded and hand-written multipart bodies, the parse
 * errors, body as a stream (bodyUsed follows the reader), a stream body
 * read with text/json/arrayBuffer/bytes, clone() as a tee, a locked or
 * disturbed stream refused as a body, an errored stream, a null body.
 * The C tests pin the guest's multipart encoding (its fixed boundary)
 * and a FormData sent with fetch and parsed back. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsdom.h"

#define ARENA (6u * 1024u * 1024u)
static unsigned char g_arena[ARENA] __attribute__((aligned(16)));
static char g_out[128 * 1024];
static char g_log[16 * 1024];
static char g_src[16 * 1024];
static wf_jspage_stats_t g_st;

/* the page's console log (lines joined with '|'), without the trailing newline */
static const char *run(const char *html) {
    int ln, i, rc;
    const char *log;
    rc = wf_jspage_run(g_arena, ARENA, html, (int)strlen(html), "http://10.0.2.2:8067/lot151/page.html", g_out,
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
    if (strcmp(got_, (want))) printf("  lot151 page:\n    want %s\n    got  %s\n", (want), got_); \
    TEST_ASSERT_EQUAL_STRING((want), got_); \
} while (0)

typedef struct { const char *src, *want; } acase_t;

static void run_cases(const acase_t *c) {
    int i;
    for (i = 0; c[i].src; i++) {
        snprintf(g_src, sizeof(g_src), "<script>%s</script>", c[i].src);
        EXPECT(g_src, c[i].want);
    }
}

static const acase_t k_page_formdata[] = {
    { "const fd = new FormData(); fd.append('a', '1'); fd.append('f', new Blob(['xyz'], {type:'text/x'})); fd.append('g"
      "', new Blob(['q']), 'name.txt'); fd.append('h', new File(['p'], 'orig.bin', {type:'a/b'}), 'over.bin'); "
      "fd.set('a', 2); console.log([...fd.keys()].join(), fd.get('a'), typeof fd.get('a'), fd.get('f').name, fd.get('f'"
      ").type, fd.get('f') instanceof File, fd.get('g').name, fd.get('g').type, fd.get('h').name, fd.get('h').type)",
      "a,f,g,h 2 string blob text/x true name.txt  over.bin a/b" },
    { "const fd = new FormData(); const f = new File(['k'], 'keep.txt'); fd.append('x', f); console.log(fd.get('x') "
      "=== f, fd.has('x', 'zz'), typeof fd[Symbol.iterator], fd[Symbol.iterator] === fd.entries, [...fd].length, "
      "fd.getAll('x').length); fd.delete('x', 'other'); console.log(fd.has('x'))",
      "true true function true 1 1|false" },
    { "const fd = new FormData(); try { fd.append('a', 'x', 'n') } catch (e) { console.log(e.name) } fd.append('a', "
      "1); fd.append('b', new Blob(['y'])); for (const [k, v] of fd) console.log(k, typeof v); fd.forEach((v, k) "
      "=> console.log('fe', k, typeof v)); console.log([...fd.values()].length, [...fd.entries()].map(e => e[0]).join()"
      ")",
      "TypeError|a string|b object|fe a string|fe b object|2 a,b" },
    { "const p = new URLSearchParams('a=1&b=2'); console.log([...p].map(e => e.join('=')).join('&'), typeof p[Symbol.it"
      "erator], [...p.keys()].join())",
      "a=1&b=2 function a,b" },
    { 0, 0 }
};

static const acase_t k_page_response[] = {
    { "(async () => { const fd = new FormData(); fd.append('a', '2'); fd.append('f', new Blob(['xyz'], {type:'text/x'})"
      "); fd.append('g', new Blob(['q']), 'name.txt'); const r = new Response(fd); console.log(r.headers.get('content-t"
      "ype').slice(0, 30)); const back = await r.formData(); for (const [k, v] of back) console.log(k, typeof v, "
      "v instanceof File ? v.name + ':' + v.type + ':' + await v.text() : v) })()",
      "multipart/form-data; boundary=|a string 2|f object blob:text/x:xyz|g object name.txt:application/octet-stream:q" },
    { "(async () => { const u = await new Response('a=1&b=%20x+y&a=3&c=%C3%A9', {headers:{'content-type':'application/x"
      "-www-form-urlencoded'}}).formData(); console.log([...u].join('|')) })()",
      "a,1|b, x y|a,3|c,\303\251" },
    { "(async () => { try { await new Response('x', {headers:{'content-type':'text/plain'}}).formData() } catch "
      "(e) { console.log(e.name, e.message) } try { await new Response('garbage', {headers:{'content-type':'multipart/f"
      "orm-data; boundary=zz'}}).formData() } catch (e) { console.log(e.name, e.message) } })()",
      "TypeError Content-Type was not one of \"multipart/form-data\" or \"application/x-www-form-urlencoded\".|TypeErro"
      "r Failed to parse body as FormData." },
    { "(async () => { const m = '--zz\\r\\nContent-Disposition: form-data; name=\"x\"\\r\\n\\r\\nhello\\r\\n--zz\\r\\nC"
      "ontent-Disposition: form-data; name=\"up\"; filename=\"a.txt\"\\r\\nContent-Type: text/csv\\r\\n\\r\\n1,2\\r\\n-"
      "-zz\\r\\nContent-Disposition: form-data; name=\"nf\"; filename=\"b\"\\r\\n\\r\\nB\\r\\n--zz--\\r\\n'; const "
      "p = await new Response(m, {headers:{'content-type':'multipart/form-data; boundary=zz'}}).formData(); for "
      "(const [k, v] of p) console.log(k, typeof v === 'string' ? v : v.name + ':' + v.type + ':' + v.size) })()",
      "x hello|up a.txt:text/csv:3|nf b:text/plain:1" },
    { "(async () => { const m = '--\"q\"\\r\\nContent-Disposition: form-data; name=\"a%22b\"\\r\\n\\r\\nl1\\r\\nl2\\r\\"
      "n--\"q\"--'; const p = await new Response(m, {headers:{'content-type':'multipart/form-data; boundary=\"\\\\\"q\\"
      "\\\"\"'}}).formData().catch(e => e.name); console.log(p instanceof FormData ? JSON.stringify([...p]) : p) "
      "})()",
      "[[\"a\\\"b\",\"l1\\r\\nl2\"]]" },
    { "(async () => { const r2 = new Response('abc'); console.log(r2.body instanceof ReadableStream, r2.bodyUsed, "
      "new Response().body, new Response(null).body); const rd = r2.body.getReader(); console.log(r2.bodyUsed); "
      "const c = await rd.read(); console.log(c.value.length, r2.bodyUsed); try { await r2.text() } catch (e) { "
      "console.log(e.name) } })()",
      "true false null null|false|3 true|TypeError" },
    { "(async () => { const r3 = new Response(new ReadableStream({ start(c) { c.enqueue(new TextEncoder().encode('he'))"
      "; c.enqueue(new Uint8Array([108, 108, 111])); c.close() } })); console.log(r3.headers.get('content-type'), "
      "r3.bodyUsed); console.log(await r3.text(), r3.bodyUsed) })()",
      "null false|hello true" },
    { "(async () => { const r4 = new Response(new ReadableStream({ start(c) { c.enqueue('str'); c.close() } })); "
      "try { await r4.text() } catch (e) { console.log(e.name, e.message) } })()",
      "TypeError Received non-Uint8Array chunk" },
    { "(async () => { const r5 = new Response('xy'); const r6 = r5.clone(); console.log(await r5.text(), await "
      "r6.text()); const r7 = new Response('zz'); r7.body; const r8 = r7.clone(); console.log(await r8.text(), "
      "await r7.text()) })()",
      "xy xy|zz zz" },
    { "(async () => { const s = new ReadableStream(); s.getReader(); try { new Response(s) } catch (e) { console.log(e."
      "name) } const r9 = new Response(new Blob(['B'])); console.log((await r9.body.getReader().read()).value.length) "
      "})()",
      "TypeError|1" },
    { "(async () => { const ra = new Response('q'); ra.text(); try { ra.body.getReader() } catch (e) { console.log(e.na"
      "me) } console.log(ra.body.locked, ra.bodyUsed) })()",
      "TypeError|true true" },
    { "(async () => { const r = new Response(new ReadableStream({ start(c) { c.enqueue(new Uint8Array([123, 34, "
      "97, 34, 58, 49, 125])); c.close() } })); console.log(JSON.stringify(await r.json())); const b = await new "
      "Response(new Blob(['abc'])).body.pipeThrough(new TextDecoderStream()).getReader().read(); console.log(b.value) "
      "})()",
      "{\"a\":1}|abc" },
    { "(async () => { const r = new Response(new ReadableStream({ start(c) { c.enqueue(new Uint8Array([1, 2])); "
      "c.close() } })); const c = r.clone(); console.log((await r.arrayBuffer()).byteLength, (await c.bytes()).join()) "
      "})()",
      "2 1,2" },
    { "(async () => { const r = new Response(new ReadableStream({ start(c) { c.error(new Error('bad')) } })); try "
      "{ await r.text() } catch (e) { console.log(e.message, r.bodyUsed) } })()",
      "bad true" },
    { "(async () => { const r = new Response(null, { status: 204 }); console.log(r.body, r.bodyUsed, await r.text()) "
      "})()",
      "null false " },
    { 0, 0 }
};

static void test_against_node(void) {
    run_cases(k_page_formdata);
    run_cases(k_page_response);
}

/* the request hook: answers the body it got with the request's type */
static int echo_body(void *ctx, wf_jsreq_t *r) {
    int n = r->body ? r->body_len : 0;
    (void)ctx;
    if (n > r->out_max) n = r->out_max;
    if (n) memcpy(r->out, r->body, (size_t)n);
    r->len = n;
    r->status = 200;
    r->truncated = 0;
    snprintf(r->ctype_out, sizeof(r->ctype_out), "%s", r->ctype ? r->ctype : "text/plain");
    snprintf(r->final_url, sizeof(r->final_url), "%s", r->url);
    return 0;
}

/* the guest's multipart body: the fixed boundary, CRLF line ends, the
 * escapes of a name and a filename, a File part with its type */
static void test_multipart_encoding(void) {
    EXPECT("<script>"
           "var f=new FormData();f.append('a\\nb','l1\\nl2\\rl3\\r\\nl4');f.append('q',new File(['z'],'a\"b\\nc.txt'));"
           "f.append('t',new Blob(['T'],{type:'text/x'}));"
           "var r=new Response(f);console.log(r.headers.get('content-type'));"
           "r.text().then(function(t){console.log(JSON.stringify(t));});"
           "</script>",
           "multipart/form-data; boundary=----mohhdyFormBoundary114|"
           "\"------mohhdyFormBoundary114\\r\\nContent-Disposition: form-data; name=\\\"a%0D%0Ab\\\"\\r\\n\\r\\nl1\\r\\nl2\\r\\nl3\\r\\nl4\\r\\n"
           "------mohhdyFormBoundary114\\r\\nContent-Disposition: form-data; name=\\\"q\\\"; filename=\\\"a%22b%0Ac.txt\\\"\\r\\n"
           "Content-Type: application/octet-stream\\r\\n\\r\\nz\\r\\n"
           "------mohhdyFormBoundary114\\r\\nContent-Disposition: form-data; name=\\\"t\\\"; filename=\\\"blob\\\"\\r\\n"
           "Content-Type: text/x\\r\\n\\r\\nT\\r\\n------mohhdyFormBoundary114--\\r\\n\"");
}

/* a FormData with a binary File goes out with fetch and parses back */
static void test_fetch_form_round_trip(void) {
    wf_jspage_set_fetch(echo_body, 0);
    EXPECT("<script>"
           "var f=new FormData();f.append('n','caf\\u00e9');f.append('bin',new File([new Uint8Array([0,255,13,10,45,45])],'b.dat',{type:'application/x-b'}));"
           "fetch('/echo',{method:'POST',body:f}).then(function(r){return r.formData();}).then(function(g){"
           "var b=g.get('bin');console.log(g.get('n'),b.name,b.type,b.size);return b.bytes();})"
           ".then(function(y){console.log(y.join());}).catch(function(e){console.log('err',e.name,e.message);});"
           "</script>",
           "caf\303\251 b.dat application/x-b 6|0,255,13,10,45,45");
    wf_jspage_set_fetch(0, 0);
}

/* a fetched answer has a body stream; 204 has a null body */
static void test_fetched_body_stream(void) {
    wf_jspage_set_fetch(echo_body, 0);
    EXPECT("<script>"
           "fetch('/echo',{method:'POST',body:'chunk'}).then(function(r){var rd=r.body.getReader();"
           "return rd.read().then(function(c){console.log(c.value.length,r.bodyUsed);return rd.read();});})"
           ".then(function(e){console.log(e.done);});"
           "</script>",
           "5 true|true");
    wf_jspage_set_fetch(0, 0);
}

/* the part bound of the parser */
static void test_form_part_bound(void) {
    EXPECT("<script>"
           "var s='';for(var i=0;i<257;i++)s+='--b\\r\\nContent-Disposition: form-data; name=\"k\"\\r\\n\\r\\nv\\r\\n';s+='--b--';"
           "new Response(s,{headers:{'content-type':'multipart/form-data; boundary=b'}}).formData()"
           ".then(function(){console.log('no');},function(e){console.log(e.name);});"
           
           "new Response(s.slice(s.indexOf('--b',4)),{headers:{'content-type':'multipart/form-data; boundary=b'}}).formData()"
           ".then(function(g){console.log(g.getAll('k').length);});"
           "</script>",
           "RangeError|256");
}

/* the page the guest opens in tests/scripts/test_qemu_lot151.py
 * (tests/fixtures/lot151/app.html, served by scripts/lot67_web_server.py)
 * gives the same line on the host; node prints the same line for the
 * script (with a stub document) */
static char g_page[16 * 1024];
static void test_guest_fixture_page(void) {
    static const char *const pre[] = { "tests/fixtures/lot151/", "fixtures/lot151/", "../fixtures/lot151/",
                                       "../../fixtures/lot151/", "../../../tests/fixtures/lot151/", 0 };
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
    TEST_ASSERT_TRUE(n > 0);
    EXPECT(g_page, "js151 stream A%2B%C3%89B blob xyz true false form v1 a.txt 2 x y hmac f7bc83f4 gcm 22 mohhdy "
                   "tz 8 AM EDT 14:00 17:30");
}

int main(void) {
    unity_init();
    RUN_TEST(test_against_node);
    RUN_TEST(test_multipart_encoding);
    RUN_TEST(test_fetch_form_round_trip);
    RUN_TEST(test_fetched_body_stream);
    RUN_TEST(test_form_part_bound);
    RUN_TEST(test_guest_fixture_page);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
