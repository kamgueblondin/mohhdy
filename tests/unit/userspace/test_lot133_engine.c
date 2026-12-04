/* Lot 133 (US-031): stray children of a plain table, and the white space
 * just before a closing tag.
 *
 * 1. CSS Tables 3 9.1.2. Lot 132 wrapped in anonymous rows and cells only
 * what came through a display: contents element. The stray children of a
 * plain table, section or row were refused ("table child refused", "table
 * cell refused") and the whole content vanished: a display: table with
 * table-cell children, <table><td><td>, <table><caption><td>, <tbody><td>,
 * text in a display: table-row. They are now wrapped the same way. Lot 136
 * moves a non-table DOM child of an HTML table, section or row to immediately
 * before the table (HTML foster parenting). A table directly in a table is
 * still refused (the parser would close the outer table).
 *
 * 2. A white space only text node just before the closing tag of an inline
 * box was lost (the parser leaves it pending on the element): in
 * <span><u>x</u> </span><u>y</u> the y touched the x. It is now a
 * collapsible space after the box's last word, or before its ::after box.
 *
 * The oracle of most tests is an equivalent page (explicit rows, or the
 * white space moved after the closing tag). Values follow
 * docs/lot133_plan.md. */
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

static void load(we_doc_t *d, we_forms_t *f, const char *html) {
    we_forms_init(f);
    we_set_forms(d, f);
    TEST_ASSERT_EQUAL(0, we_parse(d, html, (int)strlen(html)));
    TEST_ASSERT_EQUAL(0, we_style(d));
}

static void lay(we_doc_t *d, we_forms_t *f, const char *html) {
    load(d, f, html);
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

/* x and y of the painted text item with this text, -1000 when there is none */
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

/* page a against page b (the oracle): every id in the list has the same
 * box, and the display list and the page height are the same */
static void same_boxes(const char *a, const char *b, const char *ids) {
    char list[256], *id;
    lay(&g_doc, &g_forms, a);
    lay(&g_fresh, &g_forms2, b);
    strncpy(list, ids, sizeof(list) - 1); list[sizeof(list) - 1] = 0;
    for (id = strtok(list, " "); id; id = strtok(0, " ")) {
        const we_node_t *x = elo(&g_doc, id), *y = elo(&g_fresh, id);
        if (x->x != y->x || x->y != y->y || x->w != y->w || x->h != y->h)
            printf("  %s: %d %d %d %d against %d %d %d %d\n", id, x->x, x->y, x->w, x->h, y->x, y->y, y->w, y->h);
        TEST_ASSERT_TRUE(x->x == y->x && x->y == y->y && x->w == y->w && x->h == y->h);
        TEST_ASSERT_TRUE(x->w >= 0);
    }
    if (g_doc.nitems != g_fresh.nitems || memcmp(g_doc.items, g_fresh.items, g_doc.nitems * sizeof(g_doc.items[0])))
        printf("  painted items differ: %d against %d\n", (int)g_doc.nitems, (int)g_fresh.nitems);
    TEST_ASSERT_EQUAL(g_fresh.nitems, g_doc.nitems);
    TEST_ASSERT_EQUAL(0, memcmp(g_doc.items, g_fresh.items, g_doc.nitems * sizeof(g_doc.items[0])));
    EQ_MSG(g_fresh.perf.page_h, g_doc.perf.page_h, "page height");
}

static void check_box_tree(const we_doc_t *d, const char *what) {
    int i, c, end;
    for (i = 0; i < (int)d->nnodes; i++) {
        const we_node_t *n = &d->nodes[i];
        end = -1;
        for (c = n->first; c >= 0; c = d->nodes[c].next) {
            if (d->nodes[c].parent != i) printf("  %s: node %d hangs from %d, listed under %d\n", what, c, d->nodes[c].parent, i);
            TEST_ASSERT_EQUAL(i, d->nodes[c].parent);
            end = c;
        }
        if (end != n->last) printf("  %s: node %d list ends at %d, last is %d\n", what, i, end, n->last);
        TEST_ASSERT_EQUAL(end, n->last);
    }
}

static int anon_count(const we_doc_t *d, int display) {
    int i, c = 0;
    for (i = 0; i < (int)d->nnodes; i++)
        if (!d->nodes[i].is_text && !d->nodes[i].tag[0] && !d->nodes[i].id[0] && d->nodes[i].display == display) c++;
    return c;
}

/* ---------- 1. stray children of a plain table ---------- */

static void test_l133_css_table_cells(void) {
    /* table-cell children of a display: table share one anonymous row */
    same_boxes("<div id=t style='display:table;width:300px'><div id=a style='display:table-cell'>a</div><div id=b style='display:table-cell'>bb</div></div>",
               "<div id=t style='display:table;width:300px'><div style='display:table-row'><div id=a style='display:table-cell'>a</div>"
               "<div id=b style='display:table-cell'>bb</div></div></div>", "t a b");
    XY("t", 0, 0, 300, 10);
    XY("a", 0, 0, 150, 10);
    XY("b", 150, 0, 150, 10);
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, anon_count(&g_doc, WE_DISP_ROW), "one anonymous row");
    EQ_MSG(0, anon_count(&g_doc, WE_DISP_CELL), "no anonymous cell");
    EQ_MSG(0, g_doc.nodes[0].id[0] == 0 && el("a")->parent == we_find_id(&g_doc, "t"), "a hangs from the anonymous row");
    check_box_tree(&g_doc, "css table");
    /* content around them gets an anonymous cell, in its own row run */
    same_boxes("<div id=t style='display:table;width:300px'><span id=s>s</span><div id=a style='display:table-cell'>a</div></div>",
               "<div id=t style='display:table;width:300px'><div style='display:table-row'><div style='display:table-cell'><span id=s>s</span></div>"
               "<div id=a style='display:table-cell'>a</div></div></div>", "t s a");
    EQ_MSG(1, anon_count(&g_doc, WE_DISP_ROW), "the anonymous cell and the cell share a row");
    EQ_MSG(1, anon_count(&g_doc, WE_DISP_CELL), "one anonymous cell");
}

static void test_l133_html_cells_without_row(void) {
    /* the HTML parser implies the tr: the cells take the table's hints, as in a written row */
    same_boxes("<table id=t border=1 cellpadding=3><td id=a>a</td><td id=b>bb</td></table>",
               "<table id=t border=1 cellpadding=3><tr><td id=a>a</td><td id=b>bb</td></tr></table>", "t a b");
    XY("t", 0, 0, 640, 20);
    XY("a", 1, 1, 319, 18);
    XY("b", 320, 1, 319, 18);
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    same_boxes("<table id=t><th id=a>a</th><th id=b>b</th></table>",
               "<table id=t><tr><th id=a>a</th><th id=b>b</th></tr></table>", "t a b");
    /* a caption keeps its place, the cells after it get a row */
    same_boxes("<table id=t border=1><caption id=k>cap</caption><td id=a>a</td></table>",
               "<table id=t border=1><caption id=k>cap</caption><tr><td id=a>a</td></tr></table>", "t k a");
    EQ_MSG(1, el("k")->h > 0, "the caption is laid out");
    /* in a section, between rows: one anonymous row for each run */
    same_boxes("<table id=t border=1><tbody id=s><td id=a>a</td><tr><td id=b>b</td></tr><td id=c>c</td><td id=d>d</td></tbody></table>",
               "<table id=t border=1><tbody id=s><tr><td id=a>a</td></tr><tr><td id=b>b</td></tr><tr><td id=c>c</td><td id=d>d</td></tr></tbody></table>", "t a b c d");
    EQ_MSG(2, anon_count(&g_doc, WE_DISP_ROW), "two runs, two rows");
    check_box_tree(&g_doc, "section");
}

static void test_l133_row_content(void) {
    /* text in a display: table-row gets an anonymous cell */
    same_boxes("<div id=t style='display:table;width:200px'><div id=r style='display:table-row'><b id=w>text</b><div id=a style='display:table-cell'>a</div></div></div>",
               "<div id=t style='display:table;width:200px'><div id=r style='display:table-row'><div style='display:table-cell'><b id=w>text</b></div>"
               "<div id=a style='display:table-cell'>a</div></div></div>", "t r w a");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, anon_count(&g_doc, WE_DISP_CELL), "one anonymous cell");
    lays("<div id=t style='display:table;width:200px'><div id=r style='display:table-row'>text<div id=a style='display:table-cell'>a</div></div></div>");
    EQ_MSG(0, text_x(&g_doc, "text"), "bare text painted in its cell");
    XY("a", 100, 0, 100, 10);
    /* a td whose display changed is content of the row: an anonymous cell holds it */
    lays("<table id=t><tr id=r><td id=a style='display:block'>a</td><td id=b>b</td></tr></table>");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, anon_count(&g_doc, WE_DISP_CELL), "one anonymous cell");
    XY("a", 0, 0, 320, 10);
    XY("b", 320, 0, 320, 10);
    /* a tr whose display changed is content of the table: a cell, then a row */
    lays("<table id=t><tr id=r style='display:block'><td id=a>a</td></tr><tr><td id=b>b</td></tr></table>");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    EQ_MSG(1, anon_count(&g_doc, WE_DISP_CELL), "an anonymous cell");
    EQ_MSG(1, anon_count(&g_doc, WE_DISP_ROW), "in an anonymous row");
    XY("r", 0, 0, 640, 10);
    XY("b", 0, 10, 640, 10);
}

static void test_l133_html_parts_in_a_row(void) {
    /* each table element tag of an HTML row child counts: it is wrapped, a div is not */
    static const char *const parts[] = {
        "<caption id=c>c</caption>", "<col id=c style='display:block;height:5px'>",
        "<colgroup id=c style='display:block;height:5px'></colgroup>", "<thead id=c style='display:block'>h</thead>",
        "<tfoot id=c style='display:block'>h</tfoot>", "<tbody id=c style='display:block'>h</tbody>",
        "<tr id=c style='display:block'>h</tr>", 0 };
    char html[256];
    int k;
    for (k = 0; parts[k]; k++) {
        snprintf(html, sizeof(html), "<table id=t><tr id=r>%s<td id=a>a</td></tr></table>", parts[k]);
        lays(html);
        if (refused(&g_doc) || anon_count(&g_doc, WE_DISP_CELL) != 1) printf("  part %d: %s\n", k, parts[k]);
        EQ_MSG(0, refused(&g_doc), "nothing refused");
        EQ_MSG(1, anon_count(&g_doc, WE_DISP_CELL), "one anonymous cell");
        XY("a", 320, 0, 320, 10);
    }
}

static int box_parent(const char *id) { return el(id)->parent; }

/* 1 when a is a preceding sibling of b in the box tree */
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

/* Lot 136: the same pages now lay the stray out before the table. The
 * assertions are stricter: a real box (or a painted text), no diagnostic,
 * no anonymous wrap, and the node is a preceding sibling of the table.
 * A table directly in a table is still refused (not this rule). */
static void test_l133_foster_content_is_parented(void) {
    lays("<div id=w>before<table id=t>x<tr><td id=a>a</td></tr></table>after</div>");
    EQ_MSG(0, refused(&g_doc), "text not refused");
    EQ_MSG(0, anon_count(&g_doc, WE_DISP_CELL) + anon_count(&g_doc, WE_DISP_ROW), "text not wrapped");
    EQ_MSG(48, text_x(&g_doc, "x"), "x after before");
    EQ_MSG(1, text_y(&g_doc, "x"), "x on the first line");
    XY("t", 0, 10, 640, 10);
    XY("a", 0, 10, 640, 10);
    EQ_MSG(21, text_y(&g_doc, "after"), "after is below the table");

    lays("<div id=w><table id=t><div id=x>d</div><tr><td id=a>a</td></tr></table></div>");
    EQ_MSG(0, refused(&g_doc), "a div not refused");
    EQ_MSG(0, anon_count(&g_doc, WE_DISP_CELL) + anon_count(&g_doc, WE_DISP_ROW), "a div not wrapped");
    XY("x", 0, 0, 640, 10);
    XY("t", 0, 10, 640, 10);
    XY("a", 0, 10, 640, 10);
    EQ_MSG(1, box_before("x", "t"), "div before the table");
    EQ_MSG(box_parent("t"), box_parent("x"), "same parent");

    lays("<div id=w><table id=t><tbody><div id=x>d</div><tr><td id=a>a</td></tr></tbody></table></div>");
    EQ_MSG(0, refused(&g_doc), "a div in a section not refused");
    EQ_MSG(0, anon_count(&g_doc, WE_DISP_CELL) + anon_count(&g_doc, WE_DISP_ROW), "section div not wrapped");
    XY("x", 0, 0, 640, 10);
    XY("t", 0, 10, 640, 10);
    EQ_MSG(1, box_before("x", "t"), "section div before the table");

    lays("<div id=w>before<table id=t><tr><span id=x>s</span><td id=a>a</td></tr></table></div>");
    EQ_MSG(0, refused(&g_doc), "a span not refused");
    EQ_MSG(0, anon_count(&g_doc, WE_DISP_CELL) + anon_count(&g_doc, WE_DISP_ROW), "a span not wrapped");
    EQ_MSG(48, text_x(&g_doc, "s"), "s after before");
    EQ_MSG(1, text_y(&g_doc, "s"), "s on the first line");
    XY("t", 0, 10, 640, 10);
    XY("a", 0, 10, 640, 10);
    EQ_MSG(1, box_before("x", "t"), "span before the table");

    lays("<div id=w><table id=t><div id=x style='display:table-cell'>s</div><tr><td id=a>a</td></tr></table></div>");
    EQ_MSG(0, refused(&g_doc), "a div cell not refused");
    EQ_MSG(0, anon_count(&g_doc, WE_DISP_CELL) + anon_count(&g_doc, WE_DISP_ROW), "no anonymous row for it");
    XY("x", 0, 0, 640, 10);
    XY("t", 0, 10, 640, 10);
    EQ_MSG(1, box_before("x", "t"), "div cell before the table");

    lays("<div id=w><table id=t><form id=f><tr><td id=a>a</td></tr></form></table></div>");
    EQ_MSG(0, refused(&g_doc), "a form not refused");
    XY("a", 0, 0, 640, 10);
    XY("t", 0, 0, 640, 10);
    EQ_MSG(1, el("a")->w > 0 && el("a")->h > 0 ? 1 : 0, "the cell is kept");
    EQ_MSG(1, box_before("f", "t"), "form before the table");
    EQ_MSG(box_parent("t"), box_parent("f"), "form and table share a parent");

    /* a table directly in a table: an HTML parser closes the first one.
     * Lots 133-149 left the inner table refused (0x0); Lot 150 takes the
     * parser rule: the inner table follows the outer one in the box tree
     * (no anonymous wrap) and lays out below it */
    lays("<table id=t><table id=i><tr><td id=a>a</td></tr></table></table>");
    EQ_MSG(0, diag_count(&g_doc, "table child refused"), "a table in a table is no longer refused");
    EQ_MSG(0, anon_count(&g_doc, WE_DISP_CELL) + anon_count(&g_doc, WE_DISP_ROW), "no anonymous box either");
    EQ_MSG(1, box_before("t", "i"), "the inner table follows the outer one");
    EQ_MSG(box_parent("t"), box_parent("i"), "and shares its parent");
    EQ_MSG(1, el("i")->w > 0 && el("i")->h > 0 ? 1 : 0, "inner table laid out");
    EQ_MSG(1, el("a")->w > 0 && el("a")->y >= el("t")->y + el("t")->h ? 1 : 0, "its cell laid out below the outer table");

    /* the same table in a display: table div is wrapped */
    lays("<div id=t style='display:table'><table id=i><tr><td id=a>a</td></tr></table></div>");
    EQ_MSG(0, refused(&g_doc), "a table in a css table");
    EQ_MSG(1, anon_count(&g_doc, WE_DISP_CELL), "in an anonymous cell");
    EQ_MSG(1, anon_count(&g_doc, WE_DISP_ROW), "in an anonymous row");
}

static void test_l133_no_stray_no_splice(void) {
    /* a page with tables and no stray keeps its lists and takes no node */
    lays("<table id=t border=1><tbody><tr><td id=a>a</td></tr></tbody><tr><td id=b>b</td></tr></table><div id=d style='display:table'>"
         "<div style='display:table-row'><div id=c style='display:table-cell'>c</div></div></div>");
    EQ_MSG(0, g_doc.spliced, "nothing spliced");
    EQ_MSG(g_doc.source_nodes, g_doc.nnodes, "no anonymous node");
    EQ_MSG(0, refused(&g_doc), "nothing refused");
    /* one stray anywhere: the page is spliced and only that run is wrapped */
    lays("<table id=t border=1><tbody><tr><td id=a>a</td></tr></tbody><tr><td id=b>b</td></tr></table><div id=d style='display:table'>"
         "<div id=c style='display:table-cell'>c</div></div>");
    EQ_MSG(1, g_doc.spliced, "spliced");
    EQ_MSG(g_doc.source_nodes + 1, g_doc.nnodes, "one anonymous node");
    XY("c", 0, 26, 640, 10);
}

static void test_l133_restyle(void) {
    /* a second we_style drops the anonymous boxes and builds them again */
    const char *html = "<style>#t{width:300px}</style><div id=t style='display:table'><div id=a style='display:table-cell'>a</div>"
                       "<div id=b style='display:table-cell'>b</div></div><table id=u border=1><td id=c>c</td><td id=e>e</td></table>";
    int nodes, k;
    lays(html);
    nodes = (int)g_doc.nnodes;
    for (k = 0; k < 3; k++) {
        TEST_ASSERT_EQUAL(0, we_style(&g_doc));
        TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
        EQ_MSG(nodes, g_doc.nnodes, "same nodes");
        EQ_MSG(2, anon_count(&g_doc, WE_DISP_ROW), "two anonymous rows");
        check_box_tree(&g_doc, "restyle");
        XY("a", 0, 0, 150, 10);
        XY("b", 150, 0, 150, 10);
        XY("c", 1, 11, 319, 12);
        XY("e", 320, 11, 319, 12);
    }
    EQ_MSG(0, refused(&g_doc), "nothing refused");
}

static void test_l133_budget(void) {
    /* a full table of nodes: the run that finds no node stays refused, with the budget diagnostic */
    char html[4096];
    int k, j, o, full = 0;
    for (k = 120; k < 170 && !full; k++) {
        o = snprintf(html, sizeof(html), "<div id=t style='display:table'><div id=a style='display:table-cell'>a</div></div>");
        for (j = 0; j < k && o < (int)sizeof(html) - 8; j++) o += snprintf(html + o, sizeof(html) - o, "<p></p>");
        load(&g_doc, &g_forms, html);
        if (diag_count(&g_doc, "table anonymous box budget")) full = 1;
        else EQ_MSG(1, anon_count(&g_doc, WE_DISP_ROW), "room: one anonymous row");
    }
    TEST_ASSERT_TRUE(full);
    EQ_MSG(WE_MAX_NODES, g_doc.nnodes, "the table of nodes is full");
    EQ_MSG(0, anon_count(&g_doc, WE_DISP_ROW), "no anonymous row");
    TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
    EQ_MSG(1, diag_count(&g_doc, "table child refused"), "the cell stays refused");
    check_box_tree(&g_doc, "budget");
}

/* ---------- 2. white space just before a closing tag ---------- */

static void test_l133_trailing_space(void) {
    same_boxes("<div id=d><span id=s><u id=x>x</u> </span><u id=y>y</u></div>",
               "<div id=d><span id=s><u id=x>x</u></span> <u id=y>y</u></div>", "d x y");
    EQ_MSG(16, text_x(&g_doc, "y"), "y after one space");
    /* through nested inline boxes */
    same_boxes("<div id=d><span><b><i id=x>x</i> </b></span>y</div>", "<div id=d><span><b><i id=x>x</i></b></span> y</div>", "d x");
    EQ_MSG(16, text_x(&g_doc, "y"), "nested: y after one space");
    /* an empty inline box with white space only is a space */
    lays("<div>x<span id=s> </span>y</div>");
    EQ_MSG(16, text_x(&g_doc, "y"), "empty box: one space");
    /* two chunks of white space are one space */
    lays("<div><span><u>x</u> </span> <u>y</u></div>");
    EQ_MSG(16, text_x(&g_doc, "y"), "still one space");
    /* the space of a text with a glyph was already kept */
    lays("<div><span>x </span>y</div>");
    EQ_MSG(16, text_x(&g_doc, "y"), "text space");
}

static void test_l133_trailing_space_atomic(void) {
    /* an inline-block keeps its trailing space inside: it ends its own line there */
    same_boxes("<div id=d><span id=s style='display:inline-block'><u>x</u> </span>y</div>",
               "<div id=d><span id=s style='display:inline-block'><u>x</u></span>y</div>", "d s");
    EQ_MSG(8, text_x(&g_doc, "y"), "y touches the inline-block");
    /* a block (here laid out in the line of its inline parent) keeps it too */
    same_boxes("<div id=d><span><p id=p><u>x</u> </p></span>y</div>", "<div id=d><span><p id=p><u>x</u></p></span>y</div>", "d p");
    EQ_MSG(8, text_x(&g_doc, "y"), "y touches the block");
}

static void test_l133_trailing_space_after_box(void) {
    /* the ::after box comes after the white space: the space goes before it, not after it */
    lays("<style>span::after{content:'Z'}</style><div><span><u>x</u> </span>y</div>");
    EQ_MSG(16, text_x(&g_doc, "Z"), "space before the ::after box");
    EQ_MSG(24, text_x(&g_doc, "y"), "no space after it");
    /* in a block too */
    lays("<style>#d::after{content:'Z'}</style><div id=d><b>x</b> </div>");
    EQ_MSG(16, text_x(&g_doc, "Z"), "block: space before the ::after box");
    /* a ::before box does not take it */
    lays("<style>span::before{content:'B'}</style><div><span><u>x</u> </span>y</div>");
    EQ_MSG(0, text_x(&g_doc, "B"), "the ::before box starts the line");
    EQ_MSG(24, text_x(&g_doc, "y"), "the space after the box");
    /* after a word, the ::before box still touches it: only the ::after box takes the space */
    lays("<style>span::before{content:'B'}</style><div>w<span><u>x</u> </span>y</div>");
    EQ_MSG(8, text_x(&g_doc, "B"), "B touches w");
    EQ_MSG(32, text_x(&g_doc, "y"), "w B x, space, y");
}

static void test_l133_trailing_space_widths(void) {
    /* the shrink to fit width counts the space between the words */
    lays("<div id=f style='float:left'><span><u>x</u> </span><u>y</u></div>");
    XY("f", 0, 0, 24, 10);
    /* at the end of the content it adds no width */
    lays("<div id=f style='float:left'><span><u>x</u> </span></div>");
    XY("f", 0, 0, 8, 10);
    lays("<div id=f style='float:left'><span style='display:inline-block'><u>x</u> </span><u>y</u></div>");
    XY("f", 0, 0, 16, 10);
    /* the min-content width breaks there */
    lays("<div id=f style='float:left;width:min-content'><span><u>x</u> </span><u>y</u></div>");
    XY("f", 0, 0, 8, 20);
    /* it is a soft wrap opportunity */
    lays("<div style='width:16px'><span><u>x</u> </span><u>y</u></div>");
    EQ_MSG(0, text_x(&g_doc, "y"), "y on the next line");
    EQ_MSG(text_y(&g_doc, "x") + 10, text_y(&g_doc, "y"), "one line down");
    /* padding of the inline box still counts once */
    lays("<div><span style='padding-right:10px'><u>x</u> </span>y</div>");
    EQ_MSG(26, text_x(&g_doc, "y"), "x, padding, space");
}

static void test_l133_trailing_space_restyle(void) {
    int k;
    lays("<style>span::after{content:'Z'}</style><div><span><u>x</u> </span>y</div>");
    for (k = 0; k < 2; k++) {
        TEST_ASSERT_EQUAL(0, we_style(&g_doc));
        TEST_ASSERT_EQUAL(0, we_layout_viewport(&g_doc, 640, 480));
        EQ_MSG(16, text_x(&g_doc, "Z"), "restyle: Z");
        EQ_MSG(24, text_x(&g_doc, "y"), "restyle: y");
    }
}

int main(void) {
    unity_init();
    RUN_TEST(test_l133_css_table_cells);
    RUN_TEST(test_l133_html_cells_without_row);
    RUN_TEST(test_l133_row_content);
    RUN_TEST(test_l133_html_parts_in_a_row);
    RUN_TEST(test_l133_foster_content_is_parented);
    RUN_TEST(test_l133_no_stray_no_splice);
    RUN_TEST(test_l133_restyle);
    RUN_TEST(test_l133_budget);
    RUN_TEST(test_l133_trailing_space);
    RUN_TEST(test_l133_trailing_space_atomic);
    RUN_TEST(test_l133_trailing_space_after_box);
    RUN_TEST(test_l133_trailing_space_widths);
    RUN_TEST(test_l133_trailing_space_restyle);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
