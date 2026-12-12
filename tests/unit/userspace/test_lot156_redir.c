/* Lot 156 (US-031): fetch() redirect mode down to the network hook
 * (wf_jsnet.c sets wf_jsreq_t.redirect, wf_jsdom_request keeps it, the
 * guest hook in shell_fetch.c stops wf_fetch_ex at the first 3xx).
 *
 * The hook here plays a small server and keeps a log of every URL it was
 * asked for, as scripts/lot67_web_server.py does in QEMU: a redirect
 * 'manual' or 'error' fetch must ask for the redirecting URL only, never
 * for its target. The expected JS results follow the Fetch standard:
 * 'follow' (the default) gives the target with redirected true, 'manual'
 * an opaque-redirect filtered response (type opaqueredirect, status 0,
 * the request's URL), 'error' a TypeError. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsdom.h"

#define ARENA (6u * 1024u * 1024u)
static unsigned char g_arena[ARENA] __attribute__((aligned(16)));
static char g_out[64 * 1024];
static char g_log[8 * 1024];
static char g_srv[2048];       /* the URLs the "server" was asked for, ',' joined */
static wf_jspage_stats_t g_st;
static int g_last_mode;

#define BASE "http://10.0.2.2:8067"

static const char *path_of(const char *url) {
    const char *p = strstr(url, "8067");
    return p ? p + 4 : url;
}

static void srv_log(const char *path) {
    size_t n = strlen(g_srv);
    snprintf(g_srv + n, sizeof(g_srv) - n, "%s%s", n ? "," : "", path);
}

/* one hop: 3xx with a Location, or a 200 */
static int hop(const char *path, char *loc, int max) {
    loc[0] = 0;
    if (!strcmp(path, "/r302")) { snprintf(loc, (size_t)max, "/t"); return 302; }
    if (!strcmp(path, "/r301")) { snprintf(loc, (size_t)max, "/r302"); return 301; }
    if (!strcmp(path, "/r307")) { snprintf(loc, (size_t)max, "/t"); return 307; }
    if (!strcmp(path, "/r308")) { snprintf(loc, (size_t)max, "/t"); return 308; }
    if (!strcmp(path, "/r303")) { snprintf(loc, (size_t)max, "/t"); return 303; }
    if (!strcmp(path, "/loop")) { snprintf(loc, (size_t)max, "/loop"); return 302; }
    return 200;
}

static int srv_fetch(void *ctx, wf_jsreq_t *r) {
    char path[256], loc[256];
    int st, hops = 0;
    (void)ctx;
    g_last_mode = r->redirect;
    snprintf(path, sizeof(path), "%s", path_of(r->url));
    for (;;) {
        srv_log(path);
        st = hop(path, loc, (int)sizeof(loc));
        if (st == 200) break;
        if (r->redirect != WF_JSREQ_FOLLOW) {
            /* stopped at the first 3xx: answered as is */
            r->status = st;
            r->len = 0;
            snprintf(r->final_url, sizeof(r->final_url), "%s", r->url);
            return 0;
        }
        if (++hops > 5) return -1;      /* too many redirects: a network error */
        snprintf(path, sizeof(path), "%s", loc);
    }
    r->len = snprintf(r->out, (size_t)r->out_max, "body of %s by %s", path, r->method);
    r->status = 200;
    r->truncated = 0;
    snprintf(r->ctype_out, sizeof(r->ctype_out), "text/plain");
    snprintf(r->final_url, sizeof(r->final_url), BASE "%s", path);
    return 0;
}

static const char *run(const char *html) {
    int ln, i, rc;
    const char *log;
    g_srv[0] = 0;
    wf_jspage_set_fetch(srv_fetch, 0);
    rc = wf_jspage_run(g_arena, ARENA, html, (int)strlen(html), BASE "/lot156/redir.html", g_out,
                       (int)sizeof(g_out), &g_st);
    wf_jspage_set_fetch(0, 0);
    if (rc < 0) { g_log[0] = 0; return "(page run failed)"; }
    log = wf_jspage_log(&ln);
    if (ln > (int)sizeof(g_log) - 1) ln = (int)sizeof(g_log) - 1;
    memcpy(g_log, log, (size_t)ln);
    while (ln > 0 && g_log[ln - 1] == '\n') ln--;
    g_log[ln] = 0;
    for (i = 0; i < ln; i++) if (g_log[i] == '\n') g_log[i] = '|';
    return g_log;
}

#define EXPECT(html, want, srv) do { \
    const char *got_ = run(html); \
    if (strcmp(got_, (want))) printf("  lot156 redir:\n    want %s\n    got  %s\n", (want), got_); \
    TEST_ASSERT_EQUAL_STRING((want), got_); \
    if (strcmp(g_srv, (srv))) printf("  lot156 redir server log:\n    want %s\n    got  %s\n", (srv), g_srv); \
    TEST_ASSERT_EQUAL_STRING((srv), g_srv); \
} while (0)

#define SHOW "function show(r){return r.type+' '+r.status+' '+r.redirected+' '+r.url.replace('" BASE "','');}"
#define FAIL "function bad(e){console.log(e.name+': '+e.message);}"

static void test_follow_is_the_default(void) {
    EXPECT("<script>" SHOW FAIL
           "fetch('/r302').then(function(r){return r.text().then(function(t){console.log(show(r),t);});},bad);"
           "</script>",
           "basic 200 true /t body of /t by GET", "/r302,/t");
}

static void test_follow_explicit_two_hops(void) {
    EXPECT("<script>" SHOW FAIL
           "fetch('/r301',{redirect:'follow'}).then(function(r){console.log(show(r));},bad);"
           "</script>",
           "basic 200 true /t", "/r301,/r302,/t");
}

static void test_manual_stops_at_the_first_hop(void) {
    EXPECT("<script>" SHOW FAIL
           "fetch('/r302',{redirect:'manual'}).then(function(r){"
           "console.log(r.type,r.status,r.ok,r.body===null,r.url.replace('" BASE "',''));},bad);"
           "</script>",
           "opaqueredirect 0 false true /r302", "/r302");
    TEST_ASSERT_EQUAL(WF_JSREQ_MANUAL, g_last_mode);
}

static void test_manual_two_hop_chain_asks_once(void) {
    EXPECT("<script>" FAIL
           "fetch('/r301',{redirect:'manual'}).then(function(r){console.log(r.type,r.status);},bad);"
           "</script>",
           "opaqueredirect 0", "/r301");
}

static void test_error_is_a_type_error(void) {
    EXPECT("<script>" FAIL
           "fetch('/r307',{redirect:'error'}).then(function(r){console.log('resolved',r.status);},bad);"
           "</script>",
           "warn: fetch: redirect refused (redirect: 'error'): " BASE "/r307|TypeError: Failed to fetch", "/r307");
    TEST_ASSERT_EQUAL(WF_JSREQ_ERROR, g_last_mode);
}

static void test_every_redirect_status_stops(void) {
    EXPECT("<script>" FAIL
           "var o=[],u=['/r301','/r302','/r303','/r307','/r308'];"
           "Promise.all(u.map(function(x){return fetch(x,{redirect:'manual'}).then(function(r){return r.type;});}))"
           ".then(function(a){console.log(a.join(','));},bad);"
           "</script>",
           "opaqueredirect,opaqueredirect,opaqueredirect,opaqueredirect,opaqueredirect",
           "/r301,/r302,/r303,/r307,/r308");
}

static void test_manual_on_a_plain_answer(void) {
    EXPECT("<script>" SHOW FAIL
           "fetch('/plain',{redirect:'manual'}).then(function(r){console.log(show(r));},bad);"
           "</script>",
           "basic 200 false /plain", "/plain");
}

static void test_request_object_carries_the_mode(void) {
    EXPECT("<script>" FAIL
           "var q=new Request('/r302',{redirect:'manual'});console.log(q.redirect);"
           "fetch(q).then(function(r){console.log(r.type);return fetch(new Request(q,{redirect:'error'}));})"
           ".then(function(r){console.log('resolved');},bad);"
           "</script>",
           "manual|opaqueredirect|warn: fetch: redirect refused (redirect: 'error'): " BASE "/r302|TypeError: Failed to fetch", "/r302,/r302");
}

static void test_mode_does_not_leak_to_the_next_fetch(void) {
    EXPECT("<script>" SHOW FAIL
           "fetch('/r302',{redirect:'error'}).catch(function(e){console.log(e.name);return fetch('/r302');})"
           ".then(function(r){console.log(show(r));},bad);"
           "</script>",
           "warn: fetch: redirect refused (redirect: 'error'): " BASE "/r302|TypeError|basic 200 true /t", "/r302,/r302,/t");
    TEST_ASSERT_EQUAL(WF_JSREQ_FOLLOW, g_last_mode);
}

static void test_post_manual_is_not_replayed(void) {
    EXPECT("<script>" FAIL
           "fetch('/r307',{method:'POST',body:'x',redirect:'manual'}).then(function(r){console.log(r.type);},bad);"
           "</script>",
           "opaqueredirect", "/r307");
}

static void test_bad_mode_is_a_type_error(void) {
    EXPECT("<script>" FAIL
           "try{new Request('/r302',{redirect:'sideways'});console.log('made');}catch(e){console.log(e.name);}"
           "</script>",
           "TypeError", "");
}

static void test_loop_in_follow_mode_is_a_network_error(void) {
    EXPECT("<script>" FAIL
           "fetch('/loop').then(function(r){console.log('resolved');},bad);"
           "</script>",
           "warn: fetch: network error: " BASE "/loop|TypeError: Failed to fetch", "/loop,/loop,/loop,/loop,/loop,/loop");
}

static void test_loop_in_manual_mode_asks_once(void) {
    EXPECT("<script>" FAIL
           "fetch('/loop',{redirect:'manual'}).then(function(r){console.log(r.type);},bad);"
           "</script>",
           "opaqueredirect", "/loop");
}

int main(void) {
    unity_init();
    RUN_TEST(test_follow_is_the_default);
    RUN_TEST(test_follow_explicit_two_hops);
    RUN_TEST(test_manual_stops_at_the_first_hop);
    RUN_TEST(test_manual_two_hop_chain_asks_once);
    RUN_TEST(test_error_is_a_type_error);
    RUN_TEST(test_every_redirect_status_stops);
    RUN_TEST(test_manual_on_a_plain_answer);
    RUN_TEST(test_request_object_carries_the_mode);
    RUN_TEST(test_mode_does_not_leak_to_the_next_fetch);
    RUN_TEST(test_post_manual_is_not_replayed);
    RUN_TEST(test_bad_mode_is_a_type_error);
    RUN_TEST(test_loop_in_follow_mode_is_a_network_error);
    RUN_TEST(test_loop_in_manual_mode_asks_once);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
