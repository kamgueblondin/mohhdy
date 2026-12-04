/* Lot 148 (US-031): CSS-wide keywords on word-break, tab-size,
 * list-style-type, font-variant (and font-variant-caps), and
 * overflow-wrap (word-wrap is an alias). A third computed mask
 * (WE_WIDE3) holds the bits. These properties are inherited
 * (unset is inherit). revert takes ua_snap: list-style-type
 * restores the UA disc/decimal on ul/ol; the others follow
 * inherit when the parent authored a value, and initial when
 * it did not. text-shadow and caption-side stay off the map.
 * The oracle of most tests is the same page without the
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
static char g_out[2048];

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

static void out_cat(void *ctx, const char *s) {
    (void)ctx;
    size_t n = strlen(g_out), m = strlen(s);
    if (n + m + 1 < sizeof(g_out)) memcpy(g_out + n, s, m + 1);
}

static const char *insp(const char *id) {
    g_out[0] = 0;
    we_inspect(&g_doc, we_find_id(&g_doc, id), out_cat, 0);
    return g_out;
}

static void same_box_fields(const we_node_t *x, const we_node_t *y, const char *id) {
    if (x->x != y->x || x->y != y->y || x->w != y->w || x->h != y->h)
        printf("  %s: %d %d %dx%d against %d %d %dx%d\n",
               id, x->x, x->y, x->w, x->h, y->x, y->y, y->w, y->h);
    TEST_ASSERT_TRUE(x->x == y->x && x->y == y->y && x->w == y->w && x->h == y->h);
    TEST_ASSERT_TRUE(x->w >= 0);
    EQ_MSG((int)y->break_all, (int)x->break_all, "break_all");
    EQ_MSG((int)y->tab_px, (int)x->tab_px, "tab_px");
    EQ_MSG((int)y->list_style, (int)x->list_style, "list_style");
    EQ_MSG((int)y->small_caps, (int)x->small_caps, "small_caps");
    EQ_MSG((int)y->break_word, (int)x->break_word, "break_word");
    EQ_MSG((int)y->font100, (int)x->font100, "font100");
}

static void same_style(const char *a, const char *b, const char *ids) {
    char list[256], *id;
    lay(&g_doc, &g_forms, a);
    lay(&g_fresh, &g_forms2, b);
    strncpy(list, ids, sizeof(list) - 1); list[sizeof(list) - 1] = 0;
    for (id = strtok(list, " "); id; id = strtok(0, " "))
        same_box_fields(elo(&g_doc, id), elo(&g_fresh, id), id);
}

static void test_l148_word_break(void) {
    same_style("<style>#c{word-break:break-all}#c{word-break:initial}</style><div id=c>c</div>",
               "<style>#c{word-break:normal}</style><div id=c>c</div>", "c");
    same_style("<style>#c{word-break:break-all}#c{word-break:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{word-break:break-all}#c{word-break:normal}#c{word-break:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{word-break:break-all}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#c{word-break:break-all}#c{word-break:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{word-break:break-all}#c{word-break:normal}#c{word-break:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{word-break:break-all}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#p{word-break:break-all}#c{word-break:normal}#c{word-break:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{word-break:break-all}</style><div id=p><div id=c>c</div></div>", "p c");
}

static void test_l148_tab_size(void) {
    same_style("<style>#c{tab-size:16}#c{tab-size:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#c{tab-size:16}#c{tab-size:unset}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{tab-size:16}#c{tab-size:4}#c{tab-size:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{tab-size:16}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#c{tab-size:16}#c{tab-size:revert}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{tab-size:16}#c{tab-size:4}#c{tab-size:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{tab-size:16}</style><div id=p><div id=c>c</div></div>", "p c");
    lays("<div id=c>c</div>");
    EQ_MSG(64, (int)el("c")->tab_px, "default tab-size is 8 spaces");
}

static int text_item_count(const we_doc_t *d, const char *s) {
    uint32_t i;
    int c = 0;
    for (i = 0; i < d->nitems; i++)
        if (d->items[i].kind == OS_FB_WEB_TEXT && strcmp(d->items[i].text, s) == 0)
            c++;
    return c;
}

static void test_l148_list_style_type(void) {
    /* CSS initial of list-style-type is disc, not none. Lot 149
     * sets the undeclared root default to disc as well, so initial
     * on a div now matches a bare div. This is a correction of the
     * pre-existing root default, not a weakening of the assertion. */
    same_style("<style>#c{list-style-type:decimal}#c{list-style-type:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    /* initial on a ul is CSS initial (disc), which equals the UA disc */
    same_style("<style>#c{list-style-type:decimal}#c{list-style-type:initial}</style>"
               "<ul id=c><li>x</li></ul>",
               "<ul id=c><li>x</li></ul>", "c");
    /* initial on an ol is disc, not the UA decimal */
    same_style("<style>#c{list-style-type:decimal}#c{list-style-type:initial}</style>"
               "<ol id=c><li>x</li></ol>",
               "<style>#c{list-style-type:disc}</style><ol id=c><li>x</li></ol>", "c");
    /* revert on a ul restores the UA disc */
    same_style("<style>#c{list-style-type:none}#c{list-style-type:revert}</style>"
               "<ul id=c><li>x</li></ul>",
               "<ul id=c><li>x</li></ul>", "c");
    same_style("<style>#p{list-style-type:decimal}#c{list-style-type:none}#c{list-style-type:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{list-style-type:decimal}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#p{list-style-type:decimal}#c{list-style-type:none}#c{list-style-type:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{list-style-type:decimal}</style><div id=p><div id=c>c</div></div>", "p c");
    lays("<ul id=u><li id=l>x</li></ul><ol id=o><li id=m>y</li></ol><div id=c>c</div>");
    EQ_MSG(WE_LIST_DISC, (int)el("u")->list_style, "UA ul is disc");
    EQ_MSG(WE_LIST_DISC, (int)el("l")->list_style, "li inherits ul disc");
    EQ_MSG(WE_LIST_DECIMAL, (int)el("o")->list_style, "UA ol is decimal");
    EQ_MSG(WE_LIST_DECIMAL, (int)el("m")->list_style, "li inherits ol decimal");
    /* Lot 149: undeclared div follows CSS disc (root default fix) */
    EQ_MSG(WE_LIST_DISC, (int)el("c")->list_style, "undeclared div follows CSS disc");
    lays("<style>#m{list-style-type:decimal}#m{list-style-type:initial}</style>"
         "<ol id=o><li id=m>x</li></ol>");
    EQ_MSG(WE_LIST_DECIMAL, (int)el("o")->list_style, "ol UA stays decimal");
    EQ_MSG(WE_LIST_DISC, (int)el("m")->list_style, "li under ol with initial is disc");
    EQ_MSG(1, text_item_count(&g_doc, "*"), "li with initial paints a disc marker");
    EQ_MSG(0, text_item_count(&g_doc, "1."), "li with initial does not paint a decimal marker");
}

static void test_l148_font_variant(void) {
    same_style("<style>#c{font-variant:small-caps}#c{font-variant:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{font-variant:small-caps}#c{font-variant:normal}#c{font-variant:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{font-variant:small-caps}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#p{font-variant:small-caps}#c{font-variant:normal}#c{font-variant:unset}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{font-variant:small-caps}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#c{font-variant-caps:small-caps}#c{font-variant-caps:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
}

static void test_l148_overflow_wrap(void) {
    same_style("<style>#c{overflow-wrap:break-word}#c{overflow-wrap:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{overflow-wrap:anywhere}#c{overflow-wrap:normal}#c{overflow-wrap:revert}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{overflow-wrap:anywhere}</style><div id=p><div id=c>c</div></div>", "p c");
    same_style("<style>#c{word-wrap:break-word}#c{word-wrap:initial}</style><div id=c>c</div>",
               "<div id=c>c</div>", "c");
    same_style("<style>#p{word-wrap:anywhere}#c{word-wrap:normal}#c{word-wrap:inherit}</style>"
               "<div id=p><div id=c>c</div></div>",
               "<style>#p{overflow-wrap:anywhere}</style><div id=p><div id=c>c</div></div>", "p c");
}

static void test_l148_copy_isolation(void) {
    lays("<style>#p{word-break:break-all;tab-size:16;list-style-type:decimal;"
         "font-variant:small-caps;overflow-wrap:anywhere}"
         "#c{tab-size:4;list-style-type:none;font-variant:normal;overflow-wrap:normal;"
         "word-break:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(1, (int)el("c")->break_all, "word-break inherit copies break_all");
    EQ_MSG(32, (int)el("c")->tab_px, "word-break inherit does not copy tab-size");
    EQ_MSG(WE_LIST_NONE, (int)el("c")->list_style, "word-break inherit does not copy list-style-type");
    EQ_MSG(0, (int)el("c")->small_caps, "word-break inherit does not copy font-variant");
    EQ_MSG(WE_WRAP_NORMAL, (int)el("c")->break_word, "word-break inherit does not copy overflow-wrap");
    lays("<style>#p{word-break:break-all;tab-size:16;overflow-wrap:anywhere}"
         "#c{word-break:normal;overflow-wrap:normal;tab-size:inherit}</style>"
         "<div id=p><div id=c>c</div></div>");
    EQ_MSG(128, (int)el("c")->tab_px, "tab-size inherit copies tab_px");
    EQ_MSG(0, (int)el("c")->break_all, "tab-size inherit does not copy word-break");
    EQ_MSG(WE_WRAP_NORMAL, (int)el("c")->break_word, "tab-size inherit does not copy overflow-wrap");
}

static void test_l148_inspect(void) {
    lays("<style>#a{word-break:break-all;tab-size:16;list-style-type:decimal;"
         "overflow-wrap:anywhere}</style><div id=a>a</div>");
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " wb 1 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " ts 128 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " lst 2 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " fv 0 "));
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " ow 2 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " wb 1 ") < strstr(insp("a"), " font100 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " ts 128 ") < strstr(insp("a"), " font100 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " lst 2 ") < strstr(insp("a"), " font100 "));
    TEST_ASSERT_TRUE(strstr(insp("a"), " ow 2 ") < strstr(insp("a"), " font100 "));
    /* root inspect oracle of lot 117 still holds */
    lays("<body style='margin:0'><div id=a style='font-size:13.5px;line-height:1.5'>a</div></body>");
    TEST_ASSERT_NOT_NULL(strstr(insp("a"), " font100 1350 lh100 2025\n"));
}

static void test_l148_table_section(void) {
    lays("<table id=o><tr><td id=c><table id=i><tr><td>x</td></tr></table></td></tr></table>");
    EQ_MSG(0, diag_count(&g_doc, "table child refused"), "table in td is allowed");
    TEST_ASSERT_TRUE(el("i")->w > 0);
    /* Lots 148-149 refused these (0x0); Lot 150 closes the outer table
     * as an HTML parser does: the inner one follows it */
    lays("<table id=o><table id=i><tr><td>x</td></tr></table></table>");
    EQ_MSG(0, diag_count(&g_doc, "table child refused"), "direct table child is no longer refused");
    TEST_ASSERT_TRUE(el("i")->w > 0);
    EQ_MSG(el("o")->parent, el("i")->parent, "direct table child follows the outer table");
    lays("<table id=o><tbody><table id=i><tr><td>x</td></tr></table></tbody></table>");
    EQ_MSG(0, diag_count(&g_doc, "table child refused"), "table under tbody is no longer refused");
    TEST_ASSERT_TRUE(el("i")->w > 0);
    EQ_MSG(el("o")->parent, el("i")->parent, "table under tbody follows the outer table");
    lays("<table id=o><thead><table id=i><tr><td>x</td></tr></table></thead></table>");
    EQ_MSG(0, diag_count(&g_doc, "table child refused"), "table under thead is no longer refused");
    TEST_ASSERT_TRUE(el("i")->w > 0);
    EQ_MSG(el("o")->parent, el("i")->parent, "table under thead follows the outer table");
}

static void test_l148_revert_layer(void) {
    /* @layer revert-layer restamps the previous layer. The snapshot
     * at the start of a layer uses WE_WIDE3_ALL (line 6437). */
    same_style("<style>@layer a{#w{word-break:break-all}} @layer b{#w{word-break:normal;word-break:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>#w{word-break:break-all}</style><div id=w>w</div>", "w");
    same_style("<style>@layer a{#w{tab-size:16}} @layer b{#w{tab-size:4;tab-size:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>#w{tab-size:16}</style><div id=w>w</div>", "w");
    same_style("<style>@layer a{#w{list-style-type:decimal}} @layer b{#w{list-style-type:none;list-style-type:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>#w{list-style-type:decimal}</style><div id=w>w</div>", "w");
    same_style("<style>@layer a{#w{overflow-wrap:anywhere}} @layer b{#w{overflow-wrap:normal;overflow-wrap:revert-layer}}</style>"
               "<div id=w>w</div>",
               "<style>#w{overflow-wrap:anywhere}</style><div id=w>w</div>", "w");
    /* unlayered revert-layer has no layer to revert to (UA / initial). */
    same_style("<style>#i{word-break:break-all}#i{word-break:revert-layer}</style><div id=i>i</div>",
               "<div id=i>i</div>", "i");
    /* style-attribute revert-layer reads the end-of-rules snapshot
     * (WE_LAYERS_MAX + 2, line 6442). */
    same_style("<style>#z{word-break:break-all}</style>"
               "<div id=z style=\"word-break:normal;word-break:revert-layer\">z</div>",
               "<style>#z{word-break:break-all}</style><div id=z>z</div>", "z");
}

static void test_l148_offmap_probes(void) {
    lays("<style>#c{text-shadow:1px 1px black}#c{text-shadow:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->tshadow_count, "text-shadow still refused");
    EQ_MSG(1, diag_count(&g_doc, "text-shadow refused"), "text-shadow refused");
    lays("<style>#c{caption-side:bottom}#c{caption-side:initial}</style><div id=c>c</div>");
    EQ_MSG(1, (int)el("c")->caption_bottom, "caption-side still refused");
    EQ_MSG(1, diag_count(&g_doc, "caption side refused"), "caption side refused");
}

int main(void) {
    unity_init();
    RUN_TEST(test_l148_word_break);
    RUN_TEST(test_l148_tab_size);
    RUN_TEST(test_l148_list_style_type);
    RUN_TEST(test_l148_font_variant);
    RUN_TEST(test_l148_overflow_wrap);
    RUN_TEST(test_l148_copy_isolation);
    RUN_TEST(test_l148_inspect);
    RUN_TEST(test_l148_table_section);
    RUN_TEST(test_l148_revert_layer);
    RUN_TEST(test_l148_offmap_probes);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed ? 1 : 0;
}
