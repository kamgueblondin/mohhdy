/* wf_fetch.h - Lot 67: one HTTP(S) GET with redirects, over a pluggable
 * transport (Mohhdy sockets in the guest, POSIX sockets in host tests).
 * Shared by the shell `fetch` command and the GUI /browser. */
#ifndef WF_FETCH_H
#define WF_FETCH_H
#include <stdint.h>
#include "wf_http.h"
#include "wf_tls.h"
#include "wf_cookie.h"
#include "wf_cache.h"

#define WF_FETCH_MAX_REDIRECTS 5

typedef struct {
    void* net;
    /* resolves host to IPv4; 0 = ok */
    int (*resolve)(void* net, const char* host, uint8_t ip[4]);
    /* opens a TCP connection; returns a handle >= 0 or < 0 */
    int (*connect)(void* net, const uint8_t ip[4], int port);
    int (*send)(void* net, int h, const uint8_t* d, int n);
    int (*recv)(void* net, int h, uint8_t* d, int cap);   /* > 0, 0 = closed, < 0 error */
    void (*close)(void* net, int h);
    int (*rand)(void* net, uint8_t* out, int n);
    void (*log)(void* net, const char* line);              /* optional progress lines */
    const wf_trust_t* trust;
    const char* now;          /* YYYYMMDDHHMMSS or 0 (clock not trusted) */
    int max_redirects;        /* clamped to WF_FETCH_MAX_REDIRECTS; Lot 156:
                               * WF_FETCH_REDIRECT_STOP = the first 3xx is the
                               * answer, its target is never asked for */
    wf_cookie_jar_t* jar;     /* Lot 71: 0 = no cookies; else sent and stored on every hop */
    int keepalive;            /* Lot 72: 1 = HTTP keep-alive, the last connection (TLS session
                               * included) is kept and reused for the same scheme/host/port */
    uint16_t tls_suite;       /* Lot 72: 0 = offer every TLS suite, else only this one */
    wf_cache_t* cache;        /* Lot 73: 0 = no HTTP cache; else plain GETs use it (wf_cache.h) */
    uint32_t now_s;           /* Lot 73: cache clock, seconds */
} wf_fetch_env_t;

typedef struct {
    int status;               /* final HTTP status, 0 if none */
    char url[WF_URL_HOST_MAX + WF_URL_PATH_MAX + 16];   /* final URL */
    char content_type[128];
    int body_len;
    int truncated;
    int encoding;             /* Lot 69: Content-Encoding decoded (WF_ENC_*) */
    int wire_len;             /* body bytes on the wire (compressed) */
    int redirects;
    int cookies_set;          /* Lot 71: Set-Cookie stored over all hops */
    int cookies_sent;         /* cookies sent on the last hop */
    int https;
    uint8_t ip[4];
    /* TLS details of the final hop */
    char suite[40];
    char leaf_cn[64];
    char anchor_cn[64];
    char not_after[15];
    int time_checked;
    int reused;               /* Lot 72: hops sent on a kept-alive connection */
    int connections;          /* Lot 72: new TCP (+TLS) connections opened */
    int unsolicited;          /* Lot 89: bytes seen after the last answer (connection dropped) */
    int cached;               /* Lot 73: 1 served fresh from the cache (no request),
                               * 2 revalidated (304, cached body), 0 from the network */
    char err[160];
} wf_fetch_result_t;

/* 0 when a final response was received (any status), < 0 otherwise. */
int wf_fetch(const wf_fetch_env_t* env, const char* url, uint8_t* body, int cap, wf_fetch_result_t* res);
/* Lot 86: when on, every fetch fails with "network off" and opens nothing. */
void wf_fetch_set_offline(int on);
int wf_fetch_offline(void);

/* Lot 71: a request other than a plain GET. method "POST" sends body
 * (body_len bytes, content type ctype) on the first hop; a 301/302/303
 * answer is followed with a GET without body (as browsers do), 307/308
 * repeat the POST. extra: 0 or header lines each ending with CRLF (an
 * API key header for a configured search API); they are sent to the
 * first host only, never after a redirect to another host. */
#define WF_FETCH_REDIRECT_STOP (-1)
typedef struct {
    const char* method;       /* 0 = "GET" */
    const char* body;
    int body_len;
    const char* ctype;
    const char* extra;
} wf_fetch_req_t;
int wf_fetch_ex(const wf_fetch_env_t* env, const char* url, const wf_fetch_req_t* req, uint8_t* body, int cap,
                wf_fetch_result_t* res);
/* Lot 72: closes the kept-alive connection, if any (close_notify for TLS). */
void wf_fetch_drop(const wf_fetch_env_t* env);
/* Lot 72: connections opened / requests sent on a reused connection since start. */
void wf_fetch_conn_stats(int* opened, int* reused);
/* Lot 89: answers followed by bytes nobody asked for since start; each such
 * connection was closed instead of kept. */
int wf_fetch_unsolicited(void);
#endif
