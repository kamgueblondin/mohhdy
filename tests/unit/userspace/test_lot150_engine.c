/* Lot 150 (US-031): a table element whose parent is an HTML table,
 * section (tbody, thead, tfoot) or row is no longer a 0x0 "table child
 * refused" box. As an HTML parser does (a table start tag in table
 * context closes the open table), the box tree places it immediately
 * after the outer table: several keep source order, one nested in a
 * moved one follows it in turn, a table in a cell or a caption stays,
 * and content fostered out of the inner table goes before the inner
 * table (after the outer one). The DOM lists are untouched (unsplice
 * restores them): a second style pass gives the same geometry. Rows
 * that follow the inner table in the source stay in the outer table (a
 * parser would turn them into body text): that difference is kept and
 * documented in docs/lot150_plan.md. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "webeng.h"

#define EQ_MSG(e, a, m) do { int e_ = (int)(e), a_ = (int)(a); \
    if (e_ != a_) printf("  %s: expected %d, got %d\n", (m), e_, a_); \
    TEST_ASSERT_EQUAL(e_, a_); } while (0)

static we_doc_t g_doc;
static we_forms_t g_forms;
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

static int idx(const char *id) { return we_find_id(&g_doc, id); }

static void same_parent_order(const char *const *ids, int n) {
    int k;
    for (k = 0; k + 1 < n; k++) {
        if (!box_before(ids[k], ids[k + 1])) printf("  order: %s not before %s\n", ids[k], ids[k + 1]);
        TEST_ASSERT_TRUE(box_before(ids[k], ids[k + 1]));
    }
}

static void test_l150_direct_child(void) {
    static const char *const order[] = { "t", "i", "p" };
    lays("<body style='margin:0'><table id=t><tr><td id=c>outer</td></tr><table id=i><tr><td id=a>inner</td></tr></table></table><p id=p>after</p></body>");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, tree_ok(&g_doc, "direct"), "tree consistent");
    same_parent_order(order, 3);
    EQ_MSG(0, anon_count(&g_doc, WE_DISP_CELL) + anon_count(&g_doc, WE_DISP_ROW), "no anonymous box");
    EQ_MSG(1, el("c")->w > 0 && el("a")->w > 0 ? 1 : 0, "both cells laid out");
    EQ_MSG(1, el("i")->y >= el("t")->y + el("t")->h ? 1 : 0, "inner below outer");
    EQ_MSG(1, el("p")->y >= el("i")->y + el("i")->h ? 1 : 0, "p below inner");
    EQ_MSG(1, text_y(&g_doc, "inner") > text_y(&g_doc, "outer") ? 1 : 0, "inner text painted below");
}

static void test_l150_in_sections_and_rows(void) {
    lays("<table id=t><tbody id=b><tr><td>x</td></tr><table id=i><tr><td id=a>a</td></tr></table></tbody></table>");
    EQ_MSG(0, refused(&g_doc), "tbody: nothing refused");
    EQ_MSG(1, box_before("t", "i"), "tbody: after the table, not the section");
    lays("<table id=t><tfoot><table id=i><tr><td id=a>a</td></tr></table></tfoot></table>");
    EQ_MSG(0, refused(&g_doc), "tfoot: nothing refused");
    EQ_MSG(1, box_before("t", "i"), "tfoot: after the table");
    lays("<table id=t><tr id=r><td>x</td><table id=i><tr><td id=a>a</td></tr></table></tr></table>");
    EQ_MSG(0, refused(&g_doc), "row: nothing refused");
    EQ_MSG(1, box_before("t", "i"), "row: after the table");
    EQ_MSG(1, el("a")->w > 0 ? 1 : 0, "row: cell laid out");
    EQ_MSG(1, tree_ok(&g_doc, "row"), "row: tree consistent");
}

static void test_l150_several_keep_order(void) {
    static const char *const order[] = { "t", "i1", "i2", "i3", "z" };
    lays("<div id=w><table id=t><table id=i1><tr><td>1</td></tr></table><tbody><table id=i2><tr><td>2</td></tr></table></tbody>"
         "<table id=i3><tr><td>3</td></tr></table></table><span id=z>z</span></div>");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    same_parent_order(order, 5);
    EQ_MSG(idx("w"), el("i2")->parent, "all in the outer table's parent");
    EQ_MSG(1, el("i1")->y < el("i2")->y && el("i2")->y < el("i3")->y ? 1 : 0, "stacked in source order");
    EQ_MSG(1, tree_ok(&g_doc, "several"), "tree consistent");
}

static void test_l150_nested_in_moved(void) {
    static const char *const order[] = { "t", "i", "j", "k" };
    lays("<table id=t><table id=i><table id=j><tr><td>j</td></tr></table><tr><td>i</td></tr></table>"
         "<table id=k><tr><td>k</td></tr></table></table>");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    same_parent_order(order, 4);
    EQ_MSG(1, el("j")->w > 0 && el("k")->w > 0 ? 1 : 0, "all laid out");
    EQ_MSG(1, tree_ok(&g_doc, "chain"), "tree consistent");
}

static void test_l150_cell_and_caption_stay(void) {
    lays("<table id=t><caption><table id=cap><tr><td>c</td></tr></table></caption><tr><td id=c>"
         "<table id=i><tr><td id=a>a</td></tr></table></td></tr></table>");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(idx("c"), el("i")->parent, "a table in a cell stays in the cell");
    EQ_MSG(1, el("cap")->parent != el("t")->parent ? 1 : 0, "a table in a caption stays in the caption");
    EQ_MSG(1, el("a")->x >= el("c")->x && el("a")->y >= el("c")->y ? 1 : 0, "inner cell inside the outer cell");
}

static void test_l150_foster_into_inner(void) {
    static const char *const order[] = { "t", "x", "i" };
    lays("<table id=t><table id=i><div id=x>stray</div><tr><td>a</td></tr></table></table>");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    same_parent_order(order, 3);       /* the div goes before the inner table, after the outer one */
    EQ_MSG(1, el("x")->w > 0 ? 1 : 0, "stray laid out");
    EQ_MSG(1, tree_ok(&g_doc, "foster"), "tree consistent");
}

static void test_l150_hidden_and_restyle(void) {
    int y1, h1;
    lays("<table id=t><table id=n style='display:none'><tr><td>n</td></tr></table><table id=i><tr><td id=a>a</td></tr></table></table>");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, box_before("t", "i"), "visible inner after the outer");
    EQ_MSG(0, el("n")->w, "hidden one has no box");
    y1 = el("a")->y;
    h1 = el("i")->h;
    /* the DOM lists come back for the next style pass: same result */
    TEST_ASSERT_EQUAL(0, we_style(&g_doc));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
    EQ_MSG(y1, el("a")->y, "same cell y after a second pass");
    EQ_MSG(h1, el("i")->h, "same inner height after a second pass");
    EQ_MSG(1, tree_ok(&g_doc, "restyle"), "tree consistent");
}

int main(void) {
    unity_init();
    RUN_TEST(test_l150_direct_child);
    RUN_TEST(test_l150_in_sections_and_rows);
    RUN_TEST(test_l150_several_keep_order);
    RUN_TEST(test_l150_nested_in_moved);
    RUN_TEST(test_l150_cell_and_caption_stay);
    RUN_TEST(test_l150_foster_into_inner);
    RUN_TEST(test_l150_hidden_and_restyle);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
