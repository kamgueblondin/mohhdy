/* Lot 153 (US-031): CompressionStream and DecompressionStream
 * (wf_jsstream.c over the DEFLATE codec of wf_deflate.c) on the host:
 * the three formats, node's construction and receiver errors, chunk
 * types, the Z_DATA_ERROR / Z_BUF_ERROR / trailing junk errors, a
 * decompressor that gives output before the input ends, and pipe
 * chains. Each test is written by hand; the expected console lines were
 * checked against node v24.22.1. Kept difference: a write with no reader
 * waits for one (the readable side has a high water mark of 0, as the
 * Compression Standard's TransformStream), where node takes it at once. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsi.h"

#define ARENA (3u * 1024u * 1024u)
static unsigned char g_mem[ARENA];
static js_vm_t g_vm;
static char g_out[8192];

static void fresh(void) { TEST_ASSERT_EQUAL(0, js_init(&g_vm, g_mem, ARENA)); }

/* the console lines joined with '|', "!error" after an uncaught throw */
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

#define CHECK(src, want) do { fresh(); TEST_ASSERT_EQUAL_STRING((want), run(src)); } while (0)
/* a try wrapper: the error class and message, or the value */
#define TRY "const t = f => { try { return f(); } catch (e) { return e.constructor.name + ': ' + e.message; } };"

/* collect(readable) to one Uint8Array, pipe(format, class, ...chunks),
 * the UTF-8 helpers and code(promise): "ok <text>" or the error */
#define ZPRE "const collect = async rs => { const r = rs.getReader(), parts = []; let n = 0; for (;;) { const x = await r.re" \
    "ad(); if (x.done) break; parts.push(x.value); n += x.value.length; } const o = new Uint8Array(n); let k = 0; f" \
    "or (const p of parts) { o.set(p, k); k += p.length; } return o; }; const pipe = (fmt, cls, ...chunks) => { con" \
    "st s = new cls(fmt), w = s.writable.getWriter(); for (const c of chunks) w.write(c).catch(() => {}); w.close()" \
    ".catch(() => {}); return collect(s.readable); }; const enc = s => new TextEncoder().encode(s), dec = b => new " \
    "TextDecoder().decode(b); const code = p => p.then(x => 'ok ' + dec(x), e => e.constructor.name + ' ' + e.code " \
    "+ ' [' + e.message + ']');"

static void test_zip_ctor(void) {
    CHECK(TRY " console.log(t(() => new CompressionStream('zip'))); console.log(t(() => new DecompressionStream())); console."
          "log(t(() => CompressionStream('gzip')))",
          "TypeError: Failed to construct 'CompressionStream': 1st argument 'zip' is not a valid enum value of type Compr"
          "essionFormat.|TypeError: Failed to construct 'DecompressionStream': 1st argument 'undefined' is not a valid en"
          "um value of type CompressionFormat.|TypeError: Class constructor CompressionStream cannot be invoked without '"
          "new'");
    CHECK(TRY " console.log(t(() => new DecompressionStream('br'))); console.log(t(() => new CompressionStream('GZIP'))); con"
          "sole.log(typeof new CompressionStream({ toString() { return 'deflate'; } }))",
          "TypeError: Failed to construct 'DecompressionStream': 1st argument 'br' is not a valid enum value of type Comp"
          "ressionFormat.|TypeError: Failed to construct 'CompressionStream': 1st argument 'GZIP' is not a valid enum val"
          "ue of type CompressionFormat.|object");
    CHECK("const c = new CompressionStream('gzip'); console.log(Object.prototype.toString.call(c), c.readable.constructor"
          ".name, c.writable.constructor.name, Object.getOwnPropertyNames(CompressionStream.prototype).join(), Compressio"
          "nStream.length, DecompressionStream.length)",
          "[object CompressionStream] ReadableStream WritableStream constructor,readable,writable 1 1");
    CHECK("console.log(String(new DecompressionStream('deflate-raw')), Object.getPrototypeOf(CompressionStream.prototype)"
          " === Object.prototype, CompressionStream.name, typeof DecompressionStream)",
          "[object DecompressionStream] true CompressionStream function");
}

static void test_zip_getters(void) {
    CHECK(TRY " const g = Object.getOwnPropertyDescriptor(CompressionStream.prototype, 'readable').get; console.log(t(() => g"
          ".call({}))); console.log(t(() => g.call(new DecompressionStream('gzip'))))",
          "TypeError: Cannot read private member #transform from an object whose class did not declare it|TypeError: Cann"
          "ot read private member #transform from an object whose class did not declare it");
    CHECK("const c = new DecompressionStream('gzip'); console.log(c.readable === c.readable, c.writable === c.writable, c"
          ".readable.locked, c.writable.locked)",
          "true true false false");
}

static void test_zip_roundtrip(void) {
    CHECK(ZPRE " (async () => { for (const f of ['gzip', 'deflate', 'deflate-raw']) { const c = await pipe(f, CompressionStrea"
          "m, enc('hello hello hello hello')); console.log(f, Array.from(c.slice(0, 2)).join(), dec(await pipe(f, Decompr"
          "essionStream, c))); } })()",
          "gzip 31,139 hello hello hello hello|deflate 120,156 hello hello hello hello|deflate-raw 203,72 hello hello hel"
          "lo hello");
    CHECK(ZPRE " (async () => { const c = await pipe('gzip', CompressionStream, new Uint8Array(0)); console.log(c.length, Arra"
          "y.from(c).join()); console.log(Array.from(await pipe('deflate', CompressionStream)).join(), Array.from(await p"
          "ipe('deflate-raw', CompressionStream)).join()) })()",
          "20 31,139,8,0,0,0,0,0,0,3,3,0,0,0,0,0,0,0,0,0|120,156,3,0,0,0,0,1 3,0");
    CHECK(ZPRE " (async () => { const c = await pipe('deflate', CompressionStream, 'str', ' ok', new Uint8Array([33])); consol"
          "e.log(dec(await pipe('deflate', DecompressionStream, c))) })()",
          "str ok!");
    CHECK(ZPRE " (async () => { const b = new Uint8Array(6000); for (let i = 0; i < b.length; i++) b[i] = 97 + (i % 7); const "
          "c = await pipe('gzip', CompressionStream, b); const d = await pipe('gzip', DecompressionStream, c.subarray(0, "
          "5), c.subarray(5, 11), c.subarray(11)); console.log(c.length < 200, d.length, d.every((x, i) => x === 97 + (i "
          "% 7))) })()",
          "true 6000 true");
}

static void test_zip_decode_node(void) {
    CHECK(ZPRE " const one = new Uint8Array([31,139,8,0,0,0,0,0,0,3,203,72,205,201,201,7,0,134,166,16,54,5,0,0,0]); (async () "
          "=> { console.log(await code(pipe('gzip', DecompressionStream, one))); console.log(await code(pipe('deflate-raw"
          "', DecompressionStream, one.subarray(10, 17)))); console.log(await code(pipe('deflate', DecompressionStream, n"
          "ew Uint8Array([120,156,203,72,205,201,201,7,0,6,44,2,21])))) })()",
          "ok hello|ok hello|ok hello");
    CHECK(ZPRE " const gn = new Uint8Array([31,139,8,8,0,0,0,0,0,3,104,46,116,120,116,0,203,72,205,201,201,7,0,134,166,16,54,5"
          ",0,0,0]); (async () => console.log(await code(pipe('gzip', DecompressionStream, gn))))()",
          "ok hello");
    CHECK(ZPRE " const one = new Uint8Array([31,139,8,0,0,0,0,0,0,3,203,72,205,201,201,7,0,134,166,16,54,5,0,0,0]); (async () "
          "=> console.log(dec(await pipe('gzip', DecompressionStream, one.buffer.slice(0, 10), new DataView(one.buffer, 1"
          "0)))))()",
          "hello");
}

static void test_zip_errors(void) {
    CHECK(ZPRE " (async () => { console.log(await code(pipe('gzip', DecompressionStream, new Uint8Array([1,2,3,4])))); console"
          ".log(await code(pipe('deflate', DecompressionStream, new Uint8Array([1,2,3,4])))); console.log(await code(pipe"
          "('deflate-raw', DecompressionStream, new Uint8Array([255,255,255])))) })()",
          "TypeError Z_DATA_ERROR []|TypeError Z_DATA_ERROR []|TypeError Z_DATA_ERROR []");
    CHECK(ZPRE " const one = [31,139,8,0,0,0,0,0,0,3,203,72,205,201,201,7,0,134,166,16,54,5,0,0,0]; (async () => { console.log"
          "(await code(pipe('gzip', DecompressionStream, new Uint8Array(one.slice(0, 17))))); console.log(await code(pipe"
          "('gzip', DecompressionStream, new Uint8Array(0)))); const bad = one.slice(); bad[20] = 55; console.log(await c"
          "ode(pipe('gzip', DecompressionStream, new Uint8Array(bad)))) })()",
          "TypeError Z_BUF_ERROR []|TypeError Z_BUF_ERROR []|TypeError Z_DATA_ERROR []");
    CHECK(ZPRE " const one = [31,139,8,0,0,0,0,0,0,3,203,72,205,201,201,7,0,134,166,16,54,5,0,0,0]; (async () => { console.log"
          "(await code(pipe('gzip', DecompressionStream, new Uint8Array(one.concat(one))))); console.log(await code(pipe("
          "'deflate-raw', DecompressionStream, new Uint8Array([203,72,205,201,201,7,0,1])))) })()",
          "TypeError ERR_TRAILING_JUNK_AFTER_STREAM_END [Trailing junk found after the end of the compressed stream]|Type"
          "Error ERR_TRAILING_JUNK_AFTER_STREAM_END [Trailing junk found after the end of the compressed stream]");
    CHECK(ZPRE " const dz = b => code(pipe('deflate', DecompressionStream, new Uint8Array(b))); (async () => console.log(await"
          " dz([0x78,0x9d,1,2]), '/', await dz([0x78]), '/', await dz([0x08,0x1d]), '/', await dz([120,156,203,72,205,201"
          ",201,7,0,6,44,2,22])))()",
          "TypeError Z_DATA_ERROR [] / TypeError Z_BUF_ERROR [] / TypeError Z_BUF_ERROR [] / TypeError Z_DATA_ERROR []");
}

static void test_zip_chunk_types(void) {
    CHECK("const c = new CompressionStream('gzip'), w = c.writable.getWriter(); const r = c.readable.getReader().read().c"
          "atch(e => 'R:' + e.message); w.write(5).then(() => 'ok', e => 'W:' + e.constructor.name + ':' + e.message).the"
          "n(async x => console.log(x, '|', await r))",
          "W:TypeError:The \"chunk\" argument must be of type string or an instance of Buffer, TypedArray, or DataView. R"
          "eceived type number (5) | R:The \"chunk\" argument must be of type string or an instance of Buffer, TypedArray"
          ", or DataView. Received type number (5)");
    CHECK("const c = new CompressionStream('deflate'), w = c.writable.getWriter(); c.readable.getReader().read().catch(()"
          " => {}); w.write({}).catch(e => console.log(e.message)).then(() => { const d = new DecompressionStream('deflat"
          "e'), w2 = d.writable.getWriter(); d.readable.getReader().read().catch(() => {}); return w2.write(null).catch(e"
          " => console.log(e.code, e.message)); })",
          "The \"chunk\" argument must be of type string or an instance of Buffer, TypedArray, or DataView. Received an i"
          "nstance of Object|ERR_STREAM_NULL_VALUES May not write null values to stream");
}

static void test_zip_progressive(void) {
    CHECK(ZPRE " (async () => { const b = new Uint8Array(3000).fill(120); const c = await pipe('gzip', CompressionStream, b); "
          "const ds = new DecompressionStream('gzip'), w = ds.writable.getWriter(), r = ds.readable.getReader(); w.write("
          "c.subarray(0, c.length - 8)); const x = await r.read(); console.log(x.done, x.value.length, x.value.constructo"
          "r.name); w.write(c.subarray(c.length - 8)); w.close(); console.log((await r.read()).done) })()",
          "false 3000 Uint8Array|true");
    CHECK(ZPRE " const one = new Uint8Array([31,139,8,0,0,0,0,0,0,3,203,72,205,201,201,7,0,134,166,16,54,5,0,0,0]); (async () "
          "=> { const ds = new DecompressionStream('gzip'), w = ds.writable.getWriter(); const out = collect(ds.readable)"
          ".then(x => 'ok ' + x.length, e => 'E ' + e.code); await w.write(one); console.log(await w.write(new Uint8Array"
          "([7])).then(() => 'w ok', e => 'w ' + e.code), await out) })()",
          "w ok E ERR_TRAILING_JUNK_AFTER_STREAM_END");
}

static void test_zip_pipes(void) {
    CHECK(ZPRE " const rs = new ReadableStream({ start(c) { c.enqueue(enc('abc')); c.enqueue(enc('def')); c.close(); } }); col"
          "lect(rs.pipeThrough(new CompressionStream('deflate-raw')).pipeThrough(new DecompressionStream('deflate-raw')))"
          ".then(b => console.log(dec(b)))",
          "abcdef");
    CHECK(ZPRE " const rs = new ReadableStream({ start(c) { c.enqueue(enc('x')); c.close(); } }); collect(rs.pipeThrough(new T"
          "extDecoderStream()).pipeThrough(new TextEncoderStream()).pipeThrough(new CompressionStream('gzip')).pipeThroug"
          "h(new DecompressionStream('gzip'))).then(b => console.log(dec(b)))",
          "x");
    CHECK("const cs = new CompressionStream('gzip'); const rr = cs.readable.getReader(); rr.cancel('stop').then(async () "
          "=> { const ww = cs.writable.getWriter(); console.log(await ww.write(new Uint8Array(1)).then(() => 'ok', e => S"
          "tring(e))) })",
          "stop");
    CHECK("const cs = new CompressionStream('gzip'); const w = cs.writable.getWriter(); w.abort('gone'); cs.readable.getR"
          "eader().read().then(() => console.log('read'), e => console.log('err', e))",
          "err gone");
}


int main(void) {
    unity_init();
    RUN_TEST(test_zip_ctor);
    RUN_TEST(test_zip_getters);
    RUN_TEST(test_zip_roundtrip);
    RUN_TEST(test_zip_decode_node);
    RUN_TEST(test_zip_errors);
    RUN_TEST(test_zip_chunk_types);
    RUN_TEST(test_zip_progressive);
    RUN_TEST(test_zip_pipes);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
