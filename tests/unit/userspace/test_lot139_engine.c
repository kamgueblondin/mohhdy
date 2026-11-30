/* Lot 139 (US-031): CSS-wide keywords on font-size, line-height and
 * letter-spacing. These are inherited, so unset is inherit. revert of
 * font-size on <h1> / <small> takes ua_snap. The increment uses bits
 * 3..5 of the existing second wide mask. The oracle of most tests is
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
        EQ_MSG((int)y->font100, (int)x->font100, "font100");
        EQ_MSG((int)y->font_px, (int)x->font_px, "font_px");
        EQ_MSG((int)y->line_height, (int)x->line_height, "line_height");
        EQ_MSG((int)y->lh_unitless, (int)x->lh_unitless, "lh_unitless");
        EQ_MSG((int)y->lh_frac, (int)x->lh_frac, "lh_frac");
        EQ_MSG((int)y->letter_spacing, (int)x->letter_spacing, "letter_spacing");
        EQ_MSG((int)y->color, (int)x->color, "color");
        EQ_MSG((int)y->bold, (int)x->bold, "bold");
        EQ_MSG((int)y->transparency, (int)x->transparency, "transparency");
    }
    EQ_MSG((int)g_fresh.nitems, (int)g_doc.nitems, "items");
    TEST_ASSERT_EQUAL(0, memcmp(g_doc.items, g_fresh.items, g_doc.nitems * sizeof(g_doc.items[0])));
    EQ_MSG(g_fresh.perf.page_h, g_doc.perf.page_h, "page height");
    if (g_doc.ndiag) printf("  first diagnostic: %s\n", g_doc.diag[0]);
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l139_font_size(void) {
    same_style("<style>#c{font-size:24px}#c{font-size:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(1600, (int)el("c")->font100, "initial medium");
    EQ_MSG(16, (int)el("c")->font_px, "font_px 16");
    same_style("<style>#c{font-size:24px}#c{font-size:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{font-size:24px}#c{font-size:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
}

static void test_l139_font_inherit(void) {
    same_style("<style>#p{font-size:24px}#c{font-size:10px}#c{font-size:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{font-size:24px}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(2400, (int)el("c")->font100, "inherited 24px");
    same_style("<style>#p{font-size:24px}#c{font-size:10px}#c{font-size:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{font-size:24px}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(2400, (int)el("c")->font100, "unset inherits");
}

static void test_l139_font_revert_ua(void) {
    same_style("<style>#c{font-size:10px}#c{font-size:revert}</style><h1 id=c>c</h1>",
               "<h1 id=c>c</h1>", "c");
    EQ_MSG(3200, (int)el("c")->font100, "h1 revert");
    same_style("<style>#c{font-size:10px}#c{font-size:initial}</style><h1 id=c>c</h1>",
               "<style>#c{font-size:16px}</style><h1 id=c>c</h1>", "c");
    EQ_MSG(1600, (int)el("c")->font100, "h1 initial is medium");
    same_style("<style>#c{font-size:24px}#c{font-size:revert}</style><small id=c>c</small>",
               "<small id=c>c</small>", "c");
    EQ_MSG(1333, (int)el("c")->font100, "small revert");
}

static void test_l139_line_height(void) {
    same_style("<style>#c{line-height:20px}#c{line-height:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->line_height, "initial normal");
    EQ_MSG(0, (int)el("c")->lh_unitless, "not unitless");
    same_style("<style>#c{line-height:2}#c{line-height:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->line_height, "unitless cleared");
    EQ_MSG(0, (int)el("c")->lh_unitless, "unitless flag cleared");
}

static void test_l139_lh_inherit(void) {
    same_style("<style>#p{line-height:20px}#c{line-height:10px}#c{line-height:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{line-height:20px}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(20, (int)el("c")->line_height, "inherited 20px");
    same_style("<style>#p{line-height:20px}#c{line-height:10px}#c{line-height:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{line-height:20px}</style><div id=p><div id=c>c</div></div>", "p c");
}

static void test_l139_letter(void) {
    same_style("<style>#c{letter-spacing:2px}#c{letter-spacing:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->letter_spacing, "initial normal");
    same_style("<style>#c{letter-spacing:2px}#c{letter-spacing:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
}

static void test_l139_letter_inherit(void) {
    same_style("<style>#p{letter-spacing:2px}#c{letter-spacing:0}#c{letter-spacing:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{letter-spacing:2px}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(2, (int)el("c")->letter_spacing, "inherited 2px");
    same_style("<style>#p{letter-spacing:2px}#c{letter-spacing:0}#c{letter-spacing:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{letter-spacing:2px}</style><div id=p><div id=c>c</div></div>", "p c");
}

static void test_l139_layers(void) {
    same_style("<style>@layer a{#w{font-size:24px}} @layer b{#w{font-size:10px;font-size:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>@layer a{#w{font-size:24px}}</style><div id=w>w</div>", "w");
    EQ_MSG(2400, (int)el("w")->font100, "earlier layer");
    same_style("<style>#i{font-size:24px}#i{font-size:revert-layer}</style><div id=i>i</div>",
               "<div id=i>i</div>", "i");
    EQ_MSG(1600, (int)el("i")->font100, "no layer to revert");
}

static void test_l139_attribute(void) {
    same_style("<style>#z{font-size:24px}</style>"
               "<div id=z style=\"font-size:10px;font-size:revert-layer\">z</div>",
               "<style>#z{font-size:24px}</style><div id=z>z</div>", "z");
    EQ_MSG(2400, (int)el("z")->font100, "attribute");
    same_style("<h1 id=h style=\"font-size:10px;font-size:revert\">h</h1>",
               "<h1 id=h>h</h1>", "h");
    EQ_MSG(3200, (int)el("h")->font100, "attr revert");
}

static void test_l139_group_isolation(void) {
    lays("<style>#c{font-size:24px;line-height:20px;letter-spacing:2px}"
         "#c{font-size:initial}</style><div id=c>c</div>");
    EQ_MSG(1600, (int)el("c")->font100, "font reset");
    EQ_MSG(20, (int)el("c")->line_height, "lh kept");
    EQ_MSG(2, (int)el("c")->letter_spacing, "ls kept");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    lays("<style>#c{font-size:24px;line-height:20px;letter-spacing:2px}"
         "#c{line-height:initial}</style><div id=c>c</div>");
    EQ_MSG(2400, (int)el("c")->font100, "font kept");
    EQ_MSG(0, (int)el("c")->line_height, "lh reset");
    EQ_MSG(2, (int)el("c")->letter_spacing, "ls kept");
    lays("<style>#c{font-size:24px;line-height:20px;letter-spacing:2px}"
         "#c{letter-spacing:initial}</style><div id=c>c</div>");
    EQ_MSG(2400, (int)el("c")->font100, "font kept");
    EQ_MSG(20, (int)el("c")->line_height, "lh kept");
    EQ_MSG(0, (int)el("c")->letter_spacing, "ls reset");
}

static void test_l139_restyle(void) {
    lays("<style>#c{font-size:24px}#c{font-size:initial}</style><div id=c>c</div>");
    EQ_MSG(1600, (int)el("c")->font100, "first style");
    TEST_ASSERT_EQUAL(0, we_style(&g_doc));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
    EQ_MSG(1600, (int)el("c")->font100, "second style");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l139_controls(void) {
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
    RUN_TEST(test_l139_font_size);
    RUN_TEST(test_l139_font_inherit);
    RUN_TEST(test_l139_font_revert_ua);
    RUN_TEST(test_l139_line_height);
    RUN_TEST(test_l139_lh_inherit);
    RUN_TEST(test_l139_letter);
    RUN_TEST(test_l139_letter_inherit);
    RUN_TEST(test_l139_layers);
    RUN_TEST(test_l139_attribute);
    RUN_TEST(test_l139_group_isolation);
    RUN_TEST(test_l139_restyle);
    RUN_TEST(test_l139_controls);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
