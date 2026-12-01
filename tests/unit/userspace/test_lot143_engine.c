/* Lot 143 (US-031): CSS-wide keywords on overflow. overflow is not
 * inherited, so unset is initial (visible, all flags 0). The UA
 * sheet sets overflow on iframe only (axes 3, hidden 1, scroll 2),
 * so revert on an iframe restores that UA auto and revert on a
 * div equals initial. The increment uses bit 11 of the existing
 * second wide mask. overflow-x and overflow-y stay off the map.
 * The oracle of most tests is the same page without the
 * declarations the keyword cancels. */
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
static char g_ibuf[2048];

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

static void same_style(const char *a, const char *b, const char *ids) {
    char list[256], *id;
    lay(&g_doc, &g_forms, a);
    lay(&g_fresh, &g_forms2, b);
    strncpy(list, ids, sizeof(list) - 1); list[sizeof(list) - 1] = 0;
    for (id = strtok(list, " "); id; id = strtok(0, " ")) {
        const we_node_t *x = elo(&g_doc, id), *y = elo(&g_fresh, id);
        if (x->x != y->x || x->y != y->y || x->w != y->w || x->h != y->h)
            printf("  %s: %d %d %dx%d against %d %d %dx%d\n",
                   id, x->x, x->y, x->w, x->h, y->x, y->y, y->w, y->h);
        TEST_ASSERT_TRUE(x->x == y->x && x->y == y->y && x->w == y->w && x->h == y->h);
        TEST_ASSERT_TRUE(x->w >= 0);
        EQ_MSG((int)y->overflow_hidden, (int)x->overflow_hidden, "overflow_hidden");
        EQ_MSG((int)y->overflow_axes, (int)x->overflow_axes, "overflow_axes");
        EQ_MSG((int)y->overflow_scroll, (int)x->overflow_scroll, "overflow_scroll");
        EQ_MSG((int)y->word_spacing, (int)x->word_spacing, "word_spacing");
        EQ_MSG((int)y->clear_side, (int)x->clear_side, "clear_side");
        EQ_MSG((int)y->font100, (int)x->font100, "font100");
        EQ_MSG((int)y->color, (int)x->color, "color");
    }
    EQ_MSG((int)g_fresh.nitems, (int)g_doc.nitems, "items");
    TEST_ASSERT_EQUAL(0, memcmp(g_doc.items, g_fresh.items, g_doc.nitems * sizeof(g_doc.items[0])));
    EQ_MSG(g_fresh.perf.page_h, g_doc.perf.page_h, "page height");
    if (g_doc.ndiag) printf("  first diagnostic: %s\n", g_doc.diag[0]);
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void iout(void *ctx, const char *s) {
    size_t n, k;
    (void)ctx;
    n = strlen(g_ibuf); k = strlen(s);
    if (n + k < sizeof(g_ibuf) - 1) memcpy(g_ibuf + n, s, k + 1);
}
static const char *insp(const char *id) {
    int i = we_find_id(&g_doc, id);
    g_ibuf[0] = 0;
    if (i >= 0) we_inspect(&g_doc, i, iout, 0);
    return g_ibuf;
}

static void expect_ov(const we_node_t *n, int h, int ax, int sc, const char *m) {
    EQ_MSG(h, (int)n->overflow_hidden, m);
    EQ_MSG(ax, (int)n->overflow_axes, m);
    EQ_MSG(sc, (int)n->overflow_scroll, m);
}

static void test_l143_initial(void) {
    same_style("<style>#c{overflow:hidden}#c{overflow:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    expect_ov(el("c"), 0, 0, 0, "initial visible");
    same_style("<style>#c{overflow:hidden}#c{overflow:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{overflow:scroll}#c{overflow:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{overflow:auto}#c{overflow:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{overflow:hidden}#c{overflow:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
}

static void test_l143_iframe(void) {
    /* UA auto vs CSS initial visible. revert must keep ua_snap. */
    same_style("<style>#c{overflow:hidden}#c{overflow:revert}</style><iframe id=c></iframe>",
               "<iframe id=c></iframe>", "c");
    expect_ov(el("c"), 1, 3, 2, "iframe revert is UA auto");
    same_style("<style>#c{overflow:hidden}#c{overflow:initial}</style><iframe id=c></iframe>",
               "<style>#c{overflow:visible}</style><iframe id=c></iframe>", "c");
    expect_ov(el("c"), 0, 0, 0, "iframe initial is visible");
    same_style("<style>#c{overflow:hidden}#c{overflow:unset}</style><iframe id=c></iframe>",
               "<style>#c{overflow:visible}</style><iframe id=c></iframe>", "c");
    expect_ov(el("c"), 0, 0, 0, "iframe unset is initial");
    lays("<iframe id=c></iframe>");
    expect_ov(el("c"), 1, 3, 2, "bare iframe UA auto");
}

static void test_l143_inherit(void) {
    /* inherit copies the parent; unset and a missing declaration do not. */
    same_style("<style>#p{overflow:hidden}#c{overflow:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{overflow:hidden}#c{overflow:hidden}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
    expect_ov(el("c"), 1, 3, 0, "inherit copies");
    same_style("<style>#p{overflow:hidden}#c{overflow:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{overflow:hidden}</style><div id=p><div id=c>c</div></div>", "p c");
    expect_ov(el("c"), 0, 0, 0, "unset is initial");
    same_style("<style>#p{overflow:hidden}#c{overflow:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{overflow:hidden}</style><div id=p><div id=c>c</div></div>", "p c");
    expect_ov(el("c"), 0, 0, 0, "revert on a div is initial");
    lays("<style>#p{overflow:hidden}</style><div id=p><div id=c>c</div></div>");
    expect_ov(el("c"), 0, 0, 0, "not inherited at start");
}

static void test_l143_layers(void) {
    same_style("<style>@layer a{#w{overflow:hidden}} @layer b{#w{overflow:visible;overflow:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>@layer a{#w{overflow:hidden}}</style><div id=w>w</div>", "w");
    expect_ov(el("w"), 1, 3, 0, "earlier layer");
    same_style("<style>#i{overflow:hidden}#i{overflow:revert-layer}</style><div id=i>i</div>",
               "<div id=i>i</div>", "i");
    expect_ov(el("i"), 0, 0, 0, "no layer to revert");
}

static void test_l143_attribute(void) {
    same_style("<style>#z{overflow:hidden}</style>"
               "<div id=z style=\"overflow:visible;overflow:revert-layer\">z</div>",
               "<style>#z{overflow:hidden}</style><div id=z>z</div>", "z");
    expect_ov(el("z"), 1, 3, 0, "attribute");
    same_style("<div id=h style=\"overflow:scroll;overflow:revert\">h</div>",
               "<div id=h>h</div>", "h");
    expect_ov(el("h"), 0, 0, 0, "attr revert");
}

static void test_l143_group_isolation(void) {
    lays("<style>#c{overflow:hidden;word-spacing:4px}#c{overflow:initial}</style><div id=c>c</div>");
    expect_ov(el("c"), 0, 0, 0, "overflow reset");
    EQ_MSG(4, (int)el("c")->word_spacing, "ws kept");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    lays("<style>#c{overflow:hidden;word-spacing:4px}#c{word-spacing:initial}</style><div id=c>c</div>");
    expect_ov(el("c"), 1, 3, 0, "overflow kept");
    EQ_MSG(0, (int)el("c")->word_spacing, "ws reset");
    lays("<style>#c{overflow:hidden;clear:left}#c{overflow:initial}</style><div id=c>c</div>");
    expect_ov(el("c"), 0, 0, 0, "overflow reset, clear kept");
    EQ_MSG(1, (int)el("c")->clear_side, "clear kept");
}

static void test_l143_restyle(void) {
    lays("<style>#c{overflow:hidden}#c{overflow:initial}</style><div id=c>c</div>");
    expect_ov(el("c"), 0, 0, 0, "first style");
    TEST_ASSERT_EQUAL(0, we_style(&g_doc));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
    expect_ov(el("c"), 0, 0, 0, "second style");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l143_inspect(void) {
    lays("<style>#a{overflow:hidden}#b{overflow:scroll}</style>"
         "<div id=a>a</div><div id=b>b</div><div id=c>c</div><iframe id=d></iframe>");
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " ov 1 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " oa 3 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " os 0 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("b"), " ov 1 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("b"), " os 3 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("c"), " ov 0 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("c"), " oa 0 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("c"), " os 0 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("d"), " ov 1 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("d"), " oa 3 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("d"), " os 2 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " cl 0 ") < strstr(insp("a"), " ov 1 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " ov 1 ") < strstr(insp("a"), " font100 "));
}

static void test_l143_controls(void) {
    same_style("<style>#c{color:#ff0000}#c{color:revert}</style><a id=c href=#>c</a>",
               "<a id=c href=#>c</a>", "c");
    EQ_MSG(0x0645ad, (int)el("c")->color, "a color revert");
    lays("<style>#a{clear:left}#a{clear:initial}</style><div id=a>a</div>");
    EQ_MSG(0, (int)el("a")->clear_side, "clear initial");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    /* Lot 148: word-break is now on the map; text-shadow stays off it. */
    lays("<style>#c{text-shadow:1px 1px black}#c{text-shadow:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->tshadow_count, "text-shadow still refused");
    TEST_ASSERT_TRUE(diag_count(&g_doc, "text-shadow refused") > 0);
    /* Lot 148: tab-size is now on the map; caption-side stays off it. */
    lays("<style>#c{caption-side:bottom}#c{caption-side:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->caption_bottom, "caption-side still refused");
    TEST_ASSERT_TRUE(diag_count(&g_doc, "caption side refused") > 0);
}

int main(void) {
    unity_init();
    RUN_TEST(test_l143_initial);
    RUN_TEST(test_l143_iframe);
    RUN_TEST(test_l143_inherit);
    RUN_TEST(test_l143_layers);
    RUN_TEST(test_l143_attribute);
    RUN_TEST(test_l143_group_isolation);
    RUN_TEST(test_l143_restyle);
    RUN_TEST(test_l143_inspect);
    RUN_TEST(test_l143_controls);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
