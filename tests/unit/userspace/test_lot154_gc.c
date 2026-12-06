/* Lot 154 (US-031): collection inside a running script (wf_jsgc.c
 * js_gc_run), on the host.
 *
 * Until Lot 153 the arena was reclaimed only between runs, so one long
 * loop, one promise chain or one async function that made garbage filled
 * the 3 MiB arena. Now an allocation inside a run collects when enough
 * was allocated since the last collection, and an allocation that finds
 * the arena full collects and retries. The roots are those of js_gc plus
 * the private stack, the running coroutines and the stacks they were
 * resumed from, the callee-saved registers, the host's argument array and
 * the extra root areas (the parser, JSON.stringify and RegExp statics).
 *
 * Each program below runs twice in a fresh realm: once with the default
 * triggers, once with a collection every 61 allocations and freed blocks
 * poisoned (a block collected while in use shows up as a wrong value).
 * The console lines are compared with what node v24 prints for the same
 * program (the expectations were produced by node). The other tests check
 * that the same garbage loop fails without the collection inside runs
 * (so the scenarios mean something), the full-arena retry, a collection
 * from a native inside a generator inside an async function, the host's
 * arguments, the extra roots and their bound, and the heap invariants. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsi.h"

#define ARENA (3u * 1024u * 1024u)
#define SMALL (1024u * 1024u)
static unsigned char g_mem[ARENA] __attribute__((aligned(16)));
static js_vm_t g_vm;
static char g_out[8192];

static void fresh_size(uint32_t size) {
    TEST_ASSERT_EQUAL(0, js_init(&g_vm, g_mem, size));
}

static int run_rc(const char *src) {
    int rc, n, i, k = 0;
    const char *log;
    js_log_clear(&g_vm);
    js_set_budget(&g_vm, 80000000u);
    rc = js_eval(&g_vm, src, (int)strlen(src), 0);
    if (rc == JS_OK) {
        js_set_budget(&g_vm, 80000000u);
        rc = js_run_jobs(&g_vm);
    }
    log = js_log_text(&g_vm, &n);
    while (n > 0 && log[n - 1] == '\n') n--;
    for (i = 0; i < n && k < (int)sizeof(g_out) - 1; i++) g_out[k++] = log[i] == '\n' ? '|' : log[i];
    g_out[k] = 0;
    if (rc != JS_OK) snprintf(g_out + k, sizeof(g_out) - (size_t)k, "!%s", js_last_error(&g_vm));
    return rc;
}

static const char *run(const char *src) { (void)run_rc(src); return g_out; }

typedef struct { const char *src, *want; } gcase_t;

static const gcase_t k_cases[] = {
    { "let keep = []; for (let i = 0; i < 200000; i++) { const o = {i, s: 'x' + i, a: [i, i + 1]}; if (i % 40000 == 0) keep.push(o.s + ':' + o.a[1]) } console.log(keep.join())",
      "x0:1,x40000:40001,x80000:80001,x120000:120001,x160000:160001" },
    { "let t = 0; for (let i = 0; i < 60000; i++) { const a = new Array(20).fill(i); t += a.length } console.log(t)",
      "1200000" },
    { "let m = new Map(); for (let i = 0; i < 50000; i++) { m.set('k' + (i % 100), {v: i}) } console.log(m.size, m.get('k99').v)",
      "100 49999" },
    { "let s = 0; for (let i = 0; i < 40000; i++) { s += JSON.stringify({a: i, b: [i, 'q' + i]}).length } console.log(s)",
      "1246670" },
    { "let n = 0; for (let i = 0; i < 20000; i++) n += JSON.parse('{\"x\":[1,2,{\"y\":\"' + i + '\"}]}').x[2].y.length; console.log(n)",
      "88890" },
    { "let c = 0; for (let i = 0; i < 20000; i++) c += ('a-b-c-' + i).split('-').map(x => x + x).join('+').length; console.log(c)",
      "357780" },
    { "let r = 0; for (let i = 0; i < 15000; i++) r += ('abc' + i).replace(/b(c)/g, (m, g) => g.toUpperCase() + m).length; console.log(r)",
      "123890" },
    { "let w = 0; for (let i = 0; i < 30000; i++) { const re = new RegExp('(?<d>\\\\d+)-' + (i % 7)); const mm = re.exec('x12-' + (i % 7)); w += mm.groups.d.length } console.log(w)",
      "60000" },
    { "let q = []; for (let i = 0; i < 30000; i++) { q.push({i}); if (q.length > 10) q.shift() } console.log(q.length, q[0].i)",
      "10 29990" },
    { "const big = []; for (let i = 0; i < 3000; i++) big.push({k: 'v' + (i * 7919 % 3000)}); big.sort((a, b) => ('' + a.k).localeCompare('' + b.k)); console.log(big[0].k, big[2999].k)",
      "v0 v999" },
    { "const arr = Array.from({length: 3000}, (_, i) => ({i, t: 't' + i})); console.log(arr.filter(o => o.t.length > 5).map(o => [o.i, o.t + '!']).length)",
      "0" },
    { "console.log(JSON.stringify(Array.from({length: 3000}, (_, i) => i), (k, v) => typeof v === 'number' ? 'n' + v : v).length)",
      "22891" },
    { "console.log(JSON.parse(JSON.stringify(Array.from({length: 3000}, (_, i) => ({i}))), (k, v) => k === 'i' ? 'v' + v : v)[2999].i)",
      "v2999" },
    { "let acc = 0; [...Array(20000).keys()].forEach(i => { acc += {a: [i]}.a[0] }); console.log(acc)",
      "199990000" },
    { "console.log(Array.from({length: 3000}, (_, i) => 'e' + i).reduce((a, b) => a.length > 100 ? b : a + b).length)",
      "75" },
    { "function deep(n) { const mine = {n, s: 'd' + n}; if (n == 0) { let z = 0; for (let i = 0; i < 20000; i++) z += [i].length; return mine.s + z } const r = deep(n - 1); return mine.n == n && mine.s == 'd' + n ? r : 'lost' } console.log(deep(50))",
      "d020000" },
    { "function rec(n, acc) { if (n == 0) return acc.length; const loc = 'L' + n; const junk = [loc, {loc}]; return rec(n - 1, acc + junk[1].loc[0]) } console.log(rec(50, ''))",
      "50" },
    { "function* g() { for (let i = 0; i < 60000; i++) { const t = {v: 'q' + i}; yield t.v } } let n = 0; for (const v of g()) n += v.length; console.log(n)",
      "348890" },
    { "function* inner() { for (let i = 0; i < 20000; i++) yield [i, 'i' + i] } function* outer() { for (const p of inner()) yield p[1] + {x: p[0]}.x } let k = 0; for (const v of outer()) k += v.length; console.log(k)",
      "197780" },
    { "async function f() { let tot = 0; for (let i = 0; i < 20000; i++) { await null; const o = {k: [i, 'z' + i]}; tot += o.k[1].length } return tot } f().then(v => console.log(v))",
      "108890" },
    { "async function a1(i) { await 0; return {v: 'a' + i} } async function a2() { let s = 0; for (let i = 0; i < 8000; i++) s += (await a1(i)).v.length; return s } a2().then(console.log)",
      "38890" },
    { "async function* ag() { for (let i = 0; i < 8000; i++) { await null; yield 'y' + i } } (async () => { let s = 0; for await (const v of ag()) s += v.length; console.log(s) })()",
      "38890" },
    { "let p = Promise.resolve(0); for (let i = 0; i < 4000; i++) p = p.then(v => v + ('p' + i).length); p.then(console.log)",
      "18890" },
    { "const wm = new WeakMap(); let live = {name: 'live'}; wm.set(live, 'kept'); for (let i = 0; i < 50000; i++) wm.set({i}, 'tmp' + i); console.log(wm.get(live), wm.has({}))",
      "kept false" },
    { "const ws = new WeakSet(); const keepers = []; for (let i = 0; i < 30000; i++) { const o = {i}; ws.add(o); if (i % 10000 == 0) keepers.push(o) } console.log(keepers.every(o => ws.has(o)))",
      "true" },
    { "let wr = new WeakRef({tag: 'x'}); let held = {tag: 'held'}; let wr2 = new WeakRef(held); for (let i = 0; i < 50000; i++) ({i}); console.log(wr2.deref().tag)",
      "held" },
    { "let tot = 0; for (let i = 0; i < 4000; i++) { const b = new Uint8Array(256); b[i % 256] = 7; tot += b.reduce((a, c) => a + c, 0) } console.log(tot)",
      "28000" },
    { "let L = 0; const te = new TextEncoder(), td = new TextDecoder(); for (let i = 0; i < 20000; i++) L += td.decode(te.encode('h\\u00e9llo' + i)).length; console.log(L)",
      "188890" },
    { "(async () => { const parts = []; for (let i = 0; i < 200; i++) parts.push('chunk ' + i + ' ' + 'z'.repeat(i % 50)); const src = new Blob(parts).stream().pipeThrough(new CompressionStream('gzip')).pipeThrough(new DecompressionStream('gzip')).pipeThrough(new TextDecoderStream()); let n = 0, k = 0; for await (const c of src) { n += c.length; k++ } console.log(n, k > 0) })()",
      "6790 true" },
    { "(async () => { let total = 0; for (let r = 0; r < 60; r++) { const rs = new ReadableStream({ start(c) { for (let i = 0; i < 50; i++) c.enqueue('r' + r + 'i' + i); c.close() } }); const rd = rs.getReader(); for (;;) { const {done, value} = await rd.read(); if (done) break; total += value.length } } console.log(total) })()",
      "16900" },
    { 0, 0 }
};

static void check_cases(uint32_t every, int poison) {
    int i, bad = 0;
    js_gc_stats_t st;
    for (i = 0; k_cases[i].src; i++) {
        const char *got;
        fresh_size(ARENA);
        js_gc_run_config(&g_vm, 0, every, 0);
        js_gc_config(&g_vm, 0, poison, 0);
        got = run(k_cases[i].src);
        if (strcmp(got, k_cases[i].want) != 0) {
            printf("  case %d (every %u): %s\n    got  %.300s\n    want %s\n", i, every, k_cases[i].src, got, k_cases[i].want);
            bad++;
        }
        TEST_ASSERT_EQUAL(0, js_gc_check(&g_vm));
        js_gc_stats(&g_vm, &st);
        if (every) TEST_ASSERT_TRUE(st.inrun_runs > 0);
    }
    TEST_ASSERT_EQUAL(0, bad);
}

static void test_cases_default_triggers(void) { check_cases(0, 0); }
static void test_cases_stress_poison(void) { check_cases(61, 1); }

/* the first scenario makes about 30 MiB of garbage in one run */
static const char *k_churn =
    "let keep = []; for (let i = 0; i < 200000; i++) { const o = {i, s: 'x' + i, a: [i, i + 1]};"
    " if (i % 40000 == 0) keep.push(o.s) } console.log(keep.length, keep[4])";

static void test_long_run_needs_inrun_collection(void) {
    js_gc_stats_t st;
    fresh_size(ARENA);
    TEST_ASSERT_EQUAL_STRING("5 x160000", run(k_churn));
    js_gc_stats(&g_vm, &st);
    TEST_ASSERT_TRUE(st.inrun_runs >= 10);
    TEST_ASSERT_TRUE(st.freed_total > 20u * 1024u * 1024u);
    TEST_ASSERT_EQUAL(0, js_gc_check(&g_vm));
    /* the Lot 153 behaviour: the same run fills the arena */
    fresh_size(ARENA);
    js_gc_run_config(&g_vm, 0, 0, 1);
    TEST_ASSERT_EQUAL(JS_ABORTED, run_rc(k_churn));
    TEST_ASSERT_NOT_NULL(strstr(g_out, "out of memory"));
    js_gc_stats(&g_vm, &st);
    TEST_ASSERT_EQUAL(0, (int)st.inrun_runs);
    /* js_gc_config off stops both */
    fresh_size(ARENA);
    js_gc_config(&g_vm, 0, 0, 1);
    TEST_ASSERT_EQUAL(JS_ABORTED, run_rc(k_churn));
}

/* a step so large that only the full-arena path collects */
static void test_full_arena_retry(void) {
    js_gc_stats_t st;
    fresh_size(SMALL);
    js_gc_run_config(&g_vm, 0x7FFFFFFFu, 0, 0);
    TEST_ASSERT_EQUAL_STRING("400 4096",
        run("let n = 0, last; for (let i = 0; i < 400; i++) { last = 'y'.repeat(4096); n++ } console.log(n, last.length)"));
    js_gc_stats(&g_vm, &st);
    TEST_ASSERT_TRUE(st.inrun_full > 0);
    TEST_ASSERT_EQUAL(st.inrun_full, st.inrun_runs);
    TEST_ASSERT_EQUAL(0, js_gc_check(&g_vm));
    /* live data that does not fit still fails, with the same message */
    TEST_ASSERT_EQUAL(JS_ABORTED, run_rc("let a = []; for (;;) a.push('z'.repeat(8192) + a.length)"));
    TEST_ASSERT_NOT_NULL(strstr(g_out, "out of memory"));
    TEST_ASSERT_EQUAL(0, js_gc_check(&g_vm));
    /* and the realm is usable again once the array is gone */
    TEST_ASSERT_EQUAL_STRING("ok 3", run("a = null; let b = [1, 2, 3].map(x => 'q' + x); console.log('ok', b.length)"));
}

static uint32_t g_freed;
static jv gc_run_native(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)thisv; (void)argv; (void)argc; (void)m;
    g_freed = js_gc_run(vm);
    return jv_int(g_freed ? 1 : 0);
}

static void test_native_collects_inside(void) {
    fresh_size(ARENA);
    js_def_native(&g_vm, g_vm.global, "gcRun", gc_run_native, 0, 0);
    js_gc_config(&g_vm, 0, 1, 0);
    TEST_ASSERT_EQUAL_STRING("1 kept 3",
        run("let o = {v: 'kept'}; function mk() { let tmp = []; for (let i = 0; i < 2000; i++) tmp.push({i}); return tmp.length }"
            "mk(); const r = gcRun(); const arr = [1, 2, 3]; console.log(r, o.v, arr.length)"));
    TEST_ASSERT_TRUE(g_freed > 2000u * 16u);
    /* outside a run: refused */
    TEST_ASSERT_EQUAL(0, (int)js_gc_run(&g_vm));
    /* js_gc itself still refuses inside a run */
    TEST_ASSERT_EQUAL(0, js_gc_busy(&g_vm));
}

/* a generator resumed by an async function resumed by the job queue:
 * the frames of every stack in the chain keep their locals */
static void test_coroutine_chain(void) {
    fresh_size(ARENA);
    js_def_native(&g_vm, g_vm.global, "gcRun", gc_run_native, 0, 0);
    js_gc_config(&g_vm, 0, 1, 0);
    TEST_ASSERT_EQUAL_STRING("g0:a0:m|g1:a1:m|g2:a2:m|done 3",
        run("const mainLocal = {tag: 'm'};"
            "function* gen() { for (let i = 0; i < 3; i++) { const gl = {s: 'g' + i}; let junk = [];"
            "  for (let k = 0; k < 500; k++) junk.push({k}); junk = null; gcRun(); yield gl.s } }"
            "async function af() { const it = gen(); let n = 0; for (;;) { const al = {s: 'a' + n};"
            "  await null; const r = it.next(); if (r.done) break; gcRun();"
            "  console.log(r.value + ':' + al.s + ':' + mainLocal.tag); n++ } return n }"
            "af().then(n => console.log('done', n))"));
    TEST_ASSERT_EQUAL(0, js_gc_check(&g_vm));
}

/* the host's argument array is a root while the call runs */
static void test_host_arguments(void) {
    jv fn, args[2];
    uint32_t o;
    int rc;
    fresh_size(ARENA);
    js_def_native(&g_vm, g_vm.global, "gcRun", gc_run_native, 0, 0);
    js_gc_config(&g_vm, 0, 1, 0);
    TEST_ASSERT_EQUAL(JS_OK, run_rc("function use(a, b) { let t = []; for (let i = 0; i < 3000; i++) t.push([i]);"
                                    " t = null; gcRun(); console.log(a.name, b) }"));
    fn = js_get_c(&g_vm, jv_obj(g_vm.global), "use");
    o = js_obj_new(&g_vm, JS_CLASS_OBJECT, g_vm.p_object);
    js_define(&g_vm, o, js_intern(&g_vm, "name", 4), jv_str(js_str_c(&g_vm, "from the host")), P_DEFAULT);
    args[0] = jv_obj(o);
    args[1] = jv_str(js_str_c(&g_vm, "second"));
    js_log_clear(&g_vm);
    rc = js_call_value(&g_vm, fn, jv_undef(), args, 2, 0);
    TEST_ASSERT_EQUAL(JS_OK, rc);
    TEST_ASSERT_TRUE(g_freed > 0);
    TEST_ASSERT_EQUAL_STRING("from the host second\n", js_log_text(&g_vm, &rc));
    TEST_ASSERT_EQUAL(JS_CLASS_OBJECT, JOBJ(&g_vm, o)->cls);
}

static uint32_t g_xref;
static jv xr_native(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)thisv; (void)argv; (void)argc;
    if (m == 0) {
        g_xref = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);   /* only this static keeps it */
        js_define(vm, g_xref, js_intern(vm, "v", 1), jv_int(42), P_DEFAULT);
    }
    return jv_undef();
}

static void test_extra_roots(void) {
    int mark, i;
    fresh_size(ARENA);
    js_def_native(&g_vm, g_vm.global, "gcRun", gc_run_native, 0, 0);
    js_def_native(&g_vm, g_vm.global, "mk", xr_native, 0, 0);
    js_gc_config(&g_vm, 0, 1, 0);
    mark = js_gc_root_push(&g_vm, &g_xref, (uint32_t)sizeof(g_xref));
    TEST_ASSERT_EQUAL(JS_OK, run_rc("mk(); gcRun()"));
    TEST_ASSERT_EQUAL(JS_CLASS_OBJECT, JOBJ(&g_vm, g_xref)->cls);
    TEST_ASSERT_EQUAL(42, (int)js_get_c(&g_vm, jv_obj(g_xref), "v").a);
    js_gc_root_pop(&g_vm, mark);
    /* popped: the next collection inside a run frees it (poisoned) */
    TEST_ASSERT_EQUAL(JS_OK, run_rc("gcRun()"));
    TEST_ASSERT_EQUAL(0xDB, JOBJ(&g_vm, g_xref)->cls);
    /* past JS_GC_XROOTS areas no collection runs inside a run */
    for (i = 0; i < JS_GC_XROOTS + 1; i++) js_gc_root_push(&g_vm, &g_xref, 4);
    TEST_ASSERT_EQUAL(JS_OK, run_rc("gcRun()"));
    TEST_ASSERT_EQUAL(0, (int)g_freed);
    js_gc_root_pop(&g_vm, 0);
    TEST_ASSERT_EQUAL(JS_OK, run_rc("gcRun()"));
    TEST_ASSERT_TRUE(g_freed > 0);
    TEST_ASSERT_EQUAL(0, g_vm.gc_nxr);
}

/* the parser, JSON and RegExp statics hold references while they allocate */
static void test_statics_under_stress(void) {
    fresh_size(ARENA);
    js_gc_run_config(&g_vm, 0, 1, 0);
    js_gc_config(&g_vm, 0, 1, 0);
    TEST_ASSERT_EQUAL_STRING("y 3 {\"a\":[1,\"two\",{\"b\":null}],\"c\":\"x\"} 2 A-b",
        run("const s = 'xy'.slice(1); const t = 'abc'.length;"
            "const j = JSON.stringify({a: [1, 'two', {b: null}], c: 'x'}, (k, v) => v === 3 ? 0 : v);"
            "const m = /(?<first>a)-(?<second>b)/.exec('a-b'); const up = 'a-b'.replace(/(?<x>a)/, (q) => q.toUpperCase());"
            "console.log(s, t, j, Object.keys(m.groups).length, up)"));
    TEST_ASSERT_EQUAL(0, js_gc_check(&g_vm));
    TEST_ASSERT_EQUAL(0, g_vm.gc_nxr);
}

int main(void) {
    unity_init();
    RUN_TEST(test_cases_default_triggers);
    RUN_TEST(test_cases_stress_poison);
    RUN_TEST(test_long_run_needs_inrun_collection);
    RUN_TEST(test_full_arena_retry);
    RUN_TEST(test_native_collects_inside);
    RUN_TEST(test_coroutine_chain);
    RUN_TEST(test_host_arguments);
    RUN_TEST(test_extra_roots);
    RUN_TEST(test_statics_under_stress);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
