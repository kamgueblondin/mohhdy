/* test_lot158_reader.c - Lot 158: browser reader link-density and multi-row
 * results table fix (userspace/wf_score.c). Verifies that search-result tables
 * with 1..30+ rows beside small or large forms keep every result link, while
 * navbars, sidebars, and single-row layout tables keep their existing behavior.
 * Host only, no network. */
#include <stdio.h>
#include <string.h>
#include "wf_html.h"
#include "wf_form.h"
#include "wf_section.h"
#include "wf_read.h"
#include "wf_score.h"
#include "webeng.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static char g_page[65536], g_red[65536], g_out[16384];
static wf_form_page_t g_fp;
static wf_sections_t g_s;
static we_doc_t g_doc;

static void cat(const char *s) {
    size_t n = strlen(g_page), m = strlen(s);
    if (n + m + 1 < sizeof(g_page)) memcpy(g_page + n, s, m + 1);
}

static void build_serp(int results, int options, int table) {
    char line[512];
    int k;
    g_page[0] = 0;
    cat("<html><head><title>mohhdy os results</title></head><body>");
    cat("<form action=\"/lite/\" method=\"post\"><input type=\"text\" name=\"q\" value=\"mohhdy os\">");
    cat("<input type=\"submit\" value=\"Search\">");
    if (options > 0) {
        cat("<select name=\"kl\">");
        for (k = 0; k < options; k++) {
            snprintf(line, sizeof(line), "<option value=\"r%d\">Region %d</option>", k, k);
            cat(line);
        }
        cat("</select>");
    }
    cat("</form>");
    if (table) cat("<table>");
    for (k = 1; k <= results; k++) {
        if (table) {
            snprintf(line, sizeof(line),
                     "<tr><td>%d.&nbsp;</td><td><a rel=\"nofollow\" href=\"https://r%d.example/\" class=\"result-link\">Result %d title</a></td></tr>"
                     "<tr><td></td><td class=\"result-snippet\">Snippet of result %d with <b>mohhdy</b> streaming pipe details and documentation.</td></tr>"
                     "<tr><td></td><td><span class=\"link-text\">r%d.example</span></td></tr>",
                     k, k, k, k, k);
        } else {
            snprintf(line, sizeof(line),
                     "<p>%d. <a href=\"https://r%d.example/\">Result %d title</a></p>"
                     "<p>Snippet %d with streaming pipe details.</p>",
                     k, k, k, k);
        }
        cat(line);
    }
    if (table) cat("</table>");
    cat("</body></html>");
}

static int reduce_serp(void) {
    wf_html_stats_t st;
    wf_url_t base;
    memset(&base, 0, sizeof(base));
    memset(&g_fp, 0, sizeof(g_fp));
    if (wf_url_parse("https://lite.duckduckgo.com/lite/", &base) != 0) return -1;
    return wf_html_reduce_ex(g_page, (int)strlen(g_page), &base, g_red, (int)sizeof(g_red), &st, 4000, &g_fp);
}

static int count_all_links(int m, int *parse_fail) {
    int k, total = 0;
    *parse_fail = 0;
    for (k = 0; k < g_s.n; k++) {
        int n = wf_section_render(g_red, m, &g_s, k, &g_fp, g_out, (int)sizeof(g_out));
        char href[128], text[128];
        int c = 0, x = 0, y = 0;
        if (n <= 0 || we_parse(&g_doc, g_out, n) != 0) { (*parse_fail)++; continue; }
        if (we_style(&g_doc) != 0 || we_layout_viewport(&g_doc, 1000, 700) != 0) { (*parse_fail)++; continue; }
        while (we_link_nth(&g_doc, c, href, (int)sizeof(href), &x, &y, text, (int)sizeof(text))) {
            c++;
            total++;
        }
    }
    return total;
}

static void test_full_serp_sweep(void) {
    /* Full sweep including 17, 25, and 30 result rows beside a 0-option form */
    static const int results[] = { 1, 4, 10, 17, 25, 30 };
    static const int options[] = { 0, 8, 30 };
    int ri, oi, layout, pages = 0;

    for (ri = 0; ri < (int)(sizeof(results) / sizeof(results[0])); ri++) {
        for (oi = 0; oi < (int)(sizeof(options) / sizeof(options[0])); oi++) {
            for (layout = 0; layout < 2; layout++) {
                int m, fail = 0, links;
                build_serp(results[ri], options[oi], layout);
                m = reduce_serp();
                CHECK(m > 0);
                if (m <= 0) continue;
                CHECK(wf_section_index_ex(g_red, m, &g_fp, &g_s) >= 1);
                links = count_all_links(m, &fail);
                CHECK(fail == 0);
                CHECK(links == results[ri]);
                pages++;
            }
        }
    }
    CHECK(pages == 36);
}

static void test_single_row_layout_table_still_works(void) {
    /* A 1-row 2-column classic layout table (nav sidebar + main article td)
     * should still pick the article td! */
    const char *html =
        "<html><body><table><tr>"
        "<td class=\"sidebar\"><a href=\"/a\">Home</a> <a href=\"/b\">About</a> <a href=\"/c\">Docs</a></td>"
        "<td><h1>Mohhdy Kernel Pipes</h1>"
        "<p>Streaming kernel pipes connect concurrent Ring 3 processes through bounded ring buffers without intermediate truncation.</p>"
        "<p>Readers block cooperatively until writers produce bytes or exit with end of file.</p></td>"
        "</tr></table></body></html>";
    int lo = 0, hi = 0, t = 0, l = 0;
    CHECK(wf_score_pick(html, (int)strlen(html), &lo, &hi, &t, &l) == 1);
    CHECK(lo > 0 && hi > lo);
    CHECK(strstr(html + lo, "Mohhdy Kernel Pipes") != NULL);
    CHECK(t > 100 && l == 0);
}

static void test_chrome_and_nav_still_rejected(void) {
    const char *html =
        "<html><body>"
        "<div class=\"navbar\"><a href=\"/1\">One</a> <a href=\"/2\">Two</a> <a href=\"/3\">Three</a> <a href=\"/4\">Four</a></div>"
        "<div class=\"article-body\"><p>This is the real article body with substantial non-link prose for testing reader extraction.</p></div>"
        "<div class=\"site-footer\">Footer links <a href=\"/p\">Privacy</a> <a href=\"/t\">Terms</a></div>"
        "</body></html>";
    int lo = 0, hi = 0, t = 0, l = 0;
    CHECK(wf_score_pick(html, (int)strlen(html), &lo, &hi, &t, &l) == 1);
    CHECK(strstr(html + lo, "real article body") != NULL);
    CHECK(hi < (int)strlen(html) - 20);
}

int main(void) {
    test_full_serp_sweep();
    test_single_row_layout_table_still_works();
    test_chrome_and_nav_still_rejected();
    printf("test_lot158_reader: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
