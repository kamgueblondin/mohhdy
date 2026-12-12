/* Lot 154 (US-031): the streaming CompressionStream and
 * DecompressionStream (wf_jsstream.c over wf_zstream.c and the segment
 * encoder of wf_deflate.c) and the live typed array iterators, in the
 * engine on the host.
 *
 * Lot 153 kept the whole input of a (de)compression stream and decoded
 * it again after every chunk, bounded to 512 KiB in and 1 MiB out. Now
 * both directions stream with a fixed state: the programs below push
 * 1.7 MiB and 3 MiB through pipe chains, inflate one 4 KiB chunk to
 * 3 MiB (the transform pauses while nobody reads, so the queue does not
 * fill the 3 MiB arena), feed a gzip stream one byte per chunk and check
 * the node error codes. The second table covers the typed array
 * iterators: until Lot 154 a for-of or values() over a typed array
 * copied it to an array first (a 64 KiB Uint8Array became a 512 KiB
 * array, and a reader looping over 64 KiB chunks split the arena), now
 * they read live by index, with node's errors on a detached buffer.
 *
 * Each program runs twice in a fresh 3 MiB realm, once with the default
 * collection triggers and once with a collection every 61 allocations
 * and poisoned free blocks. The programs are written by hand; the
 * expected console lines were produced by node v24.22.1. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsi.h"

#define ARENA (3u * 1024u * 1024u)
static unsigned char g_mem[ARENA] __attribute__((aligned(16)));
static js_vm_t g_vm;
static char g_out[8192];

static const char *run(const char *src) {
    int rc, n, i, k = 0;
    const char *log;
    js_log_clear(&g_vm);
    js_set_budget(&g_vm, 400000000u);
    rc = js_eval(&g_vm, src, (int)strlen(src), 0);
    if (rc == JS_OK) {
        js_set_budget(&g_vm, 400000000u);
        rc = js_run_jobs(&g_vm);
    }
    log = js_log_text(&g_vm, &n);
    while (n > 0 && log[n - 1] == '\n') n--;
    for (i = 0; i < n && k < (int)sizeof(g_out) - 1; i++) g_out[k++] = log[i] == '\n' ? '|' : log[i];
    g_out[k] = 0;
    if (rc != JS_OK) snprintf(g_out + k, sizeof(g_out) - (size_t)k, "!%s", js_last_error(&g_vm));
    return g_out;
}

typedef struct { const char *src, *want; } zcase_t;

static const zcase_t k_zs[] = {
    { "const P = (s, c) => s.pipeThrough(c); const rsOf = (n, f) => { let i = 0; return new ReadableStream({ pull(c) { if (i < n) c.enqueue(f(i++)); else c.close(); } }); }; const sum = async rs => { const r = rs.getReader(); let n = 0, h = 0, k = 0; for (;;) { const x = await r.read(); if (x.done) break; k++; for (let j = 0; j < x.value.length; j++) h = (h * 31 + x.value[j]) >>> 0; n += x.value.length; } return [n, h]; }; (async () => { const [n, h] = await sum(P(P(rsOf(64, i => new TextEncoder().encode(('line ' + i + ' of the long stream\\n').repeat(1000))), new CompressionStream('gzip')), new DecompressionStream('gzip'))); console.log(n, h); })()",
      "1718000 81906792" },
    { "const rsOf = (n, f) => { let i = 0; return new ReadableStream({ pull(c) { if (i < n) c.enqueue(f(i++)); else c.close(); } }); }; (async () => { const r = rsOf(48, i => new Uint8Array(65536).fill(i)).pipeThrough(new CompressionStream('deflate')).pipeThrough(new DecompressionStream('deflate')).getReader(); let n = 0, ok = true, pos = 0; for (;;) { const x = await r.read(); if (x.done) break; for (let j = 0; j < x.value.length; j++, pos++) if (x.value[j] !== (pos >> 16)) ok = false; n += x.value.length; } console.log(n, ok); })()",
      "3145728 true" },
    { "(async () => { const c = new CompressionStream('deflate-raw'), w = c.writable.getWriter(); const z = new Uint8Array(1 << 20); w.write(z); w.write(z); w.write(z); w.close(); const parts = []; const r = c.readable.getReader(); for (;;) { const x = await r.read(); if (x.done) break; parts.push(x.value); } const all = new Uint8Array(parts.reduce((a, p) => a + p.length, 0)); let k = 0; for (const p of parts) { all.set(p, k); k += p.length; } console.log(all.length < 10000); const d = new DecompressionStream('deflate-raw'), dw = d.writable.getWriter(); dw.write(all); dw.close(); let n = 0, nz = 0; const dr = d.readable.getReader(); for (;;) { const x = await dr.read(); if (x.done) break; n += x.value.length; for (const b of x.value) if (b) nz++; } console.log(n, nz); })()",
      "true|3145728 0" },
    { "(async () => { const c = new CompressionStream('gzip'), w = c.writable.getWriter(), r = c.readable.getReader(); let txt = ''; for (let i = 0; i < 30000; i++) txt += String.fromCharCode(33 + (i * 7919) % 90); const b = new TextEncoder().encode(txt.repeat(10)); w.write(b.subarray(0, 150000)); const first = await r.read(); console.log(first.done, first.value.length > 0); w.write(b.subarray(150000)); w.close(); let n = first.value.length; for (;;) { const x = await r.read(); if (x.done) break; n += x.value.length; } console.log(n > 0 && n < 300000); })()",
      "false true|true" },
    { "const code = p => p.then(x => 'ok', e => e.constructor.name + ' ' + e.code); const run = (fmt, ...chunks) => { const d = new DecompressionStream(fmt), w = d.writable.getWriter(); for (const c of chunks) w.write(c).catch(() => {}); w.close().catch(() => {}); return (async () => { const r = d.readable.getReader(); let n = 0; for (;;) { const x = await r.read(); if (x.done) return n; n += x.value.length; } })(); }; const bytes = async rs => { const parts = []; let n = 0; for await (const p of rs) { parts.push(p); n += p.length; } const o = new Uint8Array(n); let k = 0; for (const p of parts) { o.set(p, k); k += p.length; } return o; }; (async () => { const g = await bytes(new Blob([new Uint8Array(200000).fill(65)]).stream().pipeThrough(new CompressionStream('gzip'))); console.log(await code(run('gzip', g.subarray(0, 10), g.subarray(10)))); console.log(await code(run('gzip', g.subarray(0, g.length - 3)))); console.log(await code(run('gzip', g, new Uint8Array([1, 2])))); const h = g.slice(); h[h.length - 6] ^= 1; console.log(await code(run('gzip', h))); console.log(await run('gzip', ...Array.from({ length: g.length }, (_, i) => g.subarray(i, i + 1)))); })()",
      "ok|TypeError Z_BUF_ERROR|TypeError ERR_TRAILING_JUNK_AFTER_STREAM_END|TypeError Z_DATA_ERROR|200000" },
    { "const rsOf = (n, f) => { let i = 0; return new ReadableStream({ pull(c) { if (i < n) c.enqueue(f(i++)); else c.close(); } }); }; (async () => { const src = rsOf(48, k => { const b = new Uint8Array(65536); for (let i = 0; i < b.length; i++) b[i] = ((k * 65536 + i) * 13) & 255; return b; }); let n = 0, ok = true; for await (const p of src.pipeThrough(new CompressionStream('deflate')).pipeThrough(new DecompressionStream('deflate'))) { for (let i = 0; i < p.length; i += 997) if (p[i] !== (((n + i) * 13) & 255)) ok = false; n += p.length; } console.log(n, ok); })()",
      "3145728 true" },
    { "(async () => { const c = new CompressionStream('gzip'), w = c.writable.getWriter(); w.write('h\\u00e9llo '); w.write('w\\u00f6rld'); w.close(); const d = c.readable.pipeThrough(new DecompressionStream('gzip')).pipeThrough(new TextDecoderStream()); let s = ''; for await (const x of d) s += x; console.log(s); })()",
      "h\u00e9llo w\u00f6rld" },
    { 0, 0 }
};

static const zcase_t k_ti[] = {
    { "let nz = 0; const a = new Uint8Array(65536); a[5] = 1; for (let r = 0; r < 48; r++) { for (const b of a) if (b) nz++; } console.log(nz)",
      "48" },
    { "const f = new Float64Array([1.5, 2]); for (const x of f) console.log(x); for (const x of new Int16Array([-1, 7])) { if (x < 0) continue; console.log(x) } let k = 0; for (const x of new Uint8Array(3)) { k++; if (k > 1) break; } console.log(k)",
      "1.5|2|7|2" },
    { "const g = new Uint8Array(3); console.log(JSON.stringify([...g.entries()]), JSON.stringify([...g.keys()]), [...new Int8Array([-1, 2])].join())",
      "[[0,0],[1,0],[2,0]] [0,1,2] -1,2" },
    { "const h = new Uint8Array([1, 2, 3]); const vi = h.values(); vi.next(); console.log([...vi].join(), Object.prototype.toString.call(vi), JSON.stringify(vi.next()))",
      "2,3 [object Array Iterator] {\"done\":true}" },
    { "const a = new Uint8Array(65536).fill(1); let s = 0; for (let r = 0; r < 20; r++) { const ii = a.values(); let x; while (!(x = ii.next()).done) s += x.value; } console.log(s)",
      "1310720" },
    { "const [p, q] = new Uint16Array([7, 8]); console.log(p, q, Array.from(new Uint8Array([4, 5])).join(), Math.max(...new Uint8Array([3, 9, 1])), new Set(new Uint8Array([1, 1, 2])).size)",
      "7 8 4,5 9 2" },
    { "const grow = new Uint8Array(new ArrayBuffer(2, { maxByteLength: 8 })); let c = 0; for (const x of grow) { if (c++ === 0) grow.buffer.resize(6); } console.log(c); const it = grow.values(); grow.buffer.resize(1); console.log([...it].length)",
      "6|1" },
    { "const live = new Uint8Array([1, 2, 3]); const lit = live.values(); console.log(lit.next().value); live[1] = 9; console.log(lit.next().value, lit.next().value, lit.next().done, lit.next().done)",
      "1|9 3 true true" },
    { "class T extends Uint8Array {}; console.log([...new T([5, 6])].join()); Uint8Array.prototype[Symbol.iterator] = function* () { yield 'own'; }; console.log([...new Uint8Array(2)].join()); for (const z of new Uint8Array(1)) console.log(z)",
      "5,6|own|own" },
    { "const t = f => { try { return f() } catch (x) { return x.constructor.name + ': ' + x.message } }; const buf = new ArrayBuffer(4); const v = new Uint8Array(buf); const e = v.entries(); e.next(); buf.transfer(); console.log(t(() => e.next())); const b2 = new ArrayBuffer(4); const v2 = new Uint8Array(b2); let seen = 0; console.log(t(() => { for (const x of v2) { seen++; b2.transfer() } }), seen); const r = new ArrayBuffer(4, { maxByteLength: 8 }); const v3 = new Uint8Array(r, 0, 4); const i3 = v3.values(); r.resize(2); console.log(t(() => i3.next())); let m = 0; for (const x of new Uint32Array(0)) m++; console.log(m)",
      "TypeError: Cannot perform Array Iterator.prototype.next on a detached ArrayBuffer|TypeError: Cannot perform Array Iterator.prototype.next on a detached ArrayBuffer 1|TypeError: Cannot perform Array Iterator.prototype.next on a detached ArrayBuffer|0" },
    { "(async () => { let t = 0; for await (const x of new Uint8Array([1, 2, 3])) t += x; console.log(t) })()",
      "6" },
    { 0, 0 }
};

static int check(const zcase_t *cs, uint32_t every, int poison) {
    int i, bad = 0;
    for (i = 0; cs[i].src; i++) {
        const char *got;
        if (js_init(&g_vm, g_mem, ARENA) != 0) return -1;
        js_gc_run_config(&g_vm, 0, every, 0);
        js_gc_config(&g_vm, 0, poison, 0);
        got = run(cs[i].src);
        if (strcmp(got, cs[i].want) != 0) {
            printf("  case %d (every %u): %.200s\n    got  %.300s\n    want %s\n", i, every, cs[i].src, got, cs[i].want);
            bad++;
        }
        if (js_gc_check(&g_vm) != 0) { printf("  case %d: heap check failed\n", i); bad++; }
    }
    return bad;
}

static void test_zs_cases_default(void) { TEST_ASSERT_EQUAL(0, check(k_zs, 0, 0)); }
static void test_zs_cases_stress(void) { TEST_ASSERT_EQUAL(0, check(k_zs, 61, 1)); }
static void test_ti_cases_default(void) { TEST_ASSERT_EQUAL(0, check(k_ti, 0, 0)); }
static void test_ti_cases_stress(void) { TEST_ASSERT_EQUAL(0, check(k_ti, 61, 1)); }

/* the codec state is dropped at the end of the stream and the paused
 * chunk with it: after a 3 MiB inflation the live set is small again */
static void test_zs_state_released(void) {
    js_gc_stats_t st;
    TEST_ASSERT_EQUAL(0, js_init(&g_vm, g_mem, ARENA));
    TEST_ASSERT_EQUAL_STRING("3145728",
        run("globalThis.keep = []; (async () => { const c = new CompressionStream('gzip'), w = c.writable.getWriter(); const z = new Uint8Array(1 << 20); w.write(z); w.write(z); w.write(z); w.close(); "
            "for await (const p of c.readable) keep.push(p); const d = new DecompressionStream('gzip'), dw = d.writable.getWriter(); for (const p of keep) dw.write(p); dw.close(); let n = 0; "
            "for await (const p of d.readable) n += p.length; keep = d; console.log(n) })()"));
    (void)js_gc(&g_vm);
    js_gc_stats(&g_vm, &st);
    /* the stream object stays reachable (keep), its 33 KiB decoder and
     * 64 KiB scratch buffer do not */
    TEST_ASSERT_TRUE(st.live < 400u * 1024u);
}

/* without the pause the same single chunk would be inflated to 3 MiB
 * of queued chunks at once: the reader starts only after 20 ticks */
static void test_zs_pause_without_reader(void) {
    TEST_ASSERT_EQUAL(0, js_init(&g_vm, g_mem, ARENA));
    TEST_ASSERT_EQUAL_STRING("true|3145728 48",
        run("(async () => { const c = new CompressionStream('deflate-raw'), w = c.writable.getWriter(); const z = new Uint8Array(1 << 20); w.write(z); w.write(z); w.write(z); w.close(); const parts = []; "
            "for await (const p of c.readable) parts.push(p); let n = 0; for (const p of parts) n += p.length; const all = new Uint8Array(n); n = 0; for (const p of parts) { all.set(p, n); n += p.length; } "
            "const d = new DecompressionStream('deflate-raw'), dw = d.writable.getWriter(); const wp = dw.write(all); let settled = false; wp.then(() => settled = true); dw.close(); "
            "for (let i = 0; i < 20; i++) await 0; console.log(!settled); let m = 0, ch = 0; for await (const p of d.readable) { m += p.length; ch++ } console.log(m, ch) })()"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_zs_cases_default);
    RUN_TEST(test_zs_cases_stress);
    RUN_TEST(test_ti_cases_default);
    RUN_TEST(test_ti_cases_stress);
    RUN_TEST(test_zs_state_released);
    RUN_TEST(test_zs_pause_without_reader);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
