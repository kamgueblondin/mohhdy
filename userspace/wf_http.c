/* wf_http.c - Lot 67: URL and HTTP/1.1 response parsing (see wf_http.h). */
#include "wf_http.h"

static int slen(const char* s) { int n = 0; while (s[n]) n++; return n; }
static char lc(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static int put(char* o, int cap, int p, const char* s) {
    while (*s) { if (p >= cap - 1) return -1; o[p++] = *s++; }
    o[p] = 0;
    return p;
}

static int put_int(char* o, int cap, int p, int v) {
    char t[12]; int n = 0;
    if (v == 0) t[n++] = '0';
    while (v > 0 && n < 11) { t[n++] = (char)('0' + v % 10); v /= 10; }
    while (n > 0) { if (p >= cap - 1) return -1; o[p++] = t[--n]; }
    o[p] = 0;
    return p;
}

static int prefix_ci(const char* s, const char* pre) {
    int i;
    for (i = 0; pre[i]; i++) if (lc(s[i]) != pre[i]) return 0;
    return 1;
}

int wf_url_parse(const char* s, wf_url_t* u) {
    int i = 0, h = 0, p = 0, port = -1;
    if (!s || !u) return -1;
    while (*s == ' ' || *s == '\t') s++;
    u->https = 1;
    if (prefix_ci(s, "https://")) { s += 8; }
    else if (prefix_ci(s, "http://")) { s += 7; u->https = 0; }
    else {
        for (i = 0; s[i] && s[i] != '/' && s[i] != '?'; i++)
            if (s[i] == ':' && s[i + 1] == '/' && s[i + 2] == '/') return -1;   /* other scheme */
    }
    for (i = 0; s[i] && s[i] != '/' && s[i] != '?' && s[i] != '#' && s[i] != ':'; i++) {
        char c = lc(s[i]);
        if (c == '@' || c == '[' || c == ' ' || c == '\\') return -1;
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_')) return -1;
        if (h >= WF_URL_HOST_MAX - 1) return -1;
        u->host[h++] = c;
    }
    u->host[h] = 0;
    if (h == 0) return -1;
    if (s[i] == ':') {
        i++;
        port = 0;
        if (s[i] < '0' || s[i] > '9') return -1;
        while (s[i] >= '0' && s[i] <= '9') { port = port * 10 + (s[i] - '0'); if (port > 65535) return -1; i++; }
        if (port == 0) return -1;
        if (s[i] && s[i] != '/' && s[i] != '?' && s[i] != '#') return -1;
    }

    u->port = port > 0 ? port : (u->https ? 443 : 80);
    if (s[i] != '/') u->path[p++] = '/';
    for (; s[i] && s[i] != '#'; i++) {
        char c = s[i];
        if (c == ' ' || c == '\r' || c == '\n' || c == '\t') return -1;   /* no request splitting */
        if ((unsigned char)c < 0x20U || (unsigned char)c >= 0x7fU) return -1;
        if (p >= WF_URL_PATH_MAX - 1) return -1;
        u->path[p++] = c;
    }
    u->path[p] = 0;
    return 0;
}

int wf_url_format(const wf_url_t* u, char* o, int cap) {
    int p = 0;
    if (cap < 1) return 0;
    o[0] = 0;
    p = put(o, cap, p, u->https ? "https://" : "http://");
    if (p >= 0) p = put(o, cap, p, u->host);
    if (p >= 0 && u->port != (u->https ? 443 : 80)) { p = put(o, cap, p, ":"); if (p >= 0) p = put_int(o, cap, p, u->port); }
    if (p >= 0) p = put(o, cap, p, u->path);
    return p < 0 ? slen(o) : p;
}

/* Lot 87: RFC 3986 5.2.4 on the path part (the query is kept as is).
 * "/a/b/../c" is "/a/c", "/a/./b" is "/a/b", "/../x" stays at the root. */
static void remove_dot_segments(char* path) {
    static char outp[WF_URL_PATH_MAX];
    int starts[64];
    int depth = 0, r = 1, w = 0, q, i, trail = 0;
    for (q = 0; path[q] && path[q] != '?'; q++) {}
    if (q == 0 || path[0] != '/') return;
    outp[w++] = '/';
    while (r <= q) {
        int seg = r, len;
        while (seg < q && path[seg] != '/') seg++;
        len = seg - r;
        trail = 0;
        if (len == 1 && path[r] == '.') {
            trail = 1;
        } else if (len == 2 && path[r] == '.' && path[r + 1] == '.') {
            if (depth > 0) w = starts[--depth];
            trail = 1;
        } else if (len > 0 || seg < q) {
            if (depth < 64) starts[depth++] = w;
            for (i = r; i < seg && w < WF_URL_PATH_MAX - 2; i++) outp[w++] = path[i];
            if (seg < q) outp[w++] = '/';
        }
        r = seg + 1;
    }
    /* "." or ".." as the last segment leaves a directory: "/a/b/.." -> "/a/" */
    (void)trail;
    for (i = q; path[i] && w < WF_URL_PATH_MAX - 1; i++) outp[w++] = path[i];
    outp[w] = 0;
    for (i = 0; i <= w; i++) path[i] = outp[i];
}

int wf_url_resolve(const wf_url_t* b, const char* loc, wf_url_t* out) {
    static char tmp[WF_URL_HOST_MAX + WF_URL_PATH_MAX + 16];
    int p = 0, i, last = 0;
    if (!loc || !loc[0]) return -1;
    while (*loc == ' ') loc++;
    if (prefix_ci(loc, "http://") || prefix_ci(loc, "https://")) return wf_url_parse(loc, out);
    if (loc[0] == '/' && loc[1] == '/') {
        p = put(tmp, (int)sizeof(tmp), 0, b->https ? "https:" : "http:");
        if (p < 0 || put(tmp, (int)sizeof(tmp), p, loc) < 0) return -1;
        return wf_url_parse(tmp, out);
    }
    *out = *b;
    if (loc[0] == '/') {
        p = 0;
    } else if (loc[0] == '?') {
        /* Lot 71: "?query" keeps the whole base path (RFC 3986 5.2.2), a
         * form whose action is "?q=" used to land on the directory */
        for (i = 0; b->path[i] && b->path[i] != '?'; i++) {}
        p = i;
    } else {
        /* relative: keep the base directory (up to the last '/', before any query) */
        for (i = 0; b->path[i] && b->path[i] != '?'; i++) if (b->path[i] == '/') last = i;
        p = last + 1;
    }
    for (i = 0; loc[i] && loc[i] != '#'; i++) {
        char c = loc[i];
        if ((unsigned char)c <= 0x20U || (unsigned char)c >= 0x7fU) return -1;
        if (p >= WF_URL_PATH_MAX - 1) return -1;
        out->path[p++] = c;
    }
    out->path[p] = 0;
    if (out->path[0] != '/') return -1;
    remove_dot_segments(out->path);
    return 0;
}

int wf_http_build_get(const wf_url_t* u, char* o, int cap) { return wf_http_build_request(u, "GET", 0, -1, 0, o, cap); }

/* Lot 71: GET or POST; ctype and the body length only for a body
 * (body_len >= 0), extra: header lines ending with CRLF (or 0). Header
 * values with CR/LF are refused (no header injection). */
int wf_http_build_request(const wf_url_t* u, const char* method, const char* ctype, int body_len, const char* extra,
                          char* o, int cap) {
    return wf_http_build_request_ka(u, method, ctype, body_len, extra, 0, o, cap);
}

int wf_http_build_request_ka(const wf_url_t* u, const char* method, const char* ctype, int body_len, const char* extra,
                             int keepalive, char* o, int cap) {
    int p = 0, i;
    if (ctype) for (i = 0; ctype[i]; i++) if (ctype[i] == '\r' || ctype[i] == '\n') return -1;
    if (extra) {
        /* every line must end with CRLF and no bare CR / LF in between */
        for (i = 0; extra[i]; i++) {
            if (extra[i] == '\n' && (i == 0 || extra[i - 1] != '\r')) return -1;
            if (extra[i] == '\r' && extra[i + 1] != '\n') return -1;
        }
        if (i > 0 && (i < 2 || extra[i - 1] != '\n')) return -1;
    }
    p = put(o, cap, p, method);
    if (p >= 0) p = put(o, cap, p, " ");
    if (p >= 0) p = put(o, cap, p, u->path);
    if (p >= 0) p = put(o, cap, p, " HTTP/1.1\r\nHost: ");
    if (p >= 0) p = put(o, cap, p, u->host);
    if (p >= 0 && u->port != (u->https ? 443 : 80)) { p = put(o, cap, p, ":"); if (p >= 0) p = put_int(o, cap, p, u->port); }
    if (p >= 0) p = put(o, cap, p, "\r\nUser-Agent: " WF_HTTP_USER_AGENT "\r\nAccept: text/html,text/plain,*/*\r\n"
                                   "Accept-Encoding: gzip, deflate\r\nConnection: ");
    if (p >= 0) p = put(o, cap, p, keepalive ? "keep-alive\r\n" : "close\r\n");
    if (p >= 0 && body_len >= 0) {
        p = put(o, cap, p, "Content-Type: ");
        if (p >= 0) p = put(o, cap, p, ctype ? ctype : "application/x-www-form-urlencoded");
        if (p >= 0) p = put(o, cap, p, "\r\nContent-Length: ");
        if (p >= 0) p = put_int(o, cap, p, body_len);
        if (p >= 0) p = put(o, cap, p, "\r\n");
    } else if (p >= 0 && body_len == WF_HTTP_CHUNKED) {
        /* Lot 154: a streamed body (fetch with a ReadableStream); no
         * Content-Type line when the page gave none */
        if (ctype && ctype[0]) {
            p = put(o, cap, p, "Content-Type: ");
            if (p >= 0) p = put(o, cap, p, ctype);
            if (p >= 0) p = put(o, cap, p, "\r\n");
        }
        if (p >= 0) p = put(o, cap, p, "Transfer-Encoding: chunked\r\n");
    }
    if (p >= 0 && extra) p = put(o, cap, p, extra);
    if (p >= 0) p = put(o, cap, p, "\r\n");
    return p;
}

/* Lot 154: the size line of one chunk: n in lower-case hex, then CRLF */
int wf_http_chunk_line(int n, char* o, int cap) {
    static const char hx[] = "0123456789abcdef";
    char t[8];
    int k = 0, p = 0;
    if (n < 0) return -1;
    do { t[k++] = hx[n & 15]; n >>= 4; } while (n && k < 8);
    if (cap < k + 3) return -1;
    while (k) o[p++] = t[--k];
    o[p++] = '\r';
    o[p++] = '\n';
    o[p] = 0;
    return p;
}

/* ---------------------------------------------------------------- response */

#define ST_HEAD 0
#define ST_BODY_LEN 1
#define ST_BODY_CLOSE 2
#define ST_CHUNK_SIZE 3
#define ST_CHUNK_DATA 4
#define ST_CHUNK_CRLF 5
#define ST_TRAILER 6
#define ST_DONE 7

void wf_http_resp_init(wf_http_resp_t* r, uint8_t* body, int cap) {
    uint8_t* z = (uint8_t*)r;
    int i;
    for (i = 0; i < (int)sizeof(*r); i++) z[i] = 0;
    r->body = body;
    r->body_cap = cap;
    r->content_length = -1;
}

static int fail(wf_http_resp_t* r, const char* why) {
    r->error = -1;
    r->error_text = why;
    return -1;
}

static void body_put(wf_http_resp_t* r, const uint8_t* d, int n) {
    int i;
    for (i = 0; i < n; i++) {
        if (r->body_len < r->body_cap) r->body[r->body_len++] = d[i];
        else r->truncated = 1;
    }
    r->total_body += n;
}

static void copy_val(const char* v, int n, char* out, int cap) {
    int i, k = 0;
    while (n > 0 && (*v == ' ' || *v == '\t')) { v++; n--; }
    while (n > 0 && (v[n - 1] == ' ' || v[n - 1] == '\t')) n--;
    for (i = 0; i < n && k < cap - 1; i++) out[k++] = v[i];
    out[k] = 0;
}

static int parse_head(wf_http_resp_t* r) {
    char* h = r->hdr;
    int n = r->hdr_len, p = 0, i, saw_len = 0;
    /* status line */
    if (n < 12 || !(h[0] == 'H' && h[1] == 'T' && h[2] == 'T' && h[3] == 'P' && h[4] == '/' && h[5] == '1' && h[6] == '.'))
        return fail(r, "not an HTTP/1.x response");
    if (h[8] != ' ' || h[9] < '1' || h[9] > '5' || h[10] < '0' || h[10] > '9' || h[11] < '0' || h[11] > '9')
        return fail(r, "bad status line");
    r->status = (h[9] - '0') * 100 + (h[10] - '0') * 10 + (h[11] - '0');
    if (h[7] == '0') r->conn_close = 1;          /* HTTP/1.0: closes unless it says keep-alive */
    for (p = 12; p < n && h[p] != '\n'; p++) {}
    {
        int s = 13 < p ? 13 : p, e = p;
        if (e > s && h[e - 1] == '\r') e--;
        copy_val(h + s, e - s, r->reason, (int)sizeof(r->reason));
    }
    p++;
    while (p < n) {
        int ls = p, le, colon = -1;
        for (le = p; le < n && h[le] != '\n'; le++) {}
        p = le + 1;
        if (le > ls && h[le - 1] == '\r') le--;
        if (le == ls) break;
        for (i = ls; i < le; i++) if (h[i] == ':') { colon = i; break; }
        if (colon <= ls) return fail(r, "bad header line");
        {
            int nl = colon - ls;
            const char* name = h + ls;
            const char* val = h + colon + 1;
            int vl = le - colon - 1;
            if (nl == 14 && prefix_ci(name, "content-length")) {
                long v = 0;
                char tmp[24];
                copy_val(val, vl, tmp, (int)sizeof(tmp));
                if (!tmp[0]) return fail(r, "bad Content-Length");
                for (i = 0; tmp[i]; i++) {
                    if (tmp[i] < '0' || tmp[i] > '9' || v > 100000000L) return fail(r, "bad Content-Length");
                    v = v * 10 + (tmp[i] - '0');
                }
                if (saw_len && v != r->content_length) return fail(r, "conflicting Content-Length");
                r->content_length = v;
                saw_len = 1;
            } else if (nl == 17 && prefix_ci(name, "transfer-encoding")) {
                char tmp[64];
                int k;
                copy_val(val, vl, tmp, (int)sizeof(tmp));
                for (k = 0; tmp[k]; k++) tmp[k] = lc(tmp[k]);
                k = slen(tmp);
                if (k >= 7 && tmp[k - 7] == 'c' && prefix_ci(tmp + k - 7, "chunked")) r->chunked = 1;
                else if (!(k == 8 && prefix_ci(tmp, "identity"))) return fail(r, "unsupported Transfer-Encoding");
            } else if (nl == 10 && prefix_ci(name, "connection")) {
                char tmp[64];
                int k;
                copy_val(val, vl, tmp, (int)sizeof(tmp));
                for (k = 0; tmp[k]; k++) {
                    if (prefix_ci(tmp + k, "close")) r->conn_close = 1;
                    if (prefix_ci(tmp + k, "keep-alive")) r->conn_close = 0;
                }
            } else if (nl == 8 && prefix_ci(name, "location")) {
                copy_val(val, vl, r->location, (int)sizeof(r->location));
            } else if (nl == 12 && prefix_ci(name, "content-type")) {
                copy_val(val, vl, r->content_type, (int)sizeof(r->content_type));
            } else if (nl == 16 && prefix_ci(name, "content-encoding")) {
                char tmp[32];
                copy_val(val, vl, tmp, (int)sizeof(tmp));
                if (prefix_ci(tmp, "identity") && slen(tmp) == 8) r->content_encoding = 0;
                else if ((prefix_ci(tmp, "gzip") && slen(tmp) == 4) || (prefix_ci(tmp, "x-gzip") && slen(tmp) == 6)) r->content_encoding = 1;
                else if (prefix_ci(tmp, "deflate") && slen(tmp) == 7) r->content_encoding = 2;
                else return fail(r, "unsupported Content-Encoding (only gzip and deflate)");
            }
        }
    }
    /* Lot 69: a compressed body is inflated in place in the same buffer;
     * keeping the wire bytes to a third leaves room for about 3x + the
     * consumed input of decoded output (HTML compresses 5-8x). */
    if (r->content_encoding) r->body_cap = r->body_cap / 3;
    if (r->chunked) { r->content_length = -1; r->state = ST_CHUNK_SIZE; r->line_len = 0; }
    else if (r->status == 204 || r->status == 304 || (r->status >= 100 && r->status < 200)) r->state = ST_DONE;
    else if (r->content_length >= 0) { r->remaining = r->content_length; r->state = r->remaining ? ST_BODY_LEN : ST_DONE; }
    else { r->state = ST_BODY_CLOSE; r->conn_close = 1; }
    return 0;
}

int wf_http_feed(wf_http_resp_t* r, const uint8_t* d, int n) {
    int i = 0;
    if (r->error) return r->error;
    while (i < n && r->state != ST_DONE) {
        if (r->state == ST_HEAD) {
            char c = (char)d[i++];
            if (r->hdr_len >= WF_HTTP_HDR_MAX - 1) return fail(r, "headers too large");
            r->hdr[r->hdr_len++] = c;
            r->hdr[r->hdr_len] = 0;
            if (c == '\n' && r->hdr_len >= 2 &&
                ((r->hdr_len >= 4 && r->hdr[r->hdr_len - 2] == '\r' && r->hdr[r->hdr_len - 3] == '\n') ||
                 r->hdr[r->hdr_len - 2] == '\n')) {
                if (parse_head(r) != 0) return -1;
                /* 1xx interim: start over */
                if (r->status >= 100 && r->status < 200) { r->hdr_len = 0; r->state = ST_HEAD; }
            }
        } else if (r->state == ST_BODY_LEN) {
            int k = n - i;
            if (k > r->remaining) k = (int)r->remaining;
            body_put(r, d + i, k);
            i += k;
            r->remaining -= k;
            if (r->remaining == 0) r->state = ST_DONE;
        } else if (r->state == ST_BODY_CLOSE) {
            body_put(r, d + i, n - i);
            i = n;
        } else if (r->state == ST_CHUNK_SIZE || r->state == ST_CHUNK_CRLF || r->state == ST_TRAILER) {
            char c = (char)d[i++];
            if (c != '\n') {
                if (r->line_len >= (int)sizeof(r->line) - 1) return fail(r, "chunk line too long");
                r->line[r->line_len++] = c;
                continue;
            }
            if (r->line_len > 0 && r->line[r->line_len - 1] == '\r') r->line_len--;
            r->line[r->line_len] = 0;
            if (r->state == ST_CHUNK_CRLF) {
                if (r->line_len != 0) return fail(r, "missing CRLF after chunk");
                r->state = ST_CHUNK_SIZE;
            } else if (r->state == ST_TRAILER) {
                if (r->line_len == 0) r->state = ST_DONE;
            } else {
                long v = 0;
                int k, digits = 0;
                for (k = 0; k < r->line_len && r->line[k] != ';'; k++) {
                    char h = lc(r->line[k]);
                    int x;
                    if (h == ' ' || h == '\t') continue;
                    if (h >= '0' && h <= '9') x = h - '0';
                    else if (h >= 'a' && h <= 'f') x = h - 'a' + 10;
                    else return fail(r, "bad chunk size");
                    if (v > 0x1000000L) return fail(r, "chunk too large");
                    v = v * 16 + x;
                    digits++;
                }
                if (!digits) return fail(r, "bad chunk size");
                if (v == 0) r->state = ST_TRAILER;
                else { r->remaining = v; r->state = ST_CHUNK_DATA; }
            }
            r->line_len = 0;
        } else if (r->state == ST_CHUNK_DATA) {
            int k = n - i;
            if (k > r->remaining) k = (int)r->remaining;
            body_put(r, d + i, k);
            i += k;
            r->remaining -= k;
            if (r->remaining == 0) { r->state = ST_CHUNK_CRLF; r->line_len = 0; }
        }
    }
    if (r->state == ST_DONE) { r->trailing += n - i; r->done = 1; return 1; }
    return 0;
}

int wf_http_eof(wf_http_resp_t* r) {
    if (r->error) return r->error;
    if (r->state == ST_DONE) { r->done = 1; return 1; }
    if (r->state == ST_BODY_CLOSE) { r->state = ST_DONE; r->done = 1; return 1; }
    if (r->state == ST_HEAD) return fail(r, "connection closed before the response headers");
    return fail(r, "connection closed before the end of the body");
}
