/* Lot 141 (US-031): CSS-wide keywords on word-spacing and
 * text-indent. These are inherited, so unset is inherit. The UA
 * sheet does not set them. revert on a node whose inherited value
 * is already initial equals initial. When the parent authored a
 * value, revert (no UA declaration) follows inherit. The increment
 * uses bits 8 and 9 of the existing second wide mask. The oracle
 * of most tests is the same page without the declarations the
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
        EQ_MSG((int)y->word_spacing, (int)x->word_spacing, "word_spacing");
        EQ_MSG((int)y->text_indent, (int)x->text_indent, "text_indent");
        EQ_MSG((int)y->letter_spacing, (int)x->letter_spacing, "letter_spacing");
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

static void test_l141_word_initial(void) {
    same_style("<style>#c{word-spacing:4px}#c{word-spacing:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->word_spacing, "initial normal");
    same_style("<style>#c{word-spacing:4px}#c{word-spacing:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{word-spacing:4px}#c{word-spacing:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
}

static void test_l141_word_inherit(void) {
    same_style("<style>#p{word-spacing:4px}#c{word-spacing:0}#c{word-spacing:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{word-spacing:4px}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(4, (int)el("c")->word_spacing, "inherited 4px");
    same_style("<style>#p{word-spacing:4px}#c{word-spacing:0}#c{word-spacing:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{word-spacing:4px}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(4, (int)el("c")->word_spacing, "unset inherits");
    same_style("<style>#p{word-spacing:4px}#c{word-spacing:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{word-spacing:4px}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(4, (int)el("c")->word_spacing, "revert with silent UA inherits");
}

static void test_l141_indent_initial(void) {
    same_style("<style>#c{text-indent:8px}#c{text-indent:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    EQ_MSG(0, (int)el("c")->text_indent, "initial 0");
    same_style("<style>#c{text-indent:8px}#c{text-indent:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{text-indent:8px}#c{text-indent:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
}

static void test_l141_indent_inherit(void) {
    same_style("<style>#p{text-indent:8px}#c{text-indent:0}#c{text-indent:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-indent:8px}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(8, (int)el("c")->text_indent, "inherited 8px");
    same_style("<style>#p{text-indent:8px}#c{text-indent:0}#c{text-indent:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-indent:8px}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(8, (int)el("c")->text_indent, "unset inherits");
    same_style("<style>#p{text-indent:8px}#c{text-indent:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{text-indent:8px}</style><div id=p><div id=c>c</div></div>", "p c");
    EQ_MSG(8, (int)el("c")->text_indent, "revert with silent UA inherits");
}

static void test_l141_layers(void) {
    same_style("<style>@layer a{#w{word-spacing:4px}} @layer b{#w{word-spacing:0;word-spacing:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>@layer a{#w{word-spacing:4px}}</style><div id=w>w</div>", "w");
    EQ_MSG(4, (int)el("w")->word_spacing, "earlier layer");
    same_style("<style>#i{word-spacing:4px}#i{word-spacing:revert-layer}</style><div id=i>i</div>",
               "<div id=i>i</div>", "i");
    EQ_MSG(0, (int)el("i")->word_spacing, "no layer to revert");
}

static void test_l141_attribute(void) {
    same_style("<style>#z{word-spacing:4px}</style>"
               "<div id=z style=\"word-spacing:0;word-spacing:revert-layer\">z</div>",
               "<style>#z{word-spacing:4px}</style><div id=z>z</div>", "z");
    EQ_MSG(4, (int)el("z")->word_spacing, "attribute");
    same_style("<div id=h style=\"text-indent:8px;text-indent:revert\">h</div>",
               "<div id=h>h</div>", "h");
    EQ_MSG(0, (int)el("h")->text_indent, "attr revert");
}

static void test_l141_group_isolation(void) {
    lays("<style>#c{word-spacing:4px;text-indent:8px}#c{word-spacing:initial}</style><div id=c>c</div>");
    EQ_MSG(0, (int)el("c")->word_spacing, "ws reset");
    EQ_MSG(8, (int)el("c")->text_indent, "ti kept");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    lays("<style>#c{word-spacing:4px;text-indent:8px}#c{text-indent:initial}</style><div id=c>c</div>");
    EQ_MSG(4, (int)el("c")->word_spacing, "ws kept");
    EQ_MSG(0, (int)el("c")->text_indent, "ti reset");
}

static void test_l141_restyle(void) {
    lays("<style>#c{word-spacing:4px}#c{word-spacing:initial}</style><div id=c>c</div>");
    EQ_MSG(0, (int)el("c")->word_spacing, "first style");
    TEST_ASSERT_EQUAL(0, we_style(&g_doc));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
    EQ_MSG(0, (int)el("c")->word_spacing, "second style");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
}

static void test_l141_inspect(void) {
    lays("<style>#w{word-spacing:4px}#t{text-indent:8px}</style>"
         "<div id=w>w</div><div id=t>t</div>");
    TEST_ASSERT_NOT_NULL(strstr(insp("w"), " ws 4 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("w"), " ti 0 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("t"), " ti 8 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("t"), " ws 0 "));
    TEST_ASSERT_TRUE(strstr(insp("w"), " ws 4 ") < strstr(insp("w"), " font100 "));
    TEST_ASSERT_TRUE(strstr(insp("t"), " ti 8 ") < strstr(insp("t"), " font100 "));
}

static void test_l141_controls(void) {
    same_style("<style>#c{color:#ff0000}#c{color:revert}</style><a id=c href=#>c</a>",
               "<a id=c href=#>c</a>", "c");
    EQ_MSG(0x0645ad, (int)el("c")->color, "a color revert");
    lays("<style>#a{width:80px;opacity:0.4}#a{opacity:initial}</style><div id=a>a</div>");
    EQ_MSG(80, el("a")->w, "width kept");
    EQ_MSG(0, el("a")->transparency, "opacity initial");
    EQ_MSG(0, (int)g_doc.ndiag, "no diagnostic");
    /* Lot 148: word-break is now on the map; text-shadow stays off it. */
    lays("<style>#c{text-shadow:1px 1px black}#c{text-shadow:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->tshadow_count, "text-shadow still refused");
    TEST_ASSERT_TRUE(diag_count(&g_doc, "text-shadow refused") > 0);
}

int main(void) {
    unity_init();
    RUN_TEST(test_l141_word_initial);
    RUN_TEST(test_l141_word_inherit);
    RUN_TEST(test_l141_indent_initial);
    RUN_TEST(test_l141_indent_inherit);
    RUN_TEST(test_l141_layers);
    RUN_TEST(test_l141_attribute);
    RUN_TEST(test_l141_group_isolation);
    RUN_TEST(test_l141_restyle);
    RUN_TEST(test_l141_inspect);
    RUN_TEST(test_l141_controls);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
