/* wf_guest.h - Lot 67: the Mohhdy (Ring 3) side of the web stack: Mohhdy
 * sockets through the networker, DNS over TCP, entropy, the guest clock
 * and the root store from the initrd. One entry point shared by the shell
 * `fetch` / `http-get` commands and the GUI /browser. */
#ifndef WF_GUEST_H
#define WF_GUEST_H
#include "wf_fetch.h"

typedef void (*wf_guest_log_fn)(const char* line);

/* GET url (redirects <= 5). 0 = a final response (any status). */
int wf_guest_fetch(const char* url, uint8_t* body, int cap, wf_fetch_result_t* res, wf_guest_log_fn log);
/* Lot 154: a streamed request body (chunked), see wf_upload.h */
int wf_guest_upload_begin(const char* url, const char* method, const char* ctype, char* err, int errcap);
int wf_guest_upload_chunk(const uint8_t* d, int n);
int wf_guest_upload_finish(uint8_t* body, int cap, wf_fetch_result_t* res);
void wf_guest_upload_abort(void);
/* Lot 71: POST / extra headers (see wf_fetch_ex). */
int wf_guest_fetch_ex(const char* url, const wf_fetch_req_t* req, uint8_t* body, int cap, wf_fetch_result_t* res,
                      wf_guest_log_fn log);
/* Lot 156: 1 = the next fetches stop at the first 3xx (a redirect 'manual'
 * or 'error' fetch of a page script); 0 = follow (the default). */
void wf_guest_set_redirect_stop(int on);
/* "rdrand" or "weak-tsc" (no RDRAND: TSC jitter + ticks + RTC through
 * SHA-256, not a secure source; said in every fetch report). */
const char* wf_guest_entropy(void);
/* Lot 150: n random bytes (RDRAND, else the TSC-jitter pool); 0 on success */
int wf_guest_random(uint8_t* out, int n);
/* Lot 155: current bytes per SYS_SOCKET_SEND (ring, or 72 after a fallback). */
int wf_guest_send_max(void);
/* Root store: number of roots loaded (0 if /etc/ca-roots.pem is missing),
 * and whether the test CA (/etc/ca-test.pem, test initrd only) is in. */
int wf_guest_roots(int* test_ca);
/* Guest clock used for validity dates ("YYYYMMDDHHMMSS"), or 0 when the
 * RTC is unreadable or obviously unset (year < 2025): then the dates are
 * not checked and the report says so. */
const char* wf_guest_now(void);
/* Lot 71: the shell session cookie jar (memory only, never persisted) */
wf_cookie_jar_t* wf_guest_cookies(void);
/* Lot 72: HTTP keep-alive on/off (default on) and the TLS suite offered
 * alone (0 = every suite). */
void wf_guest_set_keepalive(int on);
int wf_guest_keepalive(void);
/* Lot 73: HTTP cache of the guest fetches (wf_cache.h), on by default */
void wf_guest_set_cache(int on);
int wf_guest_cache_on(void);
wf_cache_t* wf_guest_cache(void);
void wf_guest_set_tls_suite(uint16_t id);
uint16_t wf_guest_tls_suite(void);
#endif
