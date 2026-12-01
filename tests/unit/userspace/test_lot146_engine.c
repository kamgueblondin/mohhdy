/* Lot 146 (US-031): CSS-wide keywords on the physical padding
 * and margin longhands (one bit per side), user-select,
 * text-overflow and hyphens. user-select and hyphens are
 * inherited (unset is inherit) and inherit-at-start copies
 * the parent. text-overflow and the per-side padding/margin
 * longhands are not inherited (unset is initial). The UA
 * sheet does not set user-select, text-overflow or hyphens.
 * Bits 17..27 of the second wide mask. Lot 148 mapped word-break and tab-size;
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
        EQ_MSG((int)y->spacing_value[k], (int)x->spacing_value[k], "spacing_value margin");
        EQ_MSG((int)y->spacing_value[k + 4], (int)x->spacing_value[k + 4], "spacing_value padding");
    }
    EQ_MSG((int)y->spacing_pct, (int)x->spacing_pct, "spacing_pct");
    EQ_MSG((int)y->margin_auto, (int)x->margin_auto, "margin_auto");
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

static void expect_pad(const char *id, int t, int r, int b, int l, const char *msg) {
    const we_node_t *n = el(id);
    if (n->padding[0] != t || n->padding[1] != r || n->padding[2] != b || n->padding[3] != l)
        printf("  %s: pad %d %d %d %d expected %d %d %d %d\n",
               msg, n->padding[0], n->padding[1], n->padding[2], n->padding[3], t, r, b, l);
    EQ_MSG(t, (int)n->padding[0], msg);
    EQ_MSG(r, (int)n->padding[1], msg);
    EQ_MSG(b, (int)n->padding[2], msg);
    EQ_MSG(l, (int)n->padding[3], msg);
}

static void expect_mar(const char *id, int t, int r, int b, int l, const char *msg) {
    const we_node_t *n = el(id);
    if (n->margin[0] != t || n->margin[1] != r || n->margin[2] != b || n->margin[3] != l)
        printf("  %s: mar %d %d %d %d expected %d %d %d %d\n",
               msg, n->margin[0], n->margin[1], n->margin[2], n->margin[3], t, r, b, l);
    EQ_MSG(t, (int)n->margin[0], msg);
    EQ_MSG(r, (int)n->margin[1], msg);
    EQ_MSG(b, (int)n->margin[2], msg);
    EQ_MSG(l, (int)n->margin[3], msg);
}

static void test_l146_pad_sides(void) {
    /* padding-left:inherit copies only the left side */
    lays("<style>#p{padding:10px 20px 30px 40px}#c{padding-left:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    expect_pad("p", 10, 20, 30, 40, "parent padding");
    expect_pad("c", 0, 0, 0, 40, "padding-left inherit");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    lays("<style>#p{padding:10px 20px 30px 40px}#c{padding-top:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    expect_pad("c", 10, 0, 0, 0, "padding-top inherit");
    lays("<style>#p{padding:10px 20px 30px 40px}#c{padding-right:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    expect_pad("c", 0, 20, 0, 0, "padding-right inherit");
    lays("<style>#p{padding:10px 20px 30px 40px}#c{padding-bottom:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    expect_pad("c", 0, 0, 30, 0, "padding-bottom inherit");
    /* shorthand still copies all four */
    lays("<style>#p{padding:10px 20px 30px 40px}#c{padding:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    expect_pad("c", 10, 20, 30, 40, "padding shorthand inherit");
    /* padding-left:initial after a shorthand zeros only the left side */
    same_style("<style>#c{padding:10px 20px 30px 40px}#c{padding-left:initial}</style><div id=c>c</div>",
               "<style>#c{padding:10px 20px 30px 0}</style><div id=c>c</div>", "c");
    expect_pad("c", 10, 20, 30, 0, "padding-left initial");
    same_style("<style>#c{padding:10px 20px 30px 40px}#c{padding-left:unset}</style><div id=c>c</div>",
               "<style>#c{padding:10px 20px 30px 0}</style><div id=c>c</div>", "c");
    same_style("<style>#c{padding:10px 20px 30px 40px}#c{padding-left:revert}</style><div id=c>c</div>",
               "<style>#c{padding:10px 20px 30px 0}</style><div id=c>c</div>", "c");
}

static void test_l146_pad_percent(void) {
    /* percent flag and value of one side only */
    lays("<style>#p{padding:10px;padding-left:25%}#c{padding-left:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(0, (int)el("c")->padding[0], "top px stays 0 (undeclared)");
    EQ_MSG(0, (int)el("c")->padding[1], "right undeclared");
    EQ_MSG(0, (int)el("c")->padding[2], "bottom undeclared");
    /* 25% is inherited as a percentage; each box then uses its own width */
    TEST_ASSERT_TRUE(el("c")->padding[3] > 0);
    EQ_MSG((int)el("p")->spacing_value[7], (int)el("c")->spacing_value[7], "left percent tenths");
    EQ_MSG(1, (int)!!(el("c")->spacing_pct & (1u << 7)), "left padding percent bit");
    EQ_MSG(0, (int)(el("c")->spacing_pct & (1u << 4)), "top padding percent bit clear");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l146_mar_sides(void) {
    lays("<style>#p{margin:10px 20px 30px 40px}#c{margin-left:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    expect_mar("p", 10, 20, 30, 40, "parent margin");
    expect_mar("c", 0, 0, 0, 40, "margin-left inherit");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    lays("<style>#p{margin:10px 20px 30px 40px}#c{margin-top:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    expect_mar("c", 10, 0, 0, 0, "margin-top inherit");
    lays("<style>#p{margin:10px 20px 30px 40px}#c{margin:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    expect_mar("c", 10, 20, 30, 40, "margin shorthand inherit");
    same_style("<style>#c{margin:10px 20px 30px 40px}#c{margin-left:initial}</style><div id=c>c</div>",
               "<style>#c{margin:10px 20px 30px 0}</style><div id=c>c</div>", "c");
    expect_mar("c", 10, 20, 30, 0, "margin-left initial");
    same_style("<style>#c{margin:10px 20px 30px 40px}#c{margin-left:unset}</style><div id=c>c</div>",
               "<style>#c{margin:10px 20px 30px 0}</style><div id=c>c</div>", "c");
    same_style("<style>#c{margin:10px 20px 30px 40px}#c{margin-left:revert}</style><div id=c>c</div>",
               "<style>#c{margin:10px 20px 30px 0}</style><div id=c>c</div>", "c");
}

static void test_l146_mar_auto(void) {
    /* margin-left:inherit copies only the left auto flag */
    lays("<style>#p{margin-top:8px;margin-left:auto}#c{margin-left:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(0, (int)(el("c")->margin_auto & WE_AUTO_TOP), "top auto not copied");
    EQ_MSG(WE_AUTO_LEFT, (int)(el("c")->margin_auto & WE_AUTO_LEFT), "left auto copied");
    EQ_MSG(0, (int)el("c")->margin[0], "child top margin stays 0");
    EQ_MSG(8, (int)el("p")->margin[0], "parent top margin 8");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    /* margin-left:initial clears auto on the left only */
    lays("<style>#c{margin-left:auto;margin-right:auto}#c{margin-left:initial}</style><div id=c>c</div>");
    EQ_MSG(0, (int)(el("c")->margin_auto & WE_AUTO_LEFT), "left auto cleared");
    EQ_MSG(WE_AUTO_RIGHT, (int)(el("c")->margin_auto & WE_AUTO_RIGHT), "right auto kept");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l146_user_select(void) {
    same_style("<style>#c{user-select:none}#c{user-select:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->user_select, "initial is auto");
    same_style("<style>#c{user-select:text}#c{user-select:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    lays("<style>#c{user-select:none}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->user_select, "none stays");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    /* inherit, unset follows inherit, inherit-at-start */
    same_style("<style>#p{user-select:none}#c{user-select:text}#c{user-select:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{user-select:none}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(1, (int)el("c")->user_select, "inherit none");
    same_style("<style>#p{user-select:none}#c{user-select:text}#c{user-select:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{user-select:none}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(1, (int)el("c")->user_select, "unset is inherit");
    /* no declaration: inherit at start */
    lays("<style>#p{user-select:none}</style><div id=p><div id=c>c</div></div>");
    EQ_MSG(1, (int)el("p")->user_select, "parent none");
    EQ_MSG(1, (int)el("c")->user_select, "inherit at start");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    /* revert: already-initial equals initial; under an authored parent follows inherit */
    same_style("<style>#c{user-select:none}#c{user-select:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->user_select, "revert already initial");
    same_style("<style>#p{user-select:none}#c{user-select:text}#c{user-select:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{user-select:none}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(1, (int)el("c")->user_select, "revert under authored parent");
    /* webkit alias */
    same_style("<style>#c{-webkit-user-select:none}#c{-webkit-user-select:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
}

static void test_l146_text_overflow(void) {
    same_style("<style>#c{text-overflow:ellipsis}#c{text-overflow:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->text_overflow, "initial is clip");
    same_style("<style>#c{text-overflow:ellipsis}#c{text-overflow:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    lays("<style>#c{text-overflow:ellipsis}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->text_overflow, "ellipsis stays");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    /* inherit copies, unset is initial, no inherit at start */
    same_style("<style>#p{text-overflow:ellipsis}#c{text-overflow:clip}#c{text-overflow:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-overflow:ellipsis}#c{text-overflow:ellipsis}</style>"
               "<div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(1, (int)el("c")->text_overflow, "inherit ellipsis");
    same_style("<style>#p{text-overflow:ellipsis}#c{text-overflow:ellipsis}#c{text-overflow:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-overflow:ellipsis}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(0, (int)el("c")->text_overflow, "unset is initial");
    lays("<style>#p{text-overflow:ellipsis}</style><div id=p><div id=c>c</div></div>");
    EQ_MSG(1, (int)el("p")->text_overflow, "parent ellipsis");
    EQ_MSG(0, (int)el("c")->text_overflow, "no inherit at start");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    same_style("<style>#c{text-overflow:ellipsis}#c{text-overflow:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    /* text-overflow is not inherited: revert is the UA initial (clip),
     * even when the parent authored a value. */
    same_style("<style>#p{text-overflow:ellipsis}#c{text-overflow:ellipsis}#c{text-overflow:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-overflow:ellipsis}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(0, (int)el("c")->text_overflow, "revert is initial (not inherited)");
}

static void test_l146_hyphens(void) {
    same_style("<style>#c{hyphens:none}#c{hyphens:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(WE_HYPHENS_MANUAL, (int)el("c")->hyphens, "initial is manual");
    lays("<style>#c{hyphens:none}</style><div id=c>c</div>");
    EQ_MSG(WE_HYPHENS_NONE, (int)el("c")->hyphens, "none stays");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    same_style("<style>#p{hyphens:none}#c{hyphens:manual}#c{hyphens:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{hyphens:none}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(WE_HYPHENS_NONE, (int)el("c")->hyphens, "inherit none");
    same_style("<style>#p{hyphens:none}#c{hyphens:manual}#c{hyphens:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{hyphens:none}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(WE_HYPHENS_NONE, (int)el("c")->hyphens, "unset is inherit");
    lays("<style>#p{hyphens:none}</style><div id=p><div id=c>c</div></div>");
    EQ_MSG(WE_HYPHENS_NONE, (int)el("c")->hyphens, "inherit at start");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    same_style("<style>#c{hyphens:none}#c{hyphens:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{hyphens:none}#c{hyphens:manual}#c{hyphens:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{hyphens:none}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(WE_HYPHENS_NONE, (int)el("c")->hyphens, "revert under authored parent");
}

static void test_l146_inspect(void) {
    lays("<style>#c{user-select:none;text-overflow:ellipsis;hyphens:none}</style><div id=c>c</div>");
    TEST_ASSERT_NOT_NULL(strstr(insp("c"), " us 1 "));
    TEST_ASSERT_NOT_NULL(strstr(g_ibuf, " to 1 "));
    TEST_ASSERT_NOT_NULL(strstr(g_ibuf, " hy 1 "));
    TEST_ASSERT_NOT_NULL(strstr(g_ibuf, " font100 "));
    /* tokens sit between pe and font100 */
    {
        const char *pe = strstr(g_ibuf, " pe ");
        const char *us = strstr(g_ibuf, " us 1 ");
        const char *to = strstr(g_ibuf, " to 1 ");
        const char *hy = strstr(g_ibuf, " hy 1 ");
        const char *fs = strstr(g_ibuf, " font100 ");
        TEST_ASSERT_NOT_NULL(pe);
        TEST_ASSERT_TRUE(pe < us && us < to && to < hy && hy < fs);
    }
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l146_copy_isolation(void) {
    /* padding-left:inherit must not copy user-select, text-overflow or hyphens */
    lays("<style>#p{padding:10px 20px 30px 40px;user-select:none;text-overflow:ellipsis;hyphens:none}"
         "#c{user-select:text;text-overflow:clip;hyphens:manual;padding-left:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    expect_pad("c", 0, 0, 0, 40, "left inherit only");
    EQ_MSG(2, (int)el("c")->user_select, "padding-left inherit does not copy user-select");
    EQ_MSG(0, (int)el("c")->text_overflow, "padding-left inherit does not copy text-overflow");
    EQ_MSG(WE_HYPHENS_MANUAL, (int)el("c")->hyphens, "padding-left inherit does not copy hyphens");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    /* same isolation for margin-left:inherit */
    lays("<style>#p{margin:10px 20px 30px 40px;user-select:none;text-overflow:ellipsis;hyphens:none}"
         "#c{user-select:text;text-overflow:clip;hyphens:manual;margin-left:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    expect_mar("c", 0, 0, 0, 40, "margin-left inherit only");
    EQ_MSG(2, (int)el("c")->user_select, "margin-left inherit does not copy user-select");
    EQ_MSG(0, (int)el("c")->text_overflow, "margin-left inherit does not copy text-overflow");
    EQ_MSG(WE_HYPHENS_MANUAL, (int)el("c")->hyphens, "margin-left inherit does not copy hyphens");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l146_offmap_probes(void) {
    /* Lot 148: word-break and tab-size are now on the map; text-shadow
     * and caption-side stay off it. */
    lays("<style>#c{text-shadow:1px 1px black}#c{text-shadow:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->tshadow_count, "text-shadow still refused");
    TEST_ASSERT_TRUE(diag_count(&g_doc, "text-shadow refused") > 0);
    lays("<style>#c{caption-side:bottom}#c{caption-side:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->caption_bottom, "caption-side still refused");
    TEST_ASSERT_TRUE(diag_count(&g_doc, "caption side refused") > 0);
}

int main(void) {
    unity_init();
    RUN_TEST(test_l146_pad_sides);
    RUN_TEST(test_l146_pad_percent);
    RUN_TEST(test_l146_mar_sides);
    RUN_TEST(test_l146_mar_auto);
    RUN_TEST(test_l146_user_select);
    RUN_TEST(test_l146_text_overflow);
    RUN_TEST(test_l146_hyphens);
    RUN_TEST(test_l146_inspect);
    RUN_TEST(test_l146_copy_isolation);
    RUN_TEST(test_l146_offmap_probes);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
