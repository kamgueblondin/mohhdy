/* Lot 147 (US-031): CSS-wide keywords on logical padding and
 * margin (padding-block, padding-inline, margin-block,
 * margin-inline) mapped onto the existing per-side bits,
 * per-side border longhands (WE_WIDE2 bits 28..31), and
 * @media re-evaluation after we_set_media without a reparse.
 * These properties are not inherited (unset is initial). The
 * UA sheet does not set the physical longhands. Lot 148 mapped word-break and tab-size;
 * text-shadow and caption-side stay off the map. The oracle of most tests is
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

static void same_box_fields(const we_node_t *x, const we_node_t *y, const char *id) {
    int k;
    if (x->x != y->x || x->y != y->y || x->w != y->w || x->h != y->h)
        printf("  %s: %d %d %dx%d against %d %d %dx%d\n",
               id, x->x, x->y, x->w, x->h, y->x, y->y, y->w, y->h);
    TEST_ASSERT_TRUE(x->x == y->x && x->y == y->y && x->w == y->w && x->h == y->h);
    TEST_ASSERT_TRUE(x->w >= 0);
    for (k = 0; k < 4; k++) {
        EQ_MSG((int)y->padding[k], (int)x->padding[k], "padding");
        EQ_MSG((int)y->margin[k], (int)x->margin[k], "margin");
        EQ_MSG((int)y->edge_w[k], (int)x->edge_w[k], "edge_w");
        EQ_MSG((int)y->edge_style[k], (int)x->edge_style[k], "edge_style");
        EQ_MSG((int)y->edge_color[k], (int)x->edge_color[k], "edge_color");
    }
    EQ_MSG((int)y->edge_color_set, (int)x->edge_color_set, "edge_color_set");
    EQ_MSG((int)y->border_pct, (int)x->border_pct, "border_pct");
    EQ_MSG((int)y->spacing_pct, (int)x->spacing_pct, "spacing_pct");
    EQ_MSG((int)y->margin_auto, (int)x->margin_auto, "margin_auto");
    EQ_MSG((int)y->own_edges, (int)x->own_edges, "own_edges");
    EQ_MSG((int)y->user_select, (int)x->user_select, "user_select");
    EQ_MSG((int)y->text_overflow, (int)x->text_overflow, "text_overflow");
    EQ_MSG((int)y->hyphens, (int)x->hyphens, "hyphens");
    EQ_MSG((int)y->font100, (int)x->font100, "font100");
    EQ_MSG((int)y->color, (int)x->color, "color");
}

static void same_style(const char *a, const char *b, const char *ids) {
    char list[256], *id;
    lay(&g_doc, &g_forms, a);
    lay(&g_fresh, &g_forms2, b);
    strncpy(list, ids, sizeof(list) - 1); list[sizeof(list) - 1] = 0;
    for (id = strtok(list, " "); id; id = strtok(0, " "))
        same_box_fields(elo(&g_doc, id), elo(&g_fresh, id), id);
    EQ_MSG((int)g_fresh.nitems, (int)g_doc.nitems, "items");
    TEST_ASSERT_EQUAL(0, memcmp(g_doc.items, g_fresh.items, g_doc.nitems * sizeof(g_doc.items[0])));
    EQ_MSG(g_fresh.perf.page_h, g_doc.perf.page_h, "page height");
    if (g_doc.ndiag) printf("  first diagnostic: %s\n", g_doc.diag[0]);
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l147_pad_block(void) {
    same_style("<style>#p{padding:10px 20px 30px 40px}#c{padding-block:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{padding:10px 20px 30px 40px}#c{padding-top:10px;padding-bottom:30px}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(10, (int)el("c")->padding[0], "block inherit top");
    EQ_MSG(0, (int)el("c")->padding[1], "block inherit right stays 0");
    EQ_MSG(30, (int)el("c")->padding[2], "block inherit bottom");
    EQ_MSG(0, (int)el("c")->padding[3], "block inherit left stays 0");
    same_style("<style>#a{padding:10px 20px 30px 40px}#a{padding-block:initial}</style><div id=a>a</div>",
               "<style>#a{padding-right:20px;padding-left:40px}</style><div id=a>a</div>", "a");
    same_style("<style>#a{padding:10px 20px 30px 40px}#a{padding-block:unset}</style><div id=a>a</div>",
               "<style>#a{padding-right:20px;padding-left:40px}</style><div id=a>a</div>", "a");
    same_style("<style>#p{padding:10px}#c{padding:1px}#c{padding-block:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{padding:10px}#c{padding-right:1px;padding-left:1px}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
}

static void test_l147_pad_inline(void) {
    same_style("<style>#p{padding:10px 20px 30px 40px}#c{padding-inline:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{padding:10px 20px 30px 40px}#c{padding-right:20px;padding-left:40px}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#a{padding:10px 20px 30px 40px}#a{padding-inline:initial}</style><div id=a>a</div>",
               "<style>#a{padding-top:10px;padding-bottom:30px}</style><div id=a>a</div>", "a");
    lays("<style>#p{padding:10px 20px 30px 40px}#c{padding-inline-start:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(0, (int)el("c")->padding[0], "inline-start does not copy top");
    EQ_MSG(40, (int)el("c")->padding[3], "inline-start is left in ltr");
}

static void test_l147_mar_logical(void) {
    same_style("<style>#p{margin:10px 20px 30px 40px}#c{margin-block:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{margin:10px 20px 30px 40px}#c{margin-top:10px;margin-bottom:30px}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#p{margin:10px 20px 30px 40px}#c{margin-inline:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{margin:10px 20px 30px 40px}#c{margin-right:20px;margin-left:40px}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#a{margin:10px 20px 30px 40px}#a{margin-inline:initial}</style><div id=a>a</div>",
               "<style>#a{margin-top:10px;margin-bottom:30px}</style><div id=a>a</div>", "a");
}

static void test_l147_writing_mode(void) {
    /* vertical-rl: block sides are right and left. */
    lays("<style>#p{writing-mode:vertical-rl;padding:10px 20px 30px 40px}"
         "#c{padding-block:inherit}</style><div id=p><div id=c>c</div></div>");
    EQ_MSG(0, (int)el("c")->padding[0], "vertical-rl block is not top");
    EQ_MSG(20, (int)el("c")->padding[1], "vertical-rl block start is right");
    EQ_MSG(0, (int)el("c")->padding[2], "vertical-rl block is not bottom");
    EQ_MSG(40, (int)el("c")->padding[3], "vertical-rl block end is left");
}

static void test_l147_border_side(void) {
    same_style("<style>#a{border-top:5px solid black}#a{border-left:initial}</style><div id=a>a</div>",
               "<style>#a{border-top:5px solid black}</style><div id=a>a</div>", "a");
    EQ_MSG(5, (int)el("a")->edge_w[0], "left initial keeps top");
    EQ_MSG(-1, (int)el("a")->edge_w[3], "left initial is unset");
    same_style("<style>#p{border-top:5px solid black;border-left:9px solid red}"
               "#c{border-left:inherit}</style><div id=p><div id=c>c</div></div>",
               "<style>#p{border-top:5px solid black;border-left:9px solid red}"
               "#c{border-left:9px solid red}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(-1, (int)el("c")->edge_w[0], "left inherit does not copy top");
    EQ_MSG(9, (int)el("c")->edge_w[3], "left inherit copies left");
    EQ_MSG(8, (int)el("c")->edge_color_set, "left inherit copies only the left color bit");
    same_style("<style>#a{border-top:5px solid black}#a{border-left-width:initial}</style><div id=a>a</div>",
               "<style>#a{border-top:5px solid black}</style><div id=a>a</div>", "a");
    /* border is not inherited: revert is the UA initial even under
     * an authored parent. These assertions also kill a WE_WIDE2_ALL
     * mutant that drops the new per-side border bits. */
    same_style("<style>#a{border-left:9px solid red}#a{border-left:revert}</style><div id=a>a</div>",
               "<div id=a>a</div>", "a");
    same_style("<style>#a{border-top:5px solid black}#a{border-top:revert}</style><div id=a>a</div>",
               "<div id=a>a</div>", "a");
    same_style("<style>#p{border-top:5px solid black}#c{border-top:9px solid red}"
               "#c{border-top:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{border-top:5px solid black}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
    /* revert-layer must restamp the previous layer's per-side border.
     * The snapshot uses WE_WIDE2_ALL, so dropping the new bits is
     * visible here even though revert of these properties equals
     * initial (the UA sheet does not set them). */
    same_style("<style>@layer a{#c{border-left:9px solid red}}"
               "@layer b{#c{border-left:revert-layer}}</style><div id=c>c</div>",
               "<style>#c{border-left:9px solid red}</style><div id=c>c</div>", "c");
    same_style("<style>@layer a{#c{border-top:5px solid black}}"
               "@layer b{#c{border-top:revert-layer}}</style><div id=c>c</div>",
               "<style>#c{border-top:5px solid black}</style><div id=c>c</div>", "c");
}

static void test_l147_border_logical(void) {
    same_style("<style>#p{border-top:5px solid black;border-left:9px solid red}"
               "#c{border-block:inherit}</style><div id=p><div id=c>c</div></div>",
               "<style>#p{border-top:5px solid black;border-left:9px solid red}"
               "#c{border-top:5px solid black}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#p{border-top:5px solid black;border-left:9px solid red}"
               "#c{border-inline:inherit}</style><div id=p><div id=c>c</div></div>",
               "<style>#p{border-top:5px solid black;border-left:9px solid red}"
               "#c{border-left:9px solid red}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#a{border-top:5px solid black;border-left:9px solid red}"
               "#a{border-block:initial}</style><div id=a>a</div>",
               "<style>#a{border-left:9px solid red}</style><div id=a>a</div>", "a");
}

static void test_l147_media(void) {
    const char *html = "<style>#m{width:50px}@media (min-width: 400px){#m{width:100px}}</style><div id=m>m</div>";
    lays(html);
    EQ_MSG(100, (int)el("m")->w, "default 640 matches min-width 400");
    EQ_MSG(0, (int)g_doc.perf.media_skipped, "first parse applies the rule");
    we_set_media(&g_doc, 300, 480);
    EQ_MSG(0, (int)g_doc.css_parsed, "we_set_media invalidates css_parsed");
    TEST_ASSERT_EQUAL(0, we_style(&g_doc));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 300, 480));
    EQ_MSG(50, (int)el("m")->w, "restyle at 300 drops the rule");
    EQ_MSG(1, (int)g_doc.perf.media_skipped, "skipped after re-eval");
    we_set_media(&g_doc, 640, 480);
    TEST_ASSERT_EQUAL(0, we_style(&g_doc));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
    EQ_MSG(100, (int)el("m")->w, "restyle at 640 applies the rule again");
    EQ_MSG(0, (int)g_doc.perf.media_skipped, "not skipped at 640");
}

static void test_l147_copy_isolation(void) {
    lays("<style>#p{padding:10px 20px 30px 40px;border-top:5px solid black;"
         "user-select:none;text-overflow:ellipsis;hyphens:none}"
         "#c{user-select:text;text-overflow:clip;hyphens:manual;"
         "padding-block:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(10, (int)el("c")->padding[0], "block inherit top");
    EQ_MSG(0, (int)el("c")->padding[1], "block inherit not right");
    EQ_MSG(2, (int)el("c")->user_select, "padding-block inherit does not copy user-select");
    EQ_MSG(0, (int)el("c")->text_overflow, "padding-block inherit does not copy text-overflow");
    EQ_MSG(WE_HYPHENS_MANUAL, (int)el("c")->hyphens, "padding-block inherit does not copy hyphens");
    EQ_MSG(-1, (int)el("c")->edge_w[0], "padding-block inherit does not copy border");
    lays("<style>#p{margin:10px 20px 30px 40px;border-left:9px solid red;"
         "user-select:none;text-overflow:ellipsis;hyphens:none}"
         "#c{user-select:text;text-overflow:clip;hyphens:manual;"
         "border-left:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(9, (int)el("c")->edge_w[3], "border-left inherit copies left");
    EQ_MSG(0, (int)el("c")->padding[0], "border-left inherit does not copy padding");
    EQ_MSG(0, (int)el("c")->margin[0], "border-left inherit does not copy margin top");
    EQ_MSG(2, (int)el("c")->user_select, "border-left inherit does not copy user-select");
    EQ_MSG(0, (int)el("c")->text_overflow, "border-left inherit does not copy text-overflow");
    EQ_MSG(WE_HYPHENS_MANUAL, (int)el("c")->hyphens, "border-left inherit does not copy hyphens");
}

static void test_l147_offmap_probes(void) {
    /* Lot 148: word-break and tab-size are now on the map; text-shadow
     * and caption-side stay off it. */
    lays("<style>#c{text-shadow:1px 1px black}#c{text-shadow:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->tshadow_count, "text-shadow still refused");
    EQ_MSG(1, diag_count(&g_doc, "text-shadow refused"), "text-shadow refused");
    lays("<style>#c{caption-side:bottom}#c{caption-side:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->caption_bottom, "caption-side still refused");
    EQ_MSG(1, diag_count(&g_doc, "caption side refused"), "caption side refused");
}

int main(void) {
    unity_init();
    RUN_TEST(test_l147_pad_block);
    RUN_TEST(test_l147_pad_inline);
    RUN_TEST(test_l147_mar_logical);
    RUN_TEST(test_l147_writing_mode);
    RUN_TEST(test_l147_border_side);
    RUN_TEST(test_l147_border_logical);
    RUN_TEST(test_l147_media);
    RUN_TEST(test_l147_copy_isolation);
    RUN_TEST(test_l147_offmap_probes);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed ? 1 : 0;
}
