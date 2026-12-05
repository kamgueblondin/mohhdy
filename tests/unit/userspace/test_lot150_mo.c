/* Lot 150 (US-031): MutationObserver on the page DOM (wf_jsmo.c with the
 * hooks of wf_jsdom.c).
 *
 * Each test runs one small page through wf_jspage_run and compares its
 * console log with what the WHATWG DOM standard gives for the same
 * script (the expectations are written by hand from the standard's
 * "queue a mutation record" / "queue a tree mutation record" steps and
 * checked against a desktop browser): records are delivered after the
 * script in one microtask, in the order of the mutations, one childList
 * record per compound change (innerHTML, textContent, replaceChildren,
 * replaceWith, outerHTML, a fragment insert), with previousSibling and
 * nextSibling of the changed range, attribute names and old values, the
 * option checks of observe(), takeRecords(), disconnect(), subtree, and
 * the microtask order against promises. The last tests check that the
 * crypto errors of a page (wf_jscrypto.c) are the realm's DOMException
 * and the page side of Blob (wf_jsblob.c): URL.createObjectURL and a
 * fetch of the blob: URL, Response.blob/arrayBuffer/bytes, a Blob or a
 * typed array as a fetch body (its type, or no Content-Type at all). */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsdom.h"

#define ARENA (6u * 1024u * 1024u)
static unsigned char g_arena[ARENA] __attribute__((aligned(16)));
static char g_out[128 * 1024];
static char g_log[16 * 1024];
static wf_jspage_stats_t g_st;

/* the page's console log (lines joined with '|'), without the trailing newline */
static const char *run(const char *html) {
    int ln, i, rc;
    const char *log;
    rc = wf_jspage_run(g_arena, ARENA, html, (int)strlen(html), "http://10.0.2.2:8067/lot150/mo.html", g_out,
                       (int)sizeof(g_out), &g_st);
    if (rc < 0) { g_log[0] = 0; return "(page run failed)"; }
    log = wf_jspage_log(&ln);
    if (ln > (int)sizeof(g_log) - 1) ln = (int)sizeof(g_log) - 1;
    memcpy(g_log, log, (size_t)ln);
    while (ln > 0 && g_log[ln - 1] == '\n') ln--;
    g_log[ln] = 0;
    for (i = 0; i < ln; i++) if (g_log[i] == '\n') g_log[i] = '|';
    return g_log;
}

#define EXPECT(html, want) do { \
    const char *got_ = run(html); \
    if (strcmp(got_, (want))) printf("  lot150 mo:\n    want %s\n    got  %s\n", (want), got_); \
    TEST_ASSERT_EQUAL_STRING((want), got_); \
} while (0)

/* a record as one short word: type:target:+added:-removed */
#define FMT "function f(m){return m.type+':'+(m.target.id||m.target.nodeName)+':+'+m.addedNodes.length+':-'+m.removedNodes.length;}"

static void test_child_list_basic(void) {
    EXPECT("<div id=r><p id=a>x</p></div><script>" FMT
           "var r=document.getElementById('r');"
           "var mo=new MutationObserver(function(rs,o){console.log(rs.map(f).join(',')+' '+(o===mo)+' '+(this===mo));});"
           "mo.observe(r,{childList:true});"
           "var b=document.createElement('b');b.id='b';r.appendChild(b);"
           "r.removeChild(document.getElementById('a'));"
           "console.log('sync');"
           "</script>",
           "sync|childList:r:+1:-0,childList:r:+0:-1 true true");
}

static void test_attributes_old_value_and_filter(void) {
    EXPECT("<div id=e></div><script>"
           "var e=document.getElementById('e');"
           "new MutationObserver(function(rs){console.log(rs.map(function(m){return m.attributeName+'='+m.oldValue;}).join(','));})"
           ".observe(e,{attributeOldValue:true,attributeFilter:['title','data-x']});"
           "e.setAttribute('title','t1');e.setAttribute('class','c');e.setAttribute('title','t2');"
           "e.removeAttribute('title');e.removeAttribute('nope');e.dataset.x='5';"
           "</script>",
           "title=null,title=t1,title=t2,data-x=null");
}

static void test_attributes_without_old_value(void) {
    EXPECT("<div id=e class=a></div><script>"
           "var e=document.getElementById('e');"
           "new MutationObserver(function(rs){console.log(rs.map(function(m){return m.type+' '+m.attributeName+' '+m.oldValue+' '+m.attributeNamespace;}).join(','));})"
           ".observe(e,{attributes:true});"
           "e.className='b';e.id='e2';e.toggleAttribute('hidden');"
           "</script>",
           "attributes class null null,attributes id null null,attributes hidden null null");
}

static void test_character_data_subtree(void) {
    EXPECT("<p id=p>hello</p><script>"
           "var p=document.getElementById('p'),t=p.firstChild;"
           "new MutationObserver(function(rs){console.log(rs.map(function(m){return m.type+':'+m.target.nodeName+':'+m.oldValue;}).join(','));})"
           ".observe(p,{characterData:true,subtree:true,characterDataOldValue:true});"
           "t.data='bye';t.nodeValue='z';p.appendChild(document.createTextNode('n'));"
           "</script>",
           "characterData:#text:hello,characterData:#text:bye");
}

static void test_inner_html_is_one_record(void) {
    EXPECT("<ul id=u><li>1</li><li>2</li></ul><script>" FMT
           "var u=document.getElementById('u');"
           "new MutationObserver(function(rs){console.log(rs.map(f).join(','));}).observe(u,{childList:true});"
           "u.innerHTML='<li>a</li><li>b</li><li>c</li>';"
           "u.textContent='';"
           "u.textContent='plain';"
           "</script>",
           "childList:u:+3:-2,childList:u:+0:-3,childList:u:+1:-0");
}

static void test_siblings_of_the_change(void) {
    EXPECT("<div id=d><i id=x></i><i id=y></i></div><script>"
           "var d=document.getElementById('d');"
           "function id(n){return n?n.id:'null';}"
           "new MutationObserver(function(rs){console.log(rs.map(function(m){return id(m.previousSibling)+'/'+id(m.nextSibling);}).join(','));})"
           ".observe(d,{childList:true});"
           "var b=document.createElement('b');b.id='b';"
           "d.insertBefore(b,document.getElementById('y'));"
           "d.removeChild(document.getElementById('x'));"
           "d.appendChild(document.createElement('u'));"
           "</script>",
           "x/y,null/b,y/null");
}

static void test_compound_changes(void) {
    EXPECT("<div id=d><span id=s></span><span id=t></span><span id=v></span></div><script>" FMT
           "var d=document.getElementById('d');"
           "new MutationObserver(function(rs){console.log(rs.map(f).join(','));}).observe(d,{childList:true});"
           "document.getElementById('s').replaceWith(document.createElement('a'));"
           "d.replaceChild(document.createElement('q'),document.getElementById('t'));"
           "document.getElementById('v').outerHTML='<em></em><em></em>';"
           "var fr=document.createDocumentFragment();"
           "fr.appendChild(document.createElement('b'));fr.appendChild(document.createElement('b'));fr.appendChild(document.createElement('b'));"
           "d.appendChild(fr);"
           "d.append('x',document.createElement('c'));"
           "d.replaceChildren();"
           "</script>",
           "childList:d:+1:-1,childList:d:+1:-1,childList:d:+2:-1,childList:d:+3:-0,childList:d:+2:-0,childList:d:+0:-9");
}

static void test_subtree_and_move(void) {
    EXPECT("<div id=a><div id=b></div></div><div id=c></div><script>" FMT
           "var a=document.getElementById('a'),b=document.getElementById('b'),c=document.getElementById('c');"
           "new MutationObserver(function(rs){console.log(rs.map(f).join(','));}).observe(document.body,{childList:true,subtree:true});"
           "b.appendChild(document.createElement('i'));"
           "c.appendChild(b);"
           "</script>",
           "childList:b:+1:-0,childList:a:+0:-1,childList:c:+1:-0");
}

static void test_observe_option_checks(void) {
    EXPECT("<div id=r></div><script>"
           "var r=document.getElementById('r'),mo=new MutationObserver(function(){});"
           "function t(fn){try{fn();console.log('ok');}catch(e){console.log(e.name);}}"
           "t(function(){mo.observe(r,{});});"
           "t(function(){mo.observe(r);});"
           "t(function(){mo.observe(r,{attributes:false,attributeOldValue:true});});"
           "t(function(){mo.observe(r,{characterData:false,characterDataOldValue:true});});"
           "t(function(){mo.observe(r,{attributeFilter:['a']});});"
           "t(function(){mo.observe(r,{characterDataOldValue:true});});"
           "t(function(){mo.observe({},{childList:true});});"
           "t(function(){MutationObserver(function(){});});"
           "t(function(){new MutationObserver(5);});"
           "t(function(){MutationObserver.prototype.observe.call({},r,{childList:true});});"
           "console.log(typeof WebKitMutationObserver,Object.prototype.toString.call(mo));"
           "</script>",
           "TypeError|TypeError|TypeError|TypeError|ok|ok|TypeError|TypeError|TypeError|TypeError|function [object MutationObserver]");
}

static void test_take_records_and_disconnect(void) {
    EXPECT("<div id=r></div><script>"
           "var r=document.getElementById('r');"
           "var mo=new MutationObserver(function(rs){console.log('cb '+rs.length);});"
           "mo.observe(r,{childList:true});"
           "r.appendChild(document.createElement('a'));"
           "var t=mo.takeRecords();"
           "console.log('taken '+t.length+' '+t[0].type+' '+Object.prototype.toString.call(t[0])+' '+mo.takeRecords().length);"
           "r.appendChild(document.createElement('b'));"
           "mo.disconnect();"
           "r.appendChild(document.createElement('c'));"
           "mo.observe(r,{attributes:true});"
           "r.appendChild(document.createElement('d'));"
           "r.title='x';"
           "</script>",
           "taken 1 childList [object MutationRecord] 0|cb 1");
}

static void test_reobserve_replaces_options(void) {
    EXPECT("<div id=r></div><script>"
           "var r=document.getElementById('r');"
           "var mo=new MutationObserver(function(rs){console.log(rs.map(function(m){return m.type;}).join(','));});"
           "mo.observe(r,{childList:true});"
           "mo.observe(r,{attributes:true});"
           "r.appendChild(document.createElement('a'));"
           "r.id='z';"
           "</script>",
           "attributes");
}

static void test_microtask_order(void) {
    EXPECT("<div id=r></div><script>"
           "var r=document.getElementById('r'),n=0;"
           "var mo=new MutationObserver(function(rs){console.log('mo '+rs.length);"
           "  if(n++<1)r.appendChild(document.createElement('x'));});"
           "mo.observe(r,{childList:true});"
           "Promise.resolve().then(function(){console.log('p1');});"
           "r.appendChild(document.createElement('a'));"
           "Promise.resolve().then(function(){console.log('p2');});"
           "console.log('end');"
           "</script>",
           "end|p1|mo 1|p2|mo 1");
}

static void test_two_observers_and_a_throwing_callback(void) {
    const char *got = run("<div id=r></div><script>"
                          "var r=document.getElementById('r');"
                          "new MutationObserver(function(){throw new Error('boom');}).observe(r,{childList:true});"
                          "new MutationObserver(function(rs){console.log('second '+rs.length);}).observe(r,{childList:true,attributes:true});"
                          "r.appendChild(document.createElement('a'));r.title='t';"
                          "</script>");
    TEST_ASSERT_NOT_NULL(strstr(got, "boom"));
    TEST_ASSERT_NOT_NULL(strstr(got, "second 2"));
    TEST_ASSERT_TRUE(strstr(got, "boom") < strstr(got, "second 2"));
}

static void test_parser_and_unobserved_pages_are_quiet(void) {
    /* no observer: the hooks stay off; a mutation before observe() is not seen */
    EXPECT("<div id=r></div><script>"
           "var r=document.getElementById('r');r.innerHTML='<p>1</p>';"
           "var mo=new MutationObserver(function(rs){console.log('cb '+rs.length+' '+rs[0].addedNodes[0].nodeName);});"
           "mo.observe(r,{childList:true,subtree:true});"
           "r.firstChild.innerHTML='<b>2</b><i>3</i>';"
           "</script>",
           "cb 1 B");
}

static void test_queue_is_bounded(void) {
    EXPECT("<div id=r></div><script>"
           "var r=document.getElementById('r');"
           "var mo=new MutationObserver(function(rs){console.log('cb '+rs.length);});"
           "mo.observe(r,{attributes:true});"
           "for(var i=0;i<5000;i++)r.setAttribute('data-i',''+i);"
           "</script>",
           "cb 4096");
}

static void test_crypto_errors_are_dom_exceptions(void) {
    EXPECT("<script>"
           "try{crypto.getRandomValues(new Float32Array(1));}catch(e){console.log(e instanceof DOMException,e.name,e.code);}"
           "try{crypto.getRandomValues(new Int8Array(70000));}catch(e){console.log(e instanceof DOMException,e.name,e.code);}"
           "crypto.subtle.digest('SHA-3',new Uint8Array(1)).catch(function(e){console.log(e instanceof DOMException,e.name);});"
           "</script>",
           "true TypeMismatchError 17|true QuotaExceededError 22|true NotSupportedError");
}

/* the request hook of the blob tests: answers what it got */
static int echo_fetch(void *ctx, wf_jsreq_t *r) {
    (void)ctx;
    r->len = snprintf(r->out, (size_t)r->out_max, "%s ct=%s n=%d", r->method, r->ctype ? r->ctype : "none", r->body ? r->body_len : -1);
    r->status = 200;
    r->truncated = 0;
    snprintf(r->ctype_out, sizeof(r->ctype_out), "text/plain");
    snprintf(r->final_url, sizeof(r->final_url), "%s", r->url);
    return 0;
}

static void test_blob_urls_in_a_page(void) {
    EXPECT("<script>"
           "var b=new Blob(['{\"a\":1}'],{type:'application/json'}),u=URL.createObjectURL(b);"
           "console.log(u.slice(0,26),u.length,/^blob:http:\\/\\/10\\.0\\.2\\.2:8067\\/[0-9a-f-]{36}$/.test(u));"
           "fetch(u).then(function(r){console.log(r.status,r.ok,r.headers.get('content-type'));return r.json();})"
           ".then(function(j){console.log(j.a);URL.revokeObjectURL(u);return fetch(u);})"
           ".catch(function(e){console.log(e.name);});"
           "try{URL.createObjectURL('x');}catch(e){console.log(e.name);}"
           "</script>",
           "blob:http://10.0.2.2:8067/ 62 true|TypeError|200 true application/json|1|TypeError");
}

static void test_response_bytes(void) {
    EXPECT("<script>"
           "var r=new Response(new Blob(['ab'],{type:'X/Y'}));console.log(r.headers.get('content-type'));"
           "r.blob().then(function(b){console.log(b instanceof Blob,b.type,b.size);return r.arrayBuffer();})"
           ".catch(function(e){console.log(e.name,e.message);});"
           "var q=new Response(new Uint8Array([1,2,3]));console.log(q.headers.get('content-type'));"
           "q.arrayBuffer().then(function(a){console.log(a instanceof ArrayBuffer,a.byteLength);});"
           "new Response('\u00e9').bytes().then(function(y){console.log(y instanceof Uint8Array,y.join(','));});"
           "</script>",
           "x/y|null|true x/y 2|true 3|true 195,169|"
           "TypeError Failed to execute 'arrayBuffer' on 'Response': body stream already read");
}

static void test_blob_and_typed_bodies(void) {
    wf_jspage_set_fetch(echo_fetch, 0);
    EXPECT("<script>"
           "var o=[];function t(b){return fetch('/echo',{method:'POST',body:b}).then(function(r){return r.text();});}"
           "Promise.all([t(new Blob(['abc'],{type:'text/csv'})),t(new Blob(['ab'])),t(new Uint8Array([1,2,3,4])),t('hi')])"
           ".then(function(a){console.log(a.join('|'));});"
           "</script>",
           "POST ct=text/csv n=3|POST ct=none n=2|POST ct=none n=4|POST ct=text/plain;charset=UTF-8 n=2");
    wf_jspage_set_fetch(0, 0);
}

/* the page the guest opens in tests/scripts/test_qemu_lot150.py
 * (tests/fixtures/lot150/app.html, served by scripts/lot67_web_server.py)
 * gives the same line on the host */
static char g_page[16 * 1024];
static void test_guest_fixture_page(void) {
    static const char *const pre[] = { "tests/fixtures/lot150/", "fixtures/lot150/", "../fixtures/lot150/",
                                       "../../fixtures/lot150/", "../../../tests/fixtures/lot150/", 0 };
    char path[256];
    int i, n = -1;
    for (i = 0; pre[i] && n < 0; i++) {
        FILE *f;
        snprintf(path, sizeof(path), "%sapp.html", pre[i]);
        f = fopen(path, "rb");
        if (!f) continue;
        n = (int)fread(g_page, 1, sizeof(g_page) - 1, f);
        fclose(f);
        g_page[n] = 0;
    }
    TEST_ASSERT_TRUE(n > 0);
    EXPECT(g_page, "js150 mo childList+2 attributes:title typed 0,1 0.1000 258 2 text 5 h\303\251 intl 1.234,5 1,234.5 "
                   "sha ba7816bf uuid 36 4 blob 3 text/plain data:text/plain;base64,YWJj abc items 3");
}

int main(void) {
    unity_init();
    RUN_TEST(test_child_list_basic);
    RUN_TEST(test_attributes_old_value_and_filter);
    RUN_TEST(test_attributes_without_old_value);
    RUN_TEST(test_character_data_subtree);
    RUN_TEST(test_inner_html_is_one_record);
    RUN_TEST(test_siblings_of_the_change);
    RUN_TEST(test_compound_changes);
    RUN_TEST(test_subtree_and_move);
    RUN_TEST(test_observe_option_checks);
    RUN_TEST(test_take_records_and_disconnect);
    RUN_TEST(test_reobserve_replaces_options);
    RUN_TEST(test_microtask_order);
    RUN_TEST(test_two_observers_and_a_throwing_callback);
    RUN_TEST(test_parser_and_unobserved_pages_are_quiet);
    RUN_TEST(test_queue_is_bounded);
    RUN_TEST(test_crypto_errors_are_dom_exceptions);
    RUN_TEST(test_blob_urls_in_a_page);
    RUN_TEST(test_response_bytes);
    RUN_TEST(test_blob_and_typed_bodies);
    RUN_TEST(test_guest_fixture_page);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
