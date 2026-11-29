/* Lot 137 (US-031): CSS-wide keywords on the remaining properties.
 *
 * inherit, initial, unset, revert and revert-layer were ignored (or
 * treated as 0 px / not-bold) on padding, border, background-color,
 * font-weight, text-align, display, float, visibility and white-space.
 * Lot 137: those properties join the Lot 129/134/135 map. font-weight,
 * text-align, visibility and white-space are inherited, so unset is
 * inherit. revert takes the user-agent origin (ua_snap). display:initial
 * is always inline (the CSS initial value), not the UA display of the
 * tag. The oracle of most tests is the same page without the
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

/* Compare the cascade fields this lot owns, plus the box and the paint. */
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
        EQ_MSG(y->padding[0], x->padding[0], "pad t");
        EQ_MSG(y->padding[1], x->padding[1], "pad r");
        EQ_MSG(y->padding[2], x->padding[2], "pad b");
        EQ_MSG(y->padding[3], x->padding[3], "pad l");
        EQ_MSG(y->border, x->border, "border");
        EQ_MSG(y->has_bg, x->has_bg, "has_bg");
        EQ_MSG((int)y->bg, (int)x->bg, "bg");
        EQ_MSG(y->bold, x->bold, "bold");
        EQ_MSG(y->align, x->align, "align");
        EQ_MSG(y->display, x->display, "display");
        EQ_MSG(y->float_side, x->float_side, "float");
        EQ_MSG(y->visibility, x->visibility, "vis");
        EQ_MSG(y->ws_mode, x->ws_mode, "ws");
        EQ_MSG(y->nowrap, x->nowrap, "nowrap");
        EQ_MSG((int)y->color, (int)x->color, "color");
    }
    EQ_MSG((int)g_fresh.nitems, (int)g_doc.nitems, "items");
    TEST_ASSERT_EQUAL(0, memcmp(g_doc.items, g_fresh.items, g_doc.nitems * sizeof(g_doc.items[0])));
    EQ_MSG(g_fresh.perf.page_h, g_doc.perf.page_h, "page height");
    if (g_doc.ndiag) printf("  first diagnostic: %s\n", g_doc.diag[0]);
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l137_padding_keywords(void) {
    same_style("<style>#w{padding:10px} #a{padding:30px}#a{padding:inherit}</style>"
               "<div id=w><div id=a>a</div></div>",
               "<style>#w{padding:10px} #a{padding:10px}</style><div id=w><div id=a>a</div></div>", "w a");
    EQ_MSG(10, el("a")->padding[0], "inherited padding");
    same_style("<style>#u{padding:0}#u{padding:revert}</style><ul id=u><li>i</li></ul>",
               "<ul id=u><li>i</li></ul>", "u");
    EQ_MSG(16, el("u")->padding[3], "ul revert");
    same_style("<style>#o{padding:0}#o{padding:revert}</style><ol id=o><li>i</li></ol>",
               "<ol id=o><li>i</li></ol>", "o");
    EQ_MSG(40, el("o")->padding[3], "ol revert");
    same_style("<style>#m{padding:0}#m{padding:revert}</style><menu id=m><li>i</li></menu>",
               "<menu id=m><li>i</li></menu>", "m");
    EQ_MSG(16, el("m")->padding[3], "menu revert");
    same_style("<style>#u{padding:0}#u{padding:initial}</style><ul id=u><li>i</li></ul>",
               "<style>#u{padding:0}</style><ul id=u><li>i</li></ul>", "u");
    EQ_MSG(0, el("u")->padding[3], "ul initial");
    same_style("<style>#c{padding-left:10px}#c{padding-left:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, diag_count(&g_doc, "padding refused"), "longhand not refused");
}

static void test_l137_padding_layers(void) {
    same_style("<style>@layer a{#w{padding-left:20px}} @layer b{#w{padding-left:40px;padding-left:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>@layer a{#w{padding-left:20px}}</style><div id=w>w</div>", "w");
    EQ_MSG(20, el("w")->padding[3], "earlier layer");
    same_style("<style>#i{padding-left:30px}#i{padding-left:revert-layer}</style><div id=i>i</div>",
               "<div id=i>i</div>", "i");
}

static void test_l137_padding_attribute(void) {
    same_style("<style>#z{padding-left:25px}</style>"
               "<div id=z style=\"padding-left:40px;padding-left:revert-layer\">z</div>",
               "<style>#z{padding-left:25px}</style><div id=z>z</div>", "z");
    EQ_MSG(25, el("z")->padding[3], "attribute");
    same_style("<ul id=u style=\"padding:0;padding:revert\"><li>i</li></ul>",
               "<ul id=u><li>i</li></ul>", "u");
}

static void test_l137_border_keywords(void) {
    same_style("<style>#c{border:4px solid red}#c{border:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, el("c")->border, "border initial");
    same_style("<style>#c{border-width:4px;border-style:solid}#c{border-width:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, diag_count(&g_doc, "border edge refused"), "width not refused");
    same_style("<style>#w{border:4px solid red} #a{border:2px solid blue}#a{border:inherit}</style>"
               "<div id=w><div id=a>a</div></div>",
               "<style>#w{border:4px solid red} #a{border:4px solid red}</style>"
               "<div id=w><div id=a>a</div></div>", "w a");
}

static void test_l137_background(void) {
    same_style("<style>#w{background-color:#ff0000} #a{background-color:#00ff00}#a{background-color:inherit}</style>"
               "<div id=w><div id=a>a</div></div>",
               "<style>#w{background-color:#ff0000} #a{background-color:#ff0000}</style>"
               "<div id=w><div id=a>a</div></div>", "w a");
    EQ_MSG(1, el("a")->has_bg, "inherited bg");
    EQ_MSG(0xff0000, (int)el("a")->bg, "red");
    same_style("<style>#c{background-color:#ff0000}#c{background-color:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, el("c")->has_bg, "initial clears");
    same_style("<style>#c{background-color:#00ff00}#c{background-color:revert}</style><mark id=c>c</mark>",
               "<mark id=c>c</mark>", "c");
    EQ_MSG(1, el("c")->has_bg, "mark has bg");
    EQ_MSG(0xffff00, (int)el("c")->bg, "mark yellow");
}

static void test_l137_font_weight(void) {
    same_style("<style>#w{font-weight:bold} #a{font-weight:normal}#a{font-weight:inherit}</style>"
               "<div id=w><div id=a>a</div></div>",
               "<style>#w{font-weight:bold} #a{font-weight:bold}</style><div id=w><div id=a>a</div></div>", "w a");
    EQ_MSG(1, el("a")->bold, "inherited bold");
    same_style("<style>#c{font-weight:normal}#c{font-weight:revert}</style><b id=c>c</b>",
               "<b id=c>c</b>", "c");
    EQ_MSG(1, el("c")->bold, "b revert");
    same_style("<style>#c{font-weight:normal}#c{font-weight:initial}</style><b id=c>c</b>",
               "<style>#c{font-weight:normal}</style><b id=c>c</b>", "c");
    EQ_MSG(0, el("c")->bold, "b initial");
    same_style("<style>#c{font-weight:bold}#c{font-weight:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
}

static void test_l137_text_align(void) {
    same_style("<style>#w{text-align:center} #a{text-align:left}#a{text-align:inherit}</style>"
               "<div id=w><div id=a>a</div></div>",
               "<style>#w{text-align:center} #a{text-align:center}</style><div id=w><div id=a>a</div></div>", "w a");
    EQ_MSG(WE_ALIGN_CENTER, el("a")->align, "inherited align");
    same_style("<style>#c{text-align:center}#c{text-align:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(WE_ALIGN_LEFT, el("c")->align, "initial left");
}

static void test_l137_display(void) {
    same_style("<style>#c{display:block}#c{display:initial}</style><span id=c>c</span>",
               "<span id=c>c</span>", "c");
    EQ_MSG(WE_DISP_INLINE, el("c")->display, "span initial");
    same_style("<style>#c{display:block}#c{display:unset}</style><span id=c>c</span>",
               "<span id=c>c</span>", "c");
    same_style("<style>#c{display:block}#c{display:revert}</style><span id=c>c</span>",
               "<span id=c>c</span>", "c");
    same_style("<style>#c{display:flex}#c{display:initial}</style><div id=c>c</div>",
               "<span id=c>c</span>", "c");  /* CSS initial is inline, even on a div */
    EQ_MSG(WE_DISP_INLINE, el("c")->display, "div initial is inline");
    same_style("<style>#c{display:flex}#c{display:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(WE_DISP_BLOCK, el("c")->display, "div revert is block");
    same_style("<style>#p{display:flex}#c{display:inherit}</style><div id=p><span id=c>c</span></div>",
               "<style>#p{display:flex}#c{display:flex}</style><div id=p><span id=c>c</span></div>", "p c");
    EQ_MSG(WE_DISP_FLEX, el("c")->display, "inherited flex");
    EQ_MSG(0, diag_count(&g_doc, "display refused"), "no refusal");
}

static void test_l137_float_vis_ws(void) {
    same_style("<style>#c{float:left;width:50px}#c{float:initial}</style><div id=c>c</div>",
               "<style>#c{width:50px}</style><div id=c>c</div>", "c");
    EQ_MSG(WE_FLOAT_NONE, el("c")->float_side, "float initial");
    same_style("<style>#c{visibility:hidden}#c{visibility:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, el("c")->visibility, "vis initial");
    same_style("<style>#w{visibility:hidden}#c{visibility:inherit}</style><div id=w><div id=c>c</div></div>",
               "<style>#w{visibility:hidden}#c{visibility:hidden}</style><div id=w><div id=c>c</div></div>", "w c");
    EQ_MSG(1, el("c")->visibility, "vis inherit");
    same_style("<style>#c{visibility:hidden}#c{visibility:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{white-space:pre}#c{white-space:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(WE_WS_NORMAL, el("c")->ws_mode, "ws initial");
    same_style("<style>#c{white-space:normal}#c{white-space:revert}</style><pre id=c>c</pre>",
               "<pre id=c>c</pre>", "c");
    EQ_MSG(WE_WS_PRE, el("c")->ws_mode, "pre revert");
    EQ_MSG(1, el("c")->nowrap, "pre nowrap");
}

static void test_l137_layers_and_attribute(void) {
    same_style("<style>@layer a{#e{font-weight:bold}} @layer b{#e{font-weight:normal;font-weight:revert-layer}}</style>"
               "<div id=e>e</div>",
               "<style>@layer a{#e{font-weight:bold}}</style><div id=e>e</div>", "e");
    EQ_MSG(1, el("e")->bold, "layer");
    same_style("<style>#y{font-weight:bold}</style>"
               "<div id=y style=\"font-weight:normal;font-weight:revert-layer\">y</div>",
               "<style>#y{font-weight:bold}</style><div id=y>y</div>", "y");
    EQ_MSG(1, el("y")->bold, "attribute");
    same_style("<style>@layer a{#d{display:flex}} @layer b{#d{display:grid;display:revert-layer}}</style>"
               "<div id=d>d</div>",
               "<style>@layer a{#d{display:flex}}</style><div id=d>d</div>", "d");
    EQ_MSG(WE_DISP_FLEX, el("d")->display, "display layer");
}

static void test_l137_restyle(void) {
    const char *html = "<style>#a{padding:10px}#a{padding:revert}</style><ul id=a><li>i</li></ul>";
    lays(html);
    EQ_MSG(16, el("a")->padding[3], "first");
    TEST_ASSERT_EQUAL(0, we_style(&g_doc));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
    EQ_MSG(16, el("a")->padding[3], "second");
    EQ_MSG(0, (int)g_doc.ndiag, "still no diagnostic");
}


static void test_l137_unset_inherits(void) {
    /* unset is inherit only when the inherited mask includes the group.
     * The parent must not already be at the CSS initial value, or unset
     * and initial look the same (M137-I01, M137-I02). */
    lays("<style>#w{font-weight:bold}#c{font-weight:normal}#c{font-weight:unset}</style>"
         "<div id=w><div id=c>c</div></div>");
    EQ_MSG(1, el("c")->bold, "unset inherits bold");
    lays("<style>#w{visibility:hidden}#c{visibility:visible}#c{visibility:unset}</style>"
         "<div id=w><div id=c>c</div></div>");
    EQ_MSG(1, el("c")->visibility, "unset inherits hidden");
    /* revert copies ua_snap, taken after inherited visibility is applied */
    lays("<style>#w{visibility:hidden}#c{visibility:visible}#c{visibility:revert}</style>"
         "<div id=w><div id=c>c</div></div>");
    EQ_MSG(1, el("c")->visibility, "revert uses ua_snap hidden");
}

static void test_l137_group_isolation(void) {
    /* a color keyword must copy only color, not the Lot 137 groups */
    lays("<style>#w{color:#00ff00;padding:10px;border:4px solid red;"
         "background-color:#ff0000;text-align:center;float:left;width:80px;"
         "visibility:hidden;white-space:pre}"
         "#c{color:#0000ff;padding:0;border:0;background-color:#0000ff;"
         "text-align:left;float:none;visibility:visible;white-space:normal}"
         "#c{color:inherit}</style>"
         "<div id=w><div id=c>c</div></div>");
    EQ_MSG(0x00ff00, (int)el("c")->color, "color inherited");
    EQ_MSG(0, el("c")->padding[0], "padding kept");
    EQ_MSG(0, el("c")->border, "border kept");
    EQ_MSG(1, el("c")->has_bg, "has_bg kept");
    EQ_MSG(0x0000ff, (int)el("c")->bg, "bg kept");
    EQ_MSG(WE_ALIGN_LEFT, el("c")->align, "align kept");
    EQ_MSG(WE_FLOAT_NONE, el("c")->float_side, "float kept");
    EQ_MSG(0, el("c")->visibility, "vis kept");
    EQ_MSG(WE_WS_NORMAL, el("c")->ws_mode, "ws kept");
}

static void test_l137_padding_percent(void) {
    /* inherit copies padding percentage bits and tenths (20% = 200) */
    lays("<style>#p{padding-left:20%}#c{padding-left:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(0x80, el("p")->spacing_pct & 0xf0, "parent padding bit");
    EQ_MSG(0x80, el("c")->spacing_pct & 0xf0, "inherit copies the bit");
    EQ_MSG(200, el("p")->spacing_value[7], "20 percent is 200 tenths");
    EQ_MSG(el("p")->spacing_value[7], el("c")->spacing_value[7], "inherit copies tenths");

    /* inherit of padding keeps the child's margin percentages */
    lays("<style>#p{padding-left:20%}#c{margin-left:10%;padding-left:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(0x88, el("c")->spacing_pct, "margin kept, padding inherited");
    EQ_MSG(100, el("c")->spacing_value[3], "margin tenths");
    EQ_MSG(200, el("c")->spacing_value[7], "padding tenths");
}

static void test_l137_align_logical(void) {
    /* text-align:initial clears start/end and keeps text-align-last */
    lays("<style>#c{text-align:center;text-align-last:end}#c{text-align:initial}</style>"
         "<div id=c>c</div>");
    EQ_MSG(WE_ALIGN_LEFT, el("c")->align, "text-align initial");
    EQ_MSG(0, el("c")->align_logical & 3, "start/end cleared");
    EQ_MSG(2, (el("c")->align_logical >> 2) & 3, "last end kept");

    /* inherit of start is resolved in the child's direction */
    lays("<style>#p{direction:rtl;text-align:start}#c{direction:ltr;text-align:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(1, el("c")->align_logical & 3, "start copied");
    EQ_MSG(WE_ALIGN_LEFT, el("c")->align, "start is left in ltr");
    EQ_MSG(WE_ALIGN_RIGHT, el("p")->align, "start is right in rtl");
}

static void test_l137_copy_bounds(void) {
    /* padding copy is 4 sides; a k<=4 write would smear padding[4] into border */
    lays("<style>#p{padding:10px;border:4px solid red}#c{padding:0;border:0;padding:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(10, el("c")->padding[0], "padding inherited");
    EQ_MSG(0, el("c")->border, "border not smeared");

    /* border copy is 4 edges; a k<=4 write smears edge_color[4] into gap.
     * The parent and the child must not share the same gap, or the smear
     * is invisible (A137-w5097a). */
    lays("<style>#p{display:flex;gap:20px;border:4px solid red}"
         "#c{display:flex;gap:10px;border:0;border:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(4, el("c")->border, "border inherited");
    EQ_MSG(10, el("c")->gap, "gap not smeared");
}

static void test_l137_controls(void) {
    /* already-mapped properties keep their Lot 135/129 path */
    same_style("<style>#c{color:#ff0000}#c{color:revert}</style><a id=c href=#>c</a>",
               "<a id=c href=#>c</a>", "c");
    EQ_MSG(0x0645ad, (int)el("c")->color, "a color revert");
    lays("<style>#a{width:80px;padding:10px}#a{padding:revert}</style><div id=a>a</div>");
    EQ_MSG(80, el("a")->w, "width kept");
    EQ_MSG(0, el("a")->padding[0], "padding reverted");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

int main(void) {
    unity_init();
    RUN_TEST(test_l137_padding_keywords);
    RUN_TEST(test_l137_padding_layers);
    RUN_TEST(test_l137_padding_attribute);
    RUN_TEST(test_l137_border_keywords);
    RUN_TEST(test_l137_background);
    RUN_TEST(test_l137_font_weight);
    RUN_TEST(test_l137_text_align);
    RUN_TEST(test_l137_display);
    RUN_TEST(test_l137_float_vis_ws);
    RUN_TEST(test_l137_layers_and_attribute);
    RUN_TEST(test_l137_restyle);
    RUN_TEST(test_l137_unset_inherits);
    RUN_TEST(test_l137_group_isolation);
    RUN_TEST(test_l137_padding_percent);
    RUN_TEST(test_l137_align_logical);
    RUN_TEST(test_l137_copy_bounds);
    RUN_TEST(test_l137_controls);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
