/* Lot 145 (US-031): CSS-wide keywords on vertical-align,
 * pointer-events, overflow-x and overflow-y, plus the
 * initrd table margin (fs/initrd.c). vertical-align,
 * overflow-x and overflow-y are not inherited (unset is
 * initial). pointer-events is inherited (unset is inherit)
 * and inherit-at-start copies the parent. The UA sheet
 * does not set valign or pointer-events. It sets overflow
 * on iframe only; overflow-x:initial on an iframe clears
 * only the x axis, and overflow-x:revert restores the UA
 * x axis (host-only). Engine initial for vertical-align is
 * top (0), matching style_node. Bits 13..16 of the second
 * wide mask. Lot 148 mapped word-break and tab-size; text-shadow and
 * caption-side stay off the map. The oracle of most tests is the same page without
 * the declarations the keyword cancels. */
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
        EQ_MSG((int)y->valign, (int)x->valign, "valign");
        EQ_MSG((int)y->vshift_own, (int)x->vshift_own, "vshift_own");
        EQ_MSG((int)y->pointer_events, (int)x->pointer_events, "pointer_events");
        EQ_MSG((int)y->overflow_hidden, (int)x->overflow_hidden, "overflow_hidden");
        EQ_MSG((int)y->overflow_axes, (int)x->overflow_axes, "overflow_axes");
        EQ_MSG((int)y->overflow_scroll, (int)x->overflow_scroll, "overflow_scroll");
        EQ_MSG((int)y->text_transform, (int)x->text_transform, "text_transform");
        EQ_MSG((int)y->word_spacing, (int)x->word_spacing, "word_spacing");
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

static void test_l145_valign_initial(void) {
    same_style("<style>#c{vertical-align:middle}#c{vertical-align:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(WE_VALIGN_TOP, (int)el("c")->valign, "initial is top");
    EQ_MSG(0, (int)el("c")->vshift_own, "initial vshift");
    same_style("<style>#c{vertical-align:middle}#c{vertical-align:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{vertical-align:middle}#c{vertical-align:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{vertical-align:bottom}#c{vertical-align:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{vertical-align:baseline}#c{vertical-align:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    lays("<style>#c{font-size:20px;vertical-align:sub}#c{vertical-align:initial}</style><div id=c>c</div>");
    EQ_MSG(WE_VALIGN_TOP, (int)el("c")->valign, "sub then initial valign");
    EQ_MSG(0, (int)el("c")->vshift_own, "sub then initial vshift");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l145_valign_inherit(void) {
    /* not inherited: inherit copies, unset is initial, no inherit at start */
    same_style("<style>#p{vertical-align:middle}#c{vertical-align:bottom}#c{vertical-align:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{vertical-align:middle}</style>"
               "<div id=p><div id=c style=\"vertical-align:middle\">c</div></div>", "p c");
    EQ_MSG(WE_VALIGN_MIDDLE, (int)el("c")->valign, "inherit copies");
    same_style("<style>#p{vertical-align:middle}#c{vertical-align:bottom}#c{vertical-align:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{vertical-align:middle}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(WE_VALIGN_TOP, (int)el("c")->valign, "unset is initial");
    lays("<style>#p{vertical-align:middle}</style><div id=p><div id=c>c</div></div>");
    EQ_MSG(WE_VALIGN_MIDDLE, (int)el("p")->valign, "parent middle");
    EQ_MSG(WE_VALIGN_TOP, (int)el("c")->valign, "not inherited at start");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic at start");
}

static void test_l145_pe_initial(void) {
    same_style("<style>#c{pointer-events:none}#c{pointer-events:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->pointer_events, "initial auto");
    same_style("<style>#c{pointer-events:none}#c{pointer-events:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{pointer-events:none}#c{pointer-events:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
}

static void test_l145_pe_inherit(void) {
    same_style("<style>#p{pointer-events:none}#c{pointer-events:auto}#c{pointer-events:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{pointer-events:none}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(1, (int)el("c")->pointer_events, "inherited none");
    same_style("<style>#p{pointer-events:none}#c{pointer-events:auto}#c{pointer-events:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{pointer-events:none}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(1, (int)el("c")->pointer_events, "unset inherits");
    same_style("<style>#p{pointer-events:none}#c{pointer-events:auto}#c{pointer-events:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{pointer-events:none}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(1, (int)el("c")->pointer_events, "revert follows inherit");
    lays("<style>#p{pointer-events:none}</style><div id=p><div id=c>c</div></div>");
    EQ_MSG(1, (int)el("c")->pointer_events, "inherited at start");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic at start");
}

static void test_l145_ovx_initial(void) {
    same_style("<style>#c{overflow-x:hidden}#c{overflow-x:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->overflow_hidden, "ox initial hidden");
    EQ_MSG(0, (int)el("c")->overflow_axes, "ox initial axes");
    EQ_MSG(0, (int)el("c")->overflow_scroll, "ox initial scroll");
    same_style("<style>#c{overflow-x:scroll}#c{overflow-x:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{overflow-x:hidden}#c{overflow-x:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{overflow-y:scroll}#c{overflow-y:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->overflow_hidden, "oy initial hidden");
    EQ_MSG(0, (int)el("c")->overflow_axes, "oy initial axes");
    EQ_MSG(0, (int)el("c")->overflow_scroll, "oy initial scroll");
}

static void test_l145_ovx_axes(void) {
    /* overflow:hidden then overflow-x:initial clears only x */
    lays("<style>#c{overflow:hidden}#c{overflow-x:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->overflow_hidden, "y still hidden");
    EQ_MSG(2, (int)el("c")->overflow_axes, "only y remains");
    EQ_MSG(0, (int)el("c")->overflow_scroll, "no scroll");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    /* overflow-x:hidden and overflow-y:scroll, then overflow-x:initial */
    lays("<style>#c{overflow-x:hidden;overflow-y:scroll}#c{overflow-x:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->overflow_hidden, "y still set");
    EQ_MSG(2, (int)el("c")->overflow_axes, "y axis only");
    EQ_MSG(2, (int)el("c")->overflow_scroll, "y scroll kept");
    /* inherit copies only x */
    lays("<style>#p{overflow-x:hidden;overflow-y:scroll}#c{overflow-x:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(1, (int)el("p")->overflow_hidden, "parent hidden");
    EQ_MSG(3, (int)el("p")->overflow_axes, "parent both");
    EQ_MSG(2, (int)el("p")->overflow_scroll, "parent y scroll");
    EQ_MSG(1, (int)el("c")->overflow_hidden, "child x hidden");
    EQ_MSG(1, (int)el("c")->overflow_axes, "child x only");
    EQ_MSG(0, (int)el("c")->overflow_scroll, "child no y scroll");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic inherit");
    /* not inherited at start */
    lays("<style>#p{overflow-x:hidden}</style><div id=p><div id=c>c</div></div>");
    EQ_MSG(1, (int)el("p")->overflow_axes, "parent x");
    EQ_MSG(0, (int)el("c")->overflow_axes, "child not inherited");
    /* overflow-y:inherit copies only y, including the scroll flag */
    lays("<style>#p{overflow-x:hidden;overflow-y:scroll}#c{overflow-y:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(1, (int)el("c")->overflow_hidden, "oy inherit hidden");
    EQ_MSG(2, (int)el("c")->overflow_axes, "oy inherit y only");
    EQ_MSG(2, (int)el("c")->overflow_scroll, "oy inherit y scroll");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic oy inherit");
}

static void test_l145_iframe_ua(void) {
    /* host only: US-039 strips iframe before the engine on a QEMU page */
    lays("<iframe id=f></iframe>");
    EQ_MSG(1, (int)el("f")->overflow_hidden, "iframe ua hidden");
    EQ_MSG(3, (int)el("f")->overflow_axes, "iframe ua both axes");
    EQ_MSG(2, (int)el("f")->overflow_scroll, "iframe ua y auto");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic ua");
    lays("<style>#f{overflow-x:initial}</style><iframe id=f></iframe>");
    EQ_MSG(1, (int)el("f")->overflow_hidden, "initial keeps y");
    EQ_MSG(2, (int)el("f")->overflow_axes, "initial clears x");
    EQ_MSG(2, (int)el("f")->overflow_scroll, "initial keeps y auto");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic ox initial");
    lays("<style>#f{overflow-x:visible}#f{overflow-x:revert}</style><iframe id=f></iframe>");
    EQ_MSG(1, (int)el("f")->overflow_hidden, "revert hidden");
    EQ_MSG(3, (int)el("f")->overflow_axes, "revert restores ua x");
    EQ_MSG(2, (int)el("f")->overflow_scroll, "revert keeps y auto");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic revert");
    lays("<style>#f{overflow-y:initial}</style><iframe id=f></iframe>");
    EQ_MSG(1, (int)el("f")->overflow_hidden, "oy initial keeps x");
    EQ_MSG(1, (int)el("f")->overflow_axes, "oy initial clears y");
    EQ_MSG(0, (int)el("f")->overflow_scroll, "oy initial clears y auto");
}

static void test_l145_layers(void) {
    same_style("<style>@layer a{#w{vertical-align:middle}} @layer b{#w{vertical-align:top;vertical-align:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>@layer a{#w{vertical-align:middle}}</style><div id=w>w</div>", "w");
    EQ_MSG(WE_VALIGN_MIDDLE, (int)el("w")->valign, "valign earlier layer");
    same_style("<style>@layer a{#w{pointer-events:none}} @layer b{#w{pointer-events:auto;pointer-events:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>@layer a{#w{pointer-events:none}}</style><div id=w>w</div>", "w");
    EQ_MSG(1, (int)el("w")->pointer_events, "pe earlier layer");
    same_style("<style>@layer a{#w{overflow-x:hidden}} @layer b{#w{overflow-x:visible;overflow-x:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>@layer a{#w{overflow-x:hidden}}</style><div id=w>w</div>", "w");
    EQ_MSG(1, (int)el("w")->overflow_axes, "ox earlier layer");
    same_style("<style>#i{vertical-align:middle}#i{vertical-align:revert-layer}</style><div id=i>i</div>",
               "<div id=i>i</div>", "i");
    EQ_MSG(WE_VALIGN_TOP, (int)el("i")->valign, "no layer to revert");
}

static void test_l145_attribute(void) {
    same_style("<style>#z{vertical-align:middle}</style>"
               "<div id=z style=\"vertical-align:top;vertical-align:revert-layer\">z</div>",
               "<style>#z{vertical-align:middle}</style><div id=z>z</div>", "z");
    EQ_MSG(WE_VALIGN_MIDDLE, (int)el("z")->valign, "attr valign");
    same_style("<style>#z{pointer-events:none}</style>"
               "<div id=z style=\"pointer-events:auto;pointer-events:revert-layer\">z</div>",
               "<style>#z{pointer-events:none}</style><div id=z>z</div>", "z");
    EQ_MSG(1, (int)el("z")->pointer_events, "attr pe");
    same_style("<style>#z{overflow-x:hidden}</style>"
               "<div id=z style=\"overflow-x:visible;overflow-x:revert-layer\">z</div>",
               "<style>#z{overflow-x:hidden}</style><div id=z>z</div>", "z");
    EQ_MSG(1, (int)el("z")->overflow_axes, "attr ox");
    same_style("<div id=h style=\"vertical-align:middle;vertical-align:revert\">h</div>",
               "<div id=h>h</div>", "h");
}

static void test_l145_group_isolation(void) {
    lays("<style>#c{vertical-align:middle;pointer-events:none;overflow-x:hidden;word-spacing:4px}"
         "#c{vertical-align:initial}</style><div id=c>c</div>");
    EQ_MSG(WE_VALIGN_TOP, (int)el("c")->valign, "va reset");
    EQ_MSG(1, (int)el("c")->pointer_events, "pe kept");
    EQ_MSG(1, (int)el("c")->overflow_axes, "ox kept");
    EQ_MSG(4, (int)el("c")->word_spacing, "ws kept");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    lays("<style>#c{vertical-align:middle;pointer-events:none;overflow-x:hidden}"
         "#c{pointer-events:initial}</style><div id=c>c</div>");
    EQ_MSG(WE_VALIGN_MIDDLE, (int)el("c")->valign, "va kept");
    EQ_MSG(0, (int)el("c")->pointer_events, "pe reset");
    EQ_MSG(1, (int)el("c")->overflow_axes, "ox kept after pe");
    lays("<style>#c{overflow-x:hidden;overflow-y:scroll}#c{overflow-x:initial}</style><div id=c>c</div>");
    EQ_MSG(2, (int)el("c")->overflow_axes, "oy kept after ox initial");
    EQ_MSG(2, (int)el("c")->overflow_scroll, "oy scroll kept");
    lays("<style>#c{overflow-x:hidden;word-spacing:4px}#c{word-spacing:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->overflow_axes, "ox kept after ws");
    EQ_MSG(0, (int)el("c")->word_spacing, "ws reset");
}

static void test_l145_restyle(void) {
    lays("<style>#p{pointer-events:none}#c{vertical-align:middle}#c{vertical-align:initial}"
         "#c{overflow-x:hidden}#c{overflow-x:initial}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(WE_VALIGN_TOP, (int)el("c")->valign, "first style va");
    EQ_MSG(1, (int)el("c")->pointer_events, "first style pe inherit");
    EQ_MSG(0, (int)el("c")->overflow_axes, "first style ox");
    TEST_ASSERT_EQUAL(0, we_style(&g_doc));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
    EQ_MSG(WE_VALIGN_TOP, (int)el("c")->valign, "second style va");
    EQ_MSG(1, (int)el("c")->pointer_events, "second style pe inherit");
    EQ_MSG(0, (int)el("c")->overflow_axes, "second style ox");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l145_inspect(void) {
    lays("<style>#a{vertical-align:middle;pointer-events:none;overflow-x:hidden}"
         "#b{vertical-align:bottom;overflow-y:scroll}</style>"
         "<div id=a>a</div><div id=b>b</div><div id=c>c</div>");
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " tt 0 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " va 1 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " pe 1 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " oa 1 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("b"), " va 2 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("b"), " pe 0 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("b"), " oa 2 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("c"), " va 0 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("c"), " pe 0 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " tt 0 ") < strstr(insp("a"), " va 1 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " va 1 ") < strstr(insp("a"), " pe 1 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " pe 1 ") < strstr(insp("a"), " font100 "));
}

static void test_l145_controls(void) {
    same_style("<style>#c{color:#ff0000}#c{color:revert}</style><a id=c href=#>c</a>",
               "<a id=c href=#>c</a>", "c");
    EQ_MSG(0x0645ad, (int)el("c")->color, "a color revert");
    lays("<style>#a{text-transform:uppercase}#a{text-transform:initial}</style><div id=a>a</div>");
    EQ_MSG(WE_TT_NONE, (int)el("a")->text_transform, "tt still on the map");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    lays("<style>#a{overflow:hidden}#a{overflow:initial}</style><div id=a>a</div>");
    EQ_MSG(0, (int)el("a")->overflow_hidden, "overflow shorthand still on the map");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic shorthand");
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
    RUN_TEST(test_l145_valign_initial);
    RUN_TEST(test_l145_valign_inherit);
    RUN_TEST(test_l145_pe_initial);
    RUN_TEST(test_l145_pe_inherit);
    RUN_TEST(test_l145_ovx_initial);
    RUN_TEST(test_l145_ovx_axes);
    RUN_TEST(test_l145_iframe_ua);
    RUN_TEST(test_l145_layers);
    RUN_TEST(test_l145_attribute);
    RUN_TEST(test_l145_group_isolation);
    RUN_TEST(test_l145_restyle);
    RUN_TEST(test_l145_inspect);
    RUN_TEST(test_l145_controls);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
