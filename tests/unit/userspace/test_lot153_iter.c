/* Lot 153 (US-031): %IteratorPrototype%, the Iterator global and the
 * iterator helpers (wf_jsiter.c), the iterator prototypes of the
 * built-in iterators and the generator prototypes (wf_jsrt.c,
 * wf_jsco.c), on the host. Each test is written by hand; the expected
 * console lines were checked against node v24.22.1 (V8's messages). */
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

/* ---- the Iterator global ---- */

static void test_iterator_global(void) {
    CHECK("console.log(typeof Iterator, Iterator.name, Iterator.length, Iterator.prototype.constructor === Iterator)",
          "function Iterator 0 true");
    CHECK(TRY "console.log(t(() => new Iterator())); console.log(t(() => Iterator()))",
          "TypeError: Abstract class Iterator not directly constructable|TypeError: Constructor Iterator requires 'new'");
    CHECK("console.log(Object.getOwnPropertyNames(Iterator.prototype).sort().join())",
          "constructor,drop,every,filter,find,flatMap,forEach,map,reduce,some,take,toArray");
    CHECK("console.log(Object.prototype.toString.call(Iterator.prototype), Iterator.prototype[Symbol.toStringTag])",
          "[object Iterator] Iterator");
    CHECK("console.log(Iterator.prototype.map.length, Iterator.prototype.reduce.length, Iterator.prototype.toArray.length,"
          " Iterator.from.length)", "1 1 0 1");
    CHECK("console.log(Object.keys(Iterator.prototype).length, Object.getOwnPropertyDescriptor(Iterator.prototype, 'map').enumerable)",
          "0 false");
}

static void test_subclass(void) {
    CHECK("class Nat extends Iterator { constructor() { super(); this.n = 0; } next() {"
          " return this.n < 3 ? { value: this.n++, done: false } : { value: undefined, done: true }; } }"
          " const n = new Nat(); console.log(n instanceof Iterator, n.map(x => x + 1).toArray().join(), new Nat().reduce((a, b) => a + b))",
          "true 1,2,3 3");
    CHECK("class E extends Iterator { next() { return { done: true }; } } console.log([...new E()].length)", "0");
}

static void test_tag_setter(void) {
    CHECK(TRY "console.log(t(() => { Iterator.prototype[Symbol.toStringTag] = 'x'; }))",
          "TypeError: Cannot assign to read only property 'Symbol(Symbol.toStringTag)' of object '[object Object]'");
    CHECK("const o = Object.create(Iterator.prototype); o[Symbol.toStringTag] = 'Mine';"
          " console.log(Object.prototype.toString.call(o), Object.getOwnPropertyDescriptor(o, Symbol.toStringTag).value)",
          "[object Mine] Mine");
    CHECK("const o = Object.create(Iterator.prototype); o.constructor = 5; console.log(o.constructor, Iterator.prototype.constructor === Iterator)",
          "5 true");
}

/* ---- the prototype chain of the built-in iterators ---- */

static void test_builtin_chain(void) {
    CHECK("const pr = Object.getPrototypeOf; console.log(pr(pr([].values())) === Iterator.prototype,"
          " pr(pr(new Map().keys())) === Iterator.prototype, pr(pr(new Set().values())) === Iterator.prototype,"
          " pr(pr(''[Symbol.iterator]())) === Iterator.prototype)",
          "true true true true");
    CHECK("const s = x => Object.prototype.toString.call(x); console.log(s([].keys()), s(new Map().entries()), s(new Set().values()),"
          " s('a'[Symbol.iterator]()))",
          "[object Array Iterator] [object Map Iterator] [object Set Iterator] [object String Iterator]");
    CHECK("console.log([1, 2].values() instanceof Iterator, new Map([[1, 2]]).entries().map(([k, v]) => k + v).toArray().join())",
          "true 3");
}

static void test_generator_chain(void) {
    CHECK("function* g() {} const pr = Object.getPrototypeOf; console.log(typeof g.prototype, pr(g()) === g.prototype,"
          " pr(pr(pr(g()))) === Iterator.prototype, g() instanceof Iterator, g.prototype.hasOwnProperty('constructor'))",
          "object true true true false");
    CHECK("function* g() { yield 1; } g.prototype.hi = function () { return 7; }; console.log(g().hi(), g().next().value)", "7 1");
    CHECK("function* g() { yield 1; yield 2; yield 3; } console.log(g().map(x => x * 2).toArray().join(), g().drop(1).take(1).toArray().join())",
          "2,4,6 2");
}

/* ---- the lazy helpers ---- */

static void test_map(void) {
    CHECK("const m = [1, 2, 3, 4, 5].values().map((x, i) => x * 10 + i);"
          " console.log(Object.prototype.toString.call(m), m.next().value, [...m].join())",
          "[object Iterator Helper] 10 21,32,43,54");
    CHECK(TRY "console.log(t(() => [1].values().map(5)), '|', t(() => [1].values().map()))",
          "TypeError: number 5 is not a function | TypeError: undefined is not a function");
    CHECK(TRY "console.log(t(() => Iterator.prototype.map.call(5, x => x)))",
          "TypeError: Iterator.prototype.map called on non-object");
}

static void test_filter_take_drop(void) {
    CHECK("console.log([1, 2, 3, 4, 5].values().filter(x => x % 2).toArray().join())", "1,3,5");
    CHECK("console.log([1, 2, 3, 4, 5].values().take(2).toArray().join(), [1, 2, 3, 4, 5].values().drop(3).toArray().join())",
          "1,2 4,5");
    CHECK("console.log([1, 2, 3].values().drop(0).toArray().join(), [1, 2, 3].values().drop(5).toArray().length,"
          " [1, 2, 3].values().take(0).toArray().length)", "1,2,3 0 0");
    CHECK(TRY "console.log(t(() => [1].values().take(-1)), '|', t(() => [1].values().take(NaN)), '|', t(() => [1].values().drop('x')))",
          "RangeError: -1 must be positive | RangeError: NaN must be positive | RangeError: x must be positive");
    CHECK("const inf = Iterator.from({ next() { return { value: 1, done: false }; } }); console.log(inf.take(Infinity).take(3).toArray().join())",
          "1,1,1");
    CHECK("const tk = [1, 2, 3].values().take(1); console.log(JSON.stringify(tk.next()), JSON.stringify(tk.next()))",
          "{\"value\":1,\"done\":false} {\"done\":true}");
}

static void test_flatmap(void) {
    CHECK("console.log([1, 2].values().flatMap(x => [x, x * 10]).toArray().join())", "1,10,2,20");
    CHECK("function* g() { yield 'a'; yield 'b'; } console.log([1, 2].values().flatMap(x => new Set([x, x + 10])).toArray().join(),"
          " [1].values().flatMap(() => g()).toArray().join())", "1,11,2,12 a,b");
    CHECK(TRY "console.log(t(() => [1].values().flatMap(x => x).toArray()), '|', t(() => [1].values().flatMap(x => 'ab').toArray()))",
          "TypeError: Iterator.prototype.flatMap called on non-object | TypeError: Iterator.prototype.flatMap called on non-object");
    CHECK("const fm = [[1, 2], [3]].values().flatMap(x => x); console.log(JSON.stringify(fm.next()), JSON.stringify(fm.return()),"
          " JSON.stringify(fm.next()))", "{\"value\":1,\"done\":false} {\"done\":true} {\"done\":true}");
}

/* ---- the eager methods ---- */

static void test_eager(void) {
    CHECK(TRY "console.log([1, 2, 3].values().reduce((a, b) => a + b), [1, 2, 3].values().reduce((a, b) => a + b, 10),"
          " t(() => [].values().reduce((a, b) => a + b)))", "6 16 TypeError: Reduce of a done iterator with no initial value");
    CHECK("const s = []; [1, 2].values().forEach((x, i) => s.push(x + ':' + i)); console.log(s.join())", "1:0,2:1");
    CHECK("console.log([1, 2, 3].values().some(x => x > 2), [1, 2, 3].values().every(x => x > 2), [1, 2, 3].values().find(x => x > 1))",
          "true false 2");
    CHECK(TRY "console.log(t(() => Iterator.prototype.toArray.call({})))", "TypeError: undefined is not a function");
    CHECK(TRY "console.log(t(() => Iterator.prototype.toArray.call({ next() { return 5; } })))",
          "TypeError: Iterator result 5 is not an object");
    CHECK("console.log([1, 2, 3].values().reduce((a, b, i) => a + '/' + b + '@' + i, 's'))", "s/1@0/2@1/3@2");
}

/* ---- closing the underlying iterator ---- */

static void test_closing(void) {
    CHECK("let closed = 0; const src = { i: 0, next() { return { value: this.i++, done: false }; }, return() { closed++; return {}; } };"
          " console.log(Iterator.from(src).take(2).toArray().join(), closed); Iterator.from(src).some(x => x > 5); console.log(closed)",
          "0,1 1|2");
    CHECK(TRY "let closed = 0; const src = { next() { return { value: 1, done: false }; }, return() { closed++; throw new Error('ignored'); } };"
          " console.log(t(() => Iterator.from(src).map(x => { throw new RangeError('r'); }).next()), closed)",
          "RangeError: r 1");
    CHECK("const g = (function* () { try { yield 1; yield 2; } finally { console.log('gfin'); } })(); const gm = g.map(x => x);"
          " gm.next(); console.log(JSON.stringify(gm.return())); console.log(JSON.stringify(gm.next()))",
          "gfin|{\"done\":true}|{\"done\":true}");
    CHECK("const fresh = [1, 2].values().map(x => x); console.log(JSON.stringify(fresh.return()), JSON.stringify(fresh.next()))",
          "{\"done\":true} {\"done\":true}");
}

static void test_reentrancy(void) {
    CHECK(TRY "const it2 = [1, 2].values().map(function (x) { return it2.next(); }); console.log(t(() => it2.next()))",
          "TypeError: Generator is already running");
    CHECK(TRY "const h = [1].values().map(x => x); console.log(t(() => h.next.call({}))); console.log(t(() => h.return.call(5)))",
          "TypeError: Method Iterator Helper.prototype.next called on incompatible receiver #<Object>|"
          "TypeError: Method Iterator Helper.prototype.return called on incompatible receiver 5");
}

/* ---- Iterator.from ---- */

static void test_from(void) {
    CHECK("console.log(Iterator.from([5, 6]).toArray().join(), Iterator.from('ab').toArray().join())", "5,6 a,b");
    CHECK(TRY "console.log(t(() => Iterator.from(5)))", "TypeError: Iterator.from called on non-object");
    CHECK("const src = { i: 0, next() { return { value: this.i++, done: this.i > 3 }; }, return() { console.log('closed'); return {}; } };"
          " const w = Iterator.from(src); console.log(Object.prototype.toString.call(w), w instanceof Iterator, w.next().value, typeof w.return);"
          " w.return()", "[object Iterator] true 0 function|closed");
    CHECK("const a = [1].values(); console.log(Iterator.from(a) === a)", "true");
    CHECK("console.log(Iterator.from({ next() { return { done: true }; } }).toArray().length)", "0");
}

/* ---- the helpers in the language ---- */

static void test_language(void) {
    CHECK("const out = []; for (const x of [10, 20].values().map(x => x + 1)) out.push(x); console.log(out.join())", "11,21");
    CHECK("function* g() { yield 1; yield 2; yield 3; } const [a, b, ...rest] = g().map(x => x * x); console.log(a, b, rest.join())",
          "1 4 9");
    CHECK("function* g() { yield 1; yield 2; yield 3; } console.log(new Set(g().map(x => x % 2)).size, new Map(g().map(x => [x, x])).get(2),"
          " Array.from(g().map(String)).join('|'))", "2 2 1|2|3");
    CHECK("console.log([...'h\\u00e9llo'[Symbol.iterator]().map(c => c.toUpperCase())].join(''))", "H\xc3\x89LLO");
    CHECK("console.log(typeof Iterator.prototype[Symbol.iterator], Iterator.prototype[Symbol.iterator].call(7))", "function 7");
}

/* ---- Lot 153: super() into a native constructor binds this to the
 * object it made, with new.target's prototype (wf_jsrun.c) ---- */

static void test_native_super(void) {
    CHECK("class AR extends Array {} const ar = new AR(1, 2, 3); console.log(ar instanceof AR, ar.length, ar.join())", "true 3 1,2,3");
    CHECK("class D extends Date { constructor() { super(0); this.d = 1; } } const d = new D(); console.log(d instanceof D, d.getTime(), d.d)",
          "true 0 1");
    CHECK("class RE extends RegExp { constructor() { super('a', 'g'); this.r = 1; } } const re = new RE(); console.log(re instanceof RE, re.flags, re.r,"
          " 'aXa'.replace(re, 'b'))", "true g 1 bXb");
    CHECK("class R extends ReadableStream { constructor() { super(); this.w = 1; } } const r = new R(); console.log(r instanceof R, r.w, r.locked)",
          "true 1 false");
    CHECK("class AC extends AbortController { constructor() { super(); this.n = 1; } } const ac = new AC(); ac.abort('z');"
          " console.log(ac instanceof AC, ac.n, ac.signal.reason)", "true 1 z");
    CHECK("class E2 extends Error { constructor(m) { super(m); this.x = 1; } } const e = new E2('am'); console.log(e instanceof E2, e.message, e.x, String(e))",
          "true am 1 Error: am");
}

int main(void) {
    unity_init();
    RUN_TEST(test_iterator_global);
    RUN_TEST(test_subclass);
    RUN_TEST(test_tag_setter);
    RUN_TEST(test_builtin_chain);
    RUN_TEST(test_generator_chain);
    RUN_TEST(test_map);
    RUN_TEST(test_filter_take_drop);
    RUN_TEST(test_flatmap);
    RUN_TEST(test_eager);
    RUN_TEST(test_closing);
    RUN_TEST(test_reentrancy);
    RUN_TEST(test_from);
    RUN_TEST(test_language);
    RUN_TEST(test_native_super);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
