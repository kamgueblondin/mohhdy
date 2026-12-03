/* Lot 149 (US-031): CSS-wide keywords on text-align-last,
 * text-justify, list-style-position, white-space-collapse,
 * text-wrap / text-wrap-mode, and line-clamp (and
 * -webkit-line-clamp). Bits live in WE_WIDE3 (no we_node_t
 * field). line-clamp is not inherited: unset equals initial
 * even under an authored parent. The others are inherited.
 * The undeclared root default of list-style-type is disc
 * (CSS initial). Markers still paint only for an li.
 * text-shadow and caption-side stay off the map. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "webeng.h"

#define EQ_MSG(e, a, m) do { int e_ = (int)(e), a_ = (int)(a); \
    if (e_ != a_) printf("  %s: expected %d, got %d\n", (m), e_, a_); \
    TEST_ASSERT_EQUAL(e_, a_); } while (0)

static we_doc_t g_doc, g_fresh;
static we_forms_t g_forms, g_forms2;
static we_node_t g_none;
static char g_out[2048];

static void lay(we_doc_t *d, we_forms_t *f, const char *html) {
    we_forms_init(f);
    we_set_forms(d, f);
    TEST_ASSERT_EQUAL(0, we_parse(d, html, (int)strlen(html)));
    TEST_ASSERT_EQUAL(0, we_style(d));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(d, 640, 480));
}

static void lays(const char *html) { lay(&g_doc, &g_forms, html); }

static const we_node_t *elo(const we_doc_t *d, const char *id) {
    int i = we_find_id(d, id);
    memset(&g_none, 0x5a, sizeof(g_none));
    g_none.h = -1; g_none.w = -1; g_none.x = -1; g_none.y = -1;
    return i >= 0 ? &d->nodes[i] : &g_none;
}
static const we_node_t *el(const char *id) { return elo(&g_doc, id); }

static int diag_count(const we_doc_t *d, const char *t) {
    uint32_t i;
    int c = 0;
    for (i = 0; i < d->ndiag; i++) if (strstr(d->diag[i], t)) c++;
    return c;
}

static int text_item_count(const we_doc_t *d, const char *s) {
    uint32_t i;
    int c = 0;
    for (i = 0; i < d->nitems; i++)
        if (d->items[i].kind == OS_FB_WEB_TEXT && strcmp(d->items[i].text, s) == 0)
            c++;
    return c;
}

static void out_cat(void *ctx, const char *s) {
    (void)ctx;
    size_t n = strlen(g_out), m = strlen(s);
    if (n + m + 1 < sizeof(g_out)) memcpy(g_out + n, s, m + 1);
}

static const char *insp(const char *id) {
    g_out[0] = 0;
    we_inspect(&g_doc, we_find_id(&g_doc, id), out_cat, 0);
    return g_out;
}

static void same_box_fields(const we_node_t *x, const we_node_t *y, const char *id) {
    if (x->x != y->x || x->y != y->y || x->w != y->w || x->h != y->h)
        printf("  %s: %d %d %dx%d against %d %d %dx%d\n",
               id, x->x, x->y, x->w, x->h, y->x, y->y, y->w, y->h);
    TEST_ASSERT_TRUE(x->x == y->x && x->y == y->y && x->w == y->w && x->h == y->h);
    TEST_ASSERT_TRUE(x->w >= 0);
    EQ_MSG((int)y->align_last, (int)x->align_last, "align_last");
    EQ_MSG((int)y->justify_none, (int)x->justify_none, "justify_none");
    EQ_MSG((int)y->list_inside, (int)x->list_inside, "list_inside");
    EQ_MSG((int)y->ws_mode, (int)x->ws_mode, "ws_mode");
    EQ_MSG((int)y->nowrap, (int)x->nowrap, "nowrap");
    EQ_MSG((int)y->line_clamp, (int)x->line_clamp, "line_clamp");
    EQ_MSG((int)y->list_style, (int)x->list_style, "list_style");
    EQ_MSG((int)y->font100, (int)x->font100, "font100");
}

static void same_style(const char *a, const char *b, const char *ids) {
    char list[256], *id;
    lay(&g_doc, &g_forms, a);
    lay(&g_fresh, &g_forms2, b);
    strncpy(list, ids, sizeof(list) - 1); list[sizeof(list) - 1] = 0;
    for (id = strtok(list, " "); id; id = strtok(0, " "))
        same_box_fields(elo(&g_doc, id), elo(&g_fresh, id), id);
}

static void test_l149_root_list_style(void) {
    /* CSS initial of list-style-type is disc. Markers paint only
     * for an li; a div with disc (authored or default) paints none. */
    lays("<html id=h><body id=b><div id=c>****</div></body></html>");
    EQ_MSG(WE_LIST_DISC, (int)el("h")->list_style, "undeclared html is disc");
    EQ_MSG(WE_LIST_DISC, (int)el("b")->list_style, "undeclared body is disc");
    EQ_MSG(WE_LIST_DISC, (int)el("c")->list_style, "undeclared div is disc");
    EQ_MSG(0, text_item_count(&g_doc, "*"), "plain div paints no disc marker");
    lays("<style>#c{list-style-type:disc}</style><div id=c>****</div>");
    EQ_MSG(WE_LIST_DISC, (int)el("c")->list_style, "authored disc on a div stores disc");
    EQ_MSG(0, text_item_count(&g_doc, "*"), "div with authored disc paints no marker");
    lays("<style>#c{list-style-type:none}</style><div id=c>c</div>");
    EQ_MSG(WE_LIST_NONE, (int)el("c")->list_style, "authored none stays none");
    lays("<ul id=u><li id=l>x</li></ul>");
    EQ_MSG(WE_LIST_DISC, (int)el("u")->list_style, "UA ul is disc");
    EQ_MSG(1, text_item_count(&g_doc, "*"), "li under ul paints a disc marker");
}

static void test_l149_text_align_last(void) {
    /* CSS initial of text-align-last is auto (align_last 0). */
    same_style("<style>#c{text-align-last:left}#c{text-align-last:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{text-align-last:left}#c{text-align-last:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{text-align-last:left}#c{text-align-last:right}#c{text-align-last:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-align-last:left}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#c{text-align-last:left}#c{text-align-last:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{text-align-last:left}#c{text-align-last:right}#c{text-align-last:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-align-last:left}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#p{text-align-last:left}#c{text-align-last:right}#c{text-align-last:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-align-last:left}</style><div id=p><div id=c>c</div></div>", "p c");
    lays("<style>#c{text-align-last:left}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->align_last, "left stores align_last 1");
    lays("<div id=c>c</div>");
    EQ_MSG(0, (int)el("c")->align_last, "undeclared auto is 0");
}

static void test_l149_text_justify(void) {
    /* CSS initial of text-justify is auto (justify_none 0). */
    same_style("<style>#c{text-justify:none}#c{text-justify:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{text-justify:none}#c{text-justify:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{text-justify:none}#c{text-justify:auto}#c{text-justify:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-justify:none}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#c{text-justify:none}#c{text-justify:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{text-justify:none}#c{text-justify:auto}#c{text-justify:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-justify:none}</style><div id=p><div id=c>c</div></div>", "p c");
    lays("<style>#c{text-justify:none}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->justify_none, "none stores justify_none 1");
    lays("<div id=c>c</div>");
    EQ_MSG(0, (int)el("c")->justify_none, "undeclared auto is 0");
}

static void test_l149_list_style_position(void) {
    /* CSS initial of list-style-position is outside (list_inside 0). */
    same_style("<style>#c{list-style-position:inside}#c{list-style-position:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{list-style-position:inside}#c{list-style-position:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{list-style-position:inside}#c{list-style-position:outside}#c{list-style-position:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{list-style-position:inside}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#c{list-style-position:inside}#c{list-style-position:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{list-style-position:inside}#c{list-style-position:outside}#c{list-style-position:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{list-style-position:inside}</style><div id=p><div id=c>c</div></div>", "p c");
    lays("<style>#c{list-style-position:inside}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->list_inside, "inside stores list_inside 1");
    lays("<div id=c>c</div>");
    EQ_MSG(0, (int)el("c")->list_inside, "undeclared outside is 0");
}

static void test_l149_ws_collapse_and_wrap(void) {
    /* CSS initial of white-space-collapse is collapse (ws_mode 0).
     * CSS initial of text-wrap / text-wrap-mode is wrap (nowrap 0). */
    same_style("<style>#c{white-space-collapse:preserve}#c{white-space-collapse:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{white-space-collapse:preserve}#c{white-space-collapse:collapse}#c{white-space-collapse:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{white-space-collapse:preserve}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#c{white-space-collapse:preserve}#c{white-space-collapse:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{text-wrap:nowrap}#c{text-wrap:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{text-wrap-mode:nowrap}#c{text-wrap-mode:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{text-wrap:nowrap}#c{text-wrap:wrap}#c{text-wrap:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-wrap:nowrap}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#c{text-wrap:nowrap}#c{text-wrap:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{white-space-collapse:preserve}#c{white-space-collapse:collapse}#c{white-space-collapse:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{white-space-collapse:preserve}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#p{text-wrap:nowrap}#c{text-wrap:wrap}#c{text-wrap:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-wrap:nowrap}</style><div id=p><div id=c>c</div></div>", "p c");
    lays("<style>#c{white-space-collapse:preserve}</style><div id=c>c</div>");
    EQ_MSG(WE_WS_PRE_WRAP, (int)el("c")->ws_mode, "preserve stores pre-wrap");
    lays("<style>#c{text-wrap:nowrap}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->nowrap, "nowrap stores 1");
}

static void test_l149_line_clamp(void) {
    /* CSS initial of line-clamp is none (0). The property is not
     * inherited: unset equals initial even under an authored parent.
     * revert is also initial under an authored parent. inherit still
     * copies. -webkit-line-clamp is an alias. */
    same_style("<style>#c{line-clamp:3}#c{line-clamp:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{-webkit-line-clamp:3}#c{-webkit-line-clamp:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{line-clamp:3}#c{line-clamp:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{line-clamp:3}#c{line-clamp:2}#c{line-clamp:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{line-clamp:3}</style><div id=p><div id=c>c</div></div>", "p");
    lays("<style>#p{line-clamp:3}#c{line-clamp:2}#c{line-clamp:unset}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(3, (int)el("p")->line_clamp, "parent keeps authored 3");
    EQ_MSG(0, (int)el("c")->line_clamp, "unset of non-inherited line-clamp is initial 0");
    same_style("<style>#p{line-clamp:3}#c{line-clamp:2}#c{line-clamp:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{line-clamp:3}#c{line-clamp:3}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#c{line-clamp:3}#c{line-clamp:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{line-clamp:3}#c{line-clamp:2}#c{line-clamp:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{line-clamp:3}</style><div id=p><div id=c>c</div></div>", "p");
    lays("<style>#p{line-clamp:3}#c{line-clamp:2}#c{line-clamp:revert}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(3, (int)el("p")->line_clamp, "parent keeps 3 under revert");
    EQ_MSG(0, (int)el("c")->line_clamp, "revert of non-inherited line-clamp is initial 0");
}

static void test_l149_copy_isolation(void) {
    lays("<style>#p{text-align-last:left;text-justify:none;list-style-position:inside;"
         "white-space-collapse:preserve;text-wrap:nowrap;line-clamp:3}"
         "#c{text-justify:auto;list-style-position:outside;white-space-collapse:collapse;"
         "text-wrap:wrap;line-clamp:none;text-align-last:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(1, (int)el("c")->align_last, "text-align-last inherit copies align_last");
    EQ_MSG(0, (int)el("c")->justify_none, "text-align-last inherit does not copy text-justify");
    EQ_MSG(0, (int)el("c")->list_inside, "text-align-last inherit does not copy list-style-position");
    EQ_MSG(0, (int)el("c")->ws_mode, "text-align-last inherit does not copy white-space-collapse");
    EQ_MSG(0, (int)el("c")->nowrap, "text-align-last inherit does not copy text-wrap");
    EQ_MSG(0, (int)el("c")->line_clamp, "text-align-last inherit does not copy line-clamp");
    lays("<style>#p{white-space-collapse:preserve;text-wrap:nowrap}"
         "#c{text-wrap:wrap;white-space-collapse:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    /* preserve plus nowrap stores pre (1), not pre-wrap (2). inherit
     * copies that ws_mode only; the child's authored wrap stays. */
    EQ_MSG((int)el("p")->ws_mode, (int)el("c")->ws_mode, "white-space-collapse inherit copies ws_mode");
    EQ_MSG(WE_WS_PRE, (int)el("c")->ws_mode, "parent preserve+nowrap stores pre");
    EQ_MSG(0, (int)el("c")->nowrap, "white-space-collapse inherit does not copy text-wrap");
    lays("<style>#p{white-space-collapse:preserve;text-wrap:nowrap}"
         "#c{white-space-collapse:collapse;text-wrap:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(1, (int)el("c")->nowrap, "text-wrap inherit copies nowrap");
    EQ_MSG(0, (int)el("c")->ws_mode, "text-wrap inherit does not copy white-space-collapse");
    /* inherit of text-justify must not also copy align_last (a wide_copy
     * condition written with | instead of & would always copy it). */
    lays("<style>#p{text-align-last:left;text-justify:none}"
         "#c{text-align-last:auto;text-justify:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(1, (int)el("c")->justify_none, "text-justify inherit copies justify_none");
    EQ_MSG(0, (int)el("c")->align_last, "text-justify inherit does not copy text-align-last");
}

static void test_l149_inspect(void) {
    lays("<style>#a{text-align-last:left;text-justify:none;list-style-position:inside;"
         "line-clamp:3}</style><div id=a>a</div>");
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " al 1 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " tj 1 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " lp 1 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " lc 3 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " lst 1 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " al 1 ") < strstr(insp("a"), " font100 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " tj 1 ") < strstr(insp("a"), " font100 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " lp 1 ") < strstr(insp("a"), " font100 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " lc 3 ") < strstr(insp("a"), " font100 "));
    /* preserve alone stores pre-wrap (2). with nowrap it becomes pre (1). */
    lays("<style>#a{white-space-collapse:preserve}</style><div id=a>a</div>");
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " wsc 2 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " wsc 2 ") < strstr(insp("a"), " font100 "));
    lays("<style>#a{text-wrap:nowrap}</style><div id=a>a</div>");
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " tw 1 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " tw 1 ") < strstr(insp("a"), " font100 "));
    /* root inspect oracle of lot 117 still holds */
    lays("<body style='margin:0'><div id=a style='font-size:13.5px;line-height:1.5'>a</div></body>");
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " font100 1350 lh100 2025\n"));
}

static void test_l149_offmap_probes(void) {
    lays("<style>#c{text-shadow:1px 1px black}#c{text-shadow:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->tshadow_count, "text-shadow still refused");
    EQ_MSG(1, diag_count(&g_doc, "text-shadow refused"), "text-shadow refused");
    lays("<style>#c{caption-side:bottom}#c{caption-side:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->caption_bottom, "caption-side still refused");
    EQ_MSG(1, diag_count(&g_doc, "caption side refused"), "caption side refused");
}

static void test_l149_revert_layer(void) {
    same_style("<style>#c{text-align-last:left}#c{text-align-last:revert-layer}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{line-clamp:3}#c{line-clamp:2}#c{line-clamp:revert-layer}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{line-clamp:3}</style><div id=p><div id=c>c</div></div>", "p");
    lays("<style>#p{line-clamp:3}#c{line-clamp:2}#c{line-clamp:revert-layer}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(0, (int)el("c")->line_clamp, "revert-layer of line-clamp is initial 0");
}

int main(void) {
    unity_init();
    RUN_TEST(test_l149_root_list_style);
    RUN_TEST(test_l149_text_align_last);
    RUN_TEST(test_l149_text_justify);
    RUN_TEST(test_l149_list_style_position);
    RUN_TEST(test_l149_ws_collapse_and_wrap);
    RUN_TEST(test_l149_line_clamp);
    RUN_TEST(test_l149_copy_isolation);
    RUN_TEST(test_l149_inspect);
    RUN_TEST(test_l149_offmap_probes);
    RUN_TEST(test_l149_revert_layer);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed ? 1 : 0;
}
