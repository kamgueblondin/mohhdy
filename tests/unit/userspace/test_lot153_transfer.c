/* Lot 153 (US-031): ArrayBuffer detach, transfer and resize
 * (wf_jstyped.c): transfer(), transferToFixedLength(), detached,
 * resizable buffers with maxByteLength, length-tracking typed arrays
 * and DataViews, V8's errors on a detached or out-of-bounds view, and
 * the checks again after a user callback detached the buffer mid-method.
 * Each test is written by hand; the expected console lines were checked
 * against node v24.22.1. */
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

/* ---- transfer ---- */

static void test_transfer_basics(void) {
    CHECK("const a = new Uint8Array([1, 2, 3]).buffer; const b = a.transfer(); console.log(a.detached, a.byteLength, b.detached,"
          " b.byteLength, new Uint8Array(b).join())", "true 0 false 3 1,2,3");
    CHECK("const a = new Uint8Array([1, 2, 3, 4]).buffer; const b = a.transfer(2); console.log(b.byteLength, new Uint8Array(b).join(), a.detached)",
          "2 1,2 true");
    CHECK("const a = new Uint8Array([7]).buffer; const b = a.transfer(3); console.log(b.byteLength, new Uint8Array(b).join())", "3 7,0,0");
    CHECK("const a = new ArrayBuffer(4); const b = a.transferToFixedLength(); console.log(b.resizable, b.byteLength, a.detached)", "false 4 true");
    CHECK(TRY "const a = new ArrayBuffer(4); a.transfer(); console.log(t(() => a.transfer()))",
          "TypeError: Cannot perform ArrayBuffer.prototype.transfer on a detached ArrayBuffer");
}

static void test_detached_buffer(void) {
    CHECK(TRY "const a = new ArrayBuffer(8); a.transfer(); console.log(t(() => a.slice(0)), '|', a.byteLength, a.maxByteLength)",
          "TypeError: Cannot perform ArrayBuffer.prototype.slice on a detached ArrayBuffer | 0 0");
    CHECK("const a = new ArrayBuffer(2); a.transfer(); console.log(Object.prototype.toString.call(a), a.detached, a.resizable)",
          "[object ArrayBuffer] true false");
    CHECK(TRY "const a = new ArrayBuffer(2); a.transfer(); console.log(t(() => new Uint8Array(a)))",
          "TypeError: Cannot perform Construct on a detached ArrayBuffer");
}

static void test_detached_views(void) {
    CHECK("const u = new Uint8Array([1, 2, 3]); u.buffer.transfer(); console.log(u.length, u.byteLength, u.byteOffset, u[0])", "0 0 0 undefined");
    CHECK(TRY "const u = new Uint8Array(4); u.buffer.transfer(); console.log(t(() => u.join()))",
          "TypeError: Cannot perform %TypedArray%.prototype.join on a detached ArrayBuffer");
    CHECK(TRY "const u = new Uint8Array(4); u.buffer.transfer(); console.log(t(() => u.fill(1)))",
          "TypeError: Cannot perform %TypedArray%.prototype.fill on a detached ArrayBuffer");
    CHECK(TRY "const d = new DataView(new ArrayBuffer(4)); d.buffer.transfer(); console.log(t(() => d.getUint8(0)), '|', t(() => d.byteLength))",
          "TypeError: Cannot perform DataView.prototype.getUint8 on a detached ArrayBuffer | TypeError: Cannot perform get DataView.prototype.byteLength on a detached ArrayBuffer");
    CHECK("const u = new Uint8Array(2); u.buffer.transfer(); u[0] = 5; console.log(u[0], Object.keys(u).length)", "undefined 0");
}

/* a callback that detaches the buffer while the method runs */
static void test_detach_mid_method(void) {
    CHECK(TRY "const u = new Uint8Array(4); console.log(t(() => u.fill({ valueOf() { u.buffer.transfer(); return 1; } })))",
          "TypeError: Cannot perform %TypedArray%.prototype.fill on a detached ArrayBuffer");
    CHECK(TRY "const u = new Uint8Array([1, 2, 3, 4]); console.log(t(() => u.slice({ valueOf() { u.buffer.transfer(); return 0; } })))",
          "TypeError: Cannot perform %TypedArray%.prototype.slice on a detached ArrayBuffer");
    CHECK(TRY "const u = new Uint8Array(4); const s = new Uint8Array(2); console.log(t(() => u.set(s, { valueOf() { u.buffer.transfer(); return 0; } })))",
          "TypeError: Cannot perform %TypedArray%.prototype.set on a detached ArrayBuffer");
}

/* ---- resizable buffers ---- */

static void test_resizable(void) {
    CHECK("const a = new ArrayBuffer(2, { maxByteLength: 8 }); console.log(a.resizable, a.byteLength, a.maxByteLength);"
          " a.resize(6); console.log(a.byteLength); a.resize(1); console.log(a.byteLength)", "true 2 8|6|1");
    CHECK(TRY "const a = new ArrayBuffer(2, { maxByteLength: 4 }); console.log(t(() => a.resize(5)))",
          "RangeError: ArrayBuffer.prototype.resize: Invalid length parameter");
    CHECK(TRY "console.log(t(() => new ArrayBuffer(8, { maxByteLength: 4 })))",
          "RangeError: Invalid array buffer max length");
    CHECK(TRY "const a = new ArrayBuffer(2); console.log(a.resizable, a.maxByteLength, t(() => a.resize(1)))",
          "false 2 TypeError: Method ArrayBuffer.prototype.resize called on incompatible receiver #<ArrayBuffer>");
    CHECK("const a = new ArrayBuffer(4, { maxByteLength: 16 }); const b = a.transfer(); console.log(b.resizable, b.maxByteLength,"
          " a.transferToFixedLength === undefined)", "true 16 false");
}

static void test_length_tracking(void) {
    CHECK("const a = new ArrayBuffer(4, { maxByteLength: 16 }); const u = new Uint8Array(a); console.log(u.length);"
          " a.resize(10); console.log(u.length); a.resize(2); console.log(u.length)", "4|10|2");
    CHECK("const a = new ArrayBuffer(8, { maxByteLength: 16 }); const u = new Uint16Array(a, 2); console.log(u.length, u.byteOffset);"
          " a.resize(12); console.log(u.length); a.resize(1); console.log(u.length, u.byteOffset, u.byteLength)",
          "3 2|5|0 0 0");
    CHECK("const a = new ArrayBuffer(8, { maxByteLength: 16 }); const u = new Uint8Array(a, 0, 4); a.resize(2); console.log(u.length, u[0]);"
          " a.resize(8); console.log(u.length)", "0 undefined|4");
    CHECK("const a = new ArrayBuffer(4, { maxByteLength: 8 }); const d = new DataView(a); console.log(d.byteLength); a.resize(8);"
          " console.log(d.byteLength); d.setUint8(7, 9); console.log(d.getUint8(7))", "4|8|9");
    CHECK(TRY "const a = new ArrayBuffer(8, { maxByteLength: 8 }); const d = new DataView(a, 4, 4); a.resize(2); console.log(t(() => d.byteLength))",
          "TypeError: Cannot perform get DataView.prototype.byteLength on a detached ArrayBuffer");
}

static void test_resize_values(void) {
    CHECK("const a = new ArrayBuffer(4, { maxByteLength: 8 }); const u = new Uint8Array(a); u.set([1, 2, 3, 4]); a.resize(2); a.resize(4);"
          " console.log(u.join())", "1,2,0,0");
    CHECK("const a = new ArrayBuffer(2, { maxByteLength: 4 }); const u = new Uint8Array(a); u[0] = 1; a.resize(4); u[3] = 4;"
          " console.log(Array.from(u).join(), [...u].length)", "1,0,0,4 4");
}

/* ---- display ---- */

static void test_display(void) {
    CHECK("const a = new ArrayBuffer(3); a.transfer(); console.log(a)", "ArrayBuffer { (detached), byteLength: 0 }");
}

int main(void) {
    unity_init();
    RUN_TEST(test_transfer_basics);
    RUN_TEST(test_detached_buffer);
    RUN_TEST(test_detached_views);
    RUN_TEST(test_detach_mid_method);
    RUN_TEST(test_resizable);
    RUN_TEST(test_length_tracking);
    RUN_TEST(test_resize_values);
    RUN_TEST(test_display);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
