/* Lot 150 (US-031): Blob, File and FileReader in the JavaScript subset
 * (wf_jsblob.c), on the host. The Blob and File cases compare the
 * console lines joined with '|' with what node v24 prints for the same
 * source (node has Blob and File; its error messages and the File
 * webkitRelativePath differ from the browsers, so those cases print the
 * error name only). Node has no FileReader: those cases are written by
 * hand from the File API spec and checked against Chrome's behaviour
 * (the event order loadstart, progress, load, loadend in one task;
 * abort() fires abort then loadend at once; DOMException
 * InvalidStateError while busy; readAsDataURL with
 * application/octet-stream for an untyped blob; readAsText sniffs a BOM
 * first, then the label, then UTF-8). The C tests check the bounds:
 * the 1 MiB cap of one blob and the memory of a dropped reader. */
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
    js_set_budget(&g_vm, 20000000u);
    rc = js_eval(&g_vm, src, (int)strlen(src), 0);
    if (rc == JS_OK) {
        js_set_budget(&g_vm, 20000000u);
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

/* node v24, TZ=UTC */
static const acase_t k_node[] = {
    { "const b = new Blob(['ab', 'c\\u00e9']); console.log(b.size, JSON.stringify(b.type), b instanceof Blob, Object."
      "prototype.toString.call(b))",
      "5 \"\" true [object Blob]" },
    { "const b = new Blob(['x'], { type: 'Text/HTML;Charset=UTF-8' }); console.log(b.type, new Blob([], { type: 'a"
      "\\u00e9' }).type === '', new Blob([], { type: ' a' }).type)",
      "text/html;charset=utf-8 true  a" },
    { "const u = new Uint8Array([1, 2, 3, 4]); const b = new Blob([u, u.buffer, new DataView(u.buffer, 1, 2), new Blo"
      "b(['z'])]); b.arrayBuffer().then(a => console.log(a instanceof ArrayBuffer, Array.from(new Uint8Array(a)).join"
      "(',')))",
      "true 1,2,3,4,1,2,3,4,2,3,122" },
    { "const b = new Blob(['hello world']); Promise.all([b.slice(6).text(), b.slice(-5, -2).text(), b.slice(3, 1).tex"
      "t(), b.slice(0, 100, 'x/y').type, b.slice(2).size]).then(r => console.log(JSON.stringify(r)))",
      "[\"world\",\"wor\",\"\",\"x/y\",9]" },
    { "const b = new Blob(['h\\u00e9\\u20ac\\ud83d\\ude00']); Promise.all([b.text(), b.bytes()]).then(([t, y]) => con"
      "sole.log(t.length, b.size, y instanceof Uint8Array, y.length, y[0], y[1], y[2]))",
      "5 10 true 10 104 195 169" },
    { "const b = new Blob(['\\ud800x']); b.bytes().then(y => console.log(Array.from(y).join(',')))",
      "239,191,189,120" },
    { "try { new Blob('abc'); } catch (e) { console.log(e.name); } try { Blob(); } catch (e) { console.log(e.name); }"
      " console.log(new Blob().size, new Blob(undefined).size, new Blob([1, null, {}]).size)",
      "TypeError|TypeError|0 0 20" },
    { "const f = new File(['ab'], 'n.txt', { type: 'text/plain', lastModified: 42 }); console.log(f instanceof Blob, "
      "f instanceof File, f.name, f.size, f.type, f.lastModified, Object.prototype.toString.call(f))",
      "true true n.txt 2 text/plain 42 [object File]" },
    { "try { new File(['a']); } catch (e) { console.log(e.name); } const f = new File([], 'x/y'); console.log(f.name,"
      " typeof f.lastModified, f.lastModified > 1e12, f.slice() instanceof File)",
      "TypeError|x/y number true false" },
    { "const b = new Blob(['abc']); b.text().then(t => console.log(t, Blob.prototype.slice.length, Blob.length, File."
      "length))",
      "abc 0 0 2" },
    { "const parts = []; for (let i = 0; i < 100; i++) parts.push(String(i % 10)); const b = new Blob(parts); b.slice"
      "(95).text().then(t => console.log(b.size, t))",
      "100 56789" },
    { "Promise.resolve().then(() => console.log('a')); new Blob(['q']).text().then(t => console.log(t)); console.log("
      "'s')",
      "s|a|q" }
};

/* by hand (node has no FileReader), from the File API and Chrome */
static const acase_t k_reader[] = {
    { "const r = new FileReader(); console.log(r.readyState, r.result, r.error, FileReader.EMPTY, FileReader.LOADING,"
      " FileReader.DONE, r.DONE); r.onload = e => console.log(e.type, r.readyState, r.result, e.loaded, e.total, e.le"
      "ngthComputable, e.target === r); r.readAsText(new Blob(['h\\u00e9'])); console.log(r.readyState)",
      "0 null null 0 1 2 2|1|load 2 h\303\251 3 3 true true" },
    { "const r = new FileReader(), o = []; ['loadstart', 'progress', 'load', 'abort', 'error', 'loadend'].forEach(t ="
      "> r.addEventListener(t, e => o.push(t))); r.onloadend = () => console.log(o.join(' '), r.result instanceof Arr"
      "ayBuffer, Array.from(new Uint8Array(r.result)).join(',')); r.readAsArrayBuffer(new Blob([new Uint8Array([7, 8,"
      " 9])]))",
      "loadstart progress load loadend true 7,8,9" },
    { "const go = (b) => new Promise(ok => { const r = new FileReader(); r.onload = () => ok(r.result); r.readAsDataU"
      "RL(b); }); Promise.all([go(new Blob(['abc'], { type: 'text/plain' })), go(new Blob(['ab'])), go(new Blob(['a']"
      ")), go(new Blob([]))]).then(r => console.log(r.join(' ')))",
      "data:text/plain;base64,YWJj data:application/octet-stream;base64,YWI= data:application/octet-stream;base64,YQ="
      "= data:application/octet-stream;base64," },
    { "const r = new FileReader(); r.onload = () => console.log(r.result.length, Array.from(r.result, c => c.charCode"
      "At(0)).join(',')); r.readAsBinaryString(new Blob([new Uint8Array([0, 255, 195, 169])]))",
      "4 0,255,195,169" },
    { "const go = (b, l) => new Promise(ok => { const r = new FileReader(); r.onload = () => ok(r.result); r.readAsTe"
      "xt(b, l); }); Promise.all([go(new Blob([new Uint8Array([0xe9])]), 'latin1'), go(new Blob([new Uint8Array([0xef"
      ", 0xbb, 0xbf, 0x61])])), go(new Blob([new Uint8Array([0xff, 0xfe, 0x61, 0])])), go(new Blob([new Uint8Array([0"
      "x61, 0xff])]), 'nope')]).then(r => console.log(r[0].charCodeAt(0), r[1], r[1].length, r[2], r[3].length, r[3]."
      "charCodeAt(1)))",
      "233 a 1 a 2 65533" },
    { "const r = new FileReader(), b = new Blob(['x']); r.readAsText(b); try { r.readAsDataURL(b); } catch (e) { cons"
      "ole.log(e.name, e.code, e.message); } r.onload = () => console.log('load', r.result)",
      "InvalidStateError 11 Failed to execute 'readAsDataURL' on 'FileReader': The object is already busy reading Blo"
      "bs.|load x" },
    { "const r = new FileReader(), o = []; ['loadstart', 'load', 'abort', 'loadend'].forEach(t => r.addEventListener("
      "t, () => o.push(t))); r.abort(); r.readAsText(new Blob(['x'])); r.abort(); console.log(o.join(' '), r.readySta"
      "te, r.result); Promise.resolve().then(() => Promise.resolve()).then(() => console.log(o.join(' ')))",
      "abort loadend 2 null|abort loadend" },
    { "const r = new FileReader(), o = []; r.onloadstart = () => { o.push('loadstart'); r.abort(); }; r.onprogress = "
      "() => o.push('progress'); r.onload = () => o.push('load'); r.onabort = () => o.push('abort'); r.onloadend = ()"
      " => { o.push('loadend'); console.log(o.join(' '), r.readyState); }; r.readAsText(new Blob(['x']))",
      "loadstart abort loadend 2" },
    { "const r = new FileReader(); try { r.readAsText('x'); } catch (e) { console.log(e.name, e.message); } try { Fil"
      "eReader(); } catch (e) { console.log(e.name); } try { r.readAsArrayBuffer(); } catch (e) { console.log(e.name)"
      "; }",
      "TypeError Failed to execute 'readAsText' on 'FileReader': parameter 1 is not of type 'Blob'.|TypeError|TypeErr"
      "or" },
    { "const r = new FileReader(), f = () => 1; console.log(r.onload, r.onloadend); r.onload = f; console.log(r.onloa"
      "d === f); r.onload = 5; console.log(r.onload); let n = 0, m = 0; const g = () => n++, h = () => m++; r.addEven"
      "tListener('load', g, { once: true }); r.addEventListener('load', h); r.removeEventListener('load', h); r.onloa"
      "dend = () => { if (r.result === 'b') console.log(n, m); else r.readAsText(new Blob(['b'])); }; r.readAsText(ne"
      "w Blob(['a']))",
      "null null|true|null|1 0" },
    { "const f = new File(['file body'], 'a.txt'), r = new FileReader(); r.onload = () => console.log(r.result, f.nam"
      "e); r.readAsText(f)",
      "file body a.txt" },
    { "const r = new FileReader(); r.addEventListener('load', { handleEvent(e) { console.log('obj', e.type, this === "
      "o); } }); const o = null; r.onload = function (e) { console.log(this === r, e instanceof Object); }; r.readAsT"
      "ext(new Blob(['z']))",
      "obj load false|true true" }
};

static void check(const acase_t *c, int n, const char *what) {
    int i;
    for (i = 0; i < n; i++) {
        const char *got;
        fresh();
        got = run(c[i].src);
        if (strcmp(got, c[i].want) != 0) printf("  %s case %d: %s\n    got  %s\n    want %s\n", what, i, c[i].src, got, c[i].want);
        TEST_ASSERT_EQUAL_STRING(c[i].want, got);
    }
}

static void test_blob_and_file_against_node(void) { check(k_node, (int)(sizeof(k_node) / sizeof(k_node[0])), "node"); }
static void test_file_reader(void) { check(k_reader, (int)(sizeof(k_reader) / sizeof(k_reader[0])), "reader"); }

/* one blob holds at most 1 MiB (the ArrayBuffer cap): a bigger one is a
 * RangeError, not a partial blob */
static void test_blob_cap(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("RangeError 1048576",
        run("const a = new Uint8Array(600000); try { new Blob([a, a]); } catch (e) { console.log(e.name, new Blob([a, a.subarray(0, 448576)]).size); }"));
}

/* the C side: js_blob_new copies, js_blob_bytes answers bytes and type */
static void test_c_api(void) {
    uint32_t b, len = 0, t = 0;
    uint8_t *d;
    fresh();
    b = js_blob_new(&g_vm, (const uint8_t *)"xyz", 3, "Text/Plain", 10);
    TEST_ASSERT_TRUE(b != 0);
    TEST_ASSERT_TRUE(js_is_blob(&g_vm, jv_obj(b)));
    TEST_ASSERT_FALSE(js_is_blob(&g_vm, jv_int(1)));
    d = js_blob_bytes(&g_vm, jv_obj(b), &len, &t);
    TEST_ASSERT_EQUAL(3, len);
    TEST_ASSERT_EQUAL_MEMORY("xyz", d, 3);
    TEST_ASSERT_EQUAL(10, JSTR(&g_vm, t)->len);
    TEST_ASSERT_EQUAL_MEMORY("text/plain", JSTR(&g_vm, t)->s, 10);
}

/* blob: URLs: create, look up, revoke; the registry is bounded */
static void test_blob_urls(void) {
    uint32_t b, u, u2;
    jv got;
    fresh();
    b = js_blob_new(&g_vm, (const uint8_t *)"q", 1, 0, 0);
    u = js_blob_url_create(&g_vm, jv_obj(b), "http://h:8080");
    TEST_ASSERT_TRUE(u != 0);
    TEST_ASSERT_EQUAL(19 + 36, JSTR(&g_vm, u)->len);
    TEST_ASSERT_EQUAL_MEMORY("blob:http://h:8080/", JSTR(&g_vm, u)->s, 19);
    TEST_ASSERT_EQUAL(1, js_blob_url_lookup(&g_vm, u, &got));
    TEST_ASSERT_EQUAL(b, got.a);
    u2 = js_blob_url_create(&g_vm, jv_obj(b), "");
    TEST_ASSERT_EQUAL_MEMORY("blob:null/", JSTR(&g_vm, u2)->s, 10);
    js_blob_url_revoke(&g_vm, jv_str(u));
    TEST_ASSERT_EQUAL(0, js_blob_url_lookup(&g_vm, u, &got));
    TEST_ASSERT_EQUAL(1, js_blob_url_lookup(&g_vm, u2, &got));
}

/* a reader that is dropped while a read is queued does not keep the
 * pending list growing: after the jobs ran the list is empty again */
static void test_pending_list_drains(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("done",
        run("for (let i = 0; i < 300; i++) { const r = new FileReader(); r.readAsText(new Blob(['x'])); if (i % 2) r.abort(); } Promise.resolve().then(() => console.log('done'))"));
    TEST_ASSERT_EQUAL(0, JOBJ(&g_vm, g_vm.fr_pending)->alen);
}

int main(void) {
    unity_init();
    RUN_TEST(test_blob_and_file_against_node);
    RUN_TEST(test_file_reader);
    RUN_TEST(test_blob_cap);
    RUN_TEST(test_c_api);
    RUN_TEST(test_blob_urls);
    RUN_TEST(test_pending_list_drains);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
