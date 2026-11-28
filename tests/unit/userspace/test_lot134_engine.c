/* Lot 134 (US-031): revert-layer on the layout properties.
 *
 * CSS Cascade 5 7.3.5: a declaration whose value is revert-layer rolls the
 * cascade back as if no rule of its cascade layer applied (an important one
 * also drops everything between the layer's normal and important levels);
 * with no earlier layer it rolls back to the previous origin, here the user
 * agent state and the presentational hints (their own origin for
 * revert-layer, Cascade 5 6.5). In the style attribute it only reverts the
 * attribute's own declarations. The engine refused the keyword ("flex
 * refused", "gap refused", "alignment refused", "width constraint
 * refused") or silently dropped it (width, height, box-sizing), so the
 * earlier value of the same layer stayed.
 *
 * The same 26 properties as Lot 129's other CSS-wide keywords (flex and its
 * longhands, order, the box alignment properties, gap, the sizes and
 * min/max sizes, box-sizing). The oracle of most tests is the same page
 * without the declarations that revert-layer cancels. Values follow
 * docs/lot134_plan.md. */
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

#define XY(id, X, Y, W, H) do { EQ_MSG(X, el(id)->x, id " x"); EQ_MSG(Y, el(id)->y, id " y"); \
    EQ_MSG(W, el(id)->w, id " w"); EQ_MSG(H, el(id)->h, id " h"); } while (0)

static int diag_count(const we_doc_t *d, const char *t) {
    uint32_t i;
    int c = 0;
    for (i = 0; i < d->ndiag; i++) if (strstr(d->diag[i], t)) c++;
    return c;
}

/* page a against page b (the oracle): every id in the list has the same
 * box, the display list and the page height are the same, and page a has
 * no diagnostic */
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
    }
    if (g_doc.nitems != g_fresh.nitems || memcmp(g_doc.items, g_fresh.items, g_doc.nitems * sizeof(g_doc.items[0])))
        printf("  painted items differ: %d against %d\n", (int)g_doc.nitems, (int)g_fresh.nitems);
    TEST_ASSERT_EQUAL(g_fresh.nitems, g_doc.nitems);
    TEST_ASSERT_EQUAL(0, memcmp(g_doc.items, g_fresh.items, g_doc.nitems * sizeof(g_doc.items[0])));
    EQ_MSG(g_fresh.perf.page_h, g_doc.perf.page_h, "page height");
    if (g_doc.ndiag) printf("  first diagnostic: %s\n", g_doc.diag[0]);
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

/* ---------- unlayered and same layer ---------- */

static void test_l134_unlayered(void) {
    same_boxes("<style>#a{width:80px}#a{width:revert-layer}</style><div id=a>a</div><p id=n>n</p>",
               "<div id=a>a</div><p id=n>n</p>", "a n");
    EQ_MSG(640, el("a")->w, "a auto");
    /* the sizes, min/max sizes and box-sizing */
    same_boxes("<style>#b{width:200px;padding:4px;height:40px;min-height:30px;max-height:5px;max-width:100px;min-width:700px;box-sizing:border-box}"
               "#b{height:revert-layer;min-height:revert-layer;max-height:revert-layer;max-width:revert-layer;min-width:revert-layer;box-sizing:revert-layer}</style>"
               "<div id=b>b</div><p id=n>n</p>",
               "<style>#b{width:200px;padding:4px}</style><div id=b>b</div><p id=n>n</p>", "b n");
    XY("b", 0, 0, 208, 18);
    /* the keyword is ASCII case-insensitive (the page before leaves a
     * 300px start of the unlayered rules in the saves) */
    lays("<style>@layer l{#p{width:300px}} #p{width:revert-layer}</style><div id=p>p</div>");
    XY("p", 0, 0, 300, 10);
    same_boxes("<style>#a{width:80px}#a{width:REVERT-Layer}</style><div id=a>a</div>", "<div id=a>a</div>", "a");
}

static void test_l134_same_layer(void) {
    same_boxes("<style>@layer l{#d{width:80px;width:revert-layer}}</style><div id=d>d</div>", "<div id=d>d</div>", "d");
    /* two blocks of one layer are one layer */
    same_boxes("<style>@layer l{#d{width:80px}} @layer m{#x{width:9px}} @layer l{#d{width:revert-layer}}</style><div id=d>d</div>",
               "<div id=d>d</div>", "d");
    EQ_MSG(640, el("d")->w, "d auto");
}

/* ---------- earlier layers ---------- */

static void test_l134_earlier_layer(void) {
    same_boxes("<style>@layer a{#e{width:80px}} @layer b{#e{width:90px;width:revert-layer}}</style><div id=e>e</div>",
               "<style>#e{width:80px}</style><div id=e>e</div>", "e");
    XY("e", 0, 0, 80, 10);
    /* the layer order statement decides, not the source order */
    same_boxes("<style>@layer a, b; @layer b{#e{width:90px;width:revert-layer}} @layer a{#e{width:80px}}</style><div id=e>e</div>",
               "<style>#e{width:80px}</style><div id=e>e</div>", "e");
    /* unlayered: back to the last layer */
    same_boxes("<style>@layer a{#e{width:70px}} @layer b{#e{width:80px}} #e{width:90px} #e{width:revert-layer}</style><div id=e>e</div>",
               "<style>#e{width:80px}</style><div id=e>e</div>", "e");
    /* a layer with no rule for the element in between */
    same_boxes("<style>@layer a, s, b; @layer s{#z{width:10px}} @layer a{#e{width:80px}} @layer b{#e{width:revert-layer}}</style><div id=e>e</div><div id=z>z</div>",
               "<style>#e{width:80px} #z{width:10px}</style><div id=e>e</div><div id=z>z</div>", "e z");
    /* a nested layer comes before its parent's own rules */
    same_boxes("<style>@layer o{@layer i{#e{width:80px}} #e{width:90px;width:revert-layer}}</style><div id=e>e</div>",
               "<style>#e{width:80px}</style><div id=e>e</div>", "e");
    /* max-width: the earlier layer's value, not none */
    same_boxes("<style>@layer a, b; @layer b{#z{max-width:60px}} @layer a{#z{max-width:120px}} @layer b{#z{max-width:revert-layer}}</style><div id=z>z</div>",
               "<style>#z{max-width:120px}</style><div id=z>z</div>", "z");
    XY("z", 0, 0, 120, 10);
    /* box-sizing: the earlier layer's border-box */
    same_boxes("<style>@layer a{#b{box-sizing:border-box}} #b{width:100px;padding:5px} #b{box-sizing:content-box;box-sizing:revert-layer}</style><div id=b>b</div>",
               "<style>#b{width:100px;padding:5px;box-sizing:border-box}</style><div id=b>b</div>", "b");
    XY("b", 0, 0, 100, 20);
}

/* ---------- flex, order, gap and alignment ---------- */

static void test_l134_flex(void) {
    same_boxes("<style>#f{display:flex;width:300px} @layer a{#f>b{flex:1}} #f1{flex:3;flex:revert-layer} #f2{flex-grow:5;flex-grow:revert-layer}</style>"
               "<div id=f><b id=f1>1</b><b id=f2>2</b><b id=f3>3</b></div>",
               "<style>#f{display:flex;width:300px} #f>b{flex:1}</style><div id=f><b id=f1>1</b><b id=f2>2</b><b id=f3>3</b></div>", "f f1 f2 f3");
    XY("f1", 0, 0, 100, 10);
    /* no earlier layer: flex-grow 0, the item keeps its content width */
    same_boxes("<style>#f{display:flex} #f1{flex-grow:1} #f1{flex-grow:revert-layer}</style><div id=f><b id=f1>1</b></div>",
               "<div style='display:flex' id=f><b id=f1>1</b></div>", "f f1");
    XY("f1", 0, 0, 8, 10);
    /* flex-shrink, flex-basis, order, flex-direction, flex-wrap, flex-flow */
    same_boxes("<style>@layer a{#f{display:flex;flex-direction:column;width:300px} #f2{order:-1} #f1{flex-basis:50px;flex-shrink:0}}"
               "#f{flex-direction:row;flex-wrap:wrap;flex-flow:row-reverse wrap;flex-direction:revert-layer;flex-wrap:revert-layer;flex-flow:revert-layer}"
               "#f2{order:4;order:revert-layer} #f1{flex-basis:90px;flex-shrink:3;flex-basis:revert-layer;flex-shrink:revert-layer}</style>"
               "<div id=f><b id=f1>1</b><b id=f2>2</b></div>",
               "<style>#f{display:flex;flex-direction:column;width:300px} #f2{order:-1} #f1{flex-basis:50px;flex-shrink:0}</style>"
               "<div id=f><b id=f1>1</b><b id=f2>2</b></div>", "f f1 f2");
    XY("f2", 0, 0, 300, 10);
}

static void test_l134_gap_alignment(void) {
    same_boxes("<style>@layer a{#u{display:flex;gap:10px}} @layer b{#u{gap:30px;gap:revert-layer}}</style><div id=u><b id=u1>1</b><b id=u2>2</b></div>",
               "<style>#u{display:flex;gap:10px}</style><div id=u><b id=u1>1</b><b id=u2>2</b></div>", "u u1 u2");
    XY("u2", 18, 0, 8, 10);
    same_boxes("<style>@layer a{#g{display:grid;grid-template-columns:20px 20px;row-gap:4px;column-gap:6px}}"
               "#g{row-gap:20px;column-gap:30px;row-gap:revert-layer;column-gap:revert-layer}</style>"
               "<div id=g><b id=g1>1</b><b id=g2>2</b><b id=g3>3</b></div>",
               "<style>#g{display:grid;grid-template-columns:20px 20px;row-gap:4px;column-gap:6px}</style>"
               "<div id=g><b id=g1>1</b><b id=g2>2</b><b id=g3>3</b></div>", "g g1 g2 g3");
    XY("g3", 0, 14, 20, 10);
    same_boxes("<style>@layer a{#y{display:flex;justify-content:center;align-items:flex-end;height:40px}} #y{justify-content:end;align-items:start;"
               "justify-content:revert-layer;align-items:revert-layer} #y2{align-self:center;align-self:revert-layer}</style>"
               "<div id=y><b id=y1>y</b><b id=y2>z</b></div>",
               "<style>#y{display:flex;justify-content:center;align-items:flex-end;height:40px}</style><div id=y><b id=y1>y</b><b id=y2>z</b></div>",
               "y y1 y2");
    XY("y1", 312, 30, 8, 10);
    /* the place-* shorthands and the grid item alignment */
    same_boxes("<style>@layer a{#p{display:grid;grid-template-columns:100px;justify-items:end;width:100px;height:50px;align-content:end}}"
               "#p{place-items:start;place-content:center;place-items:revert-layer;place-content:revert-layer} #p1{place-self:end;place-self:revert-layer}"
               "#p2{justify-self:start;justify-self:revert-layer}</style><div id=p><b id=p1>1</b><b id=p2>2</b></div>",
               "<style>#p{display:grid;grid-template-columns:100px;justify-items:end;width:100px;height:50px;align-content:end}</style>"
               "<div id=p><b id=p1>1</b><b id=p2>2</b></div>", "p p1 p2");
    XY("p2", 92, 40, 8, 10);
}

/* ---------- important declarations ---------- */

static void test_l134_important(void) {
    /* unlayered: the normal unlayered rules go too, no layer: auto */
    same_boxes("<style>#k{width:300px} #k{width:80px !important} #k{width:revert-layer !important}</style><div id=k>k</div>",
               "<div id=k>k</div>", "k");
    EQ_MSG(640, el("k")->w, "k auto");
    /* layer b: its normal rule, the unlayered rule in between and its
     * important rule go, layer a stays */
    same_boxes("<style>@layer a{#w{width:100px}} @layer b{#w{width:150px}} #w{width:300px} @layer b{#w{width:200px !important;width:revert-layer !important}}</style><div id=w>w</div>",
               "<style>#w{width:100px}</style><div id=w>w</div>", "w");
    XY("w", 0, 0, 100, 10);
    /* the first layer: everything after its normal level goes */
    same_boxes("<style>@layer a{#w{width:100px;width:revert-layer !important}} @layer b{#w{width:150px}} #w{width:300px}</style><div id=w>w</div>",
               "<div id=w>w</div>", "w");
    /* a layer whose rule has only important declarations: its start is
     * before the later layers' normal rules */
    same_boxes("<style>@layer a, b; @layer b{#w{width:150px}} @layer a{#w{width:revert-layer !important}}</style><div id=w>w</div>",
               "<div id=w>w</div>", "w");
    /* ... and after the earlier layers' ones */
    same_boxes("<style>@layer a, b; @layer a{#w{width:150px}} @layer b{#w{width:revert-layer !important}}</style><div id=w>w</div>",
               "<style>#w{width:150px}</style><div id=w>w</div>", "w");
    XY("w", 0, 0, 150, 10);
    /* nine layers: the important rules of l9 run before those of l8, which
     * still go back to the start of l8 */
    same_boxes("<style>@layer l1, l2, l3, l4, l5, l6, l7, l8, l9; @layer l8{#w{width:100px}} @layer l9{#w{width:200px}}"
               "@layer l9{#w{width:300px !important}} @layer l8{#w{width:revert-layer !important}}</style><div id=w>w</div>",
               "<div id=w>w</div>", "w");
    /* an unlayered important revert-layer loses to a layered important rule */
    same_boxes("<style>@layer l{#n{width:70px !important}} #n{width:revert-layer !important}</style><div id=n>n</div>",
               "<style>#n{width:70px}</style><div id=n>n</div>", "n");
}

/* ---------- style attribute and presentational hints ---------- */

static void test_l134_style_attribute(void) {
    same_boxes("<style>#r{width:80px}</style><div id=r style='width:50px;width:revert-layer'>r</div>",
               "<style>#r{width:80px}</style><div id=r>r</div>", "r");
    XY("r", 0, 0, 80, 10);
    /* it does not revert the author layers */
    same_boxes("<style>@layer l{#m{width:80px}}</style><div id=m style='width:revert-layer'>m</div>",
               "<style>#m{width:80px}</style><div id=m>m</div>", "m");
    /* important: only the attribute goes, the author important rule stays */
    same_boxes("<style>#q{width:80px !important} #q{width:60px}</style><div id=q style='width:30px !important;width:revert-layer !important'>q</div>",
               "<style>#q{width:80px}</style><div id=q>q</div>", "q");
    XY("q", 0, 0, 80, 10);
    /* ... and the attribute's normal declarations go too: the author normal
     * rule for width, the author important rule for height */
    same_boxes("<style>#q{width:60px;height:40px} #q{height:20px !important}</style><div id=q style='width:30px;height:5px;width:40px !important;"
               "width:revert-layer !important;height:revert-layer !important'>q</div><p id=n>n</p>",
               "<style>#q{width:60px;height:20px}</style><div id=q>q</div><p id=n>n</p>", "q n");
    XY("q", 0, 0, 60, 20);
    /* only in the attribute (the last bytes of the declaration pool) */
    same_boxes("<div id=a style='width:80px;width:revert-layer'></div>", "<div id=a></div>", "a");
    XY("a", 0, 0, 640, 0);
}

static void test_l134_hints(void) {
    /* the width attribute is a presentational hint: revert-layer keeps it */
    same_boxes("<style>@layer l{#t{width:100px;width:revert-layer}}</style><table id=t width=200><tr><td id=c>t</td></tr></table>",
               "<table id=t width=200><tr><td id=c>t</td></tr></table>", "t c");
    XY("t", 0, 0, 200, 10);
    same_boxes("<style>#t{width:300px} #t{width:revert-layer}</style><table id=t width=200><tr><td id=c>t</td></tr></table>",
               "<table id=t width=200><tr><td id=c>t</td></tr></table>", "t c");
    /* and an earlier layer still wins over the hint */
    same_boxes("<style>#t{width:300px} @layer l{#t{width:100px}} #t{width:revert-layer}</style><table id=t width=200><tr><td id=c>t</td></tr></table>",
               "<style>#t{width:100px}</style><table id=t width=200><tr><td id=c>t</td></tr></table>", "t c");
}

/* ---------- inheritance, generated boxes, @supports, restyle ---------- */

static void test_l134_not_inherit(void) {
    /* revert-layer is not inherit: the child is auto, not the parent's 50px */
    same_boxes("<style>#p{height:50px} #c{height:20px} #c{height:revert-layer}</style><div id=p><div id=c>c</div></div>",
               "<style>#p{height:50px}</style><div id=p><div id=c>c</div></div>", "p c");
    XY("c", 0, 0, 640, 10);
    /* each element starts from its own state */
    same_boxes("<style>@layer a{#s1{width:100px}} #s1{width:200px} #s2{width:revert-layer} #s1{width:revert-layer}</style><div id=s1>1</div><div id=s2>2</div>",
               "<style>#s1{width:100px}</style><div id=s1>1</div><div id=s2>2</div>", "s1 s2");
}

static void test_l134_generated(void) {
    same_boxes("<style>@layer a{#p::before{content:'x';display:inline-block;width:30px}} #p::before{width:60px;width:revert-layer}</style><div id=p>p</div>",
               "<style>#p::before{content:'x';display:inline-block;width:30px}</style><div id=p>p</div>", "p");
    TEST_ASSERT_TRUE(g_doc.nitems >= 2);
}

static void test_l134_supports(void) {
    lays("<style>@supports (flex-grow: revert-layer){#x{width:50px}} @supports (width: revert-layer){#y{width:60px}}"
         "@supports not (gap: revert-layer){#z{width:70px}}</style><div id=x>x</div><div id=y>y</div><div id=z>z</div>");
    XY("x", 0, 0, 50, 10);
    XY("y", 0, 10, 60, 10);
    XY("z", 0, 20, 640, 10);
    EQ_MSG(0, (int)g_doc.ndiag, "supports: no diagnostic");
}

static void test_l134_restyle(void) {
    const char *html = "<style>@layer a{#e{width:80px}} @layer b{#e{width:90px;width:revert-layer}} #k{width:30px !important} #k{width:revert-layer !important}</style>"
                       "<div id=e>e</div><div id=k style='width:revert-layer'>k</div>";
    int k;
    lays(html);
    for (k = 0; k < 3; k++) {
        TEST_ASSERT_EQUAL(0, we_style(&g_doc));
        TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
        XY("e", 0, 0, 80, 10);
        XY("k", 0, 10, 640, 10);
    }
    /* a page without the keyword after one with it: nothing left over */
    lays("<style>#e{width:90px}</style><div id=e>e</div>");
    XY("e", 0, 0, 90, 10);
    EQ_MSG(0, diag_count(&g_doc, "refused"), "nothing refused");
}

int main(void) {
    unity_init();
    RUN_TEST(test_l134_unlayered);
    RUN_TEST(test_l134_same_layer);
    RUN_TEST(test_l134_earlier_layer);
    RUN_TEST(test_l134_flex);
    RUN_TEST(test_l134_gap_alignment);
    RUN_TEST(test_l134_important);
    RUN_TEST(test_l134_style_attribute);
    RUN_TEST(test_l134_hints);
    RUN_TEST(test_l134_not_inherit);
    RUN_TEST(test_l134_generated);
    RUN_TEST(test_l134_supports);
    RUN_TEST(test_l134_restyle);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
