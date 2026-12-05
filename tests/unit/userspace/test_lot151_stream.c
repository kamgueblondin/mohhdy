/* Lot 151 (US-031): WHATWG Streams (wf_jsstream.c), on the host. The
 * tables compare the console lines joined with '|' with what node v24
 * prints for the same source: ReadableStream with start/pull/cancel,
 * desiredSize under the count and byte length strategies, the reader
 * (read, releaseLock with a pending read, closed, cancel), errors and
 * the state checks of the controller, tee (both branches, cancel of
 * both, an error after a chunk), the async iterator (break cancels,
 * preventCancel, return while reads are pending), ReadableStream.from
 * (arrays, async generators, strings, iterator return on cancel),
 * WritableStream (backpressure with highWaterMark 2, a throwing sink,
 * abort with a write in flight, close twice, a released writer),
 * TransformStream (identity, flush, error, terminate, cancel of the
 * readable side), pipeTo and pipeThrough with the prevent options,
 * TextEncoderStream and TextDecoderStream (a surrogate pair and a
 * UTF-8 sequence split over chunks, fatal), and Blob.prototype.stream.
 *
 * The host driver has no timers, so the cases that wait use promise
 * chains instead of setTimeout. Kept difference, pinned in the C tests
 * below: a queue holds at most 16384 chunks. Lot 152 closed two Lot 151
 * differences (byte streams exist, Blob.stream() gives one chunk per
 * part, as node does); their tests now check node's results. */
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

static const acase_t k_stream_basic[] = {
    { "const rs = new ReadableStream({ start(c) { c.enqueue('a'); c.enqueue('b'); c.close(); } }); const r = rs.getRead"
      "er(); console.log(rs.locked); r.read().then(x => { console.log(x.value, x.done); return r.read(); }).then(x "
      "=> { console.log(x.value, x.done); return r.read(); }).then(x => console.log(x.value, x.done))",
      "true|a false|b false|undefined true" },
    { "console.log(typeof ReadableStream, typeof WritableStream, typeof TransformStream, typeof ReadableStreamDefaultRe"
      "ader, typeof CountQueuingStrategy, typeof ByteLengthQueuingStrategy, typeof TextEncoderStream, typeof TextDecode"
      "rStream)",
      "function function function function function function function function" },
    { "console.log(Object.prototype.toString.call(new ReadableStream()), Object.prototype.toString.call(new WritableStr"
      "eam()), Object.prototype.toString.call(new TransformStream()), Object.prototype.toString.call(new ReadableStream"
      "().getReader()))",
      "[object ReadableStream] [object WritableStream] [object TransformStream] [object ReadableStreamDefaultReader]" },
    { "try { ReadableStream() } catch (e) { console.log(e.name) } try { new ReadableStreamDefaultController() } "
      "catch (e) { console.log(e.name, e.message) }",
      "TypeError|TypeError Illegal constructor" },
    { "let n = 0; const rs = new ReadableStream({ pull(c) { n++; if (n > 3) c.close(); else c.enqueue(n); } }); "
      "(async () => { const out = []; for await (const x of rs) out.push(x); console.log(out.join(), n) })()",
      "1,2,3 4" },
    { "const rs = new ReadableStream({ start(c) { console.log('desired', c.desiredSize); c.enqueue(1); console.log('des"
      "ired', c.desiredSize); c.enqueue(2); console.log('desired', c.desiredSize); } }, { highWaterMark: 3 }); "
      "console.log('after')",
      "desired 3|desired 2|desired 1|after" },
    { "const rs = new ReadableStream({ start(c) { c.error(new TypeError('boom')); } }); rs.getReader().read().then(() "
      "=> console.log('no'), e => console.log('rej', e.name, e.message))",
      "rej TypeError boom" },
    { "const rs = new ReadableStream({ start(c) { c.close(); try { c.enqueue(1) } catch (e) { console.log(e.name, "
      "e.message) } try { c.close() } catch (e) { console.log(e.name, e.message) } } }); rs.getReader().closed.then(() "
      "=> console.log('closed'))",
      "TypeError Invalid state: Controller is already closed|TypeError Invalid state: Controller is already closed|clos"
      "ed" },
    { "const rs = new ReadableStream(); rs.getReader(); try { rs.getReader() } catch (e) { console.log(e.name, "
      "e.message) } rs.cancel().catch(e => console.log('cancel', e.name, e.message))",
      "TypeError Invalid state: ReadableStream is locked|cancel TypeError Invalid state: ReadableStream is locked" },
    { "const rs = new ReadableStream({ cancel(r) { console.log('cancel called', r); return 'x' } }); rs.cancel('why').t"
      "hen(v => console.log('cancelled', v))",
      "cancel called why|cancelled undefined" },
    { "const rs = new ReadableStream({ start(c) { c.enqueue(1) } }); const r = rs.getReader(); r.releaseLock(); "
      "console.log(rs.locked); r.read().catch(e => console.log(e.name, e.message)); r.closed.catch(e => console.log('cl"
      "osed rej', e.name))",
      "false|TypeError Invalid state: The reader is not attached to a stream|closed rej TypeError" },
    { "const rs = new ReadableStream({ start(c) { Promise.resolve().then(() => Promise.resolve()).then(() => { "
      "try { c.enqueue('late') } catch (e) { console.log('enq', e.name) } }) } }); const r = rs.getReader(); const "
      "p = r.read(); r.releaseLock(); p.then(v => console.log('v', v), e => console.log('pending read', e.name))",
      "pending read TypeError" },
    { "try { new ReadableStream({ type: 'foo' }) } catch (e) { console.log(e.name, e.message) } try { new ReadableStrea"
      "m().getReader({ mode: 'byob' }) } catch (e) { console.log(e.name) }",
      "TypeError The property 'source.type' is invalid. Received 'foo'|TypeError" },
    { "try { new ReadableStream({}, { highWaterMark: -1 }) } catch (e) { console.log(e.name, e.message) } try { "
      "new ReadableStream({}, { size: 3 }) } catch (e) { console.log(e.name) } try { new ReadableStream({ pull: "
      "1 }) } catch (e) { console.log(e.name) }",
      "RangeError The property 'strategy.highWaterMark' is invalid. Received -1|TypeError|TypeError" },
    { "const rs = new ReadableStream({ start(c) { c.enqueue('abc'); c.enqueue('de'); } }, { size: ch => ch.length, "
      "highWaterMark: 10 }); console.log('ok'); new ReadableStream({ start(c) { c.enqueue('abc'); console.log(c.desired"
      "Size) } }, { size: ch => ch.length, highWaterMark: 10 })",
      "ok|7" },
    { "new ReadableStream({ start(c) { try { c.enqueue(1) } catch (e) { console.log(e.name) } } }, { size: () => "
      "-1 }).getReader().read().catch(e => console.log('read', e.name))",
      "RangeError|read RangeError" },
    { "const order = []; let go; const rs = new ReadableStream({ start() { order.push('start'); return new Promise(r "
      "=> { go = r }) }, pull(c) { order.push('pull'); c.enqueue(1) } }); Promise.resolve().then(() => { order.push('ti"
      "ck'); go() }).then(() => Promise.resolve()).then(() => Promise.resolve()).then(() => console.log(order.join()))",
      "start,tick,pull" },
    { 0, 0 }
};

static const acase_t k_stream_strategy[] = {
    { "const c = new CountQueuingStrategy({ highWaterMark: 5 }); const b = new ByteLengthQueuingStrategy({ highWaterMar"
      "k: 7 }); console.log(c.highWaterMark, c.size(), b.highWaterMark, b.size(new Uint8Array(9)), c.size === new "
      "CountQueuingStrategy({ highWaterMark: 1 }).size, Object.prototype.toString.call(c))",
      "5 1 7 9 true [object CountQueuingStrategy]" },
    { "try { new CountQueuingStrategy() } catch (e) { console.log(e.name) } try { new CountQueuingStrategy({}) "
      "} catch (e) { console.log(e.name) }",
      "TypeError|TypeError" },
    { "const rs = new ReadableStream({ start(c) { console.log(c.desiredSize); c.enqueue(new Uint8Array(3)); console.log"
      "(c.desiredSize) } }, new ByteLengthQueuingStrategy({ highWaterMark: 8 }))",
      "8|5" },
    { 0, 0 }
};

static const acase_t k_stream_tee[] = {
    { "const rs = new ReadableStream({ start(c) { c.enqueue(1); c.enqueue(2); c.close() } }); const [a, b] = rs.tee(); "
      "console.log(rs.locked); (async () => { const x = []; for await (const v of a) x.push(v); const y = []; for "
      "await (const v of b) y.push(v); console.log(x.join(), y.join()) })()",
      "true|1,2 1,2" },
    { "const rs = new ReadableStream({ cancel(r) { console.log('src cancel', r.join()) } }); const [a, b] = rs.tee(); "
      "a.cancel('x'); b.cancel('y').then(() => console.log('both'))",
      "src cancel x,y|both" },
    { "const rs = new ReadableStream({ start(c) { c.enqueue('q'); c.error(new Error('E')) } }); const [a, b] = "
      "rs.tee(); const r = a.getReader(); r.read().then(v => console.log(v.value)).then(() => r.read()).catch(e "
      "=> console.log('a err', e.message)); b.getReader().closed.catch(e => console.log('b err', e.message))",
      "b err E|a err E" },
    { 0, 0 }
};

static const acase_t k_stream_iter[] = {
    { "const rs = new ReadableStream({ start(c) { c.enqueue(1); c.enqueue(2); c.enqueue(3) }, cancel(r) { console.log('"
      "cancel', r) } }); (async () => { for await (const x of rs) { console.log(x); if (x === 2) break } console.log(rs"
      ".locked) })()",
      "1|2|cancel undefined|false" },
    { "const rs = new ReadableStream({ start(c) { c.enqueue(1) }, cancel() { console.log('no cancel expected') "
      "} }); (async () => { for await (const x of rs.values({ preventCancel: true })) { console.log(x); break } "
      "console.log(rs.locked) })()",
      "1|false" },
    { "const rs = new ReadableStream({ start(c) { c.close() } }); const it = rs[Symbol.asyncIterator](); console.log(ty"
      "peof it.next, it[Symbol.asyncIterator]() === it, Object.prototype.toString.call(Object.getPrototypeOf(Object.get"
      "PrototypeOf(it))) ); it.next().then(r => console.log(r.done, r.value)).then(() => it.next()).then(r => console.l"
      "og(r.done)).then(() => it.return('z')).then(r => console.log(r.done, r.value))",
      "function true [object Object]|true undefined|true|true z" },
    { "const rs = new ReadableStream({ pull(c) { c.enqueue('x') } }); const it = rs.values(); Promise.all([it.next(), "
      "it.next(), it.return(7)]).then(r => console.log(r.map(x => x.value + ':' + x.done).join()))",
      "x:false,x:false,7:true" },
    { 0, 0 }
};

static const acase_t k_stream_from[] = {
    { "(async () => { const out = []; for await (const x of ReadableStream.from([1, 2, Promise.resolve(3)])) out.push(x"
      "); console.log(out.join()) })()",
      "1,2,3" },
    { "(async () => { async function* g() { yield 'a'; yield 'b' } const out = []; for await (const x of ReadableStream"
      ".from(g())) out.push(x); console.log(out.join()) })()",
      "a,b" },
    { "try { ReadableStream.from(5) } catch (e) { console.log(e.name) } (async () => { const r = ReadableStream.from('h"
      "i').getReader(); console.log((await r.read()).value, (await r.read()).value, (await r.read()).done) })()",
      "TypeError|h i true" },
    { "(async () => { let closed = false; const it = { [Symbol.iterator]() { return { next() { return { value: "
      "1, done: false } }, return() { closed = true; return {} } } } }; const s = ReadableStream.from(it); await "
      "s.cancel('c'); console.log(closed) })()",
      "true" },
    { 0, 0 }
};

static const acase_t k_stream_writable[] = {
    { "const log = []; const ws = new WritableStream({ write(ch) { log.push(ch) }, close() { log.push('close') "
      "} }); const w = ws.getWriter(); console.log(ws.locked, w.desiredSize); w.write('a'); w.write('b'); w.close().the"
      "n(() => console.log(log.join()))",
      "true 1|a,b,close" },
    { "const rs = []; const ws = new WritableStream({ write(ch) { return new Promise(r => rs.push(r)) } }, { highWaterM"
      "ark: 2 }); Promise.resolve().then(() => Promise.resolve()).then(() => rs.shift()()); const w = ws.getWriter(); "
      "console.log(w.desiredSize); w.write(1); console.log(w.desiredSize); w.write(2); console.log(w.desiredSize); "
      "w.write(3); console.log(w.desiredSize); w.ready.then(() => console.log('ready', w.desiredSize))",
      "2|1|0|-1" },
    { "const ws = new WritableStream({ write() { throw new Error('W') } }); const w = ws.getWriter(); w.write(1).catch("
      "e => console.log('write', e.message)); w.closed.catch(e => console.log('closed', e.message)); w.write(2).catch(e"
      " => console.log('write2', e.message))",
      "write W|write2 W|closed W" },
    { "const ws = new WritableStream({ abort(r) { console.log('abort', r) } }); ws.abort('R').then(() => console.log('a"
      "borted')); ws.getWriter().closed.catch(e => console.log('closed', e))",
      "abort R|aborted|closed R" },
    { "const ws = new WritableStream(); const w = ws.getWriter(); try { ws.getWriter() } catch (e) { console.log(e.name"
      ", e.message) } ws.close().catch(e => console.log(e.name, e.message)); w.releaseLock(); try { w.desiredSize "
      "} catch (e) { console.log(e.name, e.message) } w.write(1).catch(e => console.log(e.name, e.message))",
      "TypeError Invalid state: WritableStream is locked|TypeError Invalid state: Writer is not bound to a WritableStre"
      "am|TypeError Invalid state: WritableStream is locked|TypeError Invalid state: Writer is not bound to a WritableS"
      "tream" },
    { "const ws = new WritableStream(); ws.close().then(() => console.log('closed')); ws.close().catch(e => console.log"
      "(e.name, e.message))",
      "TypeError Invalid state: Failure closing WritableStream|closed" },
    { "const ws = new WritableStream({ start(c) { c.error(new Error('S')) } }); const w = ws.getWriter(); w.closed.catc"
      "h(e => console.log('closed', e.message)); console.log(w.desiredSize)",
      "null|closed S" },
    { "const ws = new WritableStream(); const w = ws.getWriter(); w.close(); w.write(1).catch(e => console.log(e.name, "
      "e.message)); w.closed.then(() => console.log('done', w.desiredSize))",
      "TypeError Invalid state: WritableStream is closed|done 0" },
    { "let done; const ws = new WritableStream({ write() { return new Promise(r => { done = r }) } }); Promise.resolve("
      ").then(() => Promise.resolve()).then(() => Promise.resolve()).then(() => done && done()); const w = ws.getWriter"
      "(); w.write(1).then(() => console.log('w1'), e => console.log('w1 rej', e)); w.abort('A').then(() => console.log"
      "('abort done')); w.closed.catch(e => console.log('closed', e))",
      "w1 rej A|abort done|closed A" },
    { "try { new WritableStream({ type: 'x' }) } catch (e) { console.log(e.name) } try { new WritableStream({ write: "
      "3 }) } catch (e) { console.log(e.name) } try { WritableStream() } catch (e) { console.log(e.name) }",
      "RangeError|TypeError|TypeError" },
    { 0, 0 }
};

static const acase_t k_stream_transform[] = {
    { "const ts = new TransformStream({ transform(ch, c) { c.enqueue(ch.toUpperCase()) } }); const w = ts.writable.getW"
      "riter(); w.write('ab'); w.write('cd'); w.close(); (async () => { const out = []; for await (const x of ts.readab"
      "le) out.push(x); console.log(out.join()) })()",
      "AB,CD" },
    { "const ts = new TransformStream(); const w = ts.writable.getWriter(); const r = ts.readable.getReader(); "
      "w.write(1); r.read().then(v => console.log(v.value, v.done)); w.close(); r.read().then(v => console.log(v.done))",
      "1 false|true" },
    { "const ts = new TransformStream({ flush(c) { c.enqueue('end') } }); const w = ts.writable.getWriter(); w.write('x"
      "'); w.close(); (async () => { const out = []; for await (const x of ts.readable) out.push(x); console.log(out.jo"
      "in()) })()",
      "x,end" },
    { "const ts = new TransformStream({ transform(ch, c) { c.error(new Error('T')) } }); const w = ts.writable.getWrite"
      "r(); w.write(1).catch(e => console.log('write', e.message)); ts.readable.getReader().read().catch(e => console.l"
      "og('read', e.message))",
      "read T" },
    { "const ts = new TransformStream({ transform(ch, c) { c.enqueue(ch); c.terminate() } }); const w = ts.writable.get"
      "Writer(); w.write(1); w.write(2).catch(e => console.log('w2', e.name)); (async () => { const out = []; for "
      "await (const x of ts.readable) out.push(x); console.log(out.join()) })()",
      "1|w2 TypeError" },
    { "const ts = new TransformStream({ start(c) { console.log(c.desiredSize) } }, undefined, { highWaterMark: "
      "4 }); console.log(Object.prototype.toString.call(ts.readable), Object.prototype.toString.call(ts.writable))",
      "4|[object ReadableStream] [object WritableStream]" },
    { "try { new TransformStream({ readableType: 'bytes' }) } catch (e) { console.log(e.name) } try { new TransformStre"
      "am({ transform: 1 }) } catch (e) { console.log(e.name) }",
      "RangeError|TypeError" },
    { "const ts = new TransformStream({ cancel(r) { console.log('t cancel', r) } }); ts.readable.cancel('C'); ts.writab"
      "le.getWriter().closed.catch(e => console.log('w closed', e))",
      "t cancel C|w closed C" },
    { 0, 0 }
};

static const acase_t k_stream_pipe[] = {
    { "const out = []; const rs = new ReadableStream({ start(c) { c.enqueue(1); c.enqueue(2); c.close() } }); const "
      "ws = new WritableStream({ write(x) { out.push(x) }, close() { out.push('C') } }); rs.pipeTo(ws).then(() "
      "=> console.log(out.join(), rs.locked, ws.locked))",
      "1,2,C false false" },
    { "const rs = new ReadableStream({ start(c) { c.enqueue('a'); c.close() } }); (async () => { const r = rs.pipeThrou"
      "gh(new TransformStream({ transform(x, c) { c.enqueue(x + x) } })); const out = []; for await (const x of "
      "r) out.push(x); console.log(out.join()) })()",
      "aa" },
    { "const rs = new ReadableStream({ start(c) { c.error('E') } }); const ws = new WritableStream({ abort(r) { "
      "console.log('abort', r) } }); rs.pipeTo(ws).catch(e => console.log('pipe', e))",
      "abort E|pipe E" },
    { "const rs = new ReadableStream({ start(c) { c.error('E') } }); const ws = new WritableStream({ abort(r) { "
      "console.log('no abort') } }); rs.pipeTo(ws, { preventAbort: true }).catch(e => console.log('pipe', e, ws.locked)"
      ")",
      "pipe E false" },
    { "const rs = new ReadableStream({ start(c) { c.close() } }); const ws = new WritableStream({ close() { console.log"
      "('no close') } }); rs.pipeTo(ws, { preventClose: true }).then(() => { console.log('piped'); return ws.getWriter("
      ").write(5) }).then(() => console.log('still writable'))",
      "piped|still writable" },
    { "const rs = new ReadableStream({ pull(c) { c.enqueue(1) }, cancel(r) { console.log('cancel', r) } }); const "
      "ws = new WritableStream({ write() { throw 'W' } }); rs.pipeTo(ws).catch(e => console.log('pipe', e))",
      "cancel W|pipe W" },
    { "const rs = new ReadableStream(); rs.getReader(); rs.pipeTo(new WritableStream()).catch(e => console.log(e.name, "
      "e.message)); try { rs.pipeThrough(new TransformStream()) } catch (e) { console.log(e.name, e.message) }",
      "TypeError Invalid state: The ReadableStream is locked|TypeError Invalid state: The ReadableStream is locked" },
    { "new ReadableStream().pipeTo({}).catch(e => console.log(e.name)); try { new ReadableStream().pipeThrough({}) "
      "} catch (e) { console.log(e.name) }",
      "TypeError|TypeError" },
    { "const ws = new WritableStream(); ws.close(); const rs = new ReadableStream({ start(c) { c.enqueue(1) }, "
      "cancel(r) { console.log('cancel', r && r.name) } }); rs.pipeTo(ws).catch(e => console.log('pipe', e.name))",
      "cancel TypeError|pipe TypeError" },
    { 0, 0 }
};

static const acase_t k_stream_text[] = {
    { "(async () => { const ts = new TextEncoderStream(); const w = ts.writable.getWriter(); w.write('h\\u00e9'); "
      "w.write('\\ud83d'); w.write('\\ude00!'); w.close(); const out = []; for await (const x of ts.readable) out.push("
      "Array.from(x).join(' ')); console.log(out.join('|'), ts.encoding) })()",
      "104 195 169|240 159 152 128 33 utf-8" },
    { "(async () => { const ts = new TextEncoderStream(); const w = ts.writable.getWriter(); w.write('a\\ud83d'); "
      "w.close(); const out = []; for await (const x of ts.readable) out.push(Array.from(x).join(' ')); console.log(out"
      ".join('|')) })()",
      "97|239 191 189" },
    { "(async () => { const ts = new TextDecoderStream(); const w = ts.writable.getWriter(); w.write(new Uint8Array([0x"
      "68, 0xc3])); w.write(new Uint8Array([0xa9, 0xf0, 0x9f])); w.write(new Uint8Array([0x98, 0x80])); w.close(); "
      "const out = []; for await (const x of ts.readable) out.push(x); console.log(JSON.stringify(out), ts.encoding, "
      "ts.fatal, ts.ignoreBOM) })()",
      "[\"h\",\"\303\251\",\"\360\237\230\200\"] utf-8 false false" },
    { "(async () => { const ts = new TextDecoderStream('utf-8', { fatal: true }); const w = ts.writable.getWriter(); "
      "w.write(new Uint8Array([0xff])).catch(e => console.log('w', e.name)); try { for await (const x of ts.readable) "
      "console.log(x) } catch (e) { console.log('r', e.name) } })()",
      "r TypeError|w TypeError" },
    { "(async () => { const ts = new TextDecoderStream(); const w = ts.writable.getWriter(); w.write(new Uint8Array([0x"
      "e2, 0x82])); w.close(); const out = []; for await (const x of ts.readable) out.push(x); console.log(JSON.stringi"
      "fy(out)) })()",
      "[\"\357\277\275\"]" },
    { "(async () => { const r = new ReadableStream({ start(c) { c.enqueue('caf\\u00e9'); c.close() } }).pipeThrough(new"
      " TextEncoderStream()).pipeThrough(new TextDecoderStream()); const out = []; for await (const x of r) out.push(x)"
      "; console.log(out.join()) })()",
      "caf\303\251" },
    { 0, 0 }
};

static const acase_t k_stream_blob[] = {
    { "(async () => { const b = new Blob(['hello world']); const s = b.stream(); console.log(Object.prototype.toString."
      "call(s)); const out = []; for await (const x of s) out.push(Object.prototype.toString.call(x) + x.length); "
      "console.log(out.join()) })()",
      "[object ReadableStream]|[object Uint8Array]11" },
    { "(async () => { const b = new Blob([new Uint8Array(70000).fill(7)]); let n = 0, t = 0; for await (const x "
      "of b.stream()) { n++; t += x.length } console.log(n, t) })()",
      "1 70000" },
    { "(async () => { const r = new Blob([]).stream().getReader(); const v = await r.read(); console.log(v.done, "
      "v.value) })()",
      "true undefined" },
    { "(async () => { const r = new Blob(['x\\u00e9']).stream().pipeThrough(new TextDecoderStream()); for await "
      "(const x of r) console.log(x) })()",
      "x\303\251" },
    { 0, 0 }
};

static void test_against_node(void) {
    run_cases(k_stream_basic);
    run_cases(k_stream_strategy);
    run_cases(k_stream_tee);
    run_cases(k_stream_iter);
    run_cases(k_stream_from);
    run_cases(k_stream_writable);
    run_cases(k_stream_transform);
    run_cases(k_stream_pipe);
    run_cases(k_stream_text);
    run_cases(k_stream_blob);
}

/* Lot 152: byte streams exist (Lot 151 refused them); a BYOB reader of
 * a default stream is node's TypeError (node v24 prints the same) */
static void test_no_byte_streams(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("ok|TypeError The argument 'stream' must be a byte stream. Received ReadableStream "
        "{ locked: false, state: 'readable', supportsBYOB: false }",
        run("try { new ReadableStream({ type: 'bytes' }); console.log('ok') } catch (e) { console.log(e.name) }"
            " try { new ReadableStream().getReader({ mode: 'byob' }) } catch (e) { console.log(e.name, e.message) }"));
}

/* Lot 152: Blob.stream() gives one chunk per part, as node does (Lot 151
 * gave one chunk of the joined parts) */
static void test_blob_one_chunk(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("2 6 hello ",
        run("(async () => { const out = []; for await (const x of new Blob(['hello ', 'world']).stream()) out.push(x);"
            " console.log(out.length, out[0].length, new TextDecoder().decode(out[0])) })()"));
}

/* the guest bound: a queue past 16384 chunks errors the stream */
static void test_queue_bound(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("16384 RangeError|errored RangeError",
        run("let c; const rs = new ReadableStream({ start(x) { c = x } }, { highWaterMark: 0 }); let n = 0, e = null;"
            " try { for (let i = 0; i < 20000; i++) { c.enqueue(i); n++ } } catch (x) { e = x.name }"
            " console.log(n, e); rs.getReader().read().catch(x => console.log('errored', x.name))"));
}

/* streams, readers and pending reads live across runs and collections */
static void test_gc_keeps_streams(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("",
        run_gc("globalThis.log = []; const rs = new ReadableStream({ start(c) { globalThis.ctl = c } });"
               " globalThis.r = rs.getReader(); r.read().then(v => log.push('a' + v.value));"
               " const ts = new TransformStream({ transform(x, c) { c.enqueue(x * 2) } });"
               " globalThis.tw = ts.writable.getWriter(); globalThis.tr = ts.readable.getReader();"));
    TEST_ASSERT_EQUAL_STRING("", run_gc("ctl.enqueue(1); tw.write(21); tr.read().then(v => log.push('t' + v.value))"));
    TEST_ASSERT_EQUAL_STRING("a1,t42", run_gc("console.log(log.join())"));
    TEST_ASSERT_EQUAL_STRING("true", run_gc("ctl.close(); r.closed.then(() => console.log(true))"));
}

/* a pipe that waits on a sink keeps going after a collection */
static void test_gc_pipe(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("",
        run_gc("globalThis.got = []; globalThis.rel = null; const ws = new WritableStream({ write(x) { got.push(x); return new Promise(r => { rel = r }) } });"
               " const rs = new ReadableStream({ start(c) { c.enqueue('x'); c.enqueue('y'); c.close() } });"
               " rs.pipeTo(ws).then(() => console.log('piped', got.join()))"));
    TEST_ASSERT_EQUAL_STRING("", run_gc("rel()"));
    TEST_ASSERT_EQUAL_STRING("piped x,y", run_gc("rel()"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_against_node);
    RUN_TEST(test_no_byte_streams);
    RUN_TEST(test_blob_one_chunk);
    RUN_TEST(test_queue_bound);
    RUN_TEST(test_gc_keeps_streams);
    RUN_TEST(test_gc_pipe);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
