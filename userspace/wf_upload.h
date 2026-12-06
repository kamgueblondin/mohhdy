/* wf_upload.h - Lot 154 (US-031): a request whose body is sent while
 * it is produced (HTTP/1.1 chunked transfer coding, RFC 9112 7.1).
 *
 * fetch() with a ReadableStream body (duplex 'half') used to read the
 * whole stream, then send one body (Lot 153). With an upload session the
 * page's network hook opens the connection and sends the request head
 * when the fetch starts, every stream chunk goes out as one HTTP chunk
 * as soon as the page enqueues it, and the answer is read after the last
 * chunk. The session has its own connection and TLS state, so the page's
 * other requests (on the kept-alive connection of wf_fetch.c) can run
 * between two chunks. One session at a time (a second begin fails).
 *
 * The answer: 301/302/303 are followed with a GET without body through
 * wf_fetch_ex (as the Fetch Standard does for a POST); 307 and 308 would
 * need the body again, which a stream cannot give: they fail, as in a
 * browser ("a stream body cannot be sent again"). Content-Encoding of
 * the answer is decoded, Set-Cookie goes to the jar. */
#ifndef WF_UPLOAD_H
#define WF_UPLOAD_H
#include <stdint.h>
#include "wf_fetch.h"

#define WF_UPLOAD_CHUNK_MAX 65536    /* one HTTP chunk at most; larger stream chunks are split */

typedef struct {
    int active;                /* a session is open */
    int chunks;                /* HTTP chunks sent (not counting the last, empty one) */
    long bytes;                /* body bytes sent */
    int https;
    int failed;                /* a send failed: the session waits for wf_upload_abort */
    char err[160];
} wf_upload_state_t;

/* Opens the connection to url, sends the head of a method request
 * (POST, PUT, ...) with ctype (0: no Content-Type line) and
 * "Transfer-Encoding: chunked". 0, or -1 with the reason in *err. */
int wf_upload_begin(const wf_fetch_env_t* env, const char* url, const char* method, const char* ctype,
                    char* err, int errcap);
/* Sends d[0..n) as one or more chunks (n == 0 sends nothing). 0 or -1. */
int wf_upload_chunk(const uint8_t* d, int n);
/* Sends the last chunk and reads the answer into body[0..cap) and res
 * (as wf_fetch_ex). Ends the session. 0 or -1. */
int wf_upload_finish(uint8_t* body, int cap, wf_fetch_result_t* res);
/* Drops the session (the stream errored or the fetch was aborted): the
 * connection closes without the last chunk, so the server sees an
 * incomplete body. */
void wf_upload_abort(void);
const wf_upload_state_t* wf_upload_state(void);
/* sessions completed / aborted since start (tests and "net stats") */
void wf_upload_stats(int* done, int* aborted);
#endif
