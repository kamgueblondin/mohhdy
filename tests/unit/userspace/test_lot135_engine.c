/* Lot 135 (US-031): CSS-wide keywords on color and margin.
 *
 * inherit, initial, unset, revert and revert-layer were ignored on color
 * and on the margin longhands (the earlier author value stayed). The
 * margin shorthand treated an unknown token as 0 px, so margin:revert
 * became initial, not the user-agent margin of p / body / dl.
 * Lot 135: the Lot 129 map gains color and margin. color is inherited, so
 * unset is inherit. revert takes the user-agent origin (after ua_defaults,
 * forms_ua and hints_ua, before presentational hints). revert-layer uses
 * the Lot 134 snapshots, which now include these fields.
 * The oracle of most tests is the same page without the declarations the
 * keyword cancels. */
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

static void same_boxes(const char *a, const char *b, const char *ids) {
    char list[256], *id;
    lay(&g_doc, &g_forms, a);
    lay(&g_fresh, &g_forms2, b);
    strncpy(list, ids, sizeof(list) - 1); list[sizeof(list) - 1] = 0;
    for (id = strtok(list, " "); id; id = strtok(0, " ")) {
        const we_node_t *x = elo(&g_doc, id), *y = elo(&g_fresh, id);
        if (x->x != y->x || x->y != y->y || x->w != y->w || x->h != y->h)
            printf("  %s: %d %d %d %d against %d %d %d %d\n", id, x->x, x->y, x->w, x->h, y->x, y->y, y->w, y->h);
        TEST_ASSERT_TRUE(x->x == y->x && x->y == y->y && x->w == y->w && x->h == y->h);
        TEST_ASSERT_TRUE(x->w >= 0);
        if (x->color != y->color)
            printf("  %s: color %06x against %06x\n", id, x->color, y->color);
        TEST_ASSERT_EQUAL(y->color, x->color);
        TEST_ASSERT_TRUE(x->margin[0] == y->margin[0] && x->margin[1] == y->margin[1] &&
                         x->margin[2] == y->margin[2] && x->margin[3] == y->margin[3]);
        TEST_ASSERT_EQUAL(y->margin_auto, x->margin_auto);
    }
    if (g_doc.nitems != g_fresh.nitems || memcmp(g_doc.items, g_fresh.items, g_doc.nitems * sizeof(g_doc.items[0])))
        printf("  painted items differ: %d against %d\n", (int)g_doc.nitems, (int)g_fresh.nitems);
    TEST_ASSERT_EQUAL(g_fresh.nitems, g_doc.nitems);
    TEST_ASSERT_EQUAL(0, memcmp(g_doc.items, g_fresh.items, g_doc.nitems * sizeof(g_doc.items[0])));
    EQ_MSG(g_fresh.perf.page_h, g_doc.perf.page_h, "page height");
    if (g_doc.ndiag) printf("  first diagnostic: %s\n", g_doc.diag[0]);
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l135_color_keywords(void) {
    same_boxes("<style>#w{color:#0000ff} #a{color:#ff0000}#a{color:inherit}</style>"
               "<div id=w><div id=a>a</div></div>",
               "<style>#w{color:#0000ff} #a{color:#0000ff}</style><div id=w><div id=a>a</div></div>", "w a");
    EQ_MSG(0x0000ff, el("a")->color, "inherit");
    same_boxes("<style>#w{color:#0000ff} #a{color:#ff0000}#a{color:unset}</style>"
               "<div id=w><div id=a>a</div></div>",
               "<style>#w{color:#0000ff}</style><div id=w><div id=a>a</div></div>", "w a");
    same_boxes("<style>#w{color:#0000ff} #a{color:#ff0000}#a{color:initial}</style>"
               "<div id=w><div id=a>a</div></div>",
               "<style>#w{color:#0000ff} #a{color:#000000}</style><div id=w><div id=a>a</div></div>", "w a");
    EQ_MSG(0x000000, el("a")->color, "initial");
    /* ASCII case */
    same_boxes("<style>#a{color:#ff0000}#a{color:INHERit}</style>"
               "<div id=w style=\"color:#0000ff\"><div id=a>a</div></div>",
               "<style>#a{color:#0000ff}</style><div id=w style=\"color:#0000ff\"><div id=a>a</div></div>", "w a");
}

static void test_l135_color_revert(void) {
    same_boxes("<style>#a{color:#ff0000}#a{color:revert}</style><div id=a>a</div>",
               "<div id=a>a</div>", "a");
    EQ_MSG(0x000000, el("a")->color, "div revert is black");
    same_boxes("<style>#a{color:#ff0000}#a{color:revert}</style><a id=a>a</a>",
               "<a id=a>a</a>", "a");
    EQ_MSG(0x0645ad, el("a")->color, "a revert is the UA link colour");
    same_boxes("<style>#a{color:#ff0000}#a{color:initial}</style><a id=a>a</a>",
               "<style>#a{color:#000000}</style><a id=a>a</a>", "a");
    EQ_MSG(0x000000, el("a")->color, "a initial is black");
}

static void test_l135_color_layers(void) {
    same_boxes("<style>@layer a{#e{color:#ff0000}} @layer b{#e{color:#00ff00;color:revert-layer}}</style>"
               "<div id=e>e</div>",
               "<style>@layer a{#e{color:#ff0000}}</style><div id=e>e</div>", "e");
    EQ_MSG(0xff0000, el("e")->color, "earlier layer");
    same_boxes("<style>#a{color:#ff0000}#a{color:revert-layer}</style><div id=a>a</div>",
               "<div id=a>a</div>", "a");
    /* important: unlayered  red between the two levels of layer b */
    same_boxes("<style>@layer a{#w{color:#00aa00}} @layer b{#w{color:#0000ff !important}}"
               "#w{color:#ff0000} @layer b{#w{color:revert-layer !important}}</style><div id=w>w</div>",
               "<style>@layer a{#w{color:#00aa00}}</style><div id=w>w</div>", "w");
    EQ_MSG(0x00aa00, el("w")->color, "important revert-layer");
}

static void test_l135_color_attribute(void) {
    same_boxes("<style>#y{color:#00aa00}</style><div id=y style=\"color:#ff0000;color:revert-layer\">y</div>",
               "<style>#y{color:#00aa00}</style><div id=y>y</div>", "y");
    EQ_MSG(0x00aa00, el("y")->color, "attribute revert-layer");
    same_boxes("<style>#k{color:#ff0000 !important}</style>"
               "<div id=k style=\"color:#00ff00 !important;color:revert !important\">k</div>",
               "<div id=k>k</div>", "k");
    EQ_MSG(0x000000, el("k")->color, "important attribute revert keeps no author colour");
    same_boxes("<a id=u style=\"color:#ff0000;color:revert\">u</a>", "<a id=u>u</a>", "u");
    EQ_MSG(0x0645ad, el("u")->color, "attribute revert on a");
}

static void test_l135_margin_keywords(void) {
    same_boxes("<style>#h{margin-left:30px}#h{margin-left:revert}</style><div id=h>h</div>",
               "<div id=h>h</div>", "h");
    EQ_MSG(0, el("h")->margin[3], "div margin-left revert");
    same_boxes("<style>#n{margin-left:30px}#n{margin-left:unset}</style><div id=n>n</div>",
               "<div id=n>n</div>", "n");
    same_boxes("<style>#n{margin-left:30px}#n{margin-left:initial}</style><div id=n>n</div>",
               "<div id=n>n</div>", "n");
    /* shorthand revert on p is the UA 8 0 8 0, not 0 (box4's old accident) */
    same_boxes("<style>#t{margin:0}#t{margin:revert}</style><p id=t>t</p>",
               "<p id=t>t</p>", "t");
    EQ_MSG(8, el("t")->margin[0], "p top");
    EQ_MSG(0, el("t")->margin[1], "p right");
    EQ_MSG(8, el("t")->margin[2], "p bottom");
    EQ_MSG(0, el("t")->margin[3], "p left");
    same_boxes("<style>#u{margin:0}#u{margin:initial}</style><p id=u>u</p>",
               "<style>#u{margin:0}</style><p id=u>u</p>", "u");
    EQ_MSG(0, el("u")->margin[0], "p initial");
    /* inherit from a parent with a margin */
    same_boxes("<style>#w{margin:12px} #a{margin:30px}#a{margin:inherit}</style>"
               "<div id=w><div id=a>a</div></div>",
               "<style>#w{margin:12px} #a{margin:12px}</style><div id=w><div id=a>a</div></div>", "w a");
}

static void test_l135_margin_layers(void) {
    same_boxes("<style>@layer a{#w{margin-left:20px}} @layer b{#w{margin-left:40px;margin-left:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>@layer a{#w{margin-left:20px}}</style><div id=w>w</div>", "w");
    EQ_MSG(20, el("w")->margin[3], "earlier layer");
    same_boxes("<style>#i{margin-left:30px}#i{margin-left:revert-layer}</style><div id=i>i</div>",
               "<div id=i>i</div>", "i");
    same_boxes("<style>#p{margin:30px !important}#p{margin:revert !important}</style><p id=p>p</p>",
               "<p id=p>p</p>", "p");
    EQ_MSG(8, el("p")->margin[0], "important p revert");
}

static void test_l135_margin_attribute(void) {
    same_boxes("<style>#z{margin-left:25px}</style>"
               "<div id=z style=\"margin-left:40px;margin-left:revert-layer\">z</div>",
               "<style>#z{margin-left:25px}</style><div id=z>z</div>", "z");
    EQ_MSG(25, el("z")->margin[3], "attribute");
    same_boxes("<p id=p style=\"margin:0;margin:revert\">p</p>", "<p id=p>p</p>", "p");
}

static void test_l135_hints(void) {
    /* revert drops a presentational hint (author origin for revert) */
    same_boxes("<style>#f{color:revert}</style><font id=f color=red>f</font>",
               "<font id=f>f</font>", "f");
    EQ_MSG(0x000000, el("f")->color, "font color revert");
    /* revert-layer keeps the hint (its own origin, Cascade 5 6.5) */
    same_boxes("<style>#m{color:revert-layer}</style><font id=m color=red>m</font>",
               "<font id=m color=red>m</font>", "m");
    EQ_MSG(0xff0000, el("m")->color, "font color revert-layer");
    same_boxes("<img id=im hspace=20 style=\"margin:revert\">", "<img id=im>", "im");
    EQ_MSG(0, el("im")->margin[3], "hspace dropped");
    /* hints_ua is the user-agent sheet: dl keeps 8 0 8 0 */
    same_boxes("<dl id=l style=\"margin:0;margin:revert\">l</dl>", "<dl id=l>l</dl>", "l");
    EQ_MSG(8, el("l")->margin[0], "dl UA");
}

static void test_l135_logical_and_auto(void) {
    same_boxes("<style>#a{margin-inline-start:30px}#a{margin-inline-start:revert}</style><div id=a>a</div>",
               "<div id=a>a</div>", "a");
    same_boxes("<style>#a{margin-block:20px}#a{margin-block:revert}</style><div id=a>a</div>",
               "<div id=a>a</div>", "a");
    same_boxes("<style>#a{margin-left:auto;width:100px}#a{margin-left:revert}</style><div id=a>a</div>",
               "<style>#a{width:100px}</style><div id=a>a</div>", "a");
    EQ_MSG(0, el("a")->margin_auto, "auto cleared");
}

static void test_l135_not_width(void) {
    /* width stays on the Lot 129 path; a color revert does not touch it */
    same_boxes("<style>#a{width:80px;color:#ff0000}#a{color:revert}</style><div id=a>a</div>",
               "<style>#a{width:80px}</style><div id=a>a</div>", "a");
    EQ_MSG(80, el("a")->w, "width kept");
}

static void test_l135_restyle(void) {
    const char *html = "<style>#a{color:#ff0000}#a{color:revert}</style><div id=a>a</div>";
    lays(html);
    EQ_MSG(0x000000, el("a")->color, "first");
    TEST_ASSERT_EQUAL(0, we_style(&g_doc));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
    EQ_MSG(0x000000, el("a")->color, "second");
    EQ_MSG(0, (int)g_doc.ndiag, "still no diagnostic");
}

static void test_l135_nine_layers(void) {
    /* a deep important revert-layer (the same shape as lot 134) */
    same_boxes("<style>@layer a,b,c,d,e,f,g,h,i;"
               "@layer a{#x{color:#111111}} @layer i{#x{color:#ffffff !important}}"
               "#x{color:#ff0000} @layer i{#x{color:revert-layer !important}}</style>"
               "<div id=x>x</div>",
               "<style>@layer a{#x{color:#111111}}</style><div id=x>x</div>", "x");
    EQ_MSG(0x111111, el("x")->color, "nine layers");
}


static void test_l135_percent_and_auto(void) {
    /* inherit copies the margin percentage bits and the tenths (10% = 100) */
    lays("<style>#p{margin-left:10%}#c{margin-left:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(0x08, el("p")->spacing_pct & 0x0f, "parent margin bit");
    EQ_MSG(0x08, el("c")->spacing_pct & 0x0f, "inherit copies the bit");
    EQ_MSG(100, el("p")->spacing_value[3], "10 percent is 100 tenths");
    EQ_MSG(el("p")->spacing_value[3], el("c")->spacing_value[3], "inherit copies tenths");

    /* initial of margin clears a percentage and auto, and keeps padding % */
    lays("<style>#a{padding-left:20%;margin-left:10%}#a{margin-left:initial}</style>"
         "<div id=a>a</div>");
    EQ_MSG(0, el("a")->spacing_pct & 0x0f, "initial clears margin bits");
    EQ_MSG(0x80, el("a")->spacing_pct & 0xf0, "initial keeps padding bits");
    EQ_MSG(200, el("a")->spacing_value[7], "padding tenths kept");
    EQ_MSG(0, el("a")->margin[3], "initial margin is 0");

    /* inherit of margin keeps the child's padding percentages */
    lays("<style>#p{margin-left:10%}#c{padding-left:20%;margin-left:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(0x88, el("c")->spacing_pct, "padding kept, margin inherited");
    EQ_MSG(100, el("c")->spacing_value[3], "margin tenths");
    EQ_MSG(200, el("c")->spacing_value[7], "padding tenths");

    /* initial also clears margin-left:auto (revert already had a case) */
    lays("<style>#a{margin-left:auto;width:100px}#a{margin-left:initial}</style><div id=a>a</div>");
    EQ_MSG(0, el("a")->margin_auto, "initial clears auto");
    EQ_MSG(0, el("a")->margin[3], "initial left is 0");
}

int main(void) {
    unity_init();
    RUN_TEST(test_l135_color_keywords);
    RUN_TEST(test_l135_color_revert);
    RUN_TEST(test_l135_color_layers);
    RUN_TEST(test_l135_color_attribute);
    RUN_TEST(test_l135_margin_keywords);
    RUN_TEST(test_l135_margin_layers);
    RUN_TEST(test_l135_margin_attribute);
    RUN_TEST(test_l135_hints);
    RUN_TEST(test_l135_logical_and_auto);
    RUN_TEST(test_l135_not_width);
    RUN_TEST(test_l135_restyle);
    RUN_TEST(test_l135_nine_layers);
    RUN_TEST(test_l135_percent_and_auto);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
