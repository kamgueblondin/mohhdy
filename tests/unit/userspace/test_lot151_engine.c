/* Lot 151 (US-031): the outer table ends where a nested table starts.
 * Lot 150 placed a table found directly in a table, section or row after
 * the outer table but kept the rows that follow it in the outer table.
 * An HTML parser closes the outer table at the inner table's start tag:
 * what follows (later cells of the row, later rows, later sections) is
 * parsed in body context, where the table part tags are dropped and
 * their content (text, inline and block elements, other tables) goes
 * after the inner table, in source order. These host tests pin that box
 * tree (the DOM lists stay untouched: a second style pass gives the same
 * geometry), with the expected parser placement written from the WHATWG
 * "in table" and "in body" insertion modes. */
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

static int below(const char *t, const char *id) {
    int y = text_y(&g_doc, t);
    return y >= el(id)->y + el(id)->h;
}

static int text_x(const char *t) {
    uint32_t i;
    for (i = 0; i < g_doc.nitems; i++)
        if (g_doc.items[i].kind == OS_FB_WEB_TEXT && !strcmp(g_doc.items[i].text, t)) return g_doc.items[i].x;
    return -1000;
}

static int text_parent(const char *t) {
    uint32_t i;
    for (i = 0; i < g_doc.nnodes; i++)
        if (g_doc.nodes[i].is_text && g_doc.nodes[i].text_len == strlen(t) &&
            !memcmp(g_doc.pool + g_doc.nodes[i].text_off, t, strlen(t))) return g_doc.nodes[i].parent;
    return -2;
}

static void test_l151_rows_after_inner(void) {
    int b;
    lays("<body id=body style='margin:0'><table id=t><tr><td>outer</td></tr><table id=i><tr><td>inner</td></tr></table>"
         "<tr id=r><td id=c>after</td></tr></table><p id=p>para</p></body>");
    b = idx("body");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, tree_ok(&g_doc, "rows after"), "tree consistent");
    EQ_MSG(b, el("i")->parent, "inner table is a body child");
    EQ_MSG(-1, el("r")->parent, "the row tag is dropped from the box tree");
    EQ_MSG(-1, el("c")->parent, "the cell tag is dropped from the box tree");
    EQ_MSG(b, text_parent("after"), "the row text is body content");
    EQ_MSG(1, below("after", "i"), "row text painted below the inner table");
    EQ_MSG(1, text_y(&g_doc, "after") < el("p")->y ? 1 : 0, "row text above the next paragraph");
    EQ_MSG(1, el("t")->y + el("t")->h <= el("i")->y ? 1 : 0, "outer table ends above the inner table");
    EQ_MSG(1, text_y(&g_doc, "outer") < text_y(&g_doc, "inner") ? 1 : 0, "source order kept");
}

static void test_l151_cells_after_in_row(void) {
    int b;
    lays("<body id=body style='margin:0'><table id=t><tr id=r><td>x</td><table id=i><tr><td>in</td></tr></table>"
         "<td id=c2>yy</td><td>ww</td></tr><tr><td>zz</td></tr></table></body>");
    b = idx("body");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, tree_ok(&g_doc, "cells"), "tree consistent");
    EQ_MSG(b, el("i")->parent, "inner after the outer table");
    EQ_MSG(1, el("r")->parent >= 0 ? 1 : 0, "the row holding the inner table stays in the outer table");
    EQ_MSG(-1, el("c2")->parent, "later cell tag dropped");
    EQ_MSG(1, below("yy", "i") && below("zz", "i") ? 1 : 0, "later cells and rows below the inner table");
    EQ_MSG(text_y(&g_doc, "yy"), text_y(&g_doc, "ww"), "the later cells of the row run on one line");
    EQ_MSG(1, text_y(&g_doc, "zz") >= text_y(&g_doc, "yy") ? 1 : 0, "the later row follows");
    EQ_MSG(1, text_y(&g_doc, "x") < el("i")->y ? 1 : 0, "the first cell stays above");
}

static void test_l151_later_sections(void) {
    int b;
    lays("<body id=body style='margin:0'><table id=t><tbody id=b1><tr><td>a</td></tr><table id=i><tr><td>in</td></tr></table>"
         "<tr><td>b</td></tr></tbody><tfoot id=f><tr><td>foot</td></tr></tfoot><caption id=cap>cap</caption></table></body>");
    b = idx("body");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, tree_ok(&g_doc, "sections"), "tree consistent");
    EQ_MSG(idx("t"), el("b1")->parent, "the open section stays in the outer table");
    EQ_MSG(-1, el("f")->parent, "a later section tag is dropped");
    EQ_MSG(-1, el("cap")->parent, "a later caption tag is dropped");
    EQ_MSG(b, text_parent("foot"), "later section text is body content");
    EQ_MSG(b, text_parent("cap"), "later caption text is body content");
    EQ_MSG(1, below("b", "i") && below("foot", "i") && below("cap", "i") ? 1 : 0, "all below the inner table");
    EQ_MSG(1, text_y(&g_doc, "a") < el("i")->y ? 1 : 0, "the first row stays above");
}

static void test_l151_table_among_trailing(void) {
    static const char *const order[] = { "t", "i", "j" };
    int b;
    lays("<body id=body style='margin:0'><table id=t><tr><td>o</td></tr><table id=i><tr><td>in</td></tr></table>"
         "<tr><td>mid</td></tr><table id=j><tr><td>jj</td></tr><tr><td>j2</td></tr></table></table></body>");
    b = idx("body");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, tree_ok(&g_doc, "second"), "tree consistent");
    same_parent_order(order, 3);
    EQ_MSG(b, el("j")->parent, "the second table is a body child");
    EQ_MSG(1, below("mid", "i") ? 1 : 0, "text between the tables below the first");
    EQ_MSG(1, text_y(&g_doc, "mid") < el("j")->y ? 1 : 0, "text between the tables above the second");
    EQ_MSG(1, text_y(&g_doc, "j2") > text_y(&g_doc, "jj") ? 1 : 0, "the second table keeps its own rows");
}

static void test_l151_blocks_and_inlines(void) {
    int b;
    lays("<body id=body style='margin:0'><table id=t><tr><td>o</td></tr><table id=i><tr><td>in</td></tr></table>"
         "<tr><td><div id=d>block</div><b id=bb>bold</b> tail</td></tr><tr><td><table id=k><tr><td>kk</td></tr></table></td></tr>"
         "</table></body>");
    b = idx("body");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, tree_ok(&g_doc, "blocks"), "tree consistent");
    EQ_MSG(b, el("d")->parent, "a div in a later cell is a body child");
    EQ_MSG(b, el("bb")->parent, "a b in a later cell is a body child");
    EQ_MSG(b, el("k")->parent, "a table in a later cell is a body child");
    EQ_MSG(1, el("d")->y >= el("i")->y + el("i")->h ? 1 : 0, "div below the inner table");
    EQ_MSG(1, el("d")->w > 0 ? 1 : 0, "div laid out");
    EQ_MSG(1, text_y(&g_doc, "bold") >= el("d")->y + el("d")->h ? 1 : 0, "inline after the div");
    EQ_MSG(1, el("k")->y > text_y(&g_doc, "bold") ? 1 : 0, "table after the inline content");
}

static void test_l151_chain_order(void) {
    lays("<body style='margin:0'><table id=t><tr><td>O1</td></tr><table id=a><tr><td>A1</td></tr><table id=c><tr><td>C1</td></tr></table>"
         "<tr><td>A2</td></tr></table><tr><td>O2</td></tr></table></body>");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, tree_ok(&g_doc, "chain"), "tree consistent");
    EQ_MSG(1, text_y(&g_doc, "O1") < text_y(&g_doc, "A1") ? 1 : 0, "outer then a");
    EQ_MSG(1, text_y(&g_doc, "A1") < text_y(&g_doc, "C1") ? 1 : 0, "a then c");
    EQ_MSG(1, below("A2", "c") ? 1 : 0, "the rest of a after c");
    /* both are inline body text now: one line, as a parser makes "A2O2" */
    EQ_MSG(text_y(&g_doc, "A2"), text_y(&g_doc, "O2"), "the two rests share a line");
    EQ_MSG(1, text_x("A2") < text_x("O2") ? 1 : 0, "the rest of a before the rest of the outer table");
}

static void test_l151_hidden_inner_closes(void) {
    int b;
    lays("<body id=body style='margin:0'><table id=t><tr><td>o</td></tr><table id=n style='display:none'><tr><td>n</td></tr></table>"
         "<tr><td>after</td></tr></table></body>");
    b = idx("body");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, tree_ok(&g_doc, "hidden"), "tree consistent");
    EQ_MSG(0, el("n")->w, "hidden one has no box");
    EQ_MSG(b, text_parent("after"), "a hidden inner table still closes the outer table");
    EQ_MSG(1, text_y(&g_doc, "after") > text_y(&g_doc, "o") ? 1 : 0, "row text below the outer table");
}

static void test_l151_cell_inner_unchanged(void) {
    lays("<body style='margin:0'><table id=t><tr><td id=c><table id=i><tr><td>in</td></tr></table></td><td id=c2>next</td></tr>"
         "<tr id=r2><td>row2</td></tr></table></body>");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(idx("c"), el("i")->parent, "a table in a cell stays");
    EQ_MSG(idx("r2") >= 0 && el("r2")->parent >= 0 ? 1 : 0, 1, "later rows stay in the table");
    EQ_MSG(el("c")->y, el("c2")->y, "cells on one row");
}

static void test_l151_restyle_same(void) {
    int y1, y2, h1;
    lays("<body style='margin:0'><table id=t><tr><td>o</td></tr><table id=i><tr><td id=a>in</td></tr></table>"
         "<tr id=r><td>after</td></tr><tr><td>more</td></tr></table><p id=p>p</p></body>");
    y1 = text_y(&g_doc, "after");
    y2 = el("p")->y;
    h1 = el("i")->h;
    TEST_ASSERT_EQUAL(0, we_style(&g_doc));
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
    EQ_MSG(1, tree_ok(&g_doc, "restyle"), "tree consistent");
    EQ_MSG(y1, text_y(&g_doc, "after"), "same text y after a second pass");
    EQ_MSG(y2, el("p")->y, "same p y after a second pass");
    EQ_MSG(h1, el("i")->h, "same inner height after a second pass");
    /* the DOM is untouched: the row is still a child of its section */
    EQ_MSG(1, g_doc.dom_link[idx("r")][0] >= 0 ? 1 : 0, "the DOM keeps the row");
}

static void test_l151_many_rows_bounded(void) {
    static char html[24000];
    int k, n = 0;
    n += snprintf(html + n, sizeof(html) - (size_t)n, "<body style='margin:0'><table id=t><table id=i><tr><td>in</td></tr></table>");
    for (k = 0; k < 40; k++) n += snprintf(html + n, sizeof(html) - (size_t)n, "<tr><td>r%d</td></tr>", k);
    snprintf(html + n, sizeof(html) - (size_t)n, "</table></body>");
    lays(html);
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, tree_ok(&g_doc, "many"), "tree consistent");
    EQ_MSG(1, below("r0", "i") && below("r39", "i") ? 1 : 0, "every later row below the inner table");
}

/* the page the guest inspects in tests/scripts/test_qemu_lot151.py
 * (initrd_content/web/lot151.html): the outer table holds the first row
 * only; the inner table follows it, then the content of the two rows that
 * came after the inner table (body text now), then the div after. */
static char g_page[8 * 1024];
static void test_l151_initrd_page(void) {
    static const char *const pre[] = { "initrd_content/web/", "../initrd_content/web/", "../../initrd_content/web/",
                                       "../../../initrd_content/web/", 0 };
    char path[256];
    int i, n = -1;
    const char *order[] = { "o151", "i151", "t151", "u151", "f151" };
    for (i = 0; pre[i] && n < 0; i++) {
        FILE *f;
        snprintf(path, sizeof(path), "%slot151.html", pre[i]);
        f = fopen(path, "rb");
        if (!f) continue;
        n = (int)fread(g_page, 1, sizeof(g_page) - 1, f);
        fclose(f);
        g_page[n] = 0;
    }
    TEST_ASSERT_TRUE(n > 0);
    lays(g_page);
    EQ_MSG(0, refused(&g_doc), "nothing refused on the initrd page");
    EQ_MSG(1, tree_ok(&g_doc, "initrd page"), "tree consistent");
    for (i = 0; i < 5; i++) EQ_MSG(1, el(order[i])->w > 0 && el(order[i])->h > 0 ? 1 : 0, order[i]);
    for (i = 0; i + 1 < 5; i++)
        EQ_MSG(1, el(order[i + 1])->y >= el(order[i])->y + el(order[i])->h ? 1 : 0, order[i + 1]);
    /* one 10 px row: the rows after the inner table left the outer table */
    EQ_MSG(10, el("o151")->h, "outer table height is its first row");
    EQ_MSG(10, el("i151")->h, "inner table height");
    EQ_MSG(12, el("t151")->h, "first later row content");
    EQ_MSG(el("i151")->y + 10, el("t151")->y, "the later rows start under the inner table");
}

int main(void) {
    unity_init();
    RUN_TEST(test_l151_rows_after_inner);
    RUN_TEST(test_l151_cells_after_in_row);
    RUN_TEST(test_l151_later_sections);
    RUN_TEST(test_l151_table_among_trailing);
    RUN_TEST(test_l151_blocks_and_inlines);
    RUN_TEST(test_l151_chain_order);
    RUN_TEST(test_l151_hidden_inner_closes);
    RUN_TEST(test_l151_cell_inner_unchanged);
    RUN_TEST(test_l151_restyle_same);
    RUN_TEST(test_l151_many_rows_bounded);
    RUN_TEST(test_l151_initrd_page);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
