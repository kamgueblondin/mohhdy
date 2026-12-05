/* Lot 136 (US-031): HTML foster parenting of parasite content in a table.
 *
 * A text node, a div, a form or a span that is a child of an HTML table,
 * section or row was a 0x0 box ("table child refused" / "table cell
 * refused"). A form around a row also hid the cell (table height 0).
 * They are now moved in the box tree to immediately before the nearest
 * HTML table, in document order. Table-part descendants of a stray
 * (a tr inside a form) are lifted into the table first. A table directly
 * in a table is still refused. CSS display:table wrapping is unchanged.
 */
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

static int refused(const we_doc_t *d) {
    return diag_count(d, "table child refused") + diag_count(d, "table cell refused");
}

static int anon_count(const we_doc_t *d, int display) {
    int i, c = 0;
    for (i = (int)d->source_nodes; i < (int)d->nnodes; i++)
        if (d->nodes[i].display == display) c++;
    return c;
}

static int text_x(const we_doc_t *d, const char *t) {
    uint32_t i;
    for (i = 0; i < d->nitems; i++)
        if (d->items[i].kind == OS_FB_WEB_TEXT && !strcmp(d->items[i].text, t)) return d->items[i].x;
    return -1000;
}
static int text_y(const we_doc_t *d, const char *t) {
    uint32_t i;
    for (i = 0; i < d->nitems; i++)
        if (d->items[i].kind == OS_FB_WEB_TEXT && !strcmp(d->items[i].text, t)) return d->items[i].y;
    return -1000;
}

static int box_before(const char *a, const char *b) {
    int ia = we_find_id(&g_doc, a), ib = we_find_id(&g_doc, b), p, c;
    if (ia < 0 || ib < 0) return 0;
    p = g_doc.nodes[ib].parent;
    if (g_doc.nodes[ia].parent != p) return 0;
    for (c = g_doc.nodes[p].first; c >= 0; c = g_doc.nodes[c].next) {
        if (c == ia) return 1;
        if (c == ib) return 0;
    }
    return 0;
}


/* last must be the last child reached by first/next; every child's parent
 * must point back, and every node with a parent must sit in that list. */
static int tree_ok(const we_doc_t *d, const char *who) {
    int i, c, n, last, p;
    for (i = 0; i < (int)d->nnodes; i++) {
        last = -1;
        n = 0;
        for (c = d->nodes[i].first; c >= 0; c = d->nodes[c].next) {
            if (c >= (int)d->nnodes) {
                printf("  %s: node %d child %d out of range\n", who, i, c);
                return 0;
            }
            if (d->nodes[c].parent != i) {
                printf("  %s: node %d child %d parent %d\n", who, i, c, d->nodes[c].parent);
                return 0;
            }
            last = c;
            if (++n > (int)d->nnodes) {
                printf("  %s: node %d child cycle\n", who, i);
                return 0;
            }
        }
        if (d->nodes[i].last != last) {
            printf("  %s: node %d last %d, walk ends at %d\n", who, i, d->nodes[i].last, last);
            return 0;
        }
    }
    for (i = 0; i < (int)d->nnodes; i++) {
        p = d->nodes[i].parent;
        if (p < 0) continue;
        if (p >= (int)d->nnodes) {
            printf("  %s: node %d parent %d out of range\n", who, i, p);
            return 0;
        }
        n = 0;
        for (c = d->nodes[p].first; c >= 0; c = d->nodes[c].next) {
            if (c == i) break;
            if (++n > (int)d->nnodes) {
                printf("  %s: node %d parent %d cycle\n", who, i, p);
                return 0;
            }
        }
        if (c != i) {
            printf("  %s: node %d missing from parent %d list\n", who, i, p);
            return 0;
        }
    }
    return 1;
}

static void check_tree(const char *html, const char *who) {
    lays(html);
    EQ_MSG(1, tree_ok(&g_doc, who), who);
    TEST_ASSERT_EQUAL(0, we_style(&g_doc));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
    EQ_MSG(1, tree_ok(&g_doc, who), who);
}

static void test_l136_text(void) {
    lays("<div id=w>before<table id=t>x<tr><td id=a>a</td></tr></table>after</div>");
    EQ_MSG(0, refused(&g_doc), "no refuse");
    EQ_MSG(0, anon_count(&g_doc, WE_DISP_CELL) + anon_count(&g_doc, WE_DISP_ROW), "no wrap");
    EQ_MSG(48, text_x(&g_doc, "x"), "x after before");
    EQ_MSG(1, text_y(&g_doc, "x"), "x first line");
    XY("t", 0, 10, 640, 10);
    XY("a", 0, 10, 640, 10);
    EQ_MSG(21, text_y(&g_doc, "after"), "after below");
    EQ_MSG(1, g_doc.spliced, "spliced");
}

static void test_l136_div(void) {
    lays("<div id=w><table id=t><div id=x>d</div><tr><td id=a>a</td></tr></table></div>");
    EQ_MSG(0, refused(&g_doc), "no refuse");
    EQ_MSG(0, anon_count(&g_doc, WE_DISP_CELL) + anon_count(&g_doc, WE_DISP_ROW), "no wrap");
    XY("x", 0, 0, 640, 10);
    XY("t", 0, 10, 640, 10);
    XY("a", 0, 10, 640, 10);
    EQ_MSG(1, box_before("x", "t"), "div before the table");
}

static void test_l136_section(void) {
    lays("<div id=w><table id=t><tbody id=s><div id=x>d</div><tr><td id=a>a</td></tr></tbody></table></div>");
    EQ_MSG(0, refused(&g_doc), "no refuse");
    XY("x", 0, 0, 640, 10);
    XY("t", 0, 10, 640, 10);
    EQ_MSG(1, box_before("x", "t"), "section div before the table");
}

static void test_l136_span(void) {
    lays("<div id=w>before<table id=t><tr><span id=x>s</span><td id=a>a</td></tr></table></div>");
    EQ_MSG(0, refused(&g_doc), "no refuse");
    EQ_MSG(48, text_x(&g_doc, "s"), "s after before");
    EQ_MSG(1, text_y(&g_doc, "s"), "s first line");
    XY("t", 0, 10, 640, 10);
    EQ_MSG(1, box_before("x", "t"), "span before the table");
}

static void test_l136_form(void) {
    lays("<div id=w><table id=t><form id=f><tr><td id=a>a</td></tr></form></table></div>");
    EQ_MSG(0, refused(&g_doc), "no refuse");
    XY("a", 0, 0, 640, 10);
    XY("t", 0, 0, 640, 10);
    EQ_MSG(1, box_before("f", "t"), "form before the table");
    EQ_MSG(el("t")->parent, el("f")->parent, "same parent");
    EQ_MSG(0, el("a")->parent == el("f")->parent ? 1 : 0, "the row is not in the form");
}

static void test_l136_mix(void) {
    lays("<div id=w><p id=p>P</p><table id=t><div id=x>hello</div><tr><td id=a>cell</td></tr>"
         "<div id=y>tail</div></table><p id=q>Q</p></div>");
    EQ_MSG(0, refused(&g_doc), "no refuse");
    XY("p", 0, 8, 640, 10);
    XY("x", 0, 26, 640, 10);
    XY("y", 0, 36, 640, 10);
    XY("t", 0, 46, 640, 10);
    XY("a", 0, 46, 640, 10);
    XY("q", 0, 64, 640, 10);
    EQ_MSG(1, box_before("x", "t") && box_before("y", "t") && box_before("x", "y") ? 1 : 0,
           "x then y then the table");
}

static void test_l136_two_tables(void) {
    lays("<div id=w><table id=t><div id=x>x</div><tr><td id=a>a</td></tr></table>"
         "<table id=u><div id=y>y</div><tr><td id=b>b</td></tr></table></div>");
    EQ_MSG(0, refused(&g_doc), "no refuse");
    EQ_MSG(1, box_before("x", "t"), "x before t");
    EQ_MSG(1, box_before("y", "u"), "y before u");
    EQ_MSG(1, el("x")->y < el("t")->y ? 1 : 0, "x above t");
    EQ_MSG(1, el("y")->y < el("u")->y ? 1 : 0, "y above u");
    EQ_MSG(1, el("a")->w > 0 && el("b")->w > 0 ? 1 : 0, "both cells kept");
}

/* Lots 136-149 kept this table refused (0x0); Lot 150 takes the HTML
 * parser rule (the inner table closes the outer one and follows it) */
static void test_l136_nested_table_stays_refused(void) {
    lays("<table id=t><table id=i><tr><td id=a>a</td></tr></table></table>");
    EQ_MSG(0, diag_count(&g_doc, "table child refused"), "no longer refused");
    EQ_MSG(1, box_before("t", "i"), "inner after outer");
    EQ_MSG(1, el("i")->w > 0 && el("i")->h > 0 ? 1 : 0, "inner laid out");
    EQ_MSG(1, el("a")->w > 0 && el("a")->h > 0 ? 1 : 0, "cell laid out");
}

static void test_l136_css_unchanged(void) {
    lays("<div id=t style='display:table'><table id=i><tr><td id=a>a</td></tr></table></div>");
    EQ_MSG(0, refused(&g_doc), "css table");
    EQ_MSG(1, anon_count(&g_doc, WE_DISP_CELL), "anon cell");
    EQ_MSG(1, anon_count(&g_doc, WE_DISP_ROW), "anon row");
}

static void test_l136_clean(void) {
    lays("<table id=t><tr><td id=a>a</td></tr></table>");
    EQ_MSG(0, refused(&g_doc), "clean");
    EQ_MSG(0, g_doc.spliced, "not spliced");
    EQ_MSG(g_doc.source_nodes, g_doc.nnodes, "no extra node");
    XY("a", 0, 0, 640, 10);
}

static void test_l136_restyle(void) {
    const char *html = "<div id=w><table id=t><div id=x>d</div><tr><td id=a>a</td></tr></table></div>";
    int k;
    lays(html);
    for (k = 0; k < 3; k++) {
        TEST_ASSERT_EQUAL(0, we_style(&g_doc));
        TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
        EQ_MSG(0, refused(&g_doc), "restyle no refuse");
        XY("x", 0, 0, 640, 10);
        XY("t", 0, 10, 640, 10);
        XY("a", 0, 10, 640, 10);
        EQ_MSG(1, box_before("x", "t"), "still before");
    }
}


static void test_l136_box_tree_links(void) {
    /* Lot 136: after foster parenting, last is the last child on the
     * first/next walk, and parent is consistent. This kills last-pointer
     * mutants that leave the box tree with a stale or wrong last. */
    check_tree("<table id=t><div id=x>d</div><tr><td id=a>a</td></tr></table>", "div");
    check_tree("<table id=t>x<tr><td id=a>a</td></tr></table>", "text");
    check_tree("<table id=t><form id=f><tr><td id=a>a</td></tr></form></table>", "form");
    check_tree("<p>p</p><table id=t><div id=x>x</div><tr><td id=a>a</td></tr><div id=y>y</div></table><p>q</p>", "mix");
    check_tree("<table id=t><div id=x>x</div><tr><td id=a>a</td></tr></table><table id=u><span id=y>y</span><tr><td id=b>b</td></tr></table>", "two");
    check_tree("<table id=t><tr><td id=a>a</td></tr></table>", "clean");
    check_tree("<table id=t><form id=f><div id=x>x</div><tr><td id=a>a</td></tr></form></table>", "form-div");
}

int main(void) {
    unity_init();
    RUN_TEST(test_l136_text);
    RUN_TEST(test_l136_div);
    RUN_TEST(test_l136_section);
    RUN_TEST(test_l136_span);
    RUN_TEST(test_l136_form);
    RUN_TEST(test_l136_mix);
    RUN_TEST(test_l136_two_tables);
    RUN_TEST(test_l136_nested_table_stays_refused);
    RUN_TEST(test_l136_css_unchanged);
    RUN_TEST(test_l136_clean);
    RUN_TEST(test_l136_restyle);
    RUN_TEST(test_l136_box_tree_links);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
