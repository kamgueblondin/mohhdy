/* wf_upload.c - Lot 154: streamed (chunked) request bodies (see wf_upload.h). */
#include "wf_upload.h"
#include "wf_dns.h"
#include "wf_inflate.h"

typedef struct { const wf_fetch_env_t* env; int h; } ubridge_t;

static wf_tls_t g_utls;
static wf_http_resp_t g_uresp;
static ubridge_t g_ubr;
static wf_url_t g_uurl;
static wf_upload_state_t g_us;
static const wf_fetch_env_t* g_uenv;
static int g_udone, g_uabort;

static int ub_send(void* io, const uint8_t* d, int n) { ubridge_t* b = (ubridge_t*)io; return b->env->send(b->env->net, b->h, d, n); }
static int ub_recv(void* io, uint8_t* d, int n) { ubridge_t* b = (ubridge_t*)io; return b->env->recv(b->env->net, b->h, d, n); }
static int ub_rand(void* io, uint8_t* d, int n) { ubridge_t* b = (ubridge_t*)io; return b->env->rand(b->env->net, d, n); }

static void ucopy(char* d, int cap, const char* s) {
    int i = 0;
    if (cap <= 0) return;
    while (s && s[i] && i < cap - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}

static void uapp(char* d, int cap, const char* s) {
    int i = 0;
    while (i < cap - 1 && d[i]) i++;
    ucopy(d + i, cap - i, s);
}

static int ueq(const char* a, const char* b) { int i; for (i = 0; a[i] && a[i] == b[i]; i++) {} return a[i] == b[i]; }

static void ulog(const char* a, const char* b) {
    static char line[300];
    if (!g_uenv || !g_uenv->log) return;
    ucopy(line, (int)sizeof(line), "upload: ");
    uapp(line, (int)sizeof(line), a);
    uapp(line, (int)sizeof(line), b);
    g_uenv->log(g_uenv->net, line);
}

const wf_upload_state_t* wf_upload_state(void) { return &g_us; }
void wf_upload_stats(int* done, int* aborted) { if (done) *done = g_udone; if (aborted) *aborted = g_uabort; }

static void uclose(void) {
    if (!g_us.active) return;
    if (g_us.https) wf_tls_close(&g_utls);
    g_uenv->close(g_uenv->net, g_ubr.h);
    g_us.active = 0;
}

/* all of d[0..n) on the session's connection */
static int usend(const uint8_t* d, int n) {
    int off = 0, k;
    if (n <= 0) return 0;
    if (g_us.https) return wf_tls_write(&g_utls, d, n) == n ? 0 : -1;
    while (off < n) {
        k = g_uenv->send(g_uenv->net, g_ubr.h, d + off, n - off);
        if (k <= 0) return -1;
        off += k;
    }
    return 0;
}

int wf_upload_begin(const wf_fetch_env_t* env, const char* url, const char* method, const char* ctype,
                    char* err, int errcap) {
    static char head[WF_URL_PATH_MAX + WF_URL_HOST_MAX + WF_COOKIE_HDR + 512];
    static char ck[WF_COOKIE_HDR + 4];
    static char ipb[20];
    uint8_t ip[4];
    int h, n, i;
    const char* extra = 0;
    if (err && errcap > 0) err[0] = 0;
    if (g_us.active) { ucopy(err, errcap, "an upload is already in progress"); return -1; }
    for (i = 0; i < (int)sizeof(g_us); i++) ((uint8_t*)&g_us)[i] = 0;
    g_uenv = env;
    if (wf_fetch_offline()) { ucopy(err, errcap, "network off"); return -1; }
    if (!method || ueq(method, "GET") || ueq(method, "HEAD")) { ucopy(err, errcap, "a GET or HEAD request has no body"); return -1; }
    if (wf_url_parse(url, &g_uurl) != 0) { ucopy(err, errcap, "bad URL"); return -1; }
    if (wf_ipv4_parse(g_uurl.host, ip) != 0 && env->resolve(env->net, g_uurl.host, ip) != 0) {
        ucopy(err, errcap, "DNS: cannot resolve ");
        uapp(err, errcap, g_uurl.host);
        return -1;
    }
    ipb[0] = 0;
    for (i = 0; i < 4; i++) {
        char t[5];
        int v = ip[i], k = 0;
        if (v >= 100) t[k++] = (char)('0' + v / 100);
        if (v >= 10) t[k++] = (char)('0' + (v / 10) % 10);
        t[k++] = (char)('0' + v % 10);
        if (i < 3) t[k++] = '.';
        t[k] = 0;
        uapp(ipb, (int)sizeof(ipb), t);
    }
    ulog("connect ", ipb);
    h = env->connect(env->net, ip, g_uurl.port);
    if (h < 0) { ucopy(err, errcap, "TCP connect failed"); return -1; }
    g_ubr.env = env;
    g_ubr.h = h;
    g_us.active = 1;
    g_us.https = g_uurl.https;
    if (env->jar) {
        int k = wf_cookie_header(env->jar, g_uurl.host, g_uurl.path, g_uurl.https, ck, (int)sizeof(ck));
        if (k > 0) extra = ck;
    }
    n = wf_http_build_request_ka(&g_uurl, method, ctype, WF_HTTP_CHUNKED, extra, 0, head, (int)sizeof(head));
    if (n < 0) { uclose(); ucopy(err, errcap, "request too long"); return -1; }
    if (g_uurl.https) {
        g_utls.io = &g_ubr; g_utls.send = ub_send; g_utls.recv = ub_recv; g_utls.rand = ub_rand;
        g_utls.trust = env->trust; g_utls.host = g_uurl.host; g_utls.now = env->now;
        g_utls.only_suite = env->tls_suite;
        if (wf_tls_handshake(&g_utls) != 0) {
            ucopy(err, errcap, "TLS: ");
            uapp(err, errcap, g_utls.err);
            env->close(env->net, h);
            g_us.active = 0;
            return -1;
        }
    }
    if (usend((const uint8_t*)head, n) != 0) { uclose(); ucopy(err, errcap, "send failed"); return -1; }
    ulog("head sent to ", g_uurl.host);
    return 0;
}

int wf_upload_chunk(const uint8_t* d, int n) {
    static uint8_t line[16];
    int off = 0;
    if (!g_us.active || g_us.failed) return -1;
    while (off < n) {
        int k = n - off > WF_UPLOAD_CHUNK_MAX ? WF_UPLOAD_CHUNK_MAX : n - off;
        int ll = wf_http_chunk_line(k, (char*)line, (int)sizeof(line));
        if (ll < 0 || usend(line, ll) != 0 || usend(d + off, k) != 0 || usend((const uint8_t*)"\r\n", 2) != 0) {
            g_us.failed = 1;
            ucopy(g_us.err, (int)sizeof(g_us.err), g_us.https ? "TLS write failed" : "send failed");
            return -1;
        }
        off += k;
        g_us.chunks++;
        g_us.bytes += k;
    }
    return 0;
}

void wf_upload_abort(void) {
    if (!g_us.active) return;
    ulog("aborted after chunks: ", g_us.failed ? "send failed" : "stream ended early");
    uclose();
    g_uabort++;
}

/* the answer of the session's request, read to its end */
static int uread(uint8_t* body, int cap, wf_fetch_result_t* res) {
    static uint8_t buf[2048];
    int got, n;
    wf_http_resp_init(&g_uresp, body, cap);
    for (;;) {
        got = g_us.https ? wf_tls_read(&g_utls, buf, (int)sizeof(buf)) : g_uenv->recv(g_uenv->net, g_ubr.h, buf, (int)sizeof(buf));
        if (got < 0) {
            ucopy(res->err, (int)sizeof(res->err), g_us.https ? "TLS read: " : "receive failed");
            if (g_us.https) uapp(res->err, (int)sizeof(res->err), g_utls.err);
            return -1;
        }
        if (got == 0) {
            if (wf_http_eof(&g_uresp) < 0) {
                ucopy(res->err, (int)sizeof(res->err), "HTTP: ");
                uapp(res->err, (int)sizeof(res->err), g_uresp.error_text);
                return -1;
            }
            return 0;
        }
        n = wf_http_feed(&g_uresp, buf, got);
        if (n < 0) {
            ucopy(res->err, (int)sizeof(res->err), "HTTP: ");
            uapp(res->err, (int)sizeof(res->err), g_uresp.error_text);
            return -1;
        }
        if (n == 1) return 0;
        if (g_uresp.truncated && g_uresp.status >= 200 && g_uresp.status < 300) return 0;
    }
}

int wf_upload_finish(uint8_t* body, int cap, wf_fetch_result_t* res) {
    int i, rc;
    const wf_fetch_env_t* env = g_uenv;
    uint8_t* z = (uint8_t*)res;
    for (i = 0; i < (int)sizeof(*res); i++) z[i] = 0;
    if (!g_us.active) { ucopy(res->err, (int)sizeof(res->err), "no upload in progress"); return -1; }
    if (g_us.failed) { ucopy(res->err, (int)sizeof(res->err), g_us.err); wf_upload_abort(); return -1; }
    res->https = g_us.https;
    res->connections = 1;
    if (usend((const uint8_t*)"0\r\n\r\n", 5) != 0) {
        ucopy(res->err, (int)sizeof(res->err), "send failed");
        wf_upload_abort();
        return -1;
    }
    rc = uread(body, cap, res);
    uclose();
    if (rc != 0) { g_uabort++; return -1; }
    g_udone++;
    wf_url_format(&g_uurl, res->url, (int)sizeof(res->url));
    if (env->jar && g_uresp.status) {
        int k = wf_cookie_from_head(env->jar, g_uurl.host, g_uurl.path, g_uurl.https, g_uresp.hdr, g_uresp.hdr_len, env->now);
        res->cookies_set += k;
    }
    if (g_uresp.status == 307 || g_uresp.status == 308) {
        ucopy(res->err, (int)sizeof(res->err), "redirect 30x: a stream body cannot be sent again");
        res->err[11] = (char)('0' + g_uresp.status % 10);
        res->status = g_uresp.status;
        return -1;
    }
    if ((g_uresp.status == 301 || g_uresp.status == 302 || g_uresp.status == 303) && g_uresp.location[0]) {
        /* the Fetch Standard: a POST answered 301/302/303 goes on as a
         * GET without body; the kept-alive path of wf_fetch.c does it */
        static wf_url_t next;
        static char nurl[WF_URL_HOST_MAX + WF_URL_PATH_MAX + 16];
        int cookies = res->cookies_set;
        if (wf_url_resolve(&g_uurl, g_uresp.location, &next) != 0 || wf_url_format(&next, nurl, (int)sizeof(nurl)) < 0) {
            ucopy(res->err, (int)sizeof(res->err), "bad redirect location");
            return -1;
        }
        ulog("redirect (GET) to ", nurl);
        rc = wf_fetch_ex(env, nurl, 0, body, cap, res);
        res->redirects++;
        res->cookies_set += cookies;
        return rc;
    }
    res->status = g_uresp.status;
    res->body_len = g_uresp.body_len;
    res->truncated = g_uresp.truncated;
    res->encoding = g_uresp.content_encoding;
    res->wire_len = g_uresp.body_len;
    if (g_uresp.content_encoding != 0 && g_uresp.body_len > 0) {
        int tr = 0, n = wf_decode_body_inplace(g_uresp.content_encoding, body, g_uresp.body_len, cap, &tr);
        if (n < 0) { ucopy(res->err, (int)sizeof(res->err), "HTTP: corrupt gzip/deflate body"); return -1; }
        res->body_len = n;
        if (tr) res->truncated = 1;
    }
    ucopy(res->content_type, (int)sizeof(res->content_type), g_uresp.content_type);
    return 0;
}
