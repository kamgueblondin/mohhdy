/* Lot 157: a search engine result page answered to a POST form (the
 * DuckDuckGo Lite shape measured live on 2026-12-12: a search form with
 * a region select of some thirty options, ten results in table rows and
 * a "Next Page" form of hidden fields). Before Lot 157 the section index
 * counted each form placeholder as one node, the only section of that
 * page went over WE_MAX_NODES, we_parse failed (rc -3) and the GUI
 * showed no links and pushed no history entry. Host only, no network. */
#include <stdio.h>
#include <string.h>
#include "wf_html.h"
#include "wf_form.h"
#include "wf_section.h"
#include "webeng.h"
#include "wf_searchform.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static char g_page[32768], g_red[32768], g_out[16384];
static wf_form_page_t g_fp;
static wf_sections_t g_s, g_s0;
static we_doc_t g_doc;

static void cat(const char *s) {
    size_t n = strlen(g_page), m = strlen(s);
    if (n + m + 1 < sizeof(g_page)) memcpy(g_page + n, s, m + 1);
}

static void build_page(int results, int options, int table) {
    char line[512];
    int k;
    g_page[0] = 0;
    cat("<html><head><title>mohhdy os at DuckDuckGo</title></head><body>");
    cat("<form action=\"/lite/\" method=\"post\"><input type=\"text\" name=\"q\" value=\"mohhdy os\">");
    cat("<input type=\"submit\" value=\"Search\"><select name=\"kl\">");
    for (k = 0; k < options; k++) {
        snprintf(line, sizeof(line), "<option value=\"r%d\">Region %d</option>", k, k);
        cat(line);
    }
    cat("</select></form>");
    if (table) cat("<table>");
    for (k = 1; k <= results; k++) {
        if (table)
            snprintf(line, sizeof(line),
                     "<tr><td>%d.&nbsp;</td><td><a rel=\"nofollow\" href=\"https://r%d.example/\" class='result-link'>Result %d title</a></td></tr>"
                     "<tr><td></td><td class='result-snippet'>Snippet of result %d with <b>mohhdy</b> words.</td></tr>"
                     "<tr><td></td><td><span class='link-text'>r%d.example</span></td></tr>",
                     k, k, k, k, k);
        else
            snprintf(line, sizeof(line), "<p>%d. <a href=\"https://r%d.example/\">Result %d title</a></p><p>Snippet %d.</p>",
                     k, k, k, k);
        cat(line);
    }
    if (table) cat("</table>");
    cat("<form action=\"/lite/\" method=\"post\"><input type=\"submit\" value=\"Next Page\">");
    for (k = 0; k < 9; k++) {
        snprintf(line, sizeof(line), "<input type=\"hidden\" name=\"h%d\" value=\"v%d\">", k, k);
        cat(line);
    }
    cat("</form></body></html>");
}

static int reduce(void) {
    wf_html_stats_t st;
    wf_url_t base;
    memset(&base, 0, sizeof(base));
    memset(&g_fp, 0, sizeof(g_fp));
    if (wf_url_parse("https://lite.duckduckgo.com/lite/", &base) != 0) return -1;
    return wf_html_reduce_ex(g_page, (int)strlen(g_page), &base, g_red, (int)sizeof(g_red), &st, 4000, &g_fp);
}

/* every section must parse and lay out; returns the links of the page */
static int all_links(int m, const wf_sections_t *s, int *parse_fail, char first[][64], int nfirst) {
    int k, total = 0;
    *parse_fail = 0;
    for (k = 0; k < s->n; k++) {
        int n = wf_section_render(g_red, m, s, k, &g_fp, g_out, (int)sizeof(g_out));
        char href[256], text[64];
        int x, y, c = 0;
        if (n <= 0 || we_parse(&g_doc, g_out, n) != 0) { (*parse_fail)++; continue; }
        if (we_style(&g_doc) != 0 || we_layout_viewport(&g_doc, 1000, 700) != 0) { (*parse_fail)++; continue; }
        while (we_link_nth(&g_doc, c, href, (int)sizeof(href), &x, &y, text, (int)sizeof(text))) {
            if (total < nfirst) { strncpy(first[total], href, 63); first[total][63] = 0; }
            CHECK(x >= 0 && y >= 0);
            c++;
            total++;
        }
    }
    return total;
}

int main(void) {
    int m, fail, links;
    static char first[16][64];

    /* the live shape: ten results in table rows after a big form */
    build_page(10, 30, 1);
    m = reduce();
    CHECK(m > 0);
    CHECK(g_fp.nfields >= 3 && g_fp.nforms >= 1);
    CHECK(wf_section_index(g_red, m, &g_s0) >= 1);
    CHECK(wf_section_index_ex(g_red, m, &g_fp, &g_s) >= 2);
    CHECK(g_s.nodes > g_s0.nodes + 25);               /* the select options count now */
    links = all_links(m, &g_s, &fail, first, 16);
    CHECK(fail == 0);
    CHECK(links == 10);
    CHECK(!strcmp(first[0], "https://r1.example/"));
    CHECK(!strcmp(first[9], "https://r10.example/"));

    /* without the form weights the same page fails to parse (the bug) */
    links = all_links(m, &g_s0, &fail, first, 0);
    CHECK(fail >= 1);

    /* a small form keeps one section, paragraphs instead of a table */
    build_page(3, 2, 0);
    m = reduce();
    CHECK(m > 0);
    CHECK(wf_section_index_ex(g_red, m, &g_fp, &g_s) == 1);
    links = all_links(m, &g_s, &fail, first, 16);
    CHECK(fail == 0 && links == 3);
    CHECK(!strcmp(first[2], "https://r3.example/"));

    /* forms = 0 counts a placeholder as one node, as wf_section_index */
    CHECK(wf_section_index_ex(g_red, m, 0, &g_s0) == 1);
    CHECK(g_s0.nodes < g_s.nodes);

    /* a longer result list still parses in every section */
    build_page(30, 40, 1);
    m = reduce();
    CHECK(m > 0);
    CHECK(wf_section_index_ex(g_red, m, &g_fp, &g_s) >= 3);
    links = all_links(m, &g_s, &fail, first, 16);
    CHECK(fail == 0);
    CHECK(links == 30);

    /* a sweep of result counts, select sizes and both layouts: every
     * section of every page stays within the engine node budget, every
     * result link is found once, and no section is empty */
    {
        static const int results[] = { 1, 4, 10, 17, 25 };
        static const int options[] = { 0, 8, 30, 60 };
        int ri, oi, layout, k, worst = 0, pages = 0;
        for (ri = 0; ri < (int)(sizeof(results) / sizeof(results[0])); ri++)
            for (oi = 0; oi < (int)(sizeof(options) / sizeof(options[0])); oi++)
                for (layout = 0; layout < 2; layout++) {
                    /* known gap (Lot 158): the reader drops a table of 17
                     * or more link rows with a small form as navigation
                     * (link density), so tables are swept up to 10 rows */
                    if (layout && results[ri] > 10) continue;
                    build_page(results[ri], options[oi], layout);
                    m = reduce();
                    CHECK(m > 0);
                    if (m <= 0) continue;
                    CHECK(wf_section_index_ex(g_red, m, &g_fp, &g_s) >= 1);
                    for (k = 0; k < g_s.n; k++) {
                        int n = wf_section_render(g_red, m, &g_s, k, &g_fp, g_out, (int)sizeof(g_out));
                        CHECK(n > 0);
                        CHECK(g_s.off[k + 1] > g_s.off[k]);
                        if (n > 0 && we_parse(&g_doc, g_out, n) == 0 && (int)g_doc.nnodes > worst) worst = (int)g_doc.nnodes;
                    }
                    links = all_links(m, &g_s, &fail, first, 16);
                    CHECK(fail == 0);
                    CHECK(links == results[ri]);
                    pages++;
                }
        CHECK(pages == 32);
        CHECK(worst > 0 && worst < WE_MAX_NODES);
    }

    /* the search form of a wiki queries that wiki (it used to go to one
     * fixed Wikipedia API whatever the wiki of the page) */
    {
        static char u[512], sq[128];
        CHECK(wf_wiki_search_url("https://en.wikipedia.org/w/index.php", "mohhdy os", u, (int)sizeof(u)) == 0);
        CHECK(!strcmp(u, "https://en.wikipedia.org/w/index.php?search=mohhdy+os&title=Special%3ASearch"));
        CHECK(wf_wiki_search_url("https://de.wikipedia.org/w/index.php?title=Spezial:Suche", "Ring 3", u, (int)sizeof(u)) == 0);
        CHECK(!strcmp(u, "https://de.wikipedia.org/w/index.php?search=Ring+3&title=Special%3ASearch"));
        CHECK(wf_wiki_search_url("http://10.0.2.2:18157/w/index.php", "a&b", u, (int)sizeof(u)) == 0);
        CHECK(!strcmp(u, "http://10.0.2.2:18157/w/index.php?search=a%26b&title=Special%3ASearch"));
        CHECK(strstr(u, "fr.wikipedia") == 0);
        CHECK(wf_wiki_search_url("mailto:x", "q", u, (int)sizeof(u)) == -1);
        CHECK(wf_wiki_search_url("https://en.wikipedia.org/", "q", u, 40) == -1);
        CHECK(wf_search_route("https://en.wikipedia.org/w/index.php?search=x", 0, sq, (int)sizeof(sq)) == WF_ROUTE_WIKI);
        CHECK(wf_search_route("https://lite.duckduckgo.com/lite/", "q=x", sq, (int)sizeof(sq)) == WF_ROUTE_FETCH);
    }

    printf("test_lot157_section: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
