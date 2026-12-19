/* userspace/shell_cron.c - Lot 158: cronexpr and urlparse.
 * Freestanding C, zero heap, no libc, no 64-bit division. */
#include "shell_cron.h"

static int cr_len(const char *s) {
    int n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static int cr_eq(const char *a, const char *b) {
    if (!a || !b) return a == b;
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static char cr_up(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}

static int cr_ieq(const char *a, const char *b) {
    while (*a && cr_up(*a) == cr_up(*b)) { a++; b++; }
    return cr_up(*a) == cr_up(*b);
}

static void cr_fmt_int(int v, int pad2, char *out, int cap) {
    char tmp[16];
    int k = 0, p = 0;
    if (cap <= 0) return;
    if (v < 0) { if (p + 1 < cap) out[p++] = '-'; v = -v; }
    if (v == 0) tmp[k++] = '0';
    else while (v > 0 && k < 15) { tmp[k++] = (char)('0' + (v % 10)); v /= 10; }
    if (pad2 && k == 1 && p + 1 < cap) out[p++] = '0';
    while (k > 0 && p + 1 < cap) out[p++] = tmp[--k];
    out[p] = 0;
}

static int cr_parse_int(const char *s, int *out) {
    int i = 0, v = 0;
    if (!s || !s[0]) return 0;
    while (s[i] >= '0' && s[i] <= '9') { v = v * 10 + (s[i] - '0'); i++; }
    if (i == 0 || s[i] != 0) return 0;
    *out = v;
    return 1;
}

static int is_leap(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

static int days_in_month(int y, int m) {
    static const int md[13] = { 0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m < 1 || m > 12) return 30;
    if (m == 2 && is_leap(y)) return 29;
    return md[m];
}

/* Sakamoto's algorithm: 0 = Sunday .. 6 = Saturday */
int shcron_day_of_week(int y, int m, int d) {
    static const int t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (m < 3) y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

static int map_name(const char *tok, int is_mon, int is_dow) {
    static const char *const mons[12] = { "JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC" };
    static const char *const dows[7]  = { "SUN","MON","TUE","WED","THU","FRI","SAT" };
    int i, v = 0;
    if (is_mon) {
        for (i = 0; i < 12; i++) if (cr_ieq(tok, mons[i])) return i + 1;
    }
    if (is_dow) {
        for (i = 0; i < 7; i++) if (cr_ieq(tok, dows[i])) return i;
    }
    if (cr_parse_int(tok, &v)) return v;
    return -1;
}

static int parse_field(const char *f, uint8_t *bits, int lo, int hi, int is_mon, int is_dow, int *is_wild) {
    int i = 0;
    for (i = lo; i <= hi; i++) bits[i] = 0;
    if (is_wild) *is_wild = (f[0] == '*' && f[1] == 0);
    i = 0;
    while (f[i]) {
        char part[32];
        int k = 0, step = 1, a = lo, b = hi;
        int slash = -1, dash = -1, j;
        while (f[i] && f[i] != ',' && k + 1 < (int)sizeof(part)) part[k++] = f[i++];
        part[k] = 0;
        if (f[i] == ',') {
            i++;
            if (!f[i]) return 0; /* trailing comma */
        }
        if (k == 0) return 0;
        for (j = 0; j < k; j++) if (part[j] == '/') { slash = j; break; }
        if (slash >= 0) {
            if (!cr_parse_int(part + slash + 1, &step) || step <= 0) return 0;
            part[slash] = 0;
            k = slash;
        }
        if (part[0] == '*' && part[1] == 0) {
            a = lo; b = hi;
        } else {
            for (j = 0; j < k; j++) if (part[j] == '-') { dash = j; break; }
            if (dash >= 0) {
                part[dash] = 0;
                a = map_name(part, is_mon, is_dow);
                b = map_name(part + dash + 1, is_mon, is_dow);
                if (is_dow && a == 7) a = 0;
                if (is_dow && b == 7) b = 6;
                if (a < lo || a > hi || b < lo || b > hi || a > b) return 0;
            } else {
                a = map_name(part, is_mon, is_dow);
                if (is_dow && a == 7) a = 0;
                if (a < lo || a > hi) return 0;
                b = (slash >= 0) ? hi : a;
            }
        }
        for (j = a; j <= b; j += step) bits[j] = 1;
    }
    return 1;
}

int shcron_parse(const char *expr, shcron_t *out) {
    char fields[5][64];
    int nf = 0, i = 0;
    const char *src = expr;
    if (!expr || !out) return 0;

    if (cr_eq(expr, "@hourly"))       src = "0 * * * *";
    else if (cr_eq(expr, "@daily") || cr_eq(expr, "@midnight")) src = "0 0 * * *";
    else if (cr_eq(expr, "@weekly"))  src = "0 0 * * 0";
    else if (cr_eq(expr, "@monthly")) src = "0 0 1 * *";
    else if (cr_eq(expr, "@yearly") || cr_eq(expr, "@annually")) src = "0 0 1 1 *";

    while (src[i]) {
        int k = 0;
        while (src[i] == ' ' || src[i] == '\t') i++;
        if (!src[i]) break;
        if (nf >= 5) return 0;
        while (src[i] && src[i] != ' ' && src[i] != '\t' && k + 1 < 64) fields[nf][k++] = src[i++];
        fields[nf][k] = 0;
        nf++;
    }
    if (nf != 5) return 0;

    if (!parse_field(fields[0], out->min, 0, 59, 0, 0, 0)) return 0;
    if (!parse_field(fields[1], out->hour, 0, 23, 0, 0, 0)) return 0;
    if (!parse_field(fields[2], out->dom, 1, 31, 0, 0, &out->dom_wild)) return 0;
    if (!parse_field(fields[3], out->mon, 1, 12, 1, 0, 0)) return 0;
    if (!parse_field(fields[4], out->dow, 0, 6, 0, 1, &out->dow_wild)) return 0;
    return 1;
}

int shcron_matches(const shcron_t *c, const shcron_tm_t *t) {
    int dow, day_ok;
    if (!c || !t) return 0;
    if (t->min < 0 || t->min > 59 || t->hour < 0 || t->hour > 23) return 0;
    if (t->month < 1 || t->month > 12 || t->day < 1 || t->day > 31) return 0;
    if (!c->min[t->min] || !c->hour[t->hour] || !c->mon[t->month]) return 0;
    dow = shcron_day_of_week(t->year, t->month, t->day);
    if (c->dom_wild && c->dow_wild) day_ok = 1;
    else if (c->dom_wild) day_ok = c->dow[dow];
    else if (c->dow_wild) day_ok = c->dom[t->day];
    else day_ok = c->dom[t->day] || c->dow[dow]; /* POSIX OR when both restricted */
    return day_ok ? 1 : 0;
}

int shcron_next(const shcron_t *c, const shcron_tm_t *from, shcron_tm_t *out) {
    shcron_tm_t cur;
    int max_years = 8;
    if (!c || !from || !out) return 0;
    cur.year = from->year;
    cur.month = from->month;
    cur.day = from->day;
    cur.hour = from->hour;
    cur.min = from->min + 1;

    while (cur.year <= from->year + max_years) {
        if (cur.min >= 60) { cur.min = 0; cur.hour++; }
        if (cur.hour >= 24) { cur.hour = 0; cur.day++; }
        if (cur.month > 12) { cur.month = 1; cur.day = 1; cur.hour = 0; cur.min = 0; cur.year++; continue; }
        if (!c->mon[cur.month]) {
            cur.month++; cur.day = 1; cur.hour = 0; cur.min = 0;
            continue;
        }
        {
            int dim = days_in_month(cur.year, cur.month);
            if (cur.day > dim) {
                cur.day = 1; cur.hour = 0; cur.min = 0; cur.month++;
                continue;
            }
        }
        {
            int dow = shcron_day_of_week(cur.year, cur.month, cur.day);
            int day_ok = (c->dom_wild && c->dow_wild) ? 1 :
                         c->dom_wild ? c->dow[dow] :
                         c->dow_wild ? c->dom[cur.day] :
                         (c->dom[cur.day] || c->dow[dow]);
            if (!day_ok) {
                cur.day++; cur.hour = 0; cur.min = 0;
                continue;
            }
        }
        if (!c->hour[cur.hour]) {
            cur.hour++; cur.min = 0;
            continue;
        }
        if (!c->min[cur.min]) {
            cur.min++;
            continue;
        }
        out->year = cur.year;
        out->month = cur.month;
        out->day = cur.day;
        out->hour = cur.hour;
        out->min = cur.min;
        return 1;
    }
    return 0;
}

static int parse_datetime(const char *ds, const char *ts, shcron_tm_t *out) {
    char tmp[8];
    int v;
    if (!ds || cr_len(ds) != 10 || ds[4] != '-' || ds[7] != '-') return 0;
    if (!ts || cr_len(ts) != 5 || ts[2] != ':') return 0;
    tmp[0] = ds[0]; tmp[1] = ds[1]; tmp[2] = ds[2]; tmp[3] = ds[3]; tmp[4] = 0;
    if (!cr_parse_int(tmp, &v)) return 0; out->year = v;
    tmp[0] = ds[5]; tmp[1] = ds[6]; tmp[2] = 0;
    if (!cr_parse_int(tmp, &v)) return 0; out->month = v;
    tmp[0] = ds[8]; tmp[1] = ds[9]; tmp[2] = 0;
    if (!cr_parse_int(tmp, &v)) return 0; out->day = v;
    tmp[0] = ts[0]; tmp[1] = ts[1]; tmp[2] = 0;
    if (!cr_parse_int(tmp, &v)) return 0; out->hour = v;
    tmp[0] = ts[3]; tmp[1] = ts[4]; tmp[2] = 0;
    if (!cr_parse_int(tmp, &v)) return 0; out->min = v;
    return 1;
}

static void fmt_tm(const shcron_tm_t *t, char *out, int cap) {
    char b[8];
    int p = 0, i;
    cr_fmt_int(t->year, 0, b, 8); for (i = 0; b[i] && p + 1 < cap; i++) out[p++] = b[i];
    if (p + 1 < cap) out[p++] = '-';
    cr_fmt_int(t->month, 1, b, 8); for (i = 0; b[i] && p + 1 < cap; i++) out[p++] = b[i];
    if (p + 1 < cap) out[p++] = '-';
    cr_fmt_int(t->day, 1, b, 8); for (i = 0; b[i] && p + 1 < cap; i++) out[p++] = b[i];
    if (p + 1 < cap) out[p++] = ' ';
    cr_fmt_int(t->hour, 1, b, 8); for (i = 0; b[i] && p + 1 < cap; i++) out[p++] = b[i];
    if (p + 1 < cap) out[p++] = ':';
    cr_fmt_int(t->min, 1, b, 8); for (i = 0; b[i] && p + 1 < cap; i++) out[p++] = b[i];
    out[p] = 0;
}

int shcron_cli(char args[][128], int argc, shcr_out_fn out, shcr_out_fn err) {
    shcron_t c;
    if (argc < 2) {
        if (err) err("Usage: cronexpr <valid|match|next|explain> EXPR [YYYY-MM-DD HH:MM] [N]\n");
        return 2;
    }
    if (cr_eq(args[0], "valid")) {
        if (shcron_parse(args[1], &c)) { if (out) out("valid\n"); return 0; }
        if (out) out("invalid\n");
        return 1;
    }
    if (!shcron_parse(args[1], &c)) {
        if (err) err("cronexpr: expression invalide\n");
        return 1;
    }
    if (cr_eq(args[0], "match")) {
        shcron_tm_t t;
        if (argc < 4 || !parse_datetime(args[2], args[3], &t)) {
            if (err) err("cronexpr match: YYYY-MM-DD HH:MM requis\n");
            return 2;
        }
        if (shcron_matches(&c, &t)) { if (out) out("match\n"); return 0; }
        if (out) out("no-match\n");
        return 1;
    }
    if (cr_eq(args[0], "next")) {
        shcron_tm_t t, nxt;
        int count = 1, k;
        if (argc < 4 || !parse_datetime(args[2], args[3], &t)) {
            if (err) err("cronexpr next: YYYY-MM-DD HH:MM requis\n");
            return 2;
        }
        if (argc >= 5) {
            if (!cr_parse_int(args[4], &count) || count < 1) count = 1;
            if (count > 20) count = 20;
        }
        for (k = 0; k < count; k++) {
            char line[32];
            if (!shcron_next(&c, &t, &nxt)) { if (err) err("cronexpr: aucune occurrence\n"); return 1; }
            fmt_tm(&nxt, line, (int)sizeof(line));
            if (out) { out(line); out("\n"); }
            t = nxt;
        }
        return 0;
    }
    if (cr_eq(args[0], "explain")) {
        int m_cnt = 0, h_cnt = 0, d_cnt = 0, mo_cnt = 0, w_cnt = 0, i;
        char b[16];
        for (i = 0; i < 60; i++) m_cnt += c.min[i];
        for (i = 0; i < 24; i++) h_cnt += c.hour[i];
        for (i = 1; i <= 31; i++) d_cnt += c.dom[i];
        for (i = 1; i <= 12; i++) mo_cnt += c.mon[i];
        for (i = 0; i < 7; i++) w_cnt += c.dow[i];
        if (out) {
            out("min="); cr_fmt_int(m_cnt, 0, b, 16); out(b);
            out("/60 hour="); cr_fmt_int(h_cnt, 0, b, 16); out(b);
            out("/24 dom="); cr_fmt_int(d_cnt, 0, b, 16); out(b);
            out("/31 mon="); cr_fmt_int(mo_cnt, 0, b, 16); out(b);
            out("/12 dow="); cr_fmt_int(w_cnt, 0, b, 16); out(b);
            out("/7\n");
        }
        return 0;
    }
    if (err) err("cronexpr: sous-commande inconnue\n");
    return 2;
}

/* ---- RFC 3986 urlparse ---- */
static int is_unreserved(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
}

static int hex_d(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static void url_encode_str(const char *s, char *out, int cap) {
    static const char hex[] = "0123456789ABCDEF";
    int i = 0, p = 0;
    while (s[i] && p + 1 < cap) {
        unsigned char c = (unsigned char)s[i++];
        if (is_unreserved(c)) out[p++] = (char)c;
        else if (p + 3 < cap) {
            out[p++] = '%';
            out[p++] = hex[(c >> 4) & 0xFU];
            out[p++] = hex[c & 0xFU];
        } else break;
    }
    out[p] = 0;
}

static void url_decode_str(const char *s, char *out, int cap, int plus_space) {
    int i = 0, p = 0;
    while (s[i] && p + 1 < cap) {
        if (plus_space && s[i] == '+') { out[p++] = ' '; i++; }
        else if (s[i] == '%' && s[i + 1] && s[i + 2]) {
            int h1 = hex_d(s[i + 1]), h2 = hex_d(s[i + 2]);
            if (h1 >= 0 && h2 >= 0) {
                out[p++] = (char)((h1 << 4) | h2);
                i += 3;
            } else {
                out[p++] = s[i++];
            }
        } else {
            out[p++] = s[i++];
        }
    }
    out[p] = 0;
}

int shurl_cli(char args[][128], int argc, shcr_out_fn out, shcr_out_fn err) {
    static char buf[512];
    if (argc < 2) {
        if (err) err("Usage: urlparse <parse|encode|decode|query> STR [KEY]\n");
        return 2;
    }
    if (cr_eq(args[0], "encode")) {
        url_encode_str(args[1], buf, (int)sizeof(buf));
        if (out) { out(buf); out("\n"); }
        return 0;
    }
    if (cr_eq(args[0], "decode")) {
        url_decode_str(args[1], buf, (int)sizeof(buf), 1);
        if (out) { out(buf); out("\n"); }
        return 0;
    }
    if (cr_eq(args[0], "parse") || cr_eq(args[0], "query")) {
        const char *u = args[1];
        char scheme[32], host[128], port[16], path[160], query[256], frag[128];
        int i = 0, k;
        scheme[0] = host[0] = port[0] = path[0] = query[0] = frag[0] = 0;

        /* scheme:// */
        for (k = 0; u[k] && u[k] != ':' && u[k] != '/' && u[k] != '?' && u[k] != '#'; k++) {}
        if (u[k] == ':' && u[k + 1] == '/' && u[k + 2] == '/') {
            int j;
            for (j = 0; j < k && j < 31; j++) scheme[j] = u[j];
            scheme[j] = 0;
            i = k + 3;
            /* host[:port] */
            k = 0;
            while (u[i] && u[i] != ':' && u[i] != '/' && u[i] != '?' && u[i] != '#' && k < 127)
                host[k++] = u[i++];
            host[k] = 0;
            if (u[i] == ':') {
                i++;
                k = 0;
                while (u[i] && u[i] != '/' && u[i] != '?' && u[i] != '#' && k < 15) port[k++] = u[i++];
                port[k] = 0;
            }
        }
        /* path */
        k = 0;
        while (u[i] && u[i] != '?' && u[i] != '#' && k < 159) path[k++] = u[i++];
        path[k] = 0;
        if (!path[0] && host[0]) { path[0] = '/'; path[1] = 0; }
        /* query */
        if (u[i] == '?') {
            i++;
            k = 0;
            while (u[i] && u[i] != '#' && k < 255) query[k++] = u[i++];
            query[k] = 0;
        }
        /* fragment */
        if (u[i] == '#') {
            i++;
            k = 0;
            while (u[i] && k < 127) frag[k++] = u[i++];
            frag[k] = 0;
        }

        if (cr_eq(args[0], "parse")) {
            if (out) {
                out("scheme="); out(scheme); out("\n");
                out("host="); out(host); out("\n");
                if (port[0]) { out("port="); out(port); out("\n"); }
                out("path="); out(path); out("\n");
                if (query[0]) { out("query="); out(query); out("\n"); }
                if (frag[0]) { out("fragment="); out(frag); out("\n"); }
            }
            return 0;
        }

        /* query [KEY] */
        {
            const char *want = argc >= 3 ? args[2] : 0;
            int qi = 0, found = 0;
            while (query[qi]) {
                char rk[128], rv[256], dk[128], dv[256];
                int kl = 0, vl = 0;
                while (query[qi] && query[qi] != '=' && query[qi] != '&' && kl < 127) rk[kl++] = query[qi++];
                rk[kl] = 0;
                if (query[qi] == '=') {
                    qi++;
                    while (query[qi] && query[qi] != '&' && vl < 255) rv[vl++] = query[qi++];
                }
                rv[vl] = 0;
                if (query[qi] == '&') qi++;
                url_decode_str(rk, dk, 128, 1);
                url_decode_str(rv, dv, 256, 1);
                if (want) {
                    if (cr_eq(dk, want)) {
                        if (out) { out(dv); out("\n"); }
                        found = 1;
                    }
                } else {
                    if (out) { out(dk); out("="); out(dv); out("\n"); }
                    found = 1;
                }
            }
            return (want && !found) ? 1 : 0;
        }
    }
    if (err) err("urlparse: sous-commande inconnue\n");
    return 2;
}
