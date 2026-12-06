/* Lot 153 (US-031): AbortController, AbortSignal, EventTarget, Event,
 * CustomEvent and DOMException in the engine (wf_jsabort.c), on the
 * host (no page: AbortSignal.timeout never fires without the page
 * timers, test_lot153_page.c covers it). Each test is written by hand;
 * the expected console lines were checked against node v24.22.1, except
 * the default abort reason, which keeps the browser's message
 * ("signal is aborted without reason", pinned since Lot 114). */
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

/* ---- DOMException ---- */

static void test_domexception_basics(void) {
    CHECK("const e = new DOMException('m', 'NotFoundError'); console.log(e.name, e.message, e.code, e instanceof Error,"
          " Object.prototype.toString.call(e))", "NotFoundError m 8 true [object DOMException]");
    CHECK("const e = new DOMException(); console.log(JSON.stringify(e.name), JSON.stringify(e.message), e.code)", "\"Error\" \"\" 0");
    CHECK("console.log(DOMException.ABORT_ERR, DOMException.TIMEOUT_ERR, DOMException.prototype.DATA_CLONE_ERR, new DOMException('', 'AbortError').code)",
          "20 23 25 20");
    CHECK("console.log(new DOMException('x', 'TimeoutError').code, new DOMException('x', 'QuotaExceededError').code,"
          " new DOMException('x', 'Custom').code)", "23 22 0");
    CHECK(TRY "console.log(t(() => DOMException('x')))", "TypeError: Failed to construct 'DOMException': Please use the 'new' operator");
}

static void test_domexception_subclass(void) {
    CHECK("class MyErr extends DOMException { constructor() { super('sub', 'DataError'); } } const e = new MyErr();"
          " console.log(e instanceof MyErr, e instanceof DOMException, e.name, e.code, e.message)", "true true DataError 0 sub");
    CHECK("console.log(String(new DOMException('boom', 'SyntaxError')))", "SyntaxError: boom");
}

/* ---- AbortController and AbortSignal ---- */

static void test_controller(void) {
    CHECK("const c = new AbortController(); console.log(c.signal.aborted, c.signal.reason, c.signal === c.signal,"
          " Object.prototype.toString.call(c), Object.prototype.toString.call(c.signal))",
          "false undefined true [object AbortController] [object AbortSignal]");
    CHECK("const c = new AbortController(); c.abort('why'); console.log(c.signal.aborted, c.signal.reason); c.abort('again'); console.log(c.signal.reason)",
          "true why|why");
    CHECK("const c = new AbortController(); c.abort(); console.log(c.signal.reason.name, c.signal.reason.message, c.signal.reason instanceof DOMException)",
          "AbortError signal is aborted without reason true");
    CHECK("const c = new AbortController(); const e = new Error('e'); c.abort(e); console.log(c.signal.reason === e)", "true");
}

static void test_signal_events(void) {
    CHECK("const c = new AbortController(); const s = c.signal; const out = [];"
          " s.onabort = e => out.push('on:' + e.type + ':' + (e.target === s)); s.addEventListener('abort', () => out.push('l1'));"
          " s.addEventListener('abort', () => out.push('l2'), { once: true }); c.abort(); c.abort(); console.log(out.join())",
          "on:abort:true,l1,l2");
    CHECK("const c = new AbortController(); const out = []; const f = () => out.push('f');"
          " c.signal.addEventListener('abort', f); c.signal.addEventListener('abort', f); c.signal.removeEventListener('abort', f);"
          " c.abort(); console.log(out.length)", "0");
    CHECK("const c = new AbortController(); const r = new AbortController(); const out = [];"
          " c.signal.addEventListener('abort', () => out.push('x'), { signal: r.signal }); r.abort(); c.abort(); console.log(out.length)", "0");
}

static void test_throw_if_aborted(void) {
    CHECK(TRY "const c = new AbortController(); console.log(c.signal.throwIfAborted()); c.abort('r'); console.log(t(() => c.signal.throwIfAborted()))",
          "undefined|String: undefined");
    CHECK("const c = new AbortController(); c.abort(new TypeError('tt')); try { c.signal.throwIfAborted(); } catch (e) { console.log(e.name, e.message); }",
          "TypeError tt");
}

static void test_signal_abort_static(void) {
    CHECK("const s = AbortSignal.abort(); console.log(s.aborted, s.reason.name)", "true AbortError");
    CHECK("const s = AbortSignal.abort(42); console.log(s.aborted, s.reason)", "true 42");
    CHECK(TRY "console.log(t(() => new AbortSignal()))", "TypeError: Illegal constructor");
    CHECK("const s = AbortSignal.timeout(10); console.log(s.aborted, s instanceof AbortSignal)", "false true");
}

static void test_signal_any(void) {
    CHECK("const a = new AbortController(), b = new AbortController(); const s = AbortSignal.any([a.signal, b.signal]);"
          " console.log(s.aborted); b.abort('B'); console.log(s.aborted, s.reason); a.abort('A'); console.log(s.reason)",
          "false|true B|B");
    CHECK("const s = AbortSignal.any([AbortSignal.abort('pre'), new AbortController().signal]); console.log(s.aborted, s.reason)", "true pre");
    CHECK("const a = new AbortController(); const s1 = AbortSignal.any([a.signal]); const s2 = AbortSignal.any([s1]); const out = [];"
          " s2.onabort = () => out.push('s2:' + s1.aborted); s1.onabort = () => out.push('s1:' + s2.aborted); a.abort('x');"
          " console.log(out.join(), s2.reason)", "s1:true,s2:true x");
    CHECK("console.log(AbortSignal.any([]).aborted)", "false");
    CHECK(TRY "console.log(t(() => AbortSignal.any([1])).split(':')[0])", "TypeError");
}

/* ---- EventTarget, Event, CustomEvent ---- */

static void test_event_target(void) {
    CHECK("const t = new EventTarget(); const out = []; t.addEventListener('x', e => out.push(e.type + ':' + (e.target === t)));"
          " console.log(t.dispatchEvent(new Event('x')), out.join())", "true x:true");
    CHECK("const t = new EventTarget(); const out = []; t.addEventListener('x', () => out.push(1), { once: true });"
          " t.dispatchEvent(new Event('x')); t.dispatchEvent(new Event('x')); console.log(out.length)", "1");
    CHECK("const t = new EventTarget(); const out = []; t.addEventListener('x', e => { out.push('a'); e.stopImmediatePropagation(); });"
          " t.addEventListener('x', () => out.push('b')); t.dispatchEvent(new Event('x')); console.log(out.join())", "a");
    CHECK("const t = new EventTarget(); const out = []; const h = { handleEvent(e) { out.push('obj:' + e.type); } };"
          " t.addEventListener('y', h); t.dispatchEvent(new Event('y')); t.removeEventListener('y', h); t.dispatchEvent(new Event('y'));"
          " console.log(out.join())", "obj:y");
    CHECK("const t = new EventTarget(); const out = []; const f = () => out.push('f'); t.addEventListener('z', f, true);"
          " t.removeEventListener('z', f); t.dispatchEvent(new Event('z')); t.removeEventListener('z', f, { capture: true });"
          " t.dispatchEvent(new Event('z')); console.log(out.join())", "f");
}

static void test_event_cancel(void) {
    CHECK("const t = new EventTarget(); t.addEventListener('c', e => e.preventDefault());"
          " console.log(t.dispatchEvent(new Event('c', { cancelable: true })), t.dispatchEvent(new Event('c')))", "false true");
    CHECK("const e = new Event('k', { bubbles: true, cancelable: true }); console.log(e.type, e.bubbles, e.cancelable, e.defaultPrevented,"
          " e.isTrusted, typeof e.timeStamp)", "k true true false false number");
}

static void test_custom_event(void) {
    CHECK("const t = new EventTarget(); let d; t.addEventListener('c', e => { d = e.detail; });"
          " t.dispatchEvent(new CustomEvent('c', { detail: { n: 5 } })); console.log(d.n, new CustomEvent('q').detail)", "5 null");
    CHECK("console.log(new CustomEvent('q') instanceof Event, Object.prototype.toString.call(new CustomEvent('q')))",
          "true [object CustomEvent]");
}

static void test_event_target_subclass(void) {
    CHECK("class Bus extends EventTarget { emit(n) { this.dispatchEvent(new CustomEvent('m', { detail: n })); } }"
          " const b = new Bus(); const got = []; b.addEventListener('m', e => got.push(e.detail)); b.emit(1); b.emit(2);"
          " console.log(b instanceof EventTarget, got.join())", "true 1,2");
}

int main(void) {
    unity_init();
    RUN_TEST(test_domexception_basics);
    RUN_TEST(test_domexception_subclass);
    RUN_TEST(test_controller);
    RUN_TEST(test_signal_events);
    RUN_TEST(test_throw_if_aborted);
    RUN_TEST(test_signal_abort_static);
    RUN_TEST(test_signal_any);
    RUN_TEST(test_event_target);
    RUN_TEST(test_event_cancel);
    RUN_TEST(test_custom_event);
    RUN_TEST(test_event_target_subclass);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
