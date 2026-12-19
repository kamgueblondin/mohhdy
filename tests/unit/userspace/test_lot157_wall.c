/* Lot 157: the walls fetch names (fetch wall / fetch advice, shell_fetch.c
 * over the Lot 87 wf_compat scan), on excerpts of the pages measured live
 * on 2026-12-12 through QEMU user-mode networking. */
#include <stdio.h>
#include <string.h>
#include "wf_compat.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static wf_compat_t cp;
static char adv[256];

static int scan(const char *html, int status) {
    memset(&cp, 0, sizeof(cp));
    wf_compat_scan_ex(html, (int)strlen(html), status, &cp);
    adv[0] = 0;
    (void)wf_compat_advice(&cp, adv, (int)sizeof(adv));
    return cp.wall_kind;
}

int main(void) {
    /* www.google.com/search?q=mohhdy: the JavaScript-only page */
    const char *g_js = "<html><head><title>Google Search</title></head><body><noscript>"
        "<meta content=\"0;url=/httpservice/retry/enablejs?sei=RnYd\" http-equiv=\"refresh\">"
        "<div>If you're having trouble accessing Google Search, please&nbsp;<a href=\"/search?q=x\">click here</a></div>"
        "</noscript></body></html>";
    /* the same search with a text browser User-Agent */
    const char *g_ua = "<html><head><title>mohhdy - Google Search</title></head><body>"
        "<h1>Update your browser</h1><p>Your browser isn't supported any more. To continue your search, upgrade"
        " to a recent version.</p></body></html>";
    /* the Google home page, which renders */
    const char *g_home = "<html><head><title>Google</title></head><body><a href=\"/gmail\">Gmail</a>"
        "<form action=\"/search\" name=\"f\"><input name=\"q\" title=\"Google Search\">"
        "<input type=\"submit\" value=\"Google Search\"></form><p>Google offered in: Francais</p></body></html>";
    int w;

    w = scan(g_js, 200);
    CHECK(w == WF_WALL_ENABLEJS);
    CHECK(!strcmp(wf_compat_wall_name(w), "enablejs"));
    CHECK(cp.js_wall != 0);
    CHECK(strstr(adv, "js-wall") != 0 && strstr(adv, "/httpservice/retry/enablejs") != 0);

    w = scan(g_ua, 200);
    CHECK(w != WF_WALL_NONE);
    CHECK(cp.js_wall != 0);

    w = scan(g_home, 200);
    CHECK(w == WF_WALL_NONE);
    CHECK(cp.search_form != 0 && cp.forms == 1);

    printf("test_lot157_wall: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
