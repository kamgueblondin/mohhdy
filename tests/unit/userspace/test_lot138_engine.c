/* Lot 138 (US-031): CSS-wide keywords on outline, opacity and
 * text-decoration (and their longhands). The uint32 wide map is full
 * (bits 0..31); a second mask holds the new groups. None of these
 * properties is inherited, so unset is the CSS initial. revert of
 * text-decoration on <u> takes ua_snap. The oracle of most tests is
 * the same page without the declarations the keyword cancels. */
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

/* Compare the cascade fields this lot owns, plus the box. */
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
        EQ_MSG((int)y->transparency, (int)x->transparency, "transparency");
        EQ_MSG((int)y->outline_style, (int)x->outline_style, "outline_style");
        EQ_MSG((int)y->outline_w, (int)x->outline_w, "outline_w");
        EQ_MSG((int)y->outline_offset, (int)x->outline_offset, "outline_offset");
        EQ_MSG((int)y->outline_color_set, (int)x->outline_color_set, "outline_color_set");
        EQ_MSG((int)y->outline_color, (int)x->outline_color, "outline_color");
        EQ_MSG((int)y->deco_line, (int)x->deco_line, "deco_line");
        EQ_MSG((int)y->deco_style, (int)x->deco_style, "deco_style");
        EQ_MSG((int)y->deco_thick, (int)x->deco_thick, "deco_thick");
        EQ_MSG((int)y->deco_color_set, (int)x->deco_color_set, "deco_color_set");
        EQ_MSG((int)y->bold, (int)x->bold, "bold");
        EQ_MSG((int)y->color, (int)x->color, "color");
        EQ_MSG((int)y->display, (int)x->display, "display");
    }
    EQ_MSG((int)g_fresh.nitems, (int)g_doc.nitems, "items");
    TEST_ASSERT_EQUAL(0, memcmp(g_doc.items, g_fresh.items, g_doc.nitems * sizeof(g_doc.items[0])));
    EQ_MSG(g_fresh.perf.page_h, g_doc.perf.page_h, "page height");
    if (g_doc.ndiag) printf("  first diagnostic: %s\n", g_doc.diag[0]);
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l138_opacity(void) {
    same_style("<style>#c{opacity:0.4}#c{opacity:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, el("c")->transparency, "initial");
    same_style("<style>#c{opacity:0.4}#c{opacity:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{opacity:0.4}#c{opacity:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, diag_count(&g_doc, "opacity refused"), "not refused");
}

static void test_l138_opacity_inherit(void) {
    same_style("<style>#p{opacity:0.4}#c{opacity:inherit}</style><div id=p><div id=c>c</div></div>",
               "<style>#p{opacity:0.4}#c{opacity:0.4}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(60, el("c")->transparency, "inherited 0.4");
    same_style("<style>#p{opacity:0.4}#c{opacity:0.2}#c{opacity:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{opacity:0.4}#c{opacity:0.4}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(60, el("c")->transparency, "inherit after 0.2");
    same_style("<style>#p{opacity:0.4}#c{opacity:unset}</style><div id=p><div id=c>c</div></div>",
               "<style>#p{opacity:0.4}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(0, el("c")->transparency, "unset is initial");
}

static void test_l138_outline(void) {
    same_style("<style>#c{outline:4px solid red}#c{outline:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, el("c")->outline_style, "style none");
    EQ_MSG(3, el("c")->outline_w, "medium width");
    EQ_MSG(0, el("c")->outline_color_set, "color unset");
    same_style("<style>#c{outline:4px solid red}#c{outline:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{outline:4px solid red}#c{outline:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, diag_count(&g_doc, "outline refused"), "not refused");
}

static void test_l138_outline_inherit(void) {
    same_style("<style>#p{outline:4px solid red}#c{outline:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{outline:4px solid red}#c{outline:4px solid red}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(WE_BS_SOLID, el("c")->outline_style, "inherited style");
    EQ_MSG(4, el("c")->outline_w, "inherited width");
    EQ_MSG(1, el("c")->outline_color_set, "inherited color set");
}

static void test_l138_outline_longhand(void) {
    same_style("<style>#c{outline-width:8px}#c{outline-width:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(3, el("c")->outline_w, "width initial is medium");
    same_style("<style>#c{outline-style:solid}#c{outline-style:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, el("c")->outline_style, "style unset");
    EQ_MSG(0, diag_count(&g_doc, "outline refused"), "longhand not refused");
}

static void test_l138_deco(void) {
    same_style("<style>#c{text-decoration:underline}#c{text-decoration:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, el("c")->deco_line, "initial none");
    same_style("<style>#c{text-decoration:underline}#c{text-decoration:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{text-decoration:underline}#c{text-decoration:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, diag_count(&g_doc, "text-decoration refused"), "not refused");
}

static void test_l138_deco_inherit(void) {
    same_style("<style>#p{text-decoration:underline}#c{text-decoration:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-decoration:underline}#c{text-decoration:underline}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(WE_DECO_UNDER, el("c")->deco_line, "inherited underline");
    same_style("<style>#p{text-decoration:underline}#c{text-decoration:none}#c{text-decoration:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-decoration:underline}#c{text-decoration:underline}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
}

static void test_l138_deco_revert_ua(void) {
    same_style("<style>#c{text-decoration:none}#c{text-decoration:revert}</style><u id=c>c</u>",
               "<u id=c>c</u>", "c");
    EQ_MSG(WE_DECO_UNDER, el("c")->deco_line, "u revert");
    same_style("<style>#c{text-decoration:none}#c{text-decoration:initial}</style><u id=c>c</u>",
               "<style>#c{text-decoration:none}</style><u id=c>c</u>", "c");
    EQ_MSG(0, el("c")->deco_line, "u initial");
    same_style("<style>#c{text-decoration:none}#c{text-decoration:revert}</style><s id=c>c</s>",
               "<s id=c>c</s>", "c");
    EQ_MSG(WE_DECO_THROUGH, el("c")->deco_line, "s revert");
}

static void test_l138_deco_longhand(void) {
    same_style("<style>#c{text-decoration-line:underline}#c{text-decoration-line:initial}</style>"
               "<div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, el("c")->deco_line, "line initial");
    EQ_MSG(0, diag_count(&g_doc, "text-decoration refused"), "longhand not refused");
}

static void test_l138_layers(void) {
    same_style("<style>@layer a{#w{opacity:0.4}} @layer b{#w{opacity:0.2;opacity:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>@layer a{#w{opacity:0.4}}</style><div id=w>w</div>", "w");
    EQ_MSG(60, el("w")->transparency, "earlier layer");
    same_style("<style>#i{outline:4px solid red}#i{outline:revert-layer}</style><div id=i>i</div>",
               "<div id=i>i</div>", "i");
    EQ_MSG(0, el("i")->outline_style, "no layer to revert");
}

static void test_l138_attribute(void) {
    same_style("<style>#z{opacity:0.4}</style>"
               "<div id=z style=\"opacity:0.2;opacity:revert-layer\">z</div>",
               "<style>#z{opacity:0.4}</style><div id=z>z</div>", "z");
    EQ_MSG(60, el("z")->transparency, "attribute");
    same_style("<u id=u style=\"text-decoration:none;text-decoration:revert\">u</u>",
               "<u id=u>u</u>", "u");
    EQ_MSG(WE_DECO_UNDER, el("u")->deco_line, "attr revert");
}

static void test_l138_group_isolation(void) {
    lays("<style>#c{opacity:0.4;outline:4px solid red;text-decoration:underline}"
         "#c{opacity:initial}</style><div id=c>c</div>");
    EQ_MSG(0, el("c")->transparency, "opacity reset");
    EQ_MSG(WE_BS_SOLID, el("c")->outline_style, "outline kept");
    EQ_MSG(4, el("c")->outline_w, "outline width kept");
    EQ_MSG(WE_DECO_UNDER, el("c")->deco_line, "deco kept");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    lays("<style>#c{opacity:0.4;outline:4px solid red;text-decoration:underline}"
         "#c{outline:initial}</style><div id=c>c</div>");
    EQ_MSG(60, el("c")->transparency, "opacity kept");
    EQ_MSG(0, el("c")->outline_style, "outline reset");
    EQ_MSG(WE_DECO_UNDER, el("c")->deco_line, "deco kept");
    lays("<style>#c{opacity:0.4;outline:4px solid red;text-decoration:underline}"
         "#c{text-decoration:initial}</style><div id=c>c</div>");
    EQ_MSG(60, el("c")->transparency, "opacity kept");
    EQ_MSG(WE_BS_SOLID, el("c")->outline_style, "outline kept");
    EQ_MSG(0, el("c")->deco_line, "deco reset");
}

static void test_l138_restyle(void) {
    lays("<style>#c{opacity:0.4}#c{opacity:initial}</style><div id=c>c</div>");
    EQ_MSG(0, el("c")->transparency, "first style");
    TEST_ASSERT_EQUAL(0, we_style(&g_doc));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
    EQ_MSG(0, el("c")->transparency, "second style");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l138_controls(void) {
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
    RUN_TEST(test_l138_opacity);
    RUN_TEST(test_l138_opacity_inherit);
    RUN_TEST(test_l138_outline);
    RUN_TEST(test_l138_outline_inherit);
    RUN_TEST(test_l138_outline_longhand);
    RUN_TEST(test_l138_deco);
    RUN_TEST(test_l138_deco_inherit);
    RUN_TEST(test_l138_deco_revert_ua);
    RUN_TEST(test_l138_deco_longhand);
    RUN_TEST(test_l138_layers);
    RUN_TEST(test_l138_attribute);
    RUN_TEST(test_l138_group_isolation);
    RUN_TEST(test_l138_restyle);
    RUN_TEST(test_l138_controls);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
