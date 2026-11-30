/* Lot 140 (US-031): CSS-wide keywords on position and z-index.
 * These are not inherited, so unset is initial. revert equals
 * initial (the UA sheet does not set them). The increment uses
 * bits 6 and 7 of the existing second wide mask. The oracle of
 * most tests is the same page without the declarations the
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

static void same_pos(const we_node_t *x, const we_node_t *y) {
    EQ_MSG((int)y->relative, (int)x->relative, "relative");
    EQ_MSG((int)y->absolute, (int)x->absolute, "absolute");
    EQ_MSG((int)y->fixed, (int)x->fixed, "fixed");
    EQ_MSG((int)y->sticky, (int)x->sticky, "sticky");
    EQ_MSG((int)y->z_index, (int)x->z_index, "z_index");
    EQ_MSG((int)y->z_set, (int)x->z_set, "z_set");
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
        same_pos(x, y);
        EQ_MSG((int)y->color, (int)x->color, "color");
        EQ_MSG((int)y->font100, (int)x->font100, "font100");
    }
    EQ_MSG((int)g_fresh.nitems, (int)g_doc.nitems, "items");
    TEST_ASSERT_EQUAL(0, memcmp(g_doc.items, g_fresh.items, g_doc.nitems * sizeof(g_doc.items[0])));
    EQ_MSG(g_fresh.perf.page_h, g_doc.perf.page_h, "page height");
    if (g_doc.ndiag) printf("  first diagnostic: %s\n", g_doc.diag[0]);
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l140_position_initial(void) {
    same_style("<style>#c{position:absolute}#c{position:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->absolute, "initial static");
    EQ_MSG(0, (int)el("c")->relative, "not relative");
    EQ_MSG(0, (int)el("c")->fixed, "not fixed");
    EQ_MSG(0, (int)el("c")->sticky, "not sticky");
    EQ_MSG(640, el("c")->w, "in-flow width");
    same_style("<style>#c{position:absolute}#c{position:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{position:absolute}#c{position:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
}

static void test_l140_position_modes(void) {
    same_style("<style>#c{position:relative}#c{position:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->relative, "rel initial");
    same_style("<style>#c{position:fixed}#c{position:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->fixed, "fixed initial");
    EQ_MSG(0, (int)el("c")->absolute, "fixed not abs");
    same_style("<style>#c{position:sticky}#c{position:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->sticky, "sticky initial");
    EQ_MSG(0, (int)el("c")->relative, "sticky not rel");
}

static void test_l140_position_inherit(void) {
    same_style("<style>#p{position:absolute}#c{position:static}#c{position:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{position:absolute}#c{position:absolute}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(1, (int)el("c")->absolute, "inherited absolute");
    EQ_MSG(0, (int)el("c")->relative, "not relative");
    /* unset is initial (not inherited): a local absolute is cleared */
    same_style("<style>#p{position:absolute}#c{position:absolute}#c{position:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{position:absolute}#c{position:static}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(0, (int)el("c")->absolute, "unset is initial");
}

static void test_l140_zindex_initial(void) {
    same_style("<style>#c{z-index:3}#c{z-index:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->z_index, "initial auto");
    EQ_MSG(0, (int)el("c")->z_set, "z_set cleared");
    same_style("<style>#c{z-index:3}#c{z-index:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{z-index:3}#c{z-index:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
}

static void test_l140_zindex_inherit(void) {
    same_style("<style>#p{z-index:3}#c{z-index:0}#c{z-index:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{z-index:3}#c{z-index:3}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(3, (int)el("c")->z_index, "inherited 3");
    EQ_MSG(1, (int)el("c")->z_set, "z_set copied");
    same_style("<style>#p{z-index:3}#c{z-index:auto}#c{z-index:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{z-index:3}#c{z-index:3}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
    /* unset is initial */
    same_style("<style>#p{z-index:3}#c{z-index:3}#c{z-index:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{z-index:3}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(0, (int)el("c")->z_index, "unset auto");
    EQ_MSG(0, (int)el("c")->z_set, "unset z_set");
}

static void test_l140_layers(void) {
    same_style("<style>@layer a{#w{position:absolute}} @layer b{#w{position:static;position:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>@layer a{#w{position:absolute}}</style><div id=w>w</div>", "w");
    EQ_MSG(1, (int)el("w")->absolute, "earlier layer");
    same_style("<style>#i{position:absolute}#i{position:revert-layer}</style><div id=i>i</div>",
               "<div id=i>i</div>", "i");
    EQ_MSG(0, (int)el("i")->absolute, "no layer to revert");
}

static void test_l140_attribute(void) {
    same_style("<style>#z{position:absolute}</style>"
               "<div id=z style=\"position:static;position:revert-layer\">z</div>",
               "<style>#z{position:absolute}</style><div id=z>z</div>", "z");
    EQ_MSG(1, (int)el("z")->absolute, "attribute");
    same_style("<div id=h style=\"position:absolute;position:revert\">h</div>",
               "<div id=h>h</div>", "h");
    EQ_MSG(0, (int)el("h")->absolute, "attr revert");
}

static void test_l140_group_isolation(void) {
    lays("<style>#c{position:absolute;z-index:3}#c{position:initial}</style><div id=c>c</div>");
    EQ_MSG(0, (int)el("c")->absolute, "pos reset");
    EQ_MSG(3, (int)el("c")->z_index, "z kept");
    EQ_MSG(1, (int)el("c")->z_set, "z_set kept");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    lays("<style>#c{position:absolute;z-index:3}#c{z-index:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->absolute, "pos kept");
    EQ_MSG(0, (int)el("c")->z_index, "z reset");
    EQ_MSG(0, (int)el("c")->z_set, "z_set reset");
}

static void test_l140_restyle(void) {
    lays("<style>#c{position:absolute}#c{position:initial}</style><div id=c>c</div>");
    EQ_MSG(0, (int)el("c")->absolute, "first style");
    EQ_MSG(640, el("c")->w, "first width");
    TEST_ASSERT_EQUAL(0, we_style(&g_doc));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
    EQ_MSG(0, (int)el("c")->absolute, "second style");
    EQ_MSG(640, el("c")->w, "second width");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static char g_ibuf[2048];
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

static void test_l140_inspect(void) {
    lays("<style>#r{position:relative}#a{position:absolute}#f{position:fixed}"
         "#s{position:sticky}#z{z-index:3}</style>"
         "<div id=r>r</div><div id=a>a</div><div id=f>f</div>"
         "<div id=s>s</div><div id=z>z</div>");
    TEST_ASSERT_NOT_NULL(strstr(insp("r"), " pos 1 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " pos 2 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("f"), " pos 3 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("s"), " pos 4 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("z"), " z 3 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("z"), " zs 1 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("r"), " z 0 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("r"), " zs 0 "));
    /* tokens stay before font100 */
    TEST_ASSERT_TRUE(strstr(insp("r"), " pos 1 ") < strstr(insp("r"), " font100 "));
}

static void test_l140_controls(void) {
    same_style("<style>#c{color:#ff0000}#c{color:revert}</style><a id=c href=#>c</a>",
               "<a id=c href=#>c</a>", "c");
    EQ_MSG(0x0645ad, (int)el("c")->color, "a color revert");
    lays("<style>#a{width:80px;opacity:0.4}#a{opacity:initial}</style><div id=a>a</div>");
    EQ_MSG(80, el("a")->w, "width kept");
    EQ_MSG(0, el("a")->transparency, "opacity initial");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    /* Lot 141: word-spacing is now on the map; pointer-events stays off it. */
    lays("<style>#c{pointer-events:none}#c{pointer-events:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->pointer_events, "pointer-events still refused");
    TEST_ASSERT_TRUE(diag_count(&g_doc, "pointer-events refused") > 0);
}

int main(void) {
    unity_init();
    RUN_TEST(test_l140_position_initial);
    RUN_TEST(test_l140_position_modes);
    RUN_TEST(test_l140_position_inherit);
    RUN_TEST(test_l140_zindex_initial);
    RUN_TEST(test_l140_zindex_inherit);
    RUN_TEST(test_l140_layers);
    RUN_TEST(test_l140_attribute);
    RUN_TEST(test_l140_group_isolation);
    RUN_TEST(test_l140_restyle);
    RUN_TEST(test_l140_inspect);
    RUN_TEST(test_l140_controls);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
