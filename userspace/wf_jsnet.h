/* wf_jsnet.h - Lot 114: fetch(), Headers, Response and XMLHttpRequest of
 * the page realm (wf_jsnet.c), over the network hook of the page pass
 * (wf_jspage_set_fetch in wf_jsdom.h). Internal to the page pass.
 *
 * Bounds and limits (said in docs/lot114_plan.md): same origin only (no
 * CORS: a cross-origin request fails as a network error, with a log
 * line), WF_DOM_NET_REQS requests per pass, WF_DOM_NET_BYTES per answer
 * (a longer one fails), GET and POST with a string, URLSearchParams
 * (urlencoded) or FormData (multipart, wf_jsapi.c) body, only the
 * Content-Type request header is sent, the answer headers are
 * Content-Type alone (Lot 150-153 added Blob, ArrayBuffer and stream
 * bodies, below). A fetch
 * signal (AbortSignal) rejects the waiting promise when it aborts.
 * The request is made when fetch() or send() is called; the answer is
 * delivered as a task (a 0 ms timer) after the current script, so
 * .then() handlers and onload run after it, in request order. A
 * synchronous XMLHttpRequest (open(m, u, false)) answers in send().
 *
 * Lot 153: Request (node's checks and messages, the body methods of
 * Response, clone() as a tee); fetch(input, init) builds a Request
 * first, so its checks reject the promise (a body with GET or HEAD, a
 * ReadableStream body without duplex 'half'). A ReadableStream body is
 * read to its end before the request goes out (the hook takes a whole
 * body); a stream that errors fails the fetch (TypeError, the error as
 * its cause). Blob and ArrayBuffer bodies are sent as they are.
 * Response(blob).body gives one chunk per blob part. Simulated: the
 * Request fields mode, credentials, cache, redirect, referrer,
 * integrity and keepalive are kept and shown, the hook ignores them;
 * still GET and POST only. */
#ifndef WF_JSNET_H
#define WF_JSNET_H

#include "wf_jsi.h"
#include "wf_jsdom.h"

/* fetch, Headers, Response and XMLHttpRequest on the global object */
int js_net_init(js_vm_t *vm);
/* Lot 115: the arena references this module keeps in statics (wf_jsgc.c) */
void js_net_gc_roots(js_vm_t *vm);

/* from wf_jsdom.c */
int wf_jsdom_resolve(const char *href, char *out, int cap);
int wf_jsdom_same_origin(const char *abs);
int wf_jsdom_request(wf_jsreq_t *r);
int wf_jsdom_can_upload(void);
int wf_jsdom_upload(int op, wf_jsreq_t *r, const uint8_t *d, int n);
int wf_jsdom_task(js_vm_t *vm, jv fn, jv arg);
wf_jspage_stats_t *wf_jsdom_stats(void);

#endif
