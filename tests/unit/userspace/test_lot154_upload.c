/* Lot 154 (US-031): streamed request bodies (userspace/wf_upload.c) and
 * the chunked request head of wf_http.c, over an in-memory transport.
 *
 * The transport records every byte the session sends, per connection,
 * and replays a canned answer. The tests check the wire format against
 * RFC 9112 (the head, "Transfer-Encoding: chunked", lower-case hex size
 * lines, the last chunk), that each chunk leaves before the next one is
 * given (the bytes are on the wire right after wf_upload_chunk returns),
 * the split of large chunks, the answer (plain, chunked, gzip-encoded,
 * Set-Cookie into the jar), redirects (303 followed with a GET on a new
 * connection, 307/308 refused as a browser does), the session bound,
 * aborts, and errors (DNS, connect, send failures, a cut answer). The
 * byte strings were written by hand from the RFC; the gzip answer is
 * made with the codec of wf_deflate.c and decoded by wf_inflate.c. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_upload.h"
#include "wf_http.h"
#include "wf_deflate.h"

#define SENT_MAX 300000
static char g_sent[4][SENT_MAX];
static int g_sent_len[4];
static const char *g_replies[4];
static int g_reply_len[4];
static int g_nrep, g_next, g_off[4], g_connects, g_closes, g_fail_send_after, g_sends;
static char g_logs[2048];

static int m_resolve(void *n, const char *h, uint8_t ip[4]) {
    (void)n;
    if (strcmp(h, "nx.test") == 0) return -1;
    ip[0] = 10; ip[1] = 0; ip[2] = 2; ip[3] = 2;
    return 0;
}
static int m_connect(void *n, const uint8_t ip[4], int port) {
    (void)n; (void)ip; (void)port;
    if (g_next >= g_nrep) return -1;
    g_connects++;
    g_sent_len[g_next] = 0;
    g_off[g_next] = 0;
    return g_next++;
}
static int m_send(void *n, int h, const uint8_t *d, int len) {
    (void)n;
    g_sends++;
    if (g_fail_send_after && g_sends > g_fail_send_after) return -1;
    if (len > 700) len = 700;                      /* short writes: the session loops */
    if (g_sent_len[h] + len > SENT_MAX) return -1;
    memcpy(g_sent[h] + g_sent_len[h], d, (size_t)len);
    g_sent_len[h] += len;
    g_sent[h][g_sent_len[h]] = 0;
    return len;
}
static int m_recv(void *n, int h, uint8_t *d, int cap) {
    int left = g_reply_len[h] - g_off[h], k;
    (void)n;
    if (left <= 0) return 0;
    k = left < 5 ? left : 5;
    if (k > cap) k = cap;
    memcpy(d, g_replies[h] + g_off[h], (size_t)k);
    g_off[h] += k;
    return k;
}
static void m_close(void *n, int h) { (void)n; (void)h; g_closes++; }
static int m_rand(void *n, uint8_t *o, int len) { (void)n; memset(o, 3, (size_t)len); return 0; }
static void m_log(void *n, const char *line) {
    (void)n;
    if (strlen(g_logs) + strlen(line) + 2 < sizeof(g_logs)) { strcat(g_logs, line); strcat(g_logs, "\n"); }
}

static wf_fetch_env_t g_env;
static wf_cookie_jar_t g_jar;
static wf_fetch_result_t g_res;
static uint8_t g_body[4096];
static char g_err[160];

static void setup(int nrep) {
    memset(&g_env, 0, sizeof(g_env));
    g_env.resolve = m_resolve; g_env.connect = m_connect; g_env.send = m_send; g_env.recv = m_recv;
    g_env.close = m_close; g_env.rand = m_rand; g_env.log = m_log; g_env.max_redirects = 5;
    g_nrep = nrep;
    g_next = 0; g_connects = 0; g_closes = 0; g_fail_send_after = 0; g_sends = 0;
    g_logs[0] = 0;
    wf_fetch_drop(&g_env);
}

static void reply(int i, const char *s) { g_replies[i] = s; g_reply_len[i] = (int)strlen(s); }

static const char *OK = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 6\r\n\r\ngot it";

/* the head of a chunked POST, then each chunk as it is given */
static void test_upload_wire_format(void) {
    static const char want_head[] =
        "POST /lot154/up HTTP/1.1\r\nHost: 10.0.2.2:8067\r\nUser-Agent: Mozilla/5.0 (Mohhdy OS; i686) MohhdyWeb/157\r\n"
        "Accept: text/html,text/plain,*/*\r\nAccept-Encoding: gzip, deflate\r\nConnection: close\r\n"
        "Content-Type: text/plain\r\nTransfer-Encoding: chunked\r\n\r\n";
    int hl = (int)strlen(want_head);
    setup(1);
    reply(0, OK);
    TEST_ASSERT_EQUAL(0, wf_upload_begin(&g_env, "http://10.0.2.2:8067/lot154/up", "POST", "text/plain", g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL(1, wf_upload_state()->active);
    TEST_ASSERT_EQUAL(hl, g_sent_len[0]);
    TEST_ASSERT_EQUAL_STRING(want_head, g_sent[0]);
    /* the first chunk is on the wire before the second is given */
    TEST_ASSERT_EQUAL(0, wf_upload_chunk((const uint8_t *)"ab", 2));
    TEST_ASSERT_EQUAL_STRING("2\r\nab\r\n", g_sent[0] + hl);
    TEST_ASSERT_EQUAL(0, wf_upload_chunk((const uint8_t *)"0123456789abcdefXYZ", 19));
    TEST_ASSERT_EQUAL_STRING("2\r\nab\r\n13\r\n0123456789abcdefXYZ\r\n", g_sent[0] + hl);
    TEST_ASSERT_EQUAL(0, wf_upload_chunk((const uint8_t *)"", 0));           /* nothing: an empty chunk would end the body */
    TEST_ASSERT_EQUAL(2, wf_upload_state()->chunks);
    TEST_ASSERT_EQUAL(21, (int)wf_upload_state()->bytes);
    TEST_ASSERT_EQUAL(0, wf_upload_finish(g_body, (int)sizeof(g_body), &g_res));
    TEST_ASSERT_EQUAL_STRING("2\r\nab\r\n13\r\n0123456789abcdefXYZ\r\n0\r\n\r\n", g_sent[0] + hl);
    TEST_ASSERT_EQUAL(200, g_res.status);
    TEST_ASSERT_EQUAL(6, g_res.body_len);
    TEST_ASSERT_EQUAL(0, memcmp(g_body, "got it", 6));
    TEST_ASSERT_EQUAL_STRING("text/plain", g_res.content_type);
    TEST_ASSERT_EQUAL_STRING("http://10.0.2.2:8067/lot154/up", g_res.url);
    TEST_ASSERT_EQUAL(0, wf_upload_state()->active);
    TEST_ASSERT_EQUAL(1, g_closes);
    TEST_ASSERT_NOT_NULL(strstr(g_logs, "upload: connect 10.0.2.2"));
}

/* no Content-Type line when the page gave none; PUT keeps its method */
static void test_upload_head_variants(void) {
    setup(1);
    reply(0, OK);
    TEST_ASSERT_EQUAL(0, wf_upload_begin(&g_env, "http://h.test/x?q=1", "PUT", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_TRUE(strncmp(g_sent[0], "PUT /x?q=1 HTTP/1.1\r\nHost: h.test\r\n", 35) == 0);
    TEST_ASSERT_NULL(strstr(g_sent[0], "Content-Type"));
    TEST_ASSERT_NULL(strstr(g_sent[0], "Content-Length"));
    TEST_ASSERT_NOT_NULL(strstr(g_sent[0], "Transfer-Encoding: chunked\r\n\r\n"));
    TEST_ASSERT_EQUAL(0, wf_upload_finish(g_body, (int)sizeof(g_body), &g_res));
    /* an empty stream: the head and the last chunk only */
    TEST_ASSERT_NOT_NULL(strstr(g_sent[0], "chunked\r\n\r\n0\r\n\r\n"));
    /* a GET or HEAD has no body; a CR in the type is refused */
    setup(1);
    TEST_ASSERT_EQUAL(-1, wf_upload_begin(&g_env, "http://h.test/", "GET", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL_STRING("a GET or HEAD request has no body", g_err);
    TEST_ASSERT_EQUAL(0, g_connects);
    TEST_ASSERT_EQUAL(-1, wf_upload_begin(&g_env, "http://h.test/", "POST", "text/plain\r\nX-Evil: 1", g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL_STRING("request too long", g_err);
    TEST_ASSERT_EQUAL(0, wf_upload_state()->active);
}

/* the size line: lower-case hex, no leading zeros, CRLF */
static void test_chunk_line(void) {
    char b[16];
    TEST_ASSERT_EQUAL(3, wf_http_chunk_line(0, b, (int)sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("0\r\n", b);
    TEST_ASSERT_EQUAL(4, wf_http_chunk_line(255, b, (int)sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("ff\r\n", b);
    TEST_ASSERT_EQUAL(7, wf_http_chunk_line(65536, b, (int)sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("10000\r\n", b);
    TEST_ASSERT_EQUAL(10, wf_http_chunk_line(0x7fffffff, b, (int)sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("7fffffff\r\n", b);
    TEST_ASSERT_EQUAL(-1, wf_http_chunk_line(-1, b, (int)sizeof(b)));
    TEST_ASSERT_EQUAL(-1, wf_http_chunk_line(4096, b, 5));
}

/* a stream chunk larger than WF_UPLOAD_CHUNK_MAX goes out as several */
static void test_upload_split_large(void) {
    static uint8_t big[150000];
    int i, hl, pos, total = 0, chunks = 0;
    for (i = 0; i < (int)sizeof(big); i++) big[i] = (uint8_t)('a' + i % 26);
    setup(1);
    reply(0, OK);
    TEST_ASSERT_EQUAL(0, wf_upload_begin(&g_env, "http://h.test/big", "POST", "application/octet-stream", g_err, (int)sizeof(g_err)));
    hl = g_sent_len[0];
    TEST_ASSERT_EQUAL(0, wf_upload_chunk(big, (int)sizeof(big)));
    TEST_ASSERT_EQUAL(3, wf_upload_state()->chunks);
    TEST_ASSERT_EQUAL(0, wf_upload_finish(g_body, (int)sizeof(g_body), &g_res));
    /* decode the body as a server would: size line, bytes, CRLF */
    pos = hl;
    for (;;) {
        int n = 0;
        while (g_sent[0][pos] != '\r') {
            char c = g_sent[0][pos++];
            n = n * 16 + (c >= 'a' ? c - 'a' + 10 : c - '0');
        }
        TEST_ASSERT_EQUAL('\n', g_sent[0][pos + 1]);
        pos += 2;
        if (n == 0) break;
        TEST_ASSERT_TRUE(n <= WF_UPLOAD_CHUNK_MAX);
        TEST_ASSERT_EQUAL(0, memcmp(g_sent[0] + pos, big + total, (size_t)n));
        total += n;
        pos += n;
        TEST_ASSERT_EQUAL(0, memcmp(g_sent[0] + pos, "\r\n", 2));
        pos += 2;
        chunks++;
    }
    TEST_ASSERT_EQUAL(0, memcmp(g_sent[0] + pos, "\r\n", 2));
    TEST_ASSERT_EQUAL(pos + 2, g_sent_len[0]);
    TEST_ASSERT_EQUAL((int)sizeof(big), total);
    TEST_ASSERT_EQUAL(3, chunks);
}

/* the answer: chunked, gzip-encoded, with a cookie */
static void test_upload_answers(void) {
    static char gz_reply[600];
    static const uint8_t plain[] = "echo154 chunked 3 chunks 12 bytes";
    static uint8_t gz[256];
    int gn, k;
    setup(1);
    reply(0, "HTTP/1.1 201 Created\r\nTransfer-Encoding: chunked\r\nContent-Type: text/plain\r\nSet-Cookie: up=1; Path=/\r\n\r\n"
             "5\r\nhello\r\n6\r\n world\r\n0\r\n\r\n");
    wf_cookie_jar_init(&g_jar);
    g_env.jar = &g_jar;
    TEST_ASSERT_EQUAL(0, wf_upload_begin(&g_env, "http://h.test/a", "POST", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL(0, wf_upload_chunk((const uint8_t *)"x", 1));
    TEST_ASSERT_EQUAL(0, wf_upload_finish(g_body, (int)sizeof(g_body), &g_res));
    TEST_ASSERT_EQUAL(201, g_res.status);
    TEST_ASSERT_EQUAL(11, g_res.body_len);
    TEST_ASSERT_EQUAL(0, memcmp(g_body, "hello world", 11));
    TEST_ASSERT_EQUAL(1, g_res.cookies_set);
    /* the next upload to the host sends the cookie */
    setup(1);
    g_env.jar = &g_jar;
    reply(0, OK);
    TEST_ASSERT_EQUAL(0, wf_upload_begin(&g_env, "http://h.test/b", "POST", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_NOT_NULL(strstr(g_sent[0], "Cookie: up=1\r\n"));
    TEST_ASSERT_EQUAL(0, wf_upload_finish(g_body, (int)sizeof(g_body), &g_res));
    g_env.jar = 0;
    /* Content-Encoding: gzip is decoded */
    gn = wf_z_compress(WF_Z_GZIP, plain, (int)strlen((const char *)plain), gz, (int)sizeof(gz));
    TEST_ASSERT_TRUE(gn > 0);
    k = snprintf(gz_reply, sizeof(gz_reply), "HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\nContent-Length: %d\r\n\r\n", gn);
    memcpy(gz_reply + k, gz, (size_t)gn);
    setup(1);
    g_replies[0] = gz_reply;
    g_reply_len[0] = k + gn;
    TEST_ASSERT_EQUAL(0, wf_upload_begin(&g_env, "http://h.test/z", "POST", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL(0, wf_upload_finish(g_body, (int)sizeof(g_body), &g_res));
    TEST_ASSERT_EQUAL((int)strlen((const char *)plain), g_res.body_len);
    TEST_ASSERT_EQUAL(0, memcmp(g_body, plain, strlen((const char *)plain)));
    TEST_ASSERT_EQUAL(1, g_res.encoding);
}

/* 303 goes on with a GET without body; 307 and 308 cannot resend */
static void test_upload_redirects(void) {
    setup(2);
    reply(0, "HTTP/1.1 303 See Other\r\nLocation: /done?id=7\r\nContent-Length: 0\r\n\r\n");
    reply(1, "HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\ndone");
    TEST_ASSERT_EQUAL(0, wf_upload_begin(&g_env, "http://h.test/form", "POST", "text/plain", g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL(0, wf_upload_chunk((const uint8_t *)"data", 4));
    TEST_ASSERT_EQUAL(0, wf_upload_finish(g_body, (int)sizeof(g_body), &g_res));
    TEST_ASSERT_EQUAL(200, g_res.status);
    TEST_ASSERT_EQUAL(1, g_res.redirects);
    TEST_ASSERT_EQUAL(0, memcmp(g_body, "done", 4));
    TEST_ASSERT_EQUAL_STRING("http://h.test/done?id=7", g_res.url);
    TEST_ASSERT_TRUE(strncmp(g_sent[1], "GET /done?id=7 HTTP/1.1\r\n", 25) == 0);
    TEST_ASSERT_NULL(strstr(g_sent[1], "Transfer-Encoding"));
    TEST_ASSERT_EQUAL(2, g_connects);
    wf_fetch_drop(&g_env);
    setup(1);
    reply(0, "HTTP/1.1 307 Temporary Redirect\r\nLocation: /again\r\nContent-Length: 0\r\n\r\n");
    TEST_ASSERT_EQUAL(0, wf_upload_begin(&g_env, "http://h.test/form", "POST", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL(-1, wf_upload_finish(g_body, (int)sizeof(g_body), &g_res));
    TEST_ASSERT_EQUAL(307, g_res.status);
    TEST_ASSERT_EQUAL_STRING("redirect 307: a stream body cannot be sent again", g_res.err);
    TEST_ASSERT_EQUAL(1, g_connects);
    setup(1);
    reply(0, "HTTP/1.1 308 Permanent Redirect\r\nLocation: /again\r\nContent-Length: 0\r\n\r\n");
    TEST_ASSERT_EQUAL(0, wf_upload_begin(&g_env, "http://h.test/form", "POST", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL(-1, wf_upload_finish(g_body, (int)sizeof(g_body), &g_res));
    TEST_ASSERT_EQUAL_STRING("redirect 308: a stream body cannot be sent again", g_res.err);
}

/* one session at a time; abort closes without the last chunk */
static void test_upload_session_bound_and_abort(void) {
    int done0, ab0, done1, ab1;
    wf_upload_stats(&done0, &ab0);
    setup(2);
    reply(0, OK);
    reply(1, OK);
    TEST_ASSERT_EQUAL(0, wf_upload_begin(&g_env, "http://h.test/1", "POST", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL(-1, wf_upload_begin(&g_env, "http://h.test/2", "POST", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL_STRING("an upload is already in progress", g_err);
    TEST_ASSERT_EQUAL(1, g_connects);
    TEST_ASSERT_EQUAL(0, wf_upload_chunk((const uint8_t *)"part", 4));
    wf_upload_abort();
    TEST_ASSERT_EQUAL(0, wf_upload_state()->active);
    TEST_ASSERT_EQUAL(1, g_closes);
    TEST_ASSERT_NULL(strstr(g_sent[0], "0\r\n\r\n"));         /* the server sees an incomplete body */
    TEST_ASSERT_EQUAL(-1, wf_upload_chunk((const uint8_t *)"x", 1));
    TEST_ASSERT_EQUAL(-1, wf_upload_finish(g_body, (int)sizeof(g_body), &g_res));
    TEST_ASSERT_EQUAL_STRING("no upload in progress", g_res.err);
    wf_upload_abort();                                        /* twice: nothing */
    /* a new session after the abort */
    TEST_ASSERT_EQUAL(0, wf_upload_begin(&g_env, "http://h.test/2", "POST", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL(0, wf_upload_finish(g_body, (int)sizeof(g_body), &g_res));
    wf_upload_stats(&done1, &ab1);
    TEST_ASSERT_EQUAL(done0 + 1, done1);
    TEST_ASSERT_EQUAL(ab0 + 1, ab1);
}

static void test_upload_errors(void) {
    setup(1);
    TEST_ASSERT_EQUAL(-1, wf_upload_begin(&g_env, "http://nx.test/", "POST", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL_STRING("DNS: cannot resolve nx.test", g_err);
    setup(0);
    TEST_ASSERT_EQUAL(-1, wf_upload_begin(&g_env, "http://h.test/", "POST", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL_STRING("TCP connect failed", g_err);
    TEST_ASSERT_EQUAL(-1, wf_upload_begin(&g_env, "ftp:/x", "POST", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL_STRING("bad URL", g_err);
    /* a send failure in the middle: the chunk fails, finish reports it */
    setup(1);
    reply(0, OK);
    TEST_ASSERT_EQUAL(0, wf_upload_begin(&g_env, "http://h.test/", "POST", 0, g_err, (int)sizeof(g_err)));
    g_fail_send_after = g_sends + 1;
    TEST_ASSERT_EQUAL(-1, wf_upload_chunk((const uint8_t *)"abc", 3));
    TEST_ASSERT_EQUAL(1, wf_upload_state()->failed);
    TEST_ASSERT_EQUAL(-1, wf_upload_chunk((const uint8_t *)"d", 1));
    TEST_ASSERT_EQUAL(-1, wf_upload_finish(g_body, (int)sizeof(g_body), &g_res));
    TEST_ASSERT_EQUAL_STRING("send failed", g_res.err);
    TEST_ASSERT_EQUAL(0, wf_upload_state()->active);
    /* an answer cut before its end */
    setup(1);
    reply(0, "HTTP/1.1 200 OK\r\nContent-Length: 50\r\n\r\nshort");
    TEST_ASSERT_EQUAL(0, wf_upload_begin(&g_env, "http://h.test/", "POST", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL(-1, wf_upload_finish(g_body, (int)sizeof(g_body), &g_res));
    TEST_ASSERT_TRUE(strncmp(g_res.err, "HTTP: ", 6) == 0);
    /* network off refuses before any connection */
    setup(1);
    wf_fetch_set_offline(1);
    TEST_ASSERT_EQUAL(-1, wf_upload_begin(&g_env, "http://h.test/", "POST", 0, g_err, (int)sizeof(g_err)));
    TEST_ASSERT_EQUAL_STRING("network off", g_err);
    wf_fetch_set_offline(0);
    TEST_ASSERT_EQUAL(0, g_connects);
}

int main(void) {
    unity_init();
    RUN_TEST(test_upload_wire_format);
    RUN_TEST(test_upload_head_variants);
    RUN_TEST(test_chunk_line);
    RUN_TEST(test_upload_split_large);
    RUN_TEST(test_upload_answers);
    RUN_TEST(test_upload_redirects);
    RUN_TEST(test_upload_session_bound_and_abort);
    RUN_TEST(test_upload_errors);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
