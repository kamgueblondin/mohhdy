/* Lot 154 (US-031): string builders for `s += piece` (wf_jsrun.c), on
 * the host.
 *
 * A loop that grows a string with `s += piece` used to copy the whole
 * string at every step: 100 000 pieces made gigabytes of copies and
 * exhausted the 3 MiB arena. When the assignment is a statement, the
 * variable a declared binding and both sides strings (or numbers,
 * booleans, null, undefined), the new string gets spare room and the
 * binding is flagged as its only holder; the next append writes into the
 * room. Any other access to the binding (a read, a closure, a copy of a
 * for-let scope) clears the flag, so no string anything else can see ever
 * changes. The programs below check that: snapshots taken in the middle
 * (arrays, closures, object keys, Map keys, template literals, JSON,
 * generators, getters, the value of the assignment expression) keep their
 * value; a function called by the piece that appends to the same variable;
 * surrogate halves joining across appends; const and TDZ errors; a throw
 * in the middle. The console lines are compared with node v24 (the
 * expectations were produced by node), in the default mode and with a
 * collection inside the run every 13 allocations and freed blocks
 * poisoned. The other tests check the counters and that the builder keeps
 * the arena small without any collection. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsi.h"

#define ARENA (3u * 1024u * 1024u)
static unsigned char g_mem[ARENA] __attribute__((aligned(16)));
static js_vm_t g_vm;
static char g_out[8192];

static void fresh(void) { TEST_ASSERT_EQUAL(0, js_init(&g_vm, g_mem, ARENA)); }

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

typedef struct { const char *src, *want; } scase_t;

static const scase_t k_cases[] = {
    { "let s = ''; for (let i = 0; i < 100000; i++) s += 'p' + (i % 10); console.log(s.length, s.slice(0, 6), s.slice(-4), s.charCodeAt(50001))",
      "200000 p0p1p2 p8p9 48" },
    { "let s = ''; for (let i = 0; i < 30000; i++) s = s + i; console.log(s.length, s.slice(-10))",
      "138890 2999829999" },
    { "let s = 'start:'; for (let i = 0; i < 5000; i++) { s += i; s += ',' } console.log(s.length, s.indexOf('4999,'), s.lastIndexOf('start'))",
      "23896 23891 0" },
    { "var g = ''; for (var i = 0; i < 20000; i++) g += 'ab'; console.log(g.length, typeof g)",
      "40000 string" },
    { "function f(n) { let r = ''; for (let i = 0; i < n; i++) r += String.fromCharCode(97 + i % 26); return r } console.log(f(26 * 1000).slice(-26), f(5).length)",
      "abcdefghijklmnopqrstuvwxyz 5" },
    { "let s = ''; for (let i = 0; i < 3000; i++) s += i % 2 ? 1.5 : true; console.log(s.length, s.slice(0, 13))",
      "10500 true1.5true1." },
    { "let s = ''; for (let i = 0; i < 2000; i++) s += null; s += undefined; console.log(s.length, s.slice(-13))",
      "8009 nullundefined" },
    { "let s = ''; for (let i = 0; i < 2000; i++) s += {toString() { return 'o' }}; console.log(s.length, s.slice(0, 3))",
      "2000 ooo" },
    { "let s = ''; for (let i = 0; i < 2000; i++) s += [i]; console.log(s.length)",
      "6890" },
    { "let s = 'x'; for (let i = 0; i < 2000; i++) s += ''; console.log(s, s.length)",
      "x 1" },
    { "let s = ''; let t; for (let i = 0; i < 300; i++) { s += 'ab'; if (i == 100) t = s } console.log(t.length, s.length, t === s.slice(0, 202))",
      "202 600 true" },
    { "let s = ''; const keep = []; for (let i = 0; i < 200; i++) { s += 'xy'; if (i % 50 == 0) keep.push(s) } console.log(keep.map(k => k.length).join(), s.length)",
      "2,102,202,302 400" },
    { "let s = ''; const f = () => s; for (let i = 0; i < 200; i++) s += 'q'; const a = f(); for (let i = 0; i < 100; i++) s += 'r'; console.log(a.length, s.length, a.endsWith('q'))",
      "200 300 true" },
    { "let s = 'a'.repeat(100); function app() { s += 'Z'; return 'w' } for (let i = 0; i < 50; i++) s += app(); console.log(s.length, s.slice(98, 106))",
      "150 aawwwwww" },
    { "let s = 'b'.repeat(80); let o = {}; for (let i = 0; i < 100; i++) { s += 'k'; if (i == 10) o[s] = 1 } console.log(Object.keys(o)[0].length, s.length)",
      "91 180" },
    { "let s = 'c'.repeat(80); const m = new Map(); for (let i = 0; i < 100; i++) { s += 'm'; if (i == 20) m.set(s, i) } console.log([...m.keys()][0].length, m.get('c'.repeat(80) + 'm'.repeat(21)))",
      "101 20" },
    { "let s = 'd'.repeat(70); let u = ''; for (let i = 0; i < 100; i++) { s += 'e'; if (i == 30) u = `${s}!` } console.log(u.length, s.length)",
      "102 170" },
    { "let s = 'e'.repeat(70); function* g() { for (let i = 0; i < 50; i++) { s += 'f'; if (i == 9) yield s } } const it = g(); const y = it.next().value; it.next(); console.log(y.length, s.length)",
      "80 120" },
    { "let s = 'f'.repeat(70); let snap; for (let i = 0; i < 100; i++) { s += 'g'; if (i == 40) snap = JSON.stringify({s}) } console.log(snap.length, s.length)",
      "119 170" },
    { "let s = 'g'.repeat(70); let p; for (let i = 0; i < 100; i++) { s += 'h'; if (i == 15) p = typeof s + s.length } console.log(p, s.length)",
      "string86 170" },
    { "const fs = []; let s = 'h'.repeat(70); for (let i = 0; i < 40; i++) { s += 'i'; fs.push(() => s.length) } console.log(fs[0](), s.length)",
      "110 110" },
    { "let out = []; for (let i = 0, s = 'k'.repeat(70); i < 30; i++, s += 'l') out.push(() => s.length); console.log(out[0](), out[29]())",
      "70 99" },
    { "let s = 'k'.repeat(70); const arr = []; for (let i = 0; i < 30; i++) { s += 'z'; arr[i] = s } console.log(arr[0].length, arr[29].length, arr[0] === arr[1])",
      "71 100 false" },
    { "let s = 'm'.repeat(70), c = 0; for (let i = 0; i < 30; i++) { s += 'n'; if (s === 'm'.repeat(70) + 'n'.repeat(i + 1)) c++ } console.log(c)",
      "30" },
    { "let a = 'x'.repeat(100), b; for (let i = 0; i < 10; i++) { a += 'y'; b = a } a += 'z'; console.log(b.length, a.length, b.endsWith('y'))",
      "110 111 true" },
    { "let s = 'q'.repeat(100); let w = (s += 'r'); s += 's'; console.log(w.length, s.length)",
      "101 102" },
    { "let s = 'q'.repeat(100); const obj = {get v() { return s }}; for (let i = 0; i < 10; i++) s += 't'; const v1 = obj.v; s += 'u'; console.log(v1.length, s.length)",
      "110 111" },
    { "const s0 = 'const'; let r = s0; for (let i = 0; i < 100; i++) r += '-'; console.log(s0, r.length)",
      "const 105" },
    { "let s = 'e'.repeat(64); s += '\\ud83d'; s += '\\ude00'; console.log(s.length, s.codePointAt(64), [...s].length)",
      "66 128512 65" },
    { "let s = ''; for (let i = 0; i < 1000; i++) s += '\\u00e9\\u4e2d'; console.log(s.length, s.charCodeAt(1999), encodeURIComponent(s.slice(0, 2)))",
      "2000 20013 %C3%A9%E4%B8%AD" },
    { "const c = 'x'.repeat(70); try { c += 'y' } catch (e) { console.log(e.name, c.length) }",
      "TypeError 70" },
    { "try { tdz += 'a'; let tdz = '' } catch (e) { console.log(e.name) }",
      "ReferenceError" },
    { "let s = 'v'.repeat(100); try { for (let i = 0; i < 10; i++) s += (i == 5 ? (() => { throw new Error('boom') })() : 'w') } catch (e) { console.log(e.message, s.length) }",
      "boom 105" },
    { 0, 0 }
};

static void check_cases(uint32_t every, int poison) {
    int i, bad = 0;
    for (i = 0; k_cases[i].src; i++) {
        const char *got;
        fresh();
        js_gc_run_config(&g_vm, 0, every, 0);
        js_gc_config(&g_vm, 0, poison, 0);
        got = run(k_cases[i].src);
        if (strcmp(got, k_cases[i].want) != 0) {
            printf("  case %d (every %u): %s\n    got  %.300s\n    want %s\n", i, every, k_cases[i].src, got, k_cases[i].want);
            bad++;
        }
        TEST_ASSERT_EQUAL(0, js_gc_check(&g_vm));
    }
    TEST_ASSERT_EQUAL(0, bad);
}

static void test_cases(void) { check_cases(0, 0); }
static void test_cases_stress(void) { check_cases(13, 1); }

/* 100 000 appends: a few dozen new blocks, the rest in place, and the
 * arena stays small even with every collection off */
static void test_counters_and_memory(void) {
    js_gc_stats_t st;
    fresh();
    js_gc_config(&g_vm, 0, 0, 1);
    TEST_ASSERT_EQUAL_STRING("400000",
        run("let s = ''; for (let i = 0; i < 100000; i++) s += 'abcd'; console.log(s.length)"));
    js_gc_stats(&g_vm, &st);
    TEST_ASSERT_EQUAL(0, (int)st.runs);
    TEST_ASSERT_TRUE(st.sb_appends > 99000u);
    TEST_ASSERT_TRUE(st.sb_grows < 40u);
    TEST_ASSERT_TRUE(js_mem_used(&g_vm) < 2u * 1024u * 1024u);
    /* s = s + piece too */
    fresh();
    js_gc_config(&g_vm, 0, 0, 1);
    TEST_ASSERT_EQUAL_STRING("300000", run("let s = ''; for (let i = 0; i < 100000; i++) s = s + 'xyz'; console.log(s.length)"));
    js_gc_stats(&g_vm, &st);
    TEST_ASSERT_TRUE(st.sb_appends > 99000u);
}

/* what the builder does not take: global object properties, expression
 * values, members; they stay correct, through the collector when needed */
static void test_not_taken_paths(void) {
    js_gc_stats_t st;
    fresh();
    TEST_ASSERT_EQUAL_STRING("20000 2",
        run("var o = {s: ''}; for (let i = 0; i < 10000; i++) o.s += 'ab'; console.log(o.s.length, o.s.slice(-2).length)"));
    js_gc_stats(&g_vm, &st);
    TEST_ASSERT_EQUAL(0, (int)st.sb_appends);
    TEST_ASSERT_TRUE(st.inrun_runs > 0);       /* quadratic garbage: the collector inside the run took it */
    fresh();
    TEST_ASSERT_EQUAL_STRING("4000 4000",
        run("let s = '', t = ''; for (let i = 0; i < 2000; i++) t = (s += 'ab'); console.log(s.length, t.length)"));
    js_gc_stats(&g_vm, &st);
    TEST_ASSERT_EQUAL(0, (int)st.sb_appends);
}

/* the flag never leaks into a copy of the binding */
static void test_flag_cleared_on_access(void) {
    fresh();
    TEST_ASSERT_EQUAL(JS_OK, run_rc("let s = 'q'.repeat(100); s += 'a'; s += 'b'"));
    TEST_ASSERT_EQUAL_STRING("102 102 103", run("const c = s; s += 'c'; console.log(c.length, c.length, s.length)"));
    TEST_ASSERT_EQUAL_STRING("103 104", run("const d = s; s += 'd'; console.log(d.length, s.length)"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_cases);
    RUN_TEST(test_cases_stress);
    RUN_TEST(test_counters_and_memory);
    RUN_TEST(test_not_taken_paths);
    RUN_TEST(test_flag_cleared_on_access);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
