/* Lot 153 (US-031): streams (wf_jsstream.c) with abort signals and
 * transferred buffers, on the host: pipeTo(dest, {signal}) (abort the
 * destination and cancel the source unless preventAbort/preventCancel,
 * node's order), WritableStreamDefaultController.signal, byte streams
 * that transfer the enqueued chunk and the BYOB view's buffer, and the
 * tee of a byte stream (ReadableByteStreamTee). Each test is written by
 * hand; the expected console lines were checked against node v24.22.1
 * (the default abort reason keeps the browser's message, Lot 114). */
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

/* ---- pipeTo with a signal ---- */

static void test_pipe_signal_before(void) {
    CHECK("const log = []; const src = new ReadableStream({ cancel(r) { log.push('cancel:' + r); } });"
          " const dst = new WritableStream({ abort(r) { log.push('abort:' + r); } }); const c = new AbortController(); c.abort('stop');"
          " src.pipeTo(dst, { signal: c.signal }).catch(e => log.push('rej:' + e)).then(() => console.log(log.join(' ')))",
          "abort:stop cancel:stop rej:stop");
    CHECK("const log = []; const src = new ReadableStream({ cancel(r) { log.push('cancel'); } });"
          " const dst = new WritableStream({ abort(r) { log.push('abort'); } });"
          " src.pipeTo(dst, { signal: AbortSignal.abort('x'), preventAbort: true, preventCancel: true })"
          ".catch(e => log.push('rej:' + e)).then(() => console.log(log.join(' '), src.locked, dst.locked))",
          "rej:x false false");
}

static void test_pipe_signal_later(void) {
    CHECK("const log = []; let n = 0; const src = new ReadableStream({ pull(c) { c.enqueue(n++); if (n > 100) c.close(); },"
          " cancel(r) { log.push('src cancel ' + r); } }, { highWaterMark: 0 });"
          " const dst = new WritableStream({ write(ch) { if (ch === 2) ctl.abort('enough'); }, abort(r) { log.push('dst abort ' + r); } });"
          " const ctl = new AbortController(); src.pipeTo(dst, { signal: ctl.signal }).then(() => log.push('ok'), e => log.push('rej ' + e))"
          ".then(() => console.log(log.join('|')))",
          "dst abort enough|src cancel enough|rej enough");
    CHECK("const c = new AbortController(); const src = new ReadableStream({ start(k) { k.enqueue('a'); } }); const got = [];"
          " const dst = new WritableStream({ write(ch) { got.push(ch); } });"
          " const p = src.pipeTo(dst, { signal: c.signal }); Promise.resolve().then(() => c.abort()).then(() => p.catch(e => console.log(e.name, got.join())))",
          "AbortError a");
}

static void test_pipe_signal_errors(void) {
    CHECK("const s = new ReadableStream(); s.pipeTo(new WritableStream(), { signal: 5 }).catch(e => console.log(e.name, e.message))",
          "TypeError The \"options.signal\" property must be an instance of AbortSignal. Received type number (5)");
    CHECK("const c = new AbortController(); const s = new ReadableStream({ start(k) { k.close(); } });"
          " s.pipeTo(new WritableStream(), { signal: c.signal }).then(() => { c.abort(); console.log('done', c.signal.aborted); })",
          "done true");
}

static void test_pipe_through_signal(void) {
    CHECK("const c = new AbortController(); c.abort('pt'); const src = new ReadableStream({ cancel(r) { console.log('cancel', r); } });"
          " const out = src.pipeThrough(new TransformStream(), { signal: c.signal }); out.getReader().read().catch(e => console.log('read', e))",
          "cancel pt|read pt");
}

/* ---- WritableStreamDefaultController.signal ---- */

static void test_controller_signal(void) {
    CHECK("let ctl; const w = new WritableStream({ start(c) { ctl = c; } }); console.log(ctl.signal instanceof AbortSignal, ctl.signal.aborted);"
          " w.abort('bye').then(() => console.log(ctl.signal.aborted, ctl.signal.reason))", "true false|true bye");
    CHECK("const log = []; const w = new WritableStream({ write(ch, c) { c.signal.addEventListener('abort', () => log.push('sig:' + c.signal.reason));"
          " return new Promise(r => setTimeout0 = r); }, abort(r) { log.push('abort:' + r); } }); var setTimeout0;"
          " const wr = w.getWriter(); wr.write('x'); Promise.resolve().then(() => wr.abort('A')).then(() => console.log(log.join(' ')));"
          " Promise.resolve().then(() => Promise.resolve()).then(() => setTimeout0())",
          "sig:A abort:A");
    CHECK(TRY "const p = Object.getOwnPropertyDescriptor(WritableStreamDefaultController.prototype, 'signal'); console.log(typeof p.get, t(() => p.get.call({})).split(':')[0])",
          "function TypeError");
}

/* ---- byte streams transfer ---- */

static void test_byte_enqueue_transfers(void) {
    CHECK("const src = new Uint8Array([9, 8, 7]); const s = new ReadableStream({ type: 'bytes', start(c) { c.enqueue(src); c.close(); } });"
          " console.log(src.length, src.buffer.detached); s.getReader().read().then(r => console.log(r.value.join(), r.value.buffer.byteLength))",
          "0 true|9,8,7 3");
    CHECK("const big = new Uint8Array(new ArrayBuffer(8), 2, 3); big.set([1, 2, 3]); const s = new ReadableStream({ type: 'bytes', start(c) { c.enqueue(big); c.close(); } });"
          " s.getReader().read().then(r => console.log(r.value.join(), r.value.byteOffset, r.value.buffer.byteLength, big.buffer.detached))",
          "1,2,3 2 8 true");
    CHECK(TRY "const u = new Uint8Array(2); u.buffer.transfer(); new ReadableStream({ type: 'bytes', start(c) { console.log(t(() => c.enqueue(u))); } })",
          "TypeError: Invalid state: chunk ArrayBuffer is zero-length or detached");
}

static void test_byob_transfers(void) {
    CHECK("const s = new ReadableStream({ type: 'bytes', start(c) { c.enqueue(new Uint8Array([1, 2])); c.close(); } }); const v = new Uint8Array(3);"
          " s.getReader({ mode: 'byob' }).read(v).then(x => console.log(x.value.buffer === v.buffer, x.value.join(), v.length, v.buffer.detached,"
          " x.value.buffer.byteLength))", "false 1,2 0 true 3");
    CHECK("const s = new ReadableStream({ type: 'bytes', pull(c) { const q = c.byobRequest; q.view[0] = 5; q.respond(1); c.close(); } });"
          " const r = s.getReader({ mode: 'byob' }); r.read(new Uint8Array(4)).then(x => { console.log(x.value.join(), x.value.buffer.byteLength);"
          " return r.read(new Uint8Array(new ArrayBuffer(4), 1, 2)); }).then(x => console.log(x.done, x.value.byteOffset, x.value.byteLength, x.value.buffer.byteLength))",
          "5 4|true 1 0 4");
    CHECK("const s = new ReadableStream({ type: 'bytes', pull(c) { const v = c.byobRequest.view; c.byobRequest.respondWithNewView(new Uint8Array(v.buffer, v.byteOffset, 2).fill(3)); } });"
          " s.getReader({ mode: 'byob' }).read(new Uint8Array(6)).then(x => console.log(x.value.join(), x.value.buffer.byteLength))", "3,3 6");
    CHECK(TRY "const s = new ReadableStream({ type: 'bytes', pull(c) { const q = c.byobRequest; q.view.buffer.transfer(); console.log(t(() => q.respond(1))); c.close(); } });"
          " s.getReader({ mode: 'byob' }).read(new Uint8Array(2)).catch(e => console.log('read', e.name))",
          "TypeError: Invalid state: Viewed ArrayBuffer is detached");
}

/* ---- the tee of a byte stream ---- */

static void test_byte_tee_default(void) {
    CHECK("const src = new Uint8Array([1, 2, 3]); const s = new ReadableStream({ type: 'bytes', start(c) { c.enqueue(src); c.enqueue(new Uint8Array([4, 5])); c.close(); } });"
          " const [a, b] = s.tee(); const ra = a.getReader(), rb = b.getReader();"
          " (async () => { let x = await ra.read(), y = await rb.read(); console.log(x.value.join(), y.value.join(), x.value.buffer === y.value.buffer);"
          " x = await ra.read(); y = await rb.read(); console.log(x.value.join(), y.value.join()); x = await ra.read(); y = await rb.read(); console.log(x.done, y.done); })()",
          "1,2,3 1,2,3 false|4,5 4,5|true true");
    CHECK("const s = new ReadableStream({ type: 'bytes' }); const [a, b] = s.tee(); console.log(s.locked, a.locked, typeof a.getReader({ mode: 'byob' }).read)",
          "true false function");
}

static void test_byte_tee_byob(void) {
    CHECK("const s = new ReadableStream({ type: 'bytes', pull(c) { const q = c.byobRequest; if (q) { q.view[0] = 7; q.view[1] = 8; q.respond(2); } else c.enqueue(new Uint8Array([9])); } });"
          " const [a, b] = s.tee(); (async () => { const v = await a.getReader({ mode: 'byob' }).read(new Uint8Array(4));"
          " console.log(v.value.join(), v.value.byteLength, v.value.buffer.byteLength); const w = await b.getReader().read(); console.log(w.value.join()); })()",
          "7,8 2 4|7,8");
    CHECK("const s = new ReadableStream({ type: 'bytes', start(c) { c.enqueue(new Uint8Array([1, 2])); c.close(); } }); const [a, b] = s.tee();"
          " const ra = a.getReader({ mode: 'byob' }), rb = b.getReader({ mode: 'byob' });"
          " (async () => { const x = await ra.read(new Uint8Array(1)); const y = await rb.read(new Uint8Array(4)); console.log(x.value.join(), y.value.join());"
          " const x2 = await ra.read(new Uint8Array(4)); console.log(x2.value.join(), x2.done); const x3 = await ra.read(new Uint8Array(4)); console.log(x3.done, x3.value.byteLength); })()",
          "1 1|2 false|true 0");
}

static void test_byte_tee_cancel_error(void) {
    CHECK("let reason; const s = new ReadableStream({ type: 'bytes', cancel(r) { reason = r; } }); const [a, b] = s.tee();"
          " Promise.all([a.cancel('x'), b.cancel('y')]).then(() => console.log(JSON.stringify(reason)))", "[\"x\",\"y\"]");
    CHECK("let c0; const s = new ReadableStream({ type: 'bytes', start(c) { c0 = c; } }); const [a, b] = s.tee();"
          " const pa = a.getReader().read().catch(e => 'A:' + e.message); const pb = b.getReader().read().catch(e => 'B:' + e.message);"
          " c0.error(new Error('boom')); Promise.all([pa, pb]).then(r => console.log(r.join(' ')))", "A:boom B:boom");
    CHECK("const s = new ReadableStream({ type: 'bytes', start(c) { c.enqueue(new Uint8Array([1])); } }); const [a, b] = s.tee(); a.cancel('r1');"
          " const r = b.getReader(); r.read().then(x => { console.log(x.value.join()); r.releaseLock(); console.log(b.locked, s.locked); })",
          "1|false true");
}

static void test_byte_tee_nested(void) {
    CHECK("const s = new ReadableStream({ type: 'bytes', pull(c) { c.enqueue(new Uint8Array([5])); c.close(); } }); const [a, b] = s.tee(); const [c, d] = a.tee();"
          " (async () => console.log((await c.getReader().read()).value.join(), (await d.getReader().read()).value.join(), (await b.getReader().read()).value.join()))()",
          "5 5 5");
    CHECK("const s = new Blob(['ab', 'cd']).stream(); const [a, b] = s.tee(); (async () => { const t = []; for await (const c of a) t.push(c.join());"
          " const u = []; for await (const c of b) u.push(c.length); console.log(t.join('|'), u.join()); })()", "97,98|99,100 2,2");
}

int main(void) {
    unity_init();
    RUN_TEST(test_pipe_signal_before);
    RUN_TEST(test_pipe_signal_later);
    RUN_TEST(test_pipe_signal_errors);
    RUN_TEST(test_pipe_through_signal);
    RUN_TEST(test_controller_signal);
    RUN_TEST(test_byte_enqueue_transfers);
    RUN_TEST(test_byob_transfers);
    RUN_TEST(test_byte_tee_default);
    RUN_TEST(test_byte_tee_byob);
    RUN_TEST(test_byte_tee_cancel_error);
    RUN_TEST(test_byte_tee_nested);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
