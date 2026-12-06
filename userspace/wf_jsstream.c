/* wf_jsstream.c - Lot 151 (US-031): WHATWG Streams for the JavaScript
 * subset: ReadableStream, WritableStream, TransformStream and the pieces
 * pages use with them.
 *
 * Why: Lot 150 left Blob.stream() and Response.body out (no
 * ReadableStream); pages read downloads chunk by chunk
 * (res.body.getReader()), pipe text through TextDecoderStream, and build
 * their own streams (new ReadableStream({ pull(c) { ... } })).
 *
 * What is here, with the abstract operations of the Streams Standard
 * written out step by step (the promise steps run as microtasks in the
 * same order as the reference implementation, so the console order of a
 * test matches node and browsers):
 * - ReadableStream(source, strategy): start / pull / cancel, the
 *   highWaterMark and size strategy, desiredSize, close, enqueue, error;
 *   locked, cancel, getReader() (the default reader: read, releaseLock,
 *   cancel, closed), tee(), pipeTo(dest, {preventClose, preventAbort,
 *   preventCancel}), pipeThrough(transform), values({preventCancel}) and
 *   [Symbol.asyncIterator] (for await), ReadableStream.from(iterable or
 *   async iterable).
 * - WritableStream(sink, strategy): start / write / close / abort with
 *   the erroring states, backpressure and ready; locked, abort, close,
 *   getWriter() (write, close, abort, releaseLock, ready, closed,
 *   desiredSize); the controller's error().
 * - TransformStream(transformer, writableStrategy, readableStrategy):
 *   start / transform / flush / cancel, the controller's enqueue, error,
 *   terminate and desiredSize, the backpressure handshake.
 * - CountQueuingStrategy and ByteLengthQueuingStrategy;
 *   TextEncoderStream and TextDecoderStream (wf_jstext.c codecs);
 *   Blob.prototype.stream() and, in pages, Response.body and a
 *   ReadableStream as a Response body (wf_jsnet.c).
 * - Lot 152: byte streams. new ReadableStream({type: 'bytes',
 *   autoAllocateChunkSize}), ReadableByteStreamController (byobRequest,
 *   desiredSize, close, enqueue, error), ReadableStreamBYOBReader
 *   (read(view, {min}), releaseLock, cancel, closed; getReader({mode:
 *   'byob'})) and ReadableStreamBYOBRequest (view, respond,
 *   respondWithNewView), after the Streams Standard with node's
 *   messages. Blob.stream() and Response.body are byte streams; a blob
 *   gives one chunk per part (node does the same).
 *
 * Model: each stream, controller, reader and writer is an object whose x0
 * is a slots array (the internal slots of the standard), so the collector
 * sees every reference. Internal read requests (tee, pipeTo, the async
 * iterator) are step records [id, a, b] next to the promises of read().
 *
 * Lot 153 (docs/lot153_plan.md): pipeTo(dest, {signal}) and
 * WritableStreamDefaultController.signal (wf_jsabort.c signals); pipeTo
 * queues each write in a microtask as node does. ArrayBuffer detach is
 * in the guest now (wf_jstyped.c): enqueue() transfers the chunk's
 * buffer, a BYOB read transfers the view's buffer (the views given are
 * detached, as in node), and the tee of a byte stream is the standard
 * ReadableByteStreamTee (the second branch gets a copy, a BYOB request
 * of a branch reads through a BYOB reader on the source). Not done:
 * transferring streams (postMessage). The byte source of Blob.stream
 * copies (the blob keeps its bytes).
 *
 * Bounds: a queue holds at most 16384 chunks (a RangeError errors the
 * stream past that). Freestanding C, no libc. */
#include "wf_jsi.h"
#include "wf_deflate.h"

#define QMAX 16384u

static int cslen(const char *s) { int n = 0; while (s[n]) n++; return n; }
#define KEY(vm, s) js_intern((vm), (s), cslen(s))

/* ---- slots ---- */

enum { RS_STATE, RS_READER, RS_ERR, RS_DIST, RS_CTRL, RS_N };
enum { ST_READABLE = 0, ST_CLOSED = 1, ST_ERRORED = 2 };
enum { RC_STREAM, RC_Q, RC_QS, RC_QH, RC_QTOTAL, RC_STARTED, RC_CLOSEREQ, RC_PULLAGAIN, RC_PULLING, RC_HWM, RC_SIZE,
       RC_PULL, RC_CANCEL, RC_SRC, RC_N };
enum { RR_STREAM, RR_REQS, RR_CLOSED, RR_N };
enum { WS_STATE, WS_BP, WS_CLOSEREQ, WS_INFLW, WS_INFLC, WS_PABORT, WS_ERR, WS_WRITER, WS_WREQS, WS_WH, WS_CTRL, WS_N };
enum { WST_WRITABLE = 0, WST_CLOSED = 1, WST_ERRORING = 2, WST_ERRORED = 3 };
enum { WC_STREAM, WC_Q, WC_QS, WC_QH, WC_QTOTAL, WC_STARTED, WC_HWM, WC_SIZE, WC_WRITE, WC_CLOSE, WC_ABORT, WC_SRC, WC_SENT, WC_SIGNAL, WC_N };
enum { WW_STREAM, WW_READY, WW_CLOSED, WW_N };
enum { TS_READABLE, TS_WRITABLE, TS_BP, TS_BPCP, TS_CTRL, TS_EXTRA, TS_N };
enum { TC_STREAM, TC_TRANSFORM, TC_FLUSH, TC_CANCEL, TC_SRC, TC_FINISH, TC_N };
enum { RI_READER, RI_PREVENT, RI_ONGOING, RI_DONE, RI_N };

static uint32_t slots_new(js_vm_t *vm, int cls, uint32_t proto, int n) {
    uint32_t o = js_obj_new(vm, cls, proto), a;
    int i;
    if (!o) return 0;
    a = js_array_new(vm, (uint32_t)n);
    if (!a) return 0;
    for (i = 0; i < n; i++) js_array_push(vm, a, jv_undef());
    JOBJ(vm, o)->x0 = a;
    return o;
}

static jv G(js_vm_t *vm, uint32_t o, int i) { return js_array_get(vm, JOBJ(vm, o)->x0, (uint32_t)i); }
static void S(js_vm_t *vm, uint32_t o, int i, jv v) { js_array_set(vm, JOBJ(vm, o)->x0, (uint32_t)i, v); }
static int GI(js_vm_t *vm, uint32_t o, int i) { jv v = G(vm, o, i); return v.t == JT_INT ? (int)(int32_t)v.a : v.t == JT_BOOL ? (int)v.a : 0; }
static uint32_t GO(js_vm_t *vm, uint32_t o, int i) { jv v = G(vm, o, i); return v.t == JT_OBJ ? v.a : 0; }

static int is_cls(js_vm_t *vm, jv v, int cls) { return v.t == JT_OBJ && JOBJ(vm, v.a)->cls == cls; }

/* ---- promises ---- */

static uint32_t pnew(js_vm_t *vm) { return js_promise_new(vm); }
static void pres(js_vm_t *vm, uint32_t p, jv v) { if (p) js_promise_resolve(vm, p, v); }
static void prej(js_vm_t *vm, uint32_t p, jv v) { if (p) js_promise_reject(vm, p, v); }
static uint32_t presolved(js_vm_t *vm, jv v) { return js_promise_of(vm, v); }
static uint32_t prejected(js_vm_t *vm, jv e) {
    uint32_t p = pnew(vm);
    if (p) js_promise_reject(vm, p, e);
    return p;
}
static int ppending(js_vm_t *vm, uint32_t p) { return p && js_promise_state(vm, jv_obj(p), 0) == 0; }

static jv type_error(js_vm_t *vm, const char *msg) {
    uint32_t e = js_error_new(vm, JE_TYPE, js_str_c(vm, msg));
    return e ? jv_obj(e) : jv_undef();
}

/* take the pending exception as a value */
static jv take_exc(js_vm_t *vm) {
    jv e = vm->exc;
    vm->ctl = CTL_NONE;
    vm->exc = jv_undef();
    return e;
}

/* {value, done} */
static jv iter_result(js_vm_t *vm, jv v, int done) {
    uint32_t o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    if (!o) return jv_undef();
    js_define(vm, o, KEY(vm, "value"), v, P_DEFAULT);
    js_define(vm, o, KEY(vm, "done"), jv_bool(done), P_DEFAULT);
    return jv_obj(o);
}

/* ---- steps: one native for every promise reaction ---- */

enum {
    SP_RS_START_OK, SP_RS_START_ERR, SP_RS_PULL_OK, SP_RS_PULL_ERR, SP_RS_CANCEL_DONE, SP_RS_CANCEL_FAIL,
    SP_WS_START_OK, SP_WS_START_ERR, SP_WS_WRITE_OK, SP_WS_WRITE_ERR, SP_WS_CLOSE_OK, SP_WS_CLOSE_ERR,
    SP_WS_ABORT_OK, SP_WS_ABORT_ERR,
    SP_TEE_CLOSED_ERR, SP_TEE_CHUNK,
    SP_TS_WRITE_AFTER_BP, SP_TS_TRANSFORM_ERR, SP_TS_FLUSH_OK, SP_TS_FLUSH_ERR, SP_TS_CANCEL_OK, SP_TS_CANCEL_ERR,
    SP_TS_ABORT_OK, SP_TS_ABORT_ERR, SP_TS_START,
    SP_ITER_NEXT, SP_ITER_RETURN, SP_ITER_RETURN_DONE,
    SP_PIPE_READY, SP_PIPE_DEST_CLOSED_ERR, SP_PIPE_WRITES_DONE, SP_PIPE_FINAL_OK, SP_PIPE_FINAL_ERR, SP_PIPE_SRC_CLOSED_ERR,
    SP_FROM_NEXT_OK, SP_FROM_NEXT_ERR, SP_FROM_RETURN_OK,
    SP_COLLECT,
    SP_NATIVE_ALG, SP_REJECT_B,
    SP_BC_START_OK, SP_BC_START_ERR, SP_BC_PULL_OK, SP_BC_PULL_ERR,
    SP_PIPE_ABORT, SP_PIPE_ALL_OK, SP_PIPE_ALL_ERR, SP_PIPE_FORWARD, SP_PIPE_WOK, SP_PIPE_WERR, SP_PIPE_WRITES_FAILED, SP_BT_CHUNK, SP_BT_READER_ERR,
    SP_Z_RESUME,
    SP_COUNT,
    RQ_TEE, RQ_ITER, RQ_PIPE, RQ_COLLECT, RQ_BYOB, RQ_BTEE, RQ_EACH
};

/* native algorithms (SP_NATIVE_ALG records: [SP_NATIVE_ALG, kind, ctx, extra]) */
enum { NA_TEE_PULL, NA_TEE_CANCEL1, NA_TEE_CANCEL2, NA_TS_START, NA_TS_SINK_WRITE, NA_TS_SINK_CLOSE, NA_TS_SINK_ABORT,
       NA_TS_SRC_PULL, NA_TS_SRC_CANCEL, NA_FROM_PULL, NA_FROM_CANCEL, NA_BYTES_PULL, NA_TENC_TRANSFORM, NA_TENC_FLUSH,
       NA_TDEC_TRANSFORM, NA_TDEC_FLUSH, NA_CQS_SIZE, NA_BQS_SIZE, NA_BTEE_PULL1, NA_BTEE_PULL2, NA_BTEE_CANCEL1,
       NA_BTEE_CANCEL2, NA_Z_TRANSFORM, NA_Z_FLUSH };

/* a step record: [id, a, b, c] */
static uint32_t rec4(js_vm_t *vm, int id, jv a, jv b, jv c) {
    uint32_t r = js_array_new(vm, 4);
    if (!r) return 0;
    js_array_push(vm, r, jv_int(id));
    js_array_push(vm, r, a);
    js_array_push(vm, r, b);
    js_array_push(vm, r, c);
    return r;
}

static jv step_native(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m);

static jv step_fn(js_vm_t *vm, int id, jv a, jv b, jv c) {
    uint32_t r = rec4(vm, id, a, b, c), f;
    if (!r) return jv_undef();
    f = js_native_new(vm, "", step_native, 1, r);
    return f ? jv_obj(f) : jv_undef();
}

/* upon fulfillment / rejection of p */
static void react(js_vm_t *vm, uint32_t p, int okid, int errid, jv a, jv b, jv c) {
    jv f = okid >= 0 ? step_fn(vm, okid, a, b, c) : jv_undef();
    jv r = errid >= 0 ? step_fn(vm, errid, a, b, c) : jv_undef();
    if (!p || vm->ctl) return;
    js_promise_react(vm, p, f, r);
}

/* call an algorithm: a user method (thisv the source) or a step native;
 * the result as a promise (a throw becomes a rejected promise) */
static uint32_t call_alg(js_vm_t *vm, jv fn, jv thisv, jv *args, int n) {
    jv r;
    if (!js_is_callable(vm, fn)) return presolved(vm, jv_undef());
    r = js_call(vm, fn, thisv, args, n);
    if (vm->ctl == CTL_THROW) return prejected(vm, take_exc(vm));
    if (vm->ctl) return 0;
    return presolved(vm, r);
}

/* ---- queues (QueueWithSizes) ---- */

static int queue_len(js_vm_t *vm, uint32_t c, int q, int qh) {
    return (int)JOBJ(vm, GO(vm, c, q))->alen - GI(vm, c, qh);
}

static jf64 num_of(js_vm_t *vm, jv v) { (void)vm; return jv_f64(v); }

/* EnqueueValueWithSize: 0, or -1 after a throw */
static int enqueue_sized(js_vm_t *vm, uint32_t c, int q, int qs, int qt, jv v, jv size) {
    jf64 s = num_of(vm, size);
    if (!jv_is_num(size) || jf_isnan(s) || jf_signbit(s) || jf_isinf(s)) {
        if (jv_is_num(size) && jf_iszero(s)) goto ok;
        js_throw_err(vm, JE_RANGE, "The property 'size' is invalid. It must be a finite, non-negative number");
        return -1;
    }
ok:
    if (JOBJ(vm, GO(vm, c, q))->alen >= QMAX) {
        js_throw_err(vm, JE_RANGE, "stream queue full (the guest keeps 16384 chunks)");
        return -1;
    }
    js_array_push(vm, GO(vm, c, q), v);
    js_array_push(vm, GO(vm, c, qs), jv_num(s));
    S(vm, c, qt, jv_num(jf_add(num_of(vm, G(vm, c, qt)), s)));
    return 0;
}

static jv dequeue(js_vm_t *vm, uint32_t c, int q, int qs, int qh, int qt) {
    uint32_t qa = GO(vm, c, q), sa = GO(vm, c, qs);
    int h = GI(vm, c, qh);
    jv v = js_array_get(vm, qa, (uint32_t)h), sz = js_array_get(vm, sa, (uint32_t)h);
    jf64 t = jf_sub(num_of(vm, G(vm, c, qt)), num_of(vm, sz));
    if (jf_signbit(t)) t = jf_from_i32(0);      /* rounding */
    S(vm, c, qt, jv_num(t));
    js_array_set(vm, qa, (uint32_t)h, jv_undef());
    h++;
    if ((uint32_t)h == JOBJ(vm, qa)->alen) {
        js_array_set_len(vm, qa, 0);
        js_array_set_len(vm, sa, 0);
        h = 0;
    } else if (h >= 64 && (uint32_t)h * 2u > JOBJ(vm, qa)->alen) {
        uint32_t n = JOBJ(vm, qa)->alen, k;
        for (k = (uint32_t)h; k < n; k++) {
            js_array_set(vm, qa, k - (uint32_t)h, js_array_get(vm, qa, k));
            js_array_set(vm, sa, k - (uint32_t)h, js_array_get(vm, sa, k));
        }
        js_array_set_len(vm, qa, n - (uint32_t)h);
        js_array_set_len(vm, sa, n - (uint32_t)h);
        h = 0;
    }
    S(vm, c, qh, jv_int(h));
    return v;
}

static jv peek(js_vm_t *vm, uint32_t c, int q, int qh) { return js_array_get(vm, GO(vm, c, q), (uint32_t)GI(vm, c, qh)); }

static void reset_queue(js_vm_t *vm, uint32_t c, int q, int qs, int qh, int qt) {
    js_array_set_len(vm, GO(vm, c, q), 0);
    js_array_set_len(vm, GO(vm, c, qs), 0);
    S(vm, c, qh, jv_int(0));
    S(vm, c, qt, jv_int(0));
}

/* ---- strategies ---- */

/* ExtractHighWaterMark: 0 after a throw */
static int extract_hwm(js_vm_t *vm, jv strategy, jf64 dflt, jf64 *out) {
    jv h;
    *out = dflt;
    if (strategy.t != JT_OBJ) return 1;
    h = js_get_c(vm, strategy, "highWaterMark");
    if (vm->ctl) return 0;
    if (h.t == JT_UNDEF) return 1;
    *out = js_to_number(vm, h);
    if (vm->ctl) return 0;
    if (jf_isnan(*out) || (jf_signbit(*out) && !jf_iszero(*out))) {
        char m[96];
        int k = 0, n;
        const char *a = "The property 'strategy.highWaterMark' is invalid. Received ";
        uint32_t s = js_num_to_str(vm, *out);
        for (; *a; a++) m[k++] = *a;
        for (n = 0; s && n < (int)JSTR(vm, s)->len && k < 94; n++) m[k++] = JSTR(vm, s)->s[n];
        m[k] = 0;
        js_throw_err(vm, JE_RANGE, m);
        return 0;
    }
    return 1;
}

static int extract_size(js_vm_t *vm, jv strategy, jv *size) {
    *size = jv_undef();
    if (strategy.t != JT_OBJ) return 1;
    *size = js_get_c(vm, strategy, "size");
    if (vm->ctl) return 0;
    if (size->t != JT_UNDEF && !js_is_callable(vm, *size)) {
        js_throw_err(vm, JE_TYPE, "The \"strategy.size\" property must be of type function.");
        return 0;
    }
    return 1;
}

/* the size of a chunk; -1 after a throw */
static int chunk_size(js_vm_t *vm, jv size, jv chunk, jv *out) {
    if (size.t == JT_UNDEF) { *out = jv_int(1); return 0; }
    *out = js_call(vm, size, jv_undef(), &chunk, 1);
    if (vm->ctl) return -1;
    *out = jv_num(js_to_number(vm, *out));
    return vm->ctl ? -1 : 0;
}

/* ================= ReadableStream ================= */

int js_is_rstream(js_vm_t *vm, jv v) { return is_cls(vm, v, JS_CLASS_RSTREAM); }
int js_rstream_locked(js_vm_t *vm, jv v) { return js_is_rstream(vm, v) && GO(vm, v.a, RS_READER) != 0; }
int js_rstream_disturbed(js_vm_t *vm, jv v) { return js_is_rstream(vm, v) && GI(vm, v.a, RS_DIST); }

static uint32_t rs_ctrl(js_vm_t *vm, uint32_t s) { return GO(vm, s, RS_CTRL); }

static void rr_handle(js_vm_t *vm, uint32_t req, int what, jv v);

/* ReadableStreamClose */
static void rs_close(js_vm_t *vm, uint32_t s) {
    uint32_t r = GO(vm, s, RS_READER);
    S(vm, s, RS_STATE, jv_int(ST_CLOSED));
    if (!r) return;
    if (JOBJ(vm, r)->cls != JS_CLASS_BYOBREADER) {
        uint32_t reqs = GO(vm, r, RR_REQS), n = JOBJ(vm, reqs)->alen, i, snap = js_array_new(vm, n ? n : 1u);
        if (!snap) return;
        for (i = 0; i < n; i++) js_array_push(vm, snap, js_array_get(vm, reqs, i));
        js_array_set_len(vm, reqs, 0);
        for (i = 0; i < n && !vm->ctl; i++) rr_handle(vm, js_array_get(vm, snap, i).a, 1, jv_undef());
    }
    pres(vm, GO(vm, r, RR_CLOSED), jv_undef());
}

/* ReadableStreamError */
static void rs_error(js_vm_t *vm, uint32_t s, jv e) {
    uint32_t r = GO(vm, s, RS_READER);
    S(vm, s, RS_STATE, jv_int(ST_ERRORED));
    S(vm, s, RS_ERR, e);
    if (!r) return;
    prej(vm, GO(vm, r, RR_CLOSED), e);
    js_promise_handled(vm, GO(vm, r, RR_CLOSED));
    {
        uint32_t reqs = GO(vm, r, RR_REQS), n = JOBJ(vm, reqs)->alen, i, snap = js_array_new(vm, n ? n : 1u);
        if (!snap) return;
        for (i = 0; i < n; i++) js_array_push(vm, snap, js_array_get(vm, reqs, i));
        js_array_set_len(vm, reqs, 0);
        for (i = 0; i < n && !vm->ctl; i++) rr_handle(vm, js_array_get(vm, snap, i).a, 2, e);
    }
}

static int rc_can_close_or_enqueue(js_vm_t *vm, uint32_t c) {
    uint32_t s = GO(vm, c, RC_STREAM);
    return !GI(vm, c, RC_CLOSEREQ) && s && GI(vm, s, RS_STATE) == ST_READABLE;
}

static void rc_clear(js_vm_t *vm, uint32_t c) {
    S(vm, c, RC_PULL, jv_undef());
    S(vm, c, RC_CANCEL, jv_undef());
    S(vm, c, RC_SIZE, jv_undef());
}

/* the desired size as a number (null when errored, 0 when closed) */
static jv rc_desired(js_vm_t *vm, uint32_t c) {
    uint32_t s = GO(vm, c, RC_STREAM);
    int st = GI(vm, s, RS_STATE);
    if (st == ST_ERRORED) return jv_null();
    if (st == ST_CLOSED) return jv_int(0);
    return jv_num(jf_sub(num_of(vm, G(vm, c, RC_HWM)), num_of(vm, G(vm, c, RC_QTOTAL))));
}

static void rc_error(js_vm_t *vm, uint32_t c, jv e) {
    uint32_t s = GO(vm, c, RC_STREAM);
    if (!s || GI(vm, s, RS_STATE) != ST_READABLE) return;
    reset_queue(vm, c, RC_Q, RC_QS, RC_QH, RC_QTOTAL);
    rc_clear(vm, c);
    rs_error(vm, s, e);
}

static int reqs_count(js_vm_t *vm, uint32_t s) {
    uint32_t r = GO(vm, s, RS_READER);
    return r ? (int)JOBJ(vm, GO(vm, r, RR_REQS))->alen : 0;
}

static int rc_should_pull(js_vm_t *vm, uint32_t c) {
    uint32_t s = GO(vm, c, RC_STREAM);
    jv d;
    if (!rc_can_close_or_enqueue(vm, c) || !GI(vm, c, RC_STARTED)) return 0;
    if (GO(vm, s, RS_READER) && reqs_count(vm, s) > 0) return 1;
    d = rc_desired(vm, c);
    return jv_is_num(d) && jf_lt(jf_from_i32(0), num_of(vm, d));
}

static void rc_pull_if_needed(js_vm_t *vm, uint32_t c) {
    uint32_t p;
    jv a[1];
    if (!rc_should_pull(vm, c)) return;
    if (GI(vm, c, RC_PULLING)) { S(vm, c, RC_PULLAGAIN, jv_bool(1)); return; }
    S(vm, c, RC_PULLING, jv_bool(1));
    a[0] = jv_obj(c);
    p = call_alg(vm, G(vm, c, RC_PULL), G(vm, c, RC_SRC), a, 1);
    react(vm, p, SP_RS_PULL_OK, SP_RS_PULL_ERR, jv_obj(c), jv_undef(), jv_undef());
}

/* ReadableStreamDefaultControllerClose */
static void rc_close(js_vm_t *vm, uint32_t c) {
    if (!rc_can_close_or_enqueue(vm, c)) return;
    S(vm, c, RC_CLOSEREQ, jv_bool(1));
    if (queue_len(vm, c, RC_Q, RC_QH) == 0) {
        rc_clear(vm, c);
        rs_close(vm, GO(vm, c, RC_STREAM));
    }
}

/* ReadableStreamDefaultControllerEnqueue: -1 after a throw */
static int rc_enqueue(js_vm_t *vm, uint32_t c, jv chunk) {
    uint32_t s = GO(vm, c, RC_STREAM);
    if (!rc_can_close_or_enqueue(vm, c)) return 0;
    if (GO(vm, s, RS_READER) && reqs_count(vm, s) > 0) {
        uint32_t reqs = GO(vm, GO(vm, s, RS_READER), RR_REQS), n = JOBJ(vm, reqs)->alen, k;
        jv first = js_array_get(vm, reqs, 0);
        for (k = 0; k + 1 < n; k++) js_array_set(vm, reqs, k, js_array_get(vm, reqs, k + 1));
        js_array_set_len(vm, reqs, n - 1);
        rr_handle(vm, first.a, 0, chunk);
    } else {
        jv size;
        if (chunk_size(vm, G(vm, c, RC_SIZE), chunk, &size) < 0) {
            jv e = take_exc(vm);
            rc_error(vm, c, e);
            js_throw(vm, e);
            return -1;
        }
        if (enqueue_sized(vm, c, RC_Q, RC_QS, RC_QTOTAL, chunk, size) < 0) {
            jv e = take_exc(vm);
            rc_error(vm, c, e);
            js_throw(vm, e);
            return -1;
        }
    }
    rc_pull_if_needed(vm, c);
    return 0;
}

/* a read request: a promise of read(), or a step record */
static void rr_handle(js_vm_t *vm, uint32_t req, int what, jv v);

/* the pull steps of the default controller for one read request */
static void rc_pull_steps(js_vm_t *vm, uint32_t c, uint32_t req) {
    uint32_t s = GO(vm, c, RC_STREAM);
    if (queue_len(vm, c, RC_Q, RC_QH) > 0) {
        jv chunk = dequeue(vm, c, RC_Q, RC_QS, RC_QH, RC_QTOTAL);
        if (GI(vm, c, RC_CLOSEREQ) && queue_len(vm, c, RC_Q, RC_QH) == 0) {
            rc_clear(vm, c);
            rs_close(vm, s);
        } else rc_pull_if_needed(vm, c);
        rr_handle(vm, req, 0, chunk);
    } else {
        js_array_push(vm, GO(vm, GO(vm, s, RS_READER), RR_REQS), jv_obj(req));
        rc_pull_if_needed(vm, c);
    }
}

static void bc_pull_steps(js_vm_t *vm, uint32_t c, uint32_t req);
static uint32_t bc_cancel_steps(js_vm_t *vm, uint32_t c, jv reason);
static void bc_release_steps(js_vm_t *vm, uint32_t c);

/* ReadableStreamDefaultReaderRead */
static void reader_read(js_vm_t *vm, uint32_t r, uint32_t req) {
    uint32_t s = GO(vm, r, RR_STREAM);
    S(vm, s, RS_DIST, jv_bool(1));
    if (GI(vm, s, RS_STATE) == ST_CLOSED) rr_handle(vm, req, 1, jv_undef());
    else if (GI(vm, s, RS_STATE) == ST_ERRORED) rr_handle(vm, req, 2, G(vm, s, RS_ERR));
    else if (JOBJ(vm, rs_ctrl(vm, s))->cls == JS_CLASS_RBCTRL) bc_pull_steps(vm, rs_ctrl(vm, s), req);
    else rc_pull_steps(vm, rs_ctrl(vm, s), req);
}

/* ReadableStreamCancel: a promise */
static uint32_t rs_cancel(js_vm_t *vm, uint32_t s, jv reason) {
    uint32_t c, p, done;
    jv a[1];
    S(vm, s, RS_DIST, jv_bool(1));
    if (GI(vm, s, RS_STATE) == ST_CLOSED) return presolved(vm, jv_undef());
    if (GI(vm, s, RS_STATE) == ST_ERRORED) return prejected(vm, G(vm, s, RS_ERR));
    rs_close(vm, s);
    {
        /* a BYOB reader's read-into requests get the close steps */
        uint32_t r = GO(vm, s, RS_READER);
        if (r && JOBJ(vm, r)->cls == JS_CLASS_BYOBREADER) {
            uint32_t reqs = GO(vm, r, RR_REQS), n = JOBJ(vm, reqs)->alen, i, snap = js_array_new(vm, n ? n : 1u);
            if (snap) {
                for (i = 0; i < n; i++) js_array_push(vm, snap, js_array_get(vm, reqs, i));
                js_array_set_len(vm, reqs, 0);
                for (i = 0; i < n && !vm->ctl; i++) rr_handle(vm, js_array_get(vm, snap, i).a, 1, jv_undef());
            }
        }
    }
    c = rs_ctrl(vm, s);
    if (JOBJ(vm, c)->cls == JS_CLASS_RBCTRL) p = bc_cancel_steps(vm, c, reason);
    else {
        reset_queue(vm, c, RC_Q, RC_QS, RC_QH, RC_QTOTAL);
        a[0] = reason;
        p = call_alg(vm, G(vm, c, RC_CANCEL), G(vm, c, RC_SRC), a, 1);
        rc_clear(vm, c);
    }
    done = pnew(vm);
    /* fulfilled with undefined; a rejection passes through */
    react(vm, p, SP_RS_CANCEL_DONE, SP_RS_CANCEL_FAIL, jv_obj(done), jv_undef(), jv_undef());
    return done;
}

/* SetUpReadableStreamDefaultController: start is called now */
static int rc_setup(js_vm_t *vm, uint32_t s, jv src, jv start, jv pull, jv cancel, jf64 hwm, jv size) {
    uint32_t c = slots_new(vm, JS_CLASS_RCTRL, vm->p_rctrl, RC_N), q, qs, p;
    jv a[1], r;
    if (!c) return -1;
    q = js_array_new(vm, 4);
    qs = js_array_new(vm, 4);
    if (!q || !qs) return -1;
    S(vm, c, RC_STREAM, jv_obj(s));
    S(vm, c, RC_Q, jv_obj(q));
    S(vm, c, RC_QS, jv_obj(qs));
    S(vm, c, RC_QH, jv_int(0));
    S(vm, c, RC_QTOTAL, jv_int(0));
    S(vm, c, RC_STARTED, jv_bool(0));
    S(vm, c, RC_CLOSEREQ, jv_bool(0));
    S(vm, c, RC_PULLAGAIN, jv_bool(0));
    S(vm, c, RC_PULLING, jv_bool(0));
    S(vm, c, RC_HWM, jv_num(hwm));
    S(vm, c, RC_SIZE, size);
    S(vm, c, RC_PULL, pull);
    S(vm, c, RC_CANCEL, cancel);
    S(vm, c, RC_SRC, src);
    S(vm, s, RS_CTRL, jv_obj(c));
    a[0] = jv_obj(c);
    r = jv_undef();
    if (js_is_callable(vm, start)) {
        r = js_call(vm, start, src, a, 1);
        if (vm->ctl) return -1;
    }
    p = presolved(vm, r);
    react(vm, p, SP_RS_START_OK, SP_RS_START_ERR, jv_obj(c), jv_undef(), jv_undef());
    return vm->ctl ? -1 : 0;
}

static uint32_t rs_alloc(js_vm_t *vm, uint32_t proto) {
    uint32_t s = slots_new(vm, JS_CLASS_RSTREAM, proto ? proto : vm->p_rstream, RS_N);
    if (!s) return 0;
    S(vm, s, RS_STATE, jv_int(ST_READABLE));
    S(vm, s, RS_DIST, jv_bool(0));
    return s;
}

/* CreateReadableStream with step-native algorithms (magic records) */
static uint32_t rs_create(js_vm_t *vm, jv start, jv pull, jv cancel, jf64 hwm, jv size) {
    uint32_t s = rs_alloc(vm, 0);
    if (!s) return 0;
    if (rc_setup(vm, s, jv_undef(), start, pull, cancel, hwm, size) < 0) return 0;
    return s;
}

/* AcquireReadableStreamDefaultReader: 0 after a throw */
static uint32_t reader_new(js_vm_t *vm, uint32_t s, uint32_t proto) {
    uint32_t r, reqs, cl;
    if (GO(vm, s, RS_READER)) { js_throw_err(vm, JE_TYPE, "Invalid state: ReadableStream is locked"); return 0; }
    r = slots_new(vm, JS_CLASS_RREADER, proto ? proto : vm->p_rreader, RR_N);
    reqs = js_array_new(vm, 2);
    cl = pnew(vm);
    if (!r || !reqs || !cl) return 0;
    S(vm, r, RR_STREAM, jv_obj(s));
    S(vm, r, RR_REQS, jv_obj(reqs));
    S(vm, r, RR_CLOSED, jv_obj(cl));
    S(vm, s, RS_READER, jv_obj(r));
    if (GI(vm, s, RS_STATE) == ST_CLOSED) pres(vm, cl, jv_undef());
    else if (GI(vm, s, RS_STATE) == ST_ERRORED) {
        prej(vm, cl, G(vm, s, RS_ERR));
        js_promise_handled(vm, cl);
    }
    return r;
}

/* ReadableStreamDefaultReaderRelease */
static void reader_release(js_vm_t *vm, uint32_t r) {
    uint32_t s = GO(vm, r, RR_STREAM), cl = GO(vm, r, RR_CLOSED);
    jv e = type_error(vm, "Invalid state: Releasing reader");
    if (GI(vm, s, RS_STATE) == ST_READABLE && ppending(vm, cl)) prej(vm, cl, e);
    else {
        cl = prejected(vm, e);
        S(vm, r, RR_CLOSED, jv_obj(cl));
    }
    js_promise_handled(vm, cl);
    if (JOBJ(vm, rs_ctrl(vm, s))->cls == JS_CLASS_RBCTRL) bc_release_steps(vm, rs_ctrl(vm, s));
    {
        uint32_t reqs = GO(vm, r, RR_REQS), n = JOBJ(vm, reqs)->alen, i, snap = js_array_new(vm, n ? n : 1u);
        if (snap) {
            jv e2 = type_error(vm, "Invalid state: Releasing reader");
            for (i = 0; i < n; i++) js_array_push(vm, snap, js_array_get(vm, reqs, i));
            js_array_set_len(vm, reqs, 0);
            for (i = 0; i < n && !vm->ctl; i++) rr_handle(vm, js_array_get(vm, snap, i).a, 2, e2);
        }
    }
    S(vm, s, RS_READER, jv_undef());
    S(vm, r, RR_STREAM, jv_undef());
}

/* ================= WritableStream ================= */

static uint32_t ws_ctrl(js_vm_t *vm, uint32_t w) { return GO(vm, w, WS_CTRL); }
static int ws_state(js_vm_t *vm, uint32_t w) { return GI(vm, w, WS_STATE); }

static int ws_close_queued_or_inflight(js_vm_t *vm, uint32_t w) {
    return GO(vm, w, WS_CLOSEREQ) != 0 || GO(vm, w, WS_INFLC) != 0;
}

static int ws_has_inflight(js_vm_t *vm, uint32_t w) {
    return GO(vm, w, WS_INFLW) != 0 || GO(vm, w, WS_INFLC) != 0;
}

static jv wc_desired(js_vm_t *vm, uint32_t c) {
    return jv_num(jf_sub(num_of(vm, G(vm, c, WC_HWM)), num_of(vm, G(vm, c, WC_QTOTAL))));
}

static int wc_backpressure(js_vm_t *vm, uint32_t c) {
    jf64 d = num_of(vm, wc_desired(vm, c));
    return jf_le(d, jf_from_i32(0));
}

static void wc_clear(js_vm_t *vm, uint32_t c) {
    S(vm, c, WC_WRITE, jv_undef());
    S(vm, c, WC_CLOSE, jv_undef());
    S(vm, c, WC_ABORT, jv_undef());
    S(vm, c, WC_SIZE, jv_undef());
}

/* WritableStreamUpdateBackpressure */
static void ws_update_bp(js_vm_t *vm, uint32_t w, int bp) {
    uint32_t wr = GO(vm, w, WS_WRITER);
    if (wr && bp != GI(vm, w, WS_BP)) {
        if (bp) S(vm, wr, WW_READY, jv_obj(pnew(vm)));
        else pres(vm, GO(vm, wr, WW_READY), jv_undef());
    }
    S(vm, w, WS_BP, jv_bool(bp));
}

static void writer_ready_rejected(js_vm_t *vm, uint32_t wr, jv e) {
    uint32_t p = GO(vm, wr, WW_READY);
    if (ppending(vm, p)) prej(vm, p, e);
    else {
        p = prejected(vm, e);
        S(vm, wr, WW_READY, jv_obj(p));
    }
    js_promise_handled(vm, p);
}

static void writer_closed_rejected(js_vm_t *vm, uint32_t wr, jv e) {
    uint32_t p = GO(vm, wr, WW_CLOSED);
    if (ppending(vm, p)) prej(vm, p, e);
    else {
        p = prejected(vm, e);
        S(vm, wr, WW_CLOSED, jv_obj(p));
    }
    js_promise_handled(vm, p);
}

static void ws_finish_erroring(js_vm_t *vm, uint32_t w);

/* WritableStreamStartErroring */
static void ws_start_erroring(js_vm_t *vm, uint32_t w, jv reason) {
    uint32_t c = ws_ctrl(vm, w), wr = GO(vm, w, WS_WRITER);
    S(vm, w, WS_STATE, jv_int(WST_ERRORING));
    S(vm, w, WS_ERR, reason);
    if (wr) writer_ready_rejected(vm, wr, reason);
    if (!ws_has_inflight(vm, w) && GI(vm, c, WC_STARTED)) ws_finish_erroring(vm, w);
}

static void ws_reject_close_and_closed(js_vm_t *vm, uint32_t w) {
    uint32_t wr = GO(vm, w, WS_WRITER), cr = GO(vm, w, WS_CLOSEREQ);
    jv e = G(vm, w, WS_ERR);
    if (cr) {
        prej(vm, cr, e);
        S(vm, w, WS_CLOSEREQ, jv_undef());
    }
    if (wr) writer_closed_rejected(vm, wr, e);
}

/* WritableStreamFinishErroring */
static void ws_finish_erroring(js_vm_t *vm, uint32_t w) {
    uint32_t c = ws_ctrl(vm, w), reqs = GO(vm, w, WS_WREQS), ab, p;
    jv e = G(vm, w, WS_ERR);
    int h = GI(vm, w, WS_WH), n = (int)JOBJ(vm, reqs)->alen, i;
    S(vm, w, WS_STATE, jv_int(WST_ERRORED));
    reset_queue(vm, c, WC_Q, WC_QS, WC_QH, WC_QTOTAL);
    for (i = h; i < n; i++) prej(vm, js_array_get(vm, reqs, (uint32_t)i).a, e);
    js_array_set_len(vm, reqs, 0);
    S(vm, w, WS_WH, jv_int(0));
    ab = GO(vm, w, WS_PABORT);
    if (!ab) { ws_reject_close_and_closed(vm, w); return; }
    S(vm, w, WS_PABORT, jv_undef());
    if (js_truthy(vm, js_array_get(vm, ab, 2))) {
        prej(vm, js_array_get(vm, ab, 0).a, e);
        ws_reject_close_and_closed(vm, w);
        return;
    }
    {
        jv a[1];
        a[0] = js_array_get(vm, ab, 1);
        p = call_alg(vm, G(vm, c, WC_ABORT), G(vm, c, WC_SRC), a, 1);
        wc_clear(vm, c);
        react(vm, p, SP_WS_ABORT_OK, SP_WS_ABORT_ERR, jv_obj(w), js_array_get(vm, ab, 0), jv_undef());
    }
}

/* WritableStreamDealWithRejection */
static void ws_deal_with_rejection(js_vm_t *vm, uint32_t w, jv e) {
    if (ws_state(vm, w) == WST_WRITABLE) { ws_start_erroring(vm, w, e); return; }
    ws_finish_erroring(vm, w);
}

static void wc_error(js_vm_t *vm, uint32_t c, jv e) {
    uint32_t w = GO(vm, c, WC_STREAM);
    wc_clear(vm, c);
    ws_start_erroring(vm, w, e);
}

static void wc_error_if_needed(js_vm_t *vm, uint32_t c, jv e) {
    if (ws_state(vm, GO(vm, c, WC_STREAM)) == WST_WRITABLE) wc_error(vm, c, e);
}

static void wc_advance(js_vm_t *vm, uint32_t c);

/* WritableStreamAbort: a promise */
static uint32_t ws_abort(js_vm_t *vm, uint32_t w, jv reason) {
    uint32_t p, ab;
    int st = ws_state(vm, w), was;
    if (st == WST_CLOSED || st == WST_ERRORED) return presolved(vm, jv_undef());
    /* Lot 153: signal abort on the controller's AbortController first (its
     * listeners run now, before the sink's abort) */
    {
        uint32_t c = ws_ctrl(vm, w), sg = c ? GO(vm, c, WC_SIGNAL) : 0;
        if (sg) js_signal_abort(vm, sg, reason);
        st = ws_state(vm, w);
        if (st == WST_CLOSED || st == WST_ERRORED) return presolved(vm, jv_undef());
    }
    ab = GO(vm, w, WS_PABORT);
    if (ab) return js_array_get(vm, ab, 0).a;
    was = st == WST_ERRORING;
    if (was) reason = jv_undef();
    p = pnew(vm);
    ab = js_array_new(vm, 3);
    if (!p || !ab) return 0;
    js_array_push(vm, ab, jv_obj(p));
    js_array_push(vm, ab, reason);
    js_array_push(vm, ab, jv_bool(was));
    S(vm, w, WS_PABORT, jv_obj(ab));
    if (!was) ws_start_erroring(vm, w, reason);
    return p;
}

/* WritableStreamClose: a promise */
static uint32_t ws_close(js_vm_t *vm, uint32_t w) {
    uint32_t p, wr = GO(vm, w, WS_WRITER), c = ws_ctrl(vm, w);
    int st = ws_state(vm, w);
    if (st == WST_CLOSED || st == WST_ERRORED) return prejected(vm, type_error(vm, "Invalid state: WritableStream is closed"));
    p = pnew(vm);
    if (!p) return 0;
    S(vm, w, WS_CLOSEREQ, jv_obj(p));
    if (wr && GI(vm, w, WS_BP) && st == WST_WRITABLE) pres(vm, GO(vm, wr, WW_READY), jv_undef());
    /* WritableStreamDefaultControllerClose: the close sentinel, size 0 */
    enqueue_sized(vm, c, WC_Q, WC_QS, WC_QTOTAL, G(vm, c, WC_SENT), jv_int(0));
    wc_advance(vm, c);
    return p;
}

static void wc_process_write(js_vm_t *vm, uint32_t c, jv chunk) {
    uint32_t w = GO(vm, c, WC_STREAM), reqs = GO(vm, w, WS_WREQS), p;
    int h = GI(vm, w, WS_WH);
    jv a[2];
    /* WritableStreamMarkFirstWriteRequestInFlight */
    S(vm, w, WS_INFLW, js_array_get(vm, reqs, (uint32_t)h));
    js_array_set(vm, reqs, (uint32_t)h, jv_undef());
    h++;
    if ((uint32_t)h == JOBJ(vm, reqs)->alen) { js_array_set_len(vm, reqs, 0); h = 0; }
    S(vm, w, WS_WH, jv_int(h));
    a[0] = chunk;
    a[1] = jv_obj(c);
    p = call_alg(vm, G(vm, c, WC_WRITE), G(vm, c, WC_SRC), a, 2);
    react(vm, p, SP_WS_WRITE_OK, SP_WS_WRITE_ERR, jv_obj(c), jv_undef(), jv_undef());
}

static void wc_process_close(js_vm_t *vm, uint32_t c) {
    uint32_t w = GO(vm, c, WC_STREAM), p;
    jv a[1];
    S(vm, w, WS_INFLC, G(vm, w, WS_CLOSEREQ));
    S(vm, w, WS_CLOSEREQ, jv_undef());
    (void)dequeue(vm, c, WC_Q, WC_QS, WC_QH, WC_QTOTAL);
    a[0] = jv_undef();
    p = call_alg(vm, G(vm, c, WC_CLOSE), G(vm, c, WC_SRC), a, 0);
    wc_clear(vm, c);
    react(vm, p, SP_WS_CLOSE_OK, SP_WS_CLOSE_ERR, jv_obj(w), jv_undef(), jv_undef());
}

/* WritableStreamDefaultControllerAdvanceQueueIfNeeded */
static void wc_advance(js_vm_t *vm, uint32_t c) {
    uint32_t w = GO(vm, c, WC_STREAM);
    jv v;
    if (!GI(vm, c, WC_STARTED) || GO(vm, w, WS_INFLW)) return;
    if (ws_state(vm, w) == WST_ERRORING) { ws_finish_erroring(vm, w); return; }
    if (queue_len(vm, c, WC_Q, WC_QH) == 0) return;
    v = peek(vm, c, WC_Q, WC_QH);
    if (v.t == JT_OBJ && v.a == GO(vm, c, WC_SENT)) wc_process_close(vm, c);
    else wc_process_write(vm, c, v);
}

/* WritableStreamDefaultWriterWrite: a promise */
static uint32_t writer_write(js_vm_t *vm, uint32_t wr, jv chunk) {
    uint32_t w = GO(vm, wr, WW_STREAM), c, p;
    jv size;
    int st;
    if (!w) return prejected(vm, type_error(vm, "Invalid state: Writer is not bound to a WritableStream"));
    c = ws_ctrl(vm, w);
    if (chunk_size(vm, G(vm, c, WC_SIZE), chunk, &size) < 0) {
        jv e = take_exc(vm);
        wc_error_if_needed(vm, c, e);
        size = jv_int(1);
    }
    if (w != GO(vm, wr, WW_STREAM)) return prejected(vm, type_error(vm, "Invalid state: Writer is not bound to a WritableStream"));
    st = ws_state(vm, w);
    if (st == WST_ERRORED) return prejected(vm, G(vm, w, WS_ERR));
    if (ws_close_queued_or_inflight(vm, w) || st == WST_CLOSED)
        return prejected(vm, type_error(vm, "Invalid state: WritableStream is closed"));
    if (st == WST_ERRORING) return prejected(vm, G(vm, w, WS_ERR));
    p = pnew(vm);
    if (!p) return 0;
    js_array_push(vm, GO(vm, w, WS_WREQS), jv_obj(p));
    /* WritableStreamDefaultControllerWrite */
    if (enqueue_sized(vm, c, WC_Q, WC_QS, WC_QTOTAL, chunk, size) < 0) {
        jv e = take_exc(vm);
        wc_error_if_needed(vm, c, e);
        return p;
    }
    if (!ws_close_queued_or_inflight(vm, w) && ws_state(vm, w) == WST_WRITABLE) ws_update_bp(vm, w, wc_backpressure(vm, c));
    wc_advance(vm, c);
    return p;
}

/* AcquireWritableStreamDefaultWriter: 0 after a throw */
static uint32_t writer_new(js_vm_t *vm, uint32_t w, uint32_t proto) {
    uint32_t wr, ready, closed;
    int st;
    if (GO(vm, w, WS_WRITER)) { js_throw_err(vm, JE_TYPE, "Invalid state: WritableStream is locked"); return 0; }
    wr = slots_new(vm, JS_CLASS_WWRITER, proto ? proto : vm->p_wwriter, WW_N);
    if (!wr) return 0;
    S(vm, wr, WW_STREAM, jv_obj(w));
    S(vm, w, WS_WRITER, jv_obj(wr));
    st = ws_state(vm, w);
    ready = pnew(vm);
    closed = pnew(vm);
    if (!ready || !closed) return 0;
    if (st == WST_WRITABLE) {
        if (ws_close_queued_or_inflight(vm, w) || !GI(vm, w, WS_BP)) pres(vm, ready, jv_undef());
    } else if (st == WST_ERRORING) {
        prej(vm, ready, G(vm, w, WS_ERR));
        js_promise_handled(vm, ready);
    } else if (st == WST_CLOSED) {
        pres(vm, ready, jv_undef());
        pres(vm, closed, jv_undef());
    } else {
        prej(vm, ready, G(vm, w, WS_ERR));
        js_promise_handled(vm, ready);
        prej(vm, closed, G(vm, w, WS_ERR));
        js_promise_handled(vm, closed);
    }
    S(vm, wr, WW_READY, jv_obj(ready));
    S(vm, wr, WW_CLOSED, jv_obj(closed));
    return wr;
}

static void writer_release(js_vm_t *vm, uint32_t wr) {
    uint32_t w = GO(vm, wr, WW_STREAM);
    jv e = type_error(vm, "Invalid state: Writer has been released");
    writer_ready_rejected(vm, wr, e);
    writer_closed_rejected(vm, wr, e);
    S(vm, w, WS_WRITER, jv_undef());
    S(vm, wr, WW_STREAM, jv_undef());
}

/* SetUpWritableStreamDefaultController */
static int wc_setup(js_vm_t *vm, uint32_t w, jv src, jv start, jv write, jv close, jv abort, jf64 hwm, jv size) {
    uint32_t c = slots_new(vm, JS_CLASS_WCTRL, vm->p_wctrl, WC_N), q, qs, sent, p;
    jv a[1], r = jv_undef();
    if (!c) return -1;
    q = js_array_new(vm, 4);
    qs = js_array_new(vm, 4);
    sent = js_obj_new(vm, JS_CLASS_OBJECT, 0);
    if (!q || !qs || !sent) return -1;
    S(vm, c, WC_STREAM, jv_obj(w));
    S(vm, c, WC_Q, jv_obj(q));
    S(vm, c, WC_QS, jv_obj(qs));
    S(vm, c, WC_QH, jv_int(0));
    S(vm, c, WC_QTOTAL, jv_int(0));
    S(vm, c, WC_STARTED, jv_bool(0));
    S(vm, c, WC_HWM, jv_num(hwm));
    S(vm, c, WC_SIZE, size);
    S(vm, c, WC_WRITE, write);
    S(vm, c, WC_CLOSE, close);
    S(vm, c, WC_ABORT, abort);
    S(vm, c, WC_SRC, src);
    S(vm, c, WC_SENT, jv_obj(sent));
    {   /* Lot 153: the controller's AbortController (only its signal is kept) */
        uint32_t sg = js_signal_new(vm);
        if (!sg) return -1;
        S(vm, c, WC_SIGNAL, jv_obj(sg));
    }
    S(vm, w, WS_CTRL, jv_obj(c));
    ws_update_bp(vm, w, wc_backpressure(vm, c));
    a[0] = jv_obj(c);
    if (js_is_callable(vm, start)) {
        r = js_call(vm, start, src, a, 1);
        if (vm->ctl) return -1;
    }
    p = presolved(vm, r);
    react(vm, p, SP_WS_START_OK, SP_WS_START_ERR, jv_obj(c), jv_undef(), jv_undef());
    return vm->ctl ? -1 : 0;
}

static uint32_t ws_alloc(js_vm_t *vm, uint32_t proto) {
    uint32_t w = slots_new(vm, JS_CLASS_WSTREAM, proto ? proto : vm->p_wstream, WS_N), reqs;
    if (!w) return 0;
    reqs = js_array_new(vm, 4);
    if (!reqs) return 0;
    S(vm, w, WS_STATE, jv_int(WST_WRITABLE));
    S(vm, w, WS_BP, jv_bool(0));
    S(vm, w, WS_WREQS, jv_obj(reqs));
    S(vm, w, WS_WH, jv_int(0));
    return w;
}

/* a native algorithm as a callable */
static jv nalg(js_vm_t *vm, int kind, jv ctx, jv extra) { return step_fn(vm, SP_NATIVE_ALG, jv_int(kind), ctx, extra); }

/* ================= TransformStream ================= */

static uint32_t ts_rctrl(js_vm_t *vm, uint32_t t) { return rs_ctrl(vm, GO(vm, t, TS_READABLE)); }
static uint32_t ts_wctrl(js_vm_t *vm, uint32_t t) { return ws_ctrl(vm, GO(vm, t, TS_WRITABLE)); }

static void ts_set_bp(js_vm_t *vm, uint32_t t, int bp) {
    uint32_t p = GO(vm, t, TS_BPCP);
    if (p) pres(vm, p, jv_undef());
    S(vm, t, TS_BPCP, jv_obj(pnew(vm)));
    S(vm, t, TS_BP, jv_bool(bp));
}

static void tc_clear(js_vm_t *vm, uint32_t tc) {
    S(vm, tc, TC_TRANSFORM, jv_undef());
    S(vm, tc, TC_FLUSH, jv_undef());
    S(vm, tc, TC_CANCEL, jv_undef());
}

static void ts_unblock_write(js_vm_t *vm, uint32_t t) {
    if (G(vm, t, TS_BP).t == JT_BOOL && GI(vm, t, TS_BP)) ts_set_bp(vm, t, 0);
}

static void ts_error_writable_and_unblock(js_vm_t *vm, uint32_t t, jv e) {
    tc_clear(vm, GO(vm, t, TS_CTRL));
    wc_error_if_needed(vm, ts_wctrl(vm, t), e);
    ts_unblock_write(vm, t);
}

static void ts_error(js_vm_t *vm, uint32_t t, jv e) {
    rc_error(vm, ts_rctrl(vm, t), e);
    ts_error_writable_and_unblock(vm, t, e);
}

/* TransformStreamDefaultControllerEnqueue: -1 after a throw */
static int tc_enqueue(js_vm_t *vm, uint32_t tc, jv chunk) {
    uint32_t t = GO(vm, tc, TC_STREAM), rc = ts_rctrl(vm, t);
    int bp;
    if (!rc_can_close_or_enqueue(vm, rc)) { js_throw_err(vm, JE_TYPE, "Invalid state: Unable to enqueue"); return -1; }
    if (rc_enqueue(vm, rc, chunk) < 0) {
        jv e = take_exc(vm);
        ts_error_writable_and_unblock(vm, t, e);
        js_throw(vm, G(vm, GO(vm, t, TS_READABLE), RS_ERR));
        return -1;
    }
    bp = !rc_should_pull(vm, rc);
    if (G(vm, t, TS_BP).t != JT_BOOL || bp != GI(vm, t, TS_BP)) {
        if (bp) ts_set_bp(vm, t, 1);
    }
    return 0;
}

static void tc_terminate(js_vm_t *vm, uint32_t tc) {
    uint32_t t = GO(vm, tc, TC_STREAM);
    rc_close(vm, ts_rctrl(vm, t));
    ts_error_writable_and_unblock(vm, t, type_error(vm, "TransformStream terminated"));
}

/* PerformTransform: a promise */
static uint32_t ts_perform_transform(js_vm_t *vm, uint32_t t, jv chunk) {
    uint32_t tc = GO(vm, t, TS_CTRL), tp, done;
    jv fn = G(vm, tc, TC_TRANSFORM), a[2];
    if (js_is_callable(vm, fn)) {
        a[0] = chunk;
        a[1] = jv_obj(tc);
        tp = call_alg(vm, fn, G(vm, tc, TC_SRC), a, 2);
    } else if (fn.t == JT_NULL) {      /* the identity transform */
        if (tc_enqueue(vm, tc, chunk) < 0) tp = prejected(vm, take_exc(vm));
        else tp = presolved(vm, jv_undef());
    } else tp = presolved(vm, jv_undef());
    done = pnew(vm);
    react(vm, tp, SP_TS_FLUSH_OK, SP_TS_TRANSFORM_ERR, jv_obj(t), jv_obj(done), jv_int(-1));
    return done;
}

/* the start algorithm of both sides: the start promise */
static jv ts_alg(js_vm_t *vm, int kind, uint32_t t, jv *argv, int argc) {
    uint32_t tc = GO(vm, t, TS_CTRL), fin, p;
    jv a[1];
    switch (kind) {
    case NA_TS_SINK_WRITE:
        if (G(vm, t, TS_BP).t == JT_BOOL && GI(vm, t, TS_BP)) {
            p = pnew(vm);
            react(vm, GO(vm, t, TS_BPCP), SP_TS_WRITE_AFTER_BP, SP_REJECT_B, jv_obj(t), jv_obj(p), JARG(0));
            return jv_obj(p);
        }
        return jv_obj(ts_perform_transform(vm, t, JARG(0)));
    case NA_TS_SINK_CLOSE:
        if (GO(vm, tc, TC_FINISH)) return G(vm, tc, TC_FINISH);
        fin = pnew(vm);
        S(vm, tc, TC_FINISH, jv_obj(fin));
        p = call_alg(vm, G(vm, tc, TC_FLUSH), G(vm, tc, TC_SRC), a, (a[0] = jv_obj(tc), 1));
        tc_clear(vm, tc);
        react(vm, p, SP_TS_FLUSH_OK, SP_TS_FLUSH_ERR, jv_obj(t), jv_obj(fin), jv_int(0));
        return jv_obj(fin);
    case NA_TS_SINK_ABORT:
        if (GO(vm, tc, TC_FINISH)) return G(vm, tc, TC_FINISH);
        fin = pnew(vm);
        S(vm, tc, TC_FINISH, jv_obj(fin));
        a[0] = JARG(0);
        p = call_alg(vm, G(vm, tc, TC_CANCEL), G(vm, tc, TC_SRC), a, 1);
        tc_clear(vm, tc);
        react(vm, p, SP_TS_ABORT_OK, SP_TS_ABORT_ERR, jv_obj(t), jv_obj(fin), JARG(0));
        return jv_obj(fin);
    case NA_TS_SRC_PULL:
        ts_set_bp(vm, t, 0);
        return G(vm, t, TS_BPCP);
    case NA_TS_SRC_CANCEL:
        if (GO(vm, tc, TC_FINISH)) return G(vm, tc, TC_FINISH);
        fin = pnew(vm);
        S(vm, tc, TC_FINISH, jv_obj(fin));
        a[0] = JARG(0);
        p = call_alg(vm, G(vm, tc, TC_CANCEL), G(vm, tc, TC_SRC), a, 1);
        tc_clear(vm, tc);
        react(vm, p, SP_TS_CANCEL_OK, SP_TS_CANCEL_ERR, jv_obj(t), jv_obj(fin), JARG(0));
        return jv_obj(fin);
    }
    (void)argc;
    return jv_undef();
}

/* InitializeTransformStream + the controller; start is the transformer's */
static uint32_t ts_build(js_vm_t *vm, uint32_t t, jv transformer, jv start, jv transform, jv flush, jv cancel,
                         jf64 whwm, jv wsize, jf64 rhwm, jv rsize) {
    uint32_t sp = pnew(vm), w, r, tc;
    jv startfn, a[1], res = jv_undef();
    if (!sp) return 0;
    startfn = step_fn(vm, SP_TS_START, jv_obj(sp), jv_undef(), jv_undef());
    w = ws_alloc(vm, 0);
    if (!w) return 0;
    S(vm, t, TS_WRITABLE, jv_obj(w));
    tc = slots_new(vm, JS_CLASS_TCTRL, vm->p_tctrl, TC_N);
    if (!tc) return 0;
    S(vm, tc, TC_STREAM, jv_obj(t));
    S(vm, tc, TC_TRANSFORM, transform);
    S(vm, tc, TC_FLUSH, flush);
    S(vm, tc, TC_CANCEL, cancel);
    S(vm, tc, TC_SRC, transformer);
    S(vm, t, TS_CTRL, jv_obj(tc));
    if (wc_setup(vm, w, jv_undef(), startfn, nalg(vm, NA_TS_SINK_WRITE, jv_obj(t), jv_undef()),
                 nalg(vm, NA_TS_SINK_CLOSE, jv_obj(t), jv_undef()), nalg(vm, NA_TS_SINK_ABORT, jv_obj(t), jv_undef()),
                 whwm, wsize) < 0) return 0;
    r = rs_create(vm, startfn, nalg(vm, NA_TS_SRC_PULL, jv_obj(t), jv_undef()), nalg(vm, NA_TS_SRC_CANCEL, jv_obj(t), jv_undef()),
                  rhwm, rsize);
    if (!r) return 0;
    S(vm, t, TS_READABLE, jv_obj(r));
    ts_set_bp(vm, t, 1);
    if (js_is_callable(vm, start)) {
        a[0] = jv_obj(tc);
        res = js_call(vm, start, transformer, a, 1);
        if (vm->ctl) return 0;
    }
    js_promise_resolve(vm, sp, res);
    return t;
}

/* ================= tee ================= */

enum { T_STREAM, T_READER, T_READING, T_READAGAIN, T_C1, T_C2, T_R1, T_R2, T_B1, T_B2, T_CANCELP, T_N };

static jv tee_pull(js_vm_t *vm, uint32_t tee) {
    uint32_t req;
    if (GI(vm, tee, T_READING)) {
        S(vm, tee, T_READAGAIN, jv_bool(1));
        return jv_obj(presolved(vm, jv_undef()));
    }
    S(vm, tee, T_READING, jv_bool(1));
    req = rec4(vm, RQ_TEE, jv_obj(tee), jv_undef(), jv_undef());
    if (req) reader_read(vm, GO(vm, tee, T_READER), req);
    return jv_obj(presolved(vm, jv_undef()));
}

static jv tee_cancel(js_vm_t *vm, uint32_t tee, int which, jv reason) {
    S(vm, tee, which == 1 ? T_C1 : T_C2, jv_bool(1));
    S(vm, tee, which == 1 ? T_R1 : T_R2, reason);
    if (GI(vm, tee, which == 1 ? T_C2 : T_C1)) {
        uint32_t comp = js_array_new(vm, 2), res;
        if (!comp) return jv_undef();
        js_array_push(vm, comp, G(vm, tee, T_R1));
        js_array_push(vm, comp, G(vm, tee, T_R2));
        res = rs_cancel(vm, GO(vm, tee, T_STREAM), jv_obj(comp));
        js_promise_resolve(vm, GO(vm, tee, T_CANCELP), jv_obj(res));
    }
    return G(vm, tee, T_CANCELP);
}

static void tee_read_result(js_vm_t *vm, uint32_t tee, int what, jv v) {
    if (what == 0) {
        /* the chunk steps run in a microtask */
        jv f = step_fn(vm, SP_TEE_CHUNK, jv_obj(tee), v, jv_undef());
        if (!vm->ctl) js_queue_microtask(vm, f);
        return;
    }
    S(vm, tee, T_READING, jv_bool(0));
    if (what == 1) {
        if (!GI(vm, tee, T_C1)) rc_close(vm, rs_ctrl(vm, GO(vm, tee, T_B1)));
        if (!GI(vm, tee, T_C2)) rc_close(vm, rs_ctrl(vm, GO(vm, tee, T_B2)));
        if (!GI(vm, tee, T_C1) || !GI(vm, tee, T_C2)) pres(vm, GO(vm, tee, T_CANCELP), jv_undef());
    }
}

static uint32_t rs_tee(js_vm_t *vm, uint32_t s) {
    uint32_t tee = slots_new(vm, JS_CLASS_OBJECT, 0, T_N), r, b1, b2, out;
    if (!tee) return 0;
    r = reader_new(vm, s, 0);
    if (!r) return 0;
    S(vm, tee, T_STREAM, jv_obj(s));
    S(vm, tee, T_READER, jv_obj(r));
    S(vm, tee, T_READING, jv_bool(0));
    S(vm, tee, T_READAGAIN, jv_bool(0));
    S(vm, tee, T_C1, jv_bool(0));
    S(vm, tee, T_C2, jv_bool(0));
    S(vm, tee, T_CANCELP, jv_obj(pnew(vm)));
    b1 = rs_create(vm, jv_undef(), nalg(vm, NA_TEE_PULL, jv_obj(tee), jv_undef()), nalg(vm, NA_TEE_CANCEL1, jv_obj(tee), jv_undef()),
                   jf_from_i32(1), jv_undef());
    if (!b1) return 0;
    S(vm, tee, T_B1, jv_obj(b1));
    b2 = rs_create(vm, jv_undef(), nalg(vm, NA_TEE_PULL, jv_obj(tee), jv_undef()), nalg(vm, NA_TEE_CANCEL2, jv_obj(tee), jv_undef()),
                   jf_from_i32(1), jv_undef());
    if (!b2) return 0;
    S(vm, tee, T_B2, jv_obj(b2));
    react(vm, GO(vm, r, RR_CLOSED), -1, SP_TEE_CLOSED_ERR, jv_obj(tee), jv_undef(), jv_undef());
    out = js_array_new(vm, 2);
    if (!out) return 0;
    js_array_push(vm, out, jv_obj(b1));
    js_array_push(vm, out, jv_obj(b2));
    return out;
}

/* ================= the async iterator ================= */

static uint32_t iter_next_steps(js_vm_t *vm, uint32_t it) {
    uint32_t r = GO(vm, it, RI_READER), p, req;
    if (GI(vm, it, RI_DONE)) return presolved(vm, iter_result(vm, jv_undef(), 1));
    if (!r || !GO(vm, r, RR_STREAM)) return prejected(vm, type_error(vm, "Invalid state: The reader is not attached to a stream"));
    p = pnew(vm);
    req = rec4(vm, RQ_ITER, jv_obj(it), jv_obj(p), jv_undef());
    if (!p || !req) return 0;
    reader_read(vm, r, req);
    return p;
}

static uint32_t iter_return_steps(js_vm_t *vm, uint32_t it, jv value) {
    uint32_t r = GO(vm, it, RI_READER), p, res;
    if (GI(vm, it, RI_DONE)) return presolved(vm, iter_result(vm, value, 1));
    S(vm, it, RI_DONE, jv_bool(1));
    if (!r || !GO(vm, r, RR_STREAM)) return prejected(vm, type_error(vm, "Invalid state: The reader is not attached to a stream"));
    if (!GI(vm, it, RI_PREVENT)) {
        res = rs_cancel(vm, GO(vm, r, RR_STREAM), value);
        reader_release(vm, r);
        p = pnew(vm);
        react(vm, res, SP_ITER_RETURN_DONE, SP_RS_CANCEL_FAIL, jv_obj(p), value, jv_undef());
        return p;
    }
    reader_release(vm, r);
    return presolved(vm, iter_result(vm, value, 1));
}

static void iter_read_result(js_vm_t *vm, uint32_t it, uint32_t p, int what, jv v) {
    uint32_t r = GO(vm, it, RI_READER);
    S(vm, it, RI_ONGOING, jv_undef());
    if (what == 0) { pres(vm, p, iter_result(vm, v, 0)); return; }
    S(vm, it, RI_DONE, jv_bool(1));
    if (r && GO(vm, r, RR_STREAM)) reader_release(vm, r);
    if (what == 1) pres(vm, p, iter_result(vm, jv_undef(), 1));
    else prej(vm, p, v);
}

/* ================= ReadableStream.from ================= */

enum { F_ITER, F_NEXT, F_ASYNC, F_STREAM, F_N };

static jv from_pull(js_vm_t *vm, uint32_t fr) {
    jv r = js_call(vm, G(vm, fr, F_NEXT), G(vm, fr, F_ITER), 0, 0), done, val;
    uint32_t p = pnew(vm), np;
    if (vm->ctl == CTL_THROW) { prej(vm, p, take_exc(vm)); return jv_obj(p); }
    if (vm->ctl) return jv_undef();
    if (GI(vm, fr, F_ASYNC)) {
        np = presolved(vm, r);
        if (vm->ctl == CTL_THROW) { prej(vm, p, take_exc(vm)); return jv_obj(p); }
        react(vm, np, SP_FROM_NEXT_OK, SP_FROM_NEXT_ERR, jv_obj(fr), jv_obj(p), jv_int(-1));
        return jv_obj(p);
    }
    if (r.t != JT_OBJ) { prej(vm, p, type_error(vm, "The iterator result is not an object")); return jv_obj(p); }
    done = js_get_c(vm, r, "done");
    if (vm->ctl == CTL_THROW) { prej(vm, p, take_exc(vm)); return jv_obj(p); }
    val = js_get_c(vm, r, "value");
    if (vm->ctl == CTL_THROW) { prej(vm, p, take_exc(vm)); return jv_obj(p); }
    np = presolved(vm, val);
    if (vm->ctl == CTL_THROW) { prej(vm, p, take_exc(vm)); return jv_obj(p); }
    react(vm, np, SP_FROM_NEXT_OK, SP_FROM_NEXT_ERR, jv_obj(fr), jv_obj(p), jv_int(js_truthy(vm, done) ? 1 : 0));
    return jv_obj(p);
}

static jv from_cancel(js_vm_t *vm, uint32_t fr, jv reason) {
    jv ret = js_get_c(vm, G(vm, fr, F_ITER), "return"), r;
    uint32_t p;
    if (vm->ctl == CTL_THROW) return jv_obj(prejected(vm, take_exc(vm)));
    if (ret.t == JT_UNDEF || ret.t == JT_NULL) return jv_obj(presolved(vm, jv_undef()));
    r = js_call(vm, ret, G(vm, fr, F_ITER), &reason, 1);
    if (vm->ctl == CTL_THROW) return jv_obj(prejected(vm, take_exc(vm)));
    p = pnew(vm);
    react(vm, presolved(vm, r), SP_FROM_RETURN_OK, SP_RS_CANCEL_FAIL, jv_obj(p), jv_undef(), jv_undef());
    return jv_obj(p);
}

static uint32_t rs_from(js_vm_t *vm, jv src) {
    jv m, it, next;
    uint32_t fr = slots_new(vm, JS_CLASS_OBJECT, 0, F_N), s;
    int async = 1;
    if (!fr) return 0;
    if (src.t == JT_OBJ || src.t == JT_STR) {
        m = js_get(vm, src, vm->sym_async_iterator);
        if (vm->ctl) return 0;
        if (m.t == JT_UNDEF || m.t == JT_NULL) {
            m = js_get(vm, src, vm->sym_iterator);
            if (vm->ctl) return 0;
            async = 0;
        }
    } else m = jv_undef();
    if (!js_is_callable(vm, m)) {
        js_throw_err(vm, JE_TYPE, "The \"asyncIterable\" argument must be an iterable or an async iterable.");
        return 0;
    }
    it = js_call(vm, m, src, 0, 0);
    if (vm->ctl) return 0;
    if (it.t != JT_OBJ) { js_throw_err(vm, JE_TYPE, "The iterator is not an object"); return 0; }
    next = js_get_c(vm, it, "next");
    if (vm->ctl) return 0;
    S(vm, fr, F_ITER, it);
    S(vm, fr, F_NEXT, next);
    S(vm, fr, F_ASYNC, jv_bool(async));
    s = rs_create(vm, jv_undef(), nalg(vm, NA_FROM_PULL, jv_obj(fr), jv_undef()), nalg(vm, NA_FROM_CANCEL, jv_obj(fr), jv_undef()),
                  jf_from_i32(0), jv_undef());
    if (!s) return 0;
    S(vm, fr, F_STREAM, jv_obj(s));
    return s;
}

/* ================= pipeTo ================= */

enum { P_SRC, P_DEST, P_READER, P_WRITER, P_PCLOSE, P_PABORT, P_PCANCEL, P_PROMISE, P_SHUT, P_ACTION, P_ERR,
       P_HASERR, P_SIGNAL, P_ALG, P_WAIT, P_FAILED, P_DONE, P_PENDING, P_WFAILED, P_WFAILURE, P_STALL, P_N };
enum { PA_NONE = 0, PA_ABORT, PA_CANCEL, PA_CLOSE, PA_SIGNAL };

static void pipe_finalize(js_vm_t *vm, uint32_t ps, int has_err, jv err) {
    uint32_t wr = GO(vm, ps, P_WRITER), r = GO(vm, ps, P_READER), sg = GO(vm, ps, P_SIGNAL);
    if (GI(vm, ps, P_DONE)) return;
    S(vm, ps, P_DONE, jv_bool(1));
    if (sg) js_signal_remove(vm, sg, G(vm, ps, P_ALG));     /* Lot 153: the abort algorithm goes */
    if (wr && GO(vm, wr, WW_STREAM)) writer_release(vm, wr);
    if (r && GO(vm, r, RR_STREAM)) reader_release(vm, r);
    if (has_err) prej(vm, GO(vm, ps, P_PROMISE), err);
    else pres(vm, GO(vm, ps, P_PROMISE), jv_undef());
}

/* the action of a shutdown, once the reads are written */
static void pipe_do_action(js_vm_t *vm, uint32_t ps) {
    int act = GI(vm, ps, P_ACTION);
    uint32_t p = 0, dest = GO(vm, ps, P_DEST);
    jv err = G(vm, ps, P_ERR);
    if (act == PA_NONE) { pipe_finalize(vm, ps, GI(vm, ps, P_HASERR), err); return; }
    if (act == PA_SIGNAL) {
        /* Lot 153: the actions of the signal's abort algorithm, waited for
         * all: abort the destination (unless preventAbort), cancel the
         * source (unless preventCancel); the first rejection wins */
        uint32_t src = GO(vm, ps, P_SRC), q[2];
        int n = 0, i;
        if (!GI(vm, ps, P_PABORT))
            q[n++] = ws_state(vm, dest) == WST_WRITABLE ? ws_abort(vm, dest, err) : presolved(vm, jv_undef());
        if (!GI(vm, ps, P_PCANCEL))
            q[n++] = GI(vm, src, RS_STATE) == ST_READABLE ? rs_cancel(vm, src, err) : presolved(vm, jv_undef());
        if (n == 0) { pipe_finalize(vm, ps, 1, err); return; }
        S(vm, ps, P_WAIT, jv_int(n));
        S(vm, ps, P_FAILED, jv_bool(0));
        for (i = 0; i < n; i++) react(vm, q[i], SP_PIPE_ALL_OK, SP_PIPE_ALL_ERR, jv_obj(ps), jv_undef(), jv_undef());
        return;
    }
    if (act == PA_ABORT) p = ws_abort(vm, dest, err);
    else if (act == PA_CANCEL) p = rs_cancel(vm, GO(vm, ps, P_SRC), err);
    else {
        /* WritableStreamDefaultWriterCloseWithErrorPropagation */
        int st = ws_state(vm, dest);
        if (ws_close_queued_or_inflight(vm, dest) || st == WST_CLOSED) p = presolved(vm, jv_undef());
        else if (st == WST_ERRORED) p = prejected(vm, G(vm, dest, WS_ERR));
        else p = ws_close(vm, dest);
    }
    react(vm, p, SP_PIPE_FINAL_OK, SP_PIPE_FINAL_ERR, jv_obj(ps), jv_undef(), jv_undef());
}

/* shutdown (with an action or not): wait for the last write when the
 * destination is still writable */
static void pipe_shutdown(js_vm_t *vm, uint32_t ps, int action, int has_err, jv err) {
    uint32_t dest = GO(vm, ps, P_DEST);
    if (GI(vm, ps, P_SHUT)) return;
    S(vm, ps, P_SHUT, jv_bool(1));
    S(vm, ps, P_ACTION, jv_int(action));
    S(vm, ps, P_ERR, err);
    S(vm, ps, P_HASERR, jv_bool(has_err));
    if (ws_state(vm, dest) == WST_WRITABLE && !ws_close_queued_or_inflight(vm, dest)) {
        /* Lot 153: wait for the pending writes as node 24 does
         * (waitForPendingWrites): the pipe counts the writes it started
         * and not yet settled (a write started inside a sink's write()
         * that signalled the abort counts); none pending: one microtask,
         * else the last settle continues; a failed write rejects the
         * pipe with its error instead of the action */
        if (GI(vm, ps, P_PENDING) == 0) {
            if (GI(vm, ps, P_WFAILED))
                react(vm, prejected(vm, G(vm, ps, P_WFAILURE)), -1, SP_PIPE_WRITES_FAILED, jv_obj(ps), jv_undef(), jv_undef());
            else react(vm, presolved(vm, jv_undef()), SP_PIPE_WRITES_DONE, -1, jv_obj(ps), jv_undef(), jv_undef());
        } else S(vm, ps, P_STALL, jv_bool(1));
        return;
    }
    pipe_do_action(vm, ps);
}

static void pipe_step(js_vm_t *vm, uint32_t ps) {
    uint32_t wr = GO(vm, ps, P_WRITER);
    if (GI(vm, ps, P_SHUT)) return;
    react(vm, GO(vm, wr, WW_READY), SP_PIPE_READY, -1, jv_obj(ps), jv_undef(), jv_undef());
}

/* the chunk steps queue the write in a microtask (Streams Standard
 * ReadableStreamPipeTo step 15, as node does): a chunk read before a
 * shutdown is still written, and the shutdown waits for that write */
static void pipe_read_result(js_vm_t *vm, uint32_t ps, int what, jv v) {
    if (what != 0 || GI(vm, ps, P_SHUT)) return;
    react(vm, presolved(vm, jv_undef()), SP_PIPE_FORWARD, -1, jv_obj(ps), v, jv_undef());
}

static void pipe_forward(js_vm_t *vm, uint32_t ps, jv chunk) {
    uint32_t w;
    S(vm, ps, P_PENDING, jv_int(GI(vm, ps, P_PENDING) + 1));      /* counted before the sink runs */
    w = writer_write(vm, GO(vm, ps, P_WRITER), chunk);
    if (w) {
        js_promise_handled(vm, w);
        react(vm, w, SP_PIPE_WOK, SP_PIPE_WERR, jv_obj(ps), jv_undef(), jv_undef());
    } else S(vm, ps, P_PENDING, jv_int(GI(vm, ps, P_PENDING) - 1));
    pipe_step(vm, ps);
}

/* a write the pipe started settled: a stalled shutdown goes on when none
 * is left (node's writeTracker) */
static void pipe_write_settled(js_vm_t *vm, uint32_t ps, int failed, jv err) {
    int n = GI(vm, ps, P_PENDING) - 1;
    S(vm, ps, P_PENDING, jv_int(n < 0 ? 0 : n));
    if (failed && !GI(vm, ps, P_WFAILED)) {
        S(vm, ps, P_WFAILED, jv_bool(1));
        S(vm, ps, P_WFAILURE, err);
    }
    if (n > 0 || !GI(vm, ps, P_STALL)) return;
    S(vm, ps, P_STALL, jv_bool(0));
    if (GI(vm, ps, P_WFAILED)) pipe_finalize(vm, ps, 1, G(vm, ps, P_WFAILURE));
    else pipe_do_action(vm, ps);
}

/* the source closed (fulfilled) or errored (rejected) */
static void pipe_source_state(js_vm_t *vm, uint32_t ps, int errored, jv e) {
    if (errored) {
        if (!GI(vm, ps, P_PABORT)) pipe_shutdown(vm, ps, PA_ABORT, 1, e);
        else pipe_shutdown(vm, ps, PA_NONE, 1, e);
    } else {
        if (!GI(vm, ps, P_PCLOSE)) pipe_shutdown(vm, ps, PA_CLOSE, 0, jv_undef());
        else pipe_shutdown(vm, ps, PA_NONE, 0, jv_undef());
    }
}

static void pipe_dest_errored(js_vm_t *vm, uint32_t ps, jv e) {
    if (!GI(vm, ps, P_PCANCEL)) pipe_shutdown(vm, ps, PA_CANCEL, 1, e);
    else pipe_shutdown(vm, ps, PA_NONE, 1, e);
}

static uint32_t rs_pipe_to(js_vm_t *vm, uint32_t src, uint32_t dest, int pclose, int pabort, int pcancel, jv signal) {
    uint32_t ps = slots_new(vm, JS_CLASS_OBJECT, 0, P_N), r, wr, p;
    if (!ps) return 0;
    p = pnew(vm);
    r = reader_new(vm, src, 0);
    if (!r) return 0;
    wr = writer_new(vm, dest, 0);
    if (!wr) return 0;
    S(vm, src, RS_DIST, jv_bool(1));
    S(vm, ps, P_SRC, jv_obj(src));
    S(vm, ps, P_DEST, jv_obj(dest));
    S(vm, ps, P_READER, jv_obj(r));
    S(vm, ps, P_WRITER, jv_obj(wr));
    S(vm, ps, P_PCLOSE, jv_bool(pclose));
    S(vm, ps, P_PABORT, jv_bool(pabort));
    S(vm, ps, P_PCANCEL, jv_bool(pcancel));
    S(vm, ps, P_PROMISE, jv_obj(p));
    S(vm, ps, P_SHUT, jv_bool(0));
    /* Lot 153: the signal option. Its abort algorithm shuts the pipe down
     * with the signal's reason; an aborted signal does that at once */
    if (js_signal_is(vm, signal)) {
        jv alg = step_fn(vm, SP_PIPE_ABORT, jv_obj(ps), jv_undef(), jv_undef());
        if (vm->ctl) return 0;
        S(vm, ps, P_SIGNAL, signal);
        S(vm, ps, P_ALG, alg);
        if (js_signal_aborted(vm, signal, 0)) {
            jv why;
            js_signal_aborted(vm, signal, &why);
            pipe_shutdown(vm, ps, PA_SIGNAL, 1, why);
            return p;
        }
        if (js_signal_add(vm, signal.a, alg) < 0) return 0;
    }
    /* the states as they are now, then as they become */
    if (GI(vm, src, RS_STATE) == ST_ERRORED) pipe_source_state(vm, ps, 1, G(vm, src, RS_ERR));
    else if (ws_state(vm, dest) == WST_ERRORING || ws_state(vm, dest) == WST_ERRORED) pipe_dest_errored(vm, ps, G(vm, dest, WS_ERR));
    else if (GI(vm, src, RS_STATE) == ST_CLOSED) pipe_source_state(vm, ps, 0, jv_undef());
    else if (ws_close_queued_or_inflight(vm, dest) || ws_state(vm, dest) == WST_CLOSED) {
        jv e = type_error(vm, "Invalid state: the destination stream is closing or closed");
        if (!pcancel) pipe_shutdown(vm, ps, PA_CANCEL, 1, e);
        else pipe_shutdown(vm, ps, PA_NONE, 1, e);
    }
    if (!GI(vm, ps, P_SHUT)) {
        react(vm, GO(vm, r, RR_CLOSED), SP_PIPE_SRC_CLOSED_ERR, SP_PIPE_SRC_CLOSED_ERR, jv_obj(ps), jv_int(0), jv_undef());
        react(vm, GO(vm, wr, WW_CLOSED), -1, SP_PIPE_DEST_CLOSED_ERR, jv_obj(ps), jv_undef(), jv_undef());
        pipe_step(vm, ps);
    }
    return p;
}

/* ================= collecting bytes (Response bodies) ================= */

enum { K_READER, K_CHUNKS, K_TOTAL, K_PROMISE, K_N };

static void collect_read_result(js_vm_t *vm, uint32_t k, int what, jv v) {
    if (what == 2) { prej(vm, GO(vm, k, K_PROMISE), v); return; }
    if (what == 0) {
        uint32_t len, req;
        if (!is_cls(vm, v, JS_CLASS_TYPED) || js_typed_kind(vm, v.a) != JS_TA_UINT8) {
            jv e = type_error(vm, "Received non-Uint8Array chunk");
            rs_cancel(vm, GO(vm, GO(vm, k, K_READER), RR_STREAM), e);
            prej(vm, GO(vm, k, K_PROMISE), e);
            return;
        }
        js_buffer_bytes(vm, v, &len);
        if ((uint32_t)GI(vm, k, K_TOTAL) + len > (1u << 20)) {
            jv e = jv_obj(js_error_new(vm, JE_RANGE, js_str_c(vm, "the body is larger than the guest keeps (1 MiB)")));
            rs_cancel(vm, GO(vm, GO(vm, k, K_READER), RR_STREAM), e);
            prej(vm, GO(vm, k, K_PROMISE), e);
            return;
        }
        js_array_push(vm, GO(vm, k, K_CHUNKS), v);
        S(vm, k, K_TOTAL, jv_int(GI(vm, k, K_TOTAL) + (int)len));
        req = rec4(vm, RQ_COLLECT, jv_obj(k), jv_undef(), jv_undef());
        if (req) reader_read(vm, GO(vm, k, K_READER), req);
        return;
    }
    {
        uint32_t total = (uint32_t)GI(vm, k, K_TOTAL), b = js_abuf_new(vm, total), at = 0, i, n, len;
        uint8_t *dst, *src;
        if (!b) { prej(vm, GO(vm, k, K_PROMISE), take_exc(vm)); return; }
        dst = js_buffer_bytes(vm, jv_obj(b), &len);
        n = JOBJ(vm, GO(vm, k, K_CHUNKS))->alen;
        for (i = 0; i < n; i++) {
            uint32_t j;
            src = js_buffer_bytes(vm, js_array_get(vm, GO(vm, k, K_CHUNKS), i), &len);
            for (j = 0; j < len && at < total; j++) dst[at++] = src[j];
        }
        pres(vm, GO(vm, k, K_PROMISE), jv_obj(b));
    }
}

uint32_t js_rstream_collect(js_vm_t *vm, jv stream) {
    uint32_t k, r, req, p = pnew(vm), ch;
    if (!p) return 0;
    if (!js_is_rstream(vm, stream)) { prej(vm, p, type_error(vm, "not a ReadableStream")); return p; }
    if (GO(vm, stream.a, RS_READER)) { prej(vm, p, type_error(vm, "Invalid state: ReadableStream is locked")); return p; }
    k = slots_new(vm, JS_CLASS_OBJECT, 0, K_N);
    ch = js_array_new(vm, 4);
    r = reader_new(vm, stream.a, 0);
    if (!k || !ch || !r) { if (vm->ctl == CTL_THROW) prej(vm, p, take_exc(vm)); return p; }
    S(vm, k, K_READER, jv_obj(r));
    S(vm, k, K_CHUNKS, jv_obj(ch));
    S(vm, k, K_TOTAL, jv_int(0));
    S(vm, k, K_PROMISE, jv_obj(p));
    req = rec4(vm, RQ_COLLECT, jv_obj(k), jv_undef(), jv_undef());
    if (req) reader_read(vm, r, req);
    return p;
}

/* ================= reading chunk by chunk (Lot 154: streamed uploads) =================
 *
 * js_rstream_each reads a stream to its end as js_rstream_collect does,
 * but gives each Uint8Array chunk to a C callback as it comes instead of
 * keeping it: memory stays one chunk whatever the body size. The
 * callback returns 0 to go on, or -1 with *err set: the stream is
 * cancelled with err and the promise rejects with it. The promise
 * resolves with the byte count at the end. At most `max` bytes in all
 * (a RangeError past it). The callbacks are kept in a small table (the
 * arena has no room for a C pointer); E_FN is the index. */

enum { E_READER, E_CTX, E_TOTAL, E_PROMISE, E_FN, E_MAX, E_N };
#define EACH_FNS 4
static js_chunk_fn g_each_fn[EACH_FNS];

static void each_read_result(js_vm_t *vm, uint32_t k, int what, jv v) {
    uint32_t len, req;
    uint8_t *d;
    int fi = GI(vm, k, E_FN);
    jv err = jv_undef();
    if (what == 2) { prej(vm, GO(vm, k, E_PROMISE), v); return; }
    if (what == 1) { pres(vm, GO(vm, k, E_PROMISE), jv_int(GI(vm, k, E_TOTAL))); return; }
    if (!is_cls(vm, v, JS_CLASS_TYPED) || js_typed_kind(vm, v.a) != JS_TA_UINT8) {
        err = type_error(vm, "Received non-Uint8Array chunk");
        goto cancel;
    }
    d = js_buffer_bytes(vm, v, &len);
    if ((uint32_t)GI(vm, k, E_TOTAL) + len > (uint32_t)GI(vm, k, E_MAX)) {
        err = jv_obj(js_error_new(vm, JE_RANGE, js_str_c(vm, "the streamed body is larger than the guest sends (32 MiB)")));
        goto cancel;
    }
    S(vm, k, E_TOTAL, jv_int(GI(vm, k, E_TOTAL) + (int)len));
    if (fi < 0 || fi >= EACH_FNS || !g_each_fn[fi]) { err = type_error(vm, "no chunk callback"); goto cancel; }
    if (len && g_each_fn[fi](vm, G(vm, k, E_CTX), d, len, &err) != 0) {
        if (vm->ctl == CTL_THROW) err = take_exc(vm);
        if (err.t == JT_UNDEF) err = type_error(vm, "the chunk could not be sent");
        goto cancel;
    }
    req = rec4(vm, RQ_EACH, jv_obj(k), jv_undef(), jv_undef());
    if (req) reader_read(vm, GO(vm, k, E_READER), req);
    return;
cancel:
    rs_cancel(vm, GO(vm, GO(vm, k, E_READER), RR_STREAM), err);
    prej(vm, GO(vm, k, E_PROMISE), err);
}

uint32_t js_rstream_each(js_vm_t *vm, jv stream, js_chunk_fn fn, jv ctx, uint32_t max) {
    uint32_t k, r, req, p = pnew(vm);
    int fi;
    if (!p) return 0;
    if (!js_is_rstream(vm, stream)) { prej(vm, p, type_error(vm, "not a ReadableStream")); return p; }
    if (GO(vm, stream.a, RS_READER)) { prej(vm, p, type_error(vm, "Invalid state: ReadableStream is locked")); return p; }
    for (fi = 0; fi < EACH_FNS && g_each_fn[fi] && g_each_fn[fi] != fn; fi++) {}
    if (fi == EACH_FNS) { prej(vm, p, type_error(vm, "chunk callback table full")); return p; }
    g_each_fn[fi] = fn;
    if (max == 0 || max > 0x7fffffffu) max = 0x7fffffffu;
    k = slots_new(vm, JS_CLASS_OBJECT, 0, E_N);
    r = k ? reader_new(vm, stream.a, 0) : 0;
    if (!k || !r) { if (vm->ctl == CTL_THROW) prej(vm, p, take_exc(vm)); return p; }
    S(vm, k, E_READER, jv_obj(r));
    S(vm, k, E_CTX, ctx);
    S(vm, k, E_TOTAL, jv_int(0));
    S(vm, k, E_PROMISE, jv_obj(p));
    S(vm, k, E_FN, jv_int(fi));
    S(vm, k, E_MAX, jv_int((int)max));
    req = rec4(vm, RQ_EACH, jv_obj(k), jv_undef(), jv_undef());
    if (req) reader_read(vm, r, req);
    return p;
}

#define BYTES_CHUNK 1048576u      /* the ArrayBuffer bound: at most one chunk of 1 MiB per pull */

/* ================= byte streams (Lot 152) =================
 *
 * ReadableByteStreamController, ReadableStreamBYOBReader and
 * ReadableStreamBYOBRequest, the abstract operations of the Streams
 * Standard 4.7-4.10 step by step. The queue holds [buffer, offset,
 * length] entries; a pull-into descriptor is a slots array (D_*). The
 * guest has no detached ArrayBuffers: enqueue() copies the chunk (the
 * transfer of the standard leaves the producer without the bytes, the
 * copy leaves it with an unshared copy, the consumer sees the same
 * bytes), and a read(view) fills the view's own buffer (the standard
 * transfers it, so view.buffer is detached in a browser and the result
 * is a view of a new ArrayBuffer object). */

static jv this_err(js_vm_t *vm, const char *cls);
static jv rejected_this(js_vm_t *vm, const char *cls);
static jv need_new(js_vm_t *vm, const char *name);
static uint32_t new_proto(js_vm_t *vm, uint32_t dflt);

enum { BC_STREAM, BC_Q, BC_QH, BC_QTOTAL, BC_STARTED, BC_CLOSEREQ, BC_PULLAGAIN, BC_PULLING, BC_HWM, BC_PULL, BC_CANCEL,
       BC_SRC, BC_AUTO, BC_PEND, BC_REQ, BC_N };
enum { D_BUF, D_OFF, D_LEN, D_FILLED, D_MIN, D_ESIZE, D_KIND, D_RTYPE, D_N };
enum { RT_DEFAULT = 0, RT_BYOB = 1, RT_NONE = 2 };
enum { BQ_CTRL, BQ_VIEW, BQ_N };

static int is_bctrl(js_vm_t *vm, uint32_t c) { return c && JOBJ(vm, c)->cls == JS_CLASS_RBCTRL; }
static int is_byob_reader(js_vm_t *vm, uint32_t r) { return r && JOBJ(vm, r)->cls == JS_CLASS_BYOBREADER; }

static uint32_t abuf_len(js_vm_t *vm, uint32_t b) { return JOBJ(vm, b)->x1; }
static uint8_t *abuf_bytes(js_vm_t *vm, uint32_t b) { uint32_t l; return js_buffer_bytes(vm, jv_obj(b), &l); }

static int pend_len(js_vm_t *vm, uint32_t c) { return (int)JOBJ(vm, GO(vm, c, BC_PEND))->alen; }
static uint32_t pend_first(js_vm_t *vm, uint32_t c) { return js_array_get(vm, GO(vm, c, BC_PEND), 0).a; }

static uint32_t pend_shift(js_vm_t *vm, uint32_t c) {
    uint32_t a = GO(vm, c, BC_PEND), n = JOBJ(vm, a)->alen, k, d = js_array_get(vm, a, 0).a;
    for (k = 0; k + 1 < n; k++) js_array_set(vm, a, k, js_array_get(vm, a, k + 1));
    js_array_set_len(vm, a, n - 1);
    return d;
}


static uint32_t bq_head(js_vm_t *vm, uint32_t c) { return js_array_get(vm, GO(vm, c, BC_Q), (uint32_t)GI(vm, c, BC_QH)).a; }

static void bq_drop_head(js_vm_t *vm, uint32_t c) {
    uint32_t q = GO(vm, c, BC_Q);
    int h = GI(vm, c, BC_QH) + 1;
    if ((uint32_t)h >= JOBJ(vm, q)->alen) {
        js_array_set_len(vm, q, 0);
        h = 0;
    } else js_array_set(vm, q, (uint32_t)h - 1u, jv_undef());
    S(vm, c, BC_QH, jv_int(h));
}

static void bc_reset_queue(js_vm_t *vm, uint32_t c) {
    js_array_set_len(vm, GO(vm, c, BC_Q), 0);
    S(vm, c, BC_QH, jv_int(0));
    S(vm, c, BC_QTOTAL, jv_int(0));
}

static void bc_clear_algs(js_vm_t *vm, uint32_t c) {
    S(vm, c, BC_PULL, jv_undef());
    S(vm, c, BC_CANCEL, jv_undef());
}

/* ReadableByteStreamControllerInvalidateBYOBRequest */
static void bc_invalidate_req(js_vm_t *vm, uint32_t c) {
    uint32_t q = GO(vm, c, BC_REQ);
    if (!q) return;
    S(vm, q, BQ_CTRL, jv_undef());
    S(vm, q, BQ_VIEW, jv_null());
    S(vm, c, BC_REQ, jv_undef());
}

static void bc_clear_pending(js_vm_t *vm, uint32_t c) {
    bc_invalidate_req(vm, c);
    js_array_set_len(vm, GO(vm, c, BC_PEND), 0);
}

/* ReadableByteStreamControllerError */
static void bc_error(js_vm_t *vm, uint32_t c, jv e) {
    uint32_t s = GO(vm, c, BC_STREAM);
    if (!s || GI(vm, s, RS_STATE) != ST_READABLE) return;
    bc_clear_pending(vm, c);
    bc_reset_queue(vm, c);
    bc_clear_algs(vm, c);
    rs_error(vm, s, e);
}

static jv bc_desired(js_vm_t *vm, uint32_t c) {
    uint32_t s = GO(vm, c, BC_STREAM);
    int st = GI(vm, s, RS_STATE);
    if (st == ST_ERRORED) return jv_null();
    if (st == ST_CLOSED) return jv_int(0);
    return jv_num(jf_sub(num_of(vm, G(vm, c, BC_HWM)), jf_from_i32(GI(vm, c, BC_QTOTAL))));
}

static int stream_reqs(js_vm_t *vm, uint32_t s, int byob) {
    uint32_t r = GO(vm, s, RS_READER);
    if (!r || is_byob_reader(vm, r) != byob) return 0;
    return (int)JOBJ(vm, GO(vm, r, RR_REQS))->alen;
}

/* ReadableByteStreamControllerShouldCallPull */
static int bc_should_pull(js_vm_t *vm, uint32_t c) {
    uint32_t s = GO(vm, c, BC_STREAM);
    jv d;
    if (GI(vm, s, RS_STATE) != ST_READABLE || GI(vm, c, BC_CLOSEREQ) || !GI(vm, c, BC_STARTED)) return 0;
    if (stream_reqs(vm, s, 0) > 0 || stream_reqs(vm, s, 1) > 0) return 1;
    d = bc_desired(vm, c);
    return jv_is_num(d) && jf_lt(jf_from_i32(0), num_of(vm, d));
}

static void bc_pull_if_needed(js_vm_t *vm, uint32_t c) {
    uint32_t p;
    jv a[1];
    if (!bc_should_pull(vm, c)) return;
    if (GI(vm, c, BC_PULLING)) { S(vm, c, BC_PULLAGAIN, jv_bool(1)); return; }
    S(vm, c, BC_PULLING, jv_bool(1));
    a[0] = jv_obj(c);
    p = call_alg(vm, G(vm, c, BC_PULL), G(vm, c, BC_SRC), a, 1);
    react(vm, p, SP_BC_PULL_OK, SP_BC_PULL_ERR, jv_obj(c), jv_undef(), jv_undef());
}

/* the first request of the reader */
static uint32_t reqs_shift(js_vm_t *vm, uint32_t s) {
    uint32_t reqs = GO(vm, GO(vm, s, RS_READER), RR_REQS), n = JOBJ(vm, reqs)->alen, k;
    jv first = js_array_get(vm, reqs, 0);
    for (k = 0; k + 1 < n; k++) js_array_set(vm, reqs, k, js_array_get(vm, reqs, k + 1));
    js_array_set_len(vm, reqs, n - 1);
    return first.a;
}

/* ReadableByteStreamControllerEnqueueChunkToQueue */
static int bc_queue_push(js_vm_t *vm, uint32_t c, uint32_t buf, uint32_t off, uint32_t len) {
    uint32_t e = js_array_new(vm, 3);
    if (!e) return -1;
    if (JOBJ(vm, GO(vm, c, BC_Q))->alen >= QMAX) {
        js_throw_err(vm, JE_RANGE, "stream queue full (the guest keeps 16384 chunks)");
        return -1;
    }
    js_array_push(vm, e, jv_obj(buf));
    js_array_push(vm, e, jv_int((int32_t)off));
    js_array_push(vm, e, jv_int((int32_t)len));
    js_array_push(vm, GO(vm, c, BC_Q), jv_obj(e));
    S(vm, c, BC_QTOTAL, jv_int(GI(vm, c, BC_QTOTAL) + (int)len));
    return 0;
}

/* a copy of len bytes of buf from off, into the queue */
static int bc_queue_clone(js_vm_t *vm, uint32_t c, uint32_t buf, uint32_t off, uint32_t len) {
    uint32_t b = js_abuf_new(vm, len), i;
    uint8_t *d, *s;
    if (!b) return -1;
    d = abuf_bytes(vm, b);
    s = abuf_bytes(vm, buf);
    for (i = 0; i < len; i++) d[i] = s[off + i];
    return bc_queue_push(vm, c, b, 0, len);
}

/* ReadableByteStreamControllerHandleQueueDrain */
static void bc_handle_drain(js_vm_t *vm, uint32_t c) {
    if (GI(vm, c, BC_QTOTAL) == 0 && GI(vm, c, BC_CLOSEREQ)) {
        bc_clear_algs(vm, c);
        rs_close(vm, GO(vm, c, BC_STREAM));
    } else bc_pull_if_needed(vm, c);
}

/* ReadableByteStreamControllerFillReadRequestFromQueue */
static void bc_fill_read_request(js_vm_t *vm, uint32_t c, uint32_t req) {
    uint32_t e = bq_head(vm, c), buf = js_array_get(vm, e, 0).a, view;
    int off = js_to_int32(vm, js_array_get(vm, e, 1)), len = js_to_int32(vm, js_array_get(vm, e, 2));
    bq_drop_head(vm, c);
    S(vm, c, BC_QTOTAL, jv_int(GI(vm, c, BC_QTOTAL) - len));
    bc_handle_drain(vm, c);
    view = js_view_make(vm, JS_TA_UINT8, buf, (uint32_t)off, (uint32_t)len);
    if (view) rr_handle(vm, req, 0, jv_obj(view));
}

static void bc_process_read_requests(js_vm_t *vm, uint32_t c) {
    uint32_t s = GO(vm, c, BC_STREAM);
    while (stream_reqs(vm, s, 0) > 0 && !vm->ctl) {
        if (GI(vm, c, BC_QTOTAL) == 0) return;
        bc_fill_read_request(vm, c, reqs_shift(vm, s));
    }
}

/* a new descriptor */
static uint32_t desc_new(js_vm_t *vm, uint32_t buf, uint32_t off, uint32_t len, uint32_t min, int esize, int kind, int rtype) {
    uint32_t d = js_array_new(vm, D_N);
    if (!d) return 0;
    js_array_push(vm, d, jv_obj(buf));
    js_array_push(vm, d, jv_int((int32_t)off));
    js_array_push(vm, d, jv_int((int32_t)len));
    js_array_push(vm, d, jv_int(0));
    js_array_push(vm, d, jv_int((int32_t)min));
    js_array_push(vm, d, jv_int(esize));
    js_array_push(vm, d, jv_int(kind));
    js_array_push(vm, d, jv_int(rtype));
    return d;
}

static int DG(js_vm_t *vm, uint32_t d, int i) { return js_to_int32(vm, js_array_get(vm, d, (uint32_t)i)); }
static void DS(js_vm_t *vm, uint32_t d, int i, int v) { js_array_set(vm, d, (uint32_t)i, jv_int(v)); }

/* ReadableByteStreamControllerConvertPullIntoDescriptor */
static uint32_t desc_view(js_vm_t *vm, uint32_t d) {
    int kind = DG(vm, d, D_KIND), es = DG(vm, d, D_ESIZE);
    return js_view_make(vm, kind, js_array_get(vm, d, D_BUF).a, (uint32_t)DG(vm, d, D_OFF), (uint32_t)(DG(vm, d, D_FILLED) / es));
}

/* ReadableByteStreamControllerCommitPullIntoDescriptor */
static void bc_commit(js_vm_t *vm, uint32_t s, uint32_t d) {
    int done = GI(vm, s, RS_STATE) == ST_CLOSED;
    uint32_t view = desc_view(vm, d);
    if (!view) return;
    if (DG(vm, d, D_RTYPE) == RT_DEFAULT) {
        if (stream_reqs(vm, s, 0) > 0) rr_handle(vm, reqs_shift(vm, s), done ? 1 : 0, done ? jv_undef() : jv_obj(view));
    } else if (stream_reqs(vm, s, 1) > 0) {
        rr_handle(vm, reqs_shift(vm, s), done ? 1 : 0, jv_obj(view));
    }
}

/* ReadableByteStreamControllerFillPullIntoDescriptorFromQueue */
static int bc_fill_desc(js_vm_t *vm, uint32_t c, uint32_t d) {
    int filled = DG(vm, d, D_FILLED), len = DG(vm, d, D_LEN), es = DG(vm, d, D_ESIZE), min = DG(vm, d, D_MIN);
    int total = GI(vm, c, BC_QTOTAL), maxcopy = total < len - filled ? total : len - filled;
    int maxfilled = filled + maxcopy, remaining = maxcopy, ready = 0, aligned = maxfilled - maxfilled % es;
    uint32_t dbuf = js_array_get(vm, d, D_BUF).a;
    int doff = DG(vm, d, D_OFF);
    if (aligned >= min) {
        remaining = aligned - filled;
        ready = 1;
    }
    while (remaining > 0) {
        uint32_t e = bq_head(vm, c), hb = js_array_get(vm, e, 0).a;
        int hoff = js_to_int32(vm, js_array_get(vm, e, 1)), hlen = js_to_int32(vm, js_array_get(vm, e, 2));
        int n = remaining < hlen ? remaining : hlen, i;
        uint8_t *src = abuf_bytes(vm, hb), *dst = abuf_bytes(vm, dbuf);
        int at = doff + DG(vm, d, D_FILLED);
        for (i = 0; i < n; i++) dst[at + i] = src[hoff + i];
        if (hlen == n) bq_drop_head(vm, c);
        else {
            js_array_set(vm, e, 1, jv_int(hoff + n));
            js_array_set(vm, e, 2, jv_int(hlen - n));
        }
        S(vm, c, BC_QTOTAL, jv_int(GI(vm, c, BC_QTOTAL) - n));
        DS(vm, d, D_FILLED, DG(vm, d, D_FILLED) + n);
        remaining -= n;
    }
    return ready;
}

static void bc_process_pull_intos(js_vm_t *vm, uint32_t c) {
    uint32_t s = GO(vm, c, BC_STREAM);
    while (pend_len(vm, c) > 0 && !vm->ctl) {
        uint32_t d;
        if (GI(vm, c, BC_QTOTAL) == 0) return;
        d = pend_first(vm, c);
        if (bc_fill_desc(vm, c, d)) {
            pend_shift(vm, c);
            bc_commit(vm, s, d);
        } else return;
    }
}

/* ReadableByteStreamControllerEnqueueDetachedPullIntoToQueue */
static int bc_enqueue_detached(js_vm_t *vm, uint32_t c, uint32_t d) {
    int filled = DG(vm, d, D_FILLED);
    if (filled > 0 && bc_queue_clone(vm, c, js_array_get(vm, d, D_BUF).a, (uint32_t)DG(vm, d, D_OFF), (uint32_t)filled) < 0) return -1;
    pend_shift(vm, c);
    return 0;
}

/* ReadableByteStreamControllerEnqueue (after the checks): -1 after a
 * throw. Lot 153: the chunk's buffer is transferred (the producer's view
 * is detached, the queue keeps [new buffer, offset, length]); the first
 * pending descriptor's buffer is transferred too (the BYOB request's view
 * is detached). An internal source (blob bytes) passes transfer 0 and
 * the bytes are copied, the blob keeps its buffer. */
static int bc_enqueue(js_vm_t *vm, uint32_t c, uint32_t vbuf, uint32_t voff, uint32_t vlen, int transfer) {
    uint32_t s = GO(vm, c, BC_STREAM), buf;
    uint32_t i;
    if (GI(vm, c, BC_CLOSEREQ) || GI(vm, s, RS_STATE) != ST_READABLE) return 0;
    if (transfer) {
        buf = js_abuf_transfer(vm, vbuf);
        if (!buf) return -1;
    } else {
        uint8_t *d, *src;
        buf = js_abuf_new(vm, vlen);
        if (!buf) return -1;
        d = abuf_bytes(vm, buf);
        src = abuf_bytes(vm, vbuf);
        for (i = 0; i < vlen; i++) d[i] = src[voff + i];
        voff = 0;
    }
    if (pend_len(vm, c) > 0) {
        uint32_t first = pend_first(vm, c), fb = js_array_get(vm, first, D_BUF).a;
        if (!js_abuf_detached(vm, fb)) {
            uint32_t nb = js_abuf_transfer(vm, fb);
            if (!nb) return -1;
            js_array_set(vm, first, D_BUF, jv_obj(nb));
        }
        bc_invalidate_req(vm, c);
        if (DG(vm, first, D_RTYPE) == RT_NONE && bc_enqueue_detached(vm, c, first) < 0) return -1;
    }
    if (GO(vm, s, RS_READER) && !is_byob_reader(vm, GO(vm, s, RS_READER))) {
        bc_process_read_requests(vm, c);
        if (stream_reqs(vm, s, 0) == 0) {
            if (bc_queue_push(vm, c, buf, voff, vlen) < 0) return -1;
        } else {
            uint32_t view;
            if (pend_len(vm, c) > 0) pend_shift(vm, c);
            view = js_view_make(vm, JS_TA_UINT8, buf, voff, vlen);
            if (view) rr_handle(vm, reqs_shift(vm, s), 0, jv_obj(view));
        }
    } else if (GO(vm, s, RS_READER)) {
        if (bc_queue_push(vm, c, buf, voff, vlen) < 0) return -1;
        bc_process_pull_intos(vm, c);
    } else if (bc_queue_push(vm, c, buf, voff, vlen) < 0) return -1;
    bc_pull_if_needed(vm, c);
    return 0;
}

/* the "insufficient bytes" errors of the standard, in node's words: a
 * close with a partial element pending, a read past the last bytes */
static jv insufficient(js_vm_t *vm, int at_close) {
    return type_error(vm, at_close ? "Invalid state: Partial read" : "Invalid state: ReadableStream closed");
}

/* ReadableByteStreamControllerClose: -1 after a throw */
static int bc_close(js_vm_t *vm, uint32_t c) {
    uint32_t s = GO(vm, c, BC_STREAM);
    if (GI(vm, c, BC_CLOSEREQ) || GI(vm, s, RS_STATE) != ST_READABLE) return 0;
    if (GI(vm, c, BC_QTOTAL) > 0) {
        S(vm, c, BC_CLOSEREQ, jv_bool(1));
        return 0;
    }
    if (pend_len(vm, c) > 0) {
        uint32_t first = pend_first(vm, c);
        if (DG(vm, first, D_FILLED) % DG(vm, first, D_ESIZE) != 0) {
            jv e = insufficient(vm, 1);
            bc_error(vm, c, e);
            js_throw(vm, e);
            return -1;
        }
    }
    bc_clear_algs(vm, c);
    rs_close(vm, s);
    return 0;
}

/* the pull steps for a default read request */
static void bc_pull_steps(js_vm_t *vm, uint32_t c, uint32_t req) {
    uint32_t s = GO(vm, c, BC_STREAM);
    int autoa = GI(vm, c, BC_AUTO);
    if (GI(vm, c, BC_QTOTAL) > 0) {
        bc_fill_read_request(vm, c, req);
        return;
    }
    if (autoa > 0) {
        uint32_t b = js_abuf_new(vm, (uint32_t)autoa), d;
        if (!b) {
            rr_handle(vm, req, 2, take_exc(vm));
            return;
        }
        d = desc_new(vm, b, 0, (uint32_t)autoa, 1, 1, JS_TA_UINT8, RT_DEFAULT);
        if (d) js_array_push(vm, GO(vm, c, BC_PEND), jv_obj(d));
    }
    js_array_push(vm, GO(vm, GO(vm, s, RS_READER), RR_REQS), jv_obj(req));
    bc_pull_if_needed(vm, c);
}

/* ReadableByteStreamControllerPullInto */
static void bc_pull_into(js_vm_t *vm, uint32_t c, jv view, uint32_t min, uint32_t req) {
    uint32_t s = GO(vm, c, BC_STREAM), buf, off, len, d;
    int kind, es;
    js_view_parts(vm, view, &buf, &off, &len, &kind);
    es = js_view_esize(kind);
    /* Lot 153: the view's buffer is transferred to the descriptor */
    buf = js_abuf_transfer(vm, buf);
    if (!buf) {
        rr_handle(vm, req, 2, take_exc(vm));
        return;
    }
    d = desc_new(vm, buf, off, len, min * (uint32_t)es, es, kind, RT_BYOB);
    if (!d) return;
    if (pend_len(vm, c) > 0) {
        js_array_push(vm, GO(vm, c, BC_PEND), jv_obj(d));
        js_array_push(vm, GO(vm, GO(vm, s, RS_READER), RR_REQS), jv_obj(req));
        return;
    }
    if (GI(vm, s, RS_STATE) == ST_CLOSED) {
        uint32_t empty = js_view_make(vm, kind, buf, off, 0);
        if (empty) rr_handle(vm, req, 1, jv_obj(empty));
        return;
    }
    if (GI(vm, c, BC_QTOTAL) > 0) {
        if (bc_fill_desc(vm, c, d)) {
            uint32_t v = desc_view(vm, d);
            bc_handle_drain(vm, c);
            if (v) rr_handle(vm, req, 0, jv_obj(v));
            return;
        }
        if (GI(vm, c, BC_CLOSEREQ)) {
            jv e = insufficient(vm, 0);
            bc_error(vm, c, e);
            rr_handle(vm, req, 2, e);
            return;
        }
    }
    js_array_push(vm, GO(vm, c, BC_PEND), jv_obj(d));
    js_array_push(vm, GO(vm, GO(vm, s, RS_READER), RR_REQS), jv_obj(req));
    bc_pull_if_needed(vm, c);
}

/* ReadableByteStreamControllerRespondInternal */
static void bc_respond_internal(js_vm_t *vm, uint32_t c, uint32_t written) {
    uint32_t s = GO(vm, c, BC_STREAM), first = pend_first(vm, c);
    bc_invalidate_req(vm, c);
    if (GI(vm, s, RS_STATE) == ST_CLOSED) {
        if (DG(vm, first, D_RTYPE) == RT_NONE) pend_shift(vm, c);
        if (is_byob_reader(vm, GO(vm, s, RS_READER)))
            while (stream_reqs(vm, s, 1) > 0 && pend_len(vm, c) > 0 && !vm->ctl) bc_commit(vm, s, pend_shift(vm, c));
    } else {
        int rem;
        DS(vm, first, D_FILLED, DG(vm, first, D_FILLED) + (int)written);
        if (DG(vm, first, D_RTYPE) == RT_NONE) {
            if (bc_enqueue_detached(vm, c, first) < 0) return;
            bc_process_pull_intos(vm, c);
        } else if (DG(vm, first, D_FILLED) >= DG(vm, first, D_MIN)) {
            pend_shift(vm, c);
            rem = DG(vm, first, D_FILLED) % DG(vm, first, D_ESIZE);
            if (rem > 0) {
                int end = DG(vm, first, D_OFF) + DG(vm, first, D_FILLED);
                if (bc_queue_clone(vm, c, js_array_get(vm, first, D_BUF).a, (uint32_t)(end - rem), (uint32_t)rem) < 0) return;
            }
            DS(vm, first, D_FILLED, DG(vm, first, D_FILLED) - rem);
            bc_commit(vm, s, first);
            bc_process_pull_intos(vm, c);
        }
    }
    bc_pull_if_needed(vm, c);
}

/* the byobRequest getter */
static jv bc_byob_request(js_vm_t *vm, uint32_t c) {
    uint32_t q = GO(vm, c, BC_REQ);
    if (!q && pend_len(vm, c) > 0) {
        uint32_t first = pend_first(vm, c), v;
        int off = DG(vm, first, D_OFF) + DG(vm, first, D_FILLED), len = DG(vm, first, D_LEN) - DG(vm, first, D_FILLED);
        v = js_view_make(vm, JS_TA_UINT8, js_array_get(vm, first, D_BUF).a, (uint32_t)off, (uint32_t)len);
        q = slots_new(vm, JS_CLASS_BYOBREQ, vm->p_byobreq, BQ_N);
        if (!v || !q) return jv_undef();
        S(vm, q, BQ_CTRL, jv_obj(c));
        S(vm, q, BQ_VIEW, jv_obj(v));
        S(vm, c, BC_REQ, jv_obj(q));
    }
    return q ? jv_obj(q) : jv_null();
}

/* [[CancelSteps]] of the byte controller: a promise */
static uint32_t bc_cancel_steps(js_vm_t *vm, uint32_t c, jv reason) {
    uint32_t p;
    jv a[1];
    bc_clear_pending(vm, c);
    bc_reset_queue(vm, c);
    a[0] = reason;
    p = call_alg(vm, G(vm, c, BC_CANCEL), G(vm, c, BC_SRC), a, 1);
    bc_clear_algs(vm, c);
    return p;
}

/* [[ReleaseSteps]]: the first descriptor stays, without a reader */
static void bc_release_steps(js_vm_t *vm, uint32_t c) {
    if (pend_len(vm, c) > 0) {
        uint32_t first = pend_first(vm, c), a = GO(vm, c, BC_PEND);
        DS(vm, first, D_RTYPE, RT_NONE);
        js_array_set_len(vm, a, 1);
    }
}

/* SetUpReadableByteStreamControllerFromUnderlyingSource */
static int bc_setup(js_vm_t *vm, uint32_t s, jv src, jv start, jv pull, jv cancel, jf64 hwm, int autoa) {
    uint32_t c = slots_new(vm, JS_CLASS_RBCTRL, vm->p_rbctrl, BC_N), q, pend, p;
    jv a[1], r;
    if (!c) return -1;
    q = js_array_new(vm, 4);
    pend = js_array_new(vm, 2);
    if (!q || !pend) return -1;
    S(vm, c, BC_STREAM, jv_obj(s));
    S(vm, c, BC_Q, jv_obj(q));
    S(vm, c, BC_QH, jv_int(0));
    S(vm, c, BC_QTOTAL, jv_int(0));
    S(vm, c, BC_STARTED, jv_bool(0));
    S(vm, c, BC_CLOSEREQ, jv_bool(0));
    S(vm, c, BC_PULLAGAIN, jv_bool(0));
    S(vm, c, BC_PULLING, jv_bool(0));
    S(vm, c, BC_HWM, jv_num(hwm));
    S(vm, c, BC_PULL, pull);
    S(vm, c, BC_CANCEL, cancel);
    S(vm, c, BC_SRC, src);
    S(vm, c, BC_AUTO, jv_int(autoa));
    S(vm, c, BC_PEND, jv_obj(pend));
    S(vm, s, RS_CTRL, jv_obj(c));
    a[0] = jv_obj(c);
    r = jv_undef();
    if (js_is_callable(vm, start)) {
        r = js_call(vm, start, src, a, 1);
        if (vm->ctl) return -1;
    }
    p = presolved(vm, r);
    react(vm, p, SP_BC_START_OK, SP_BC_START_ERR, jv_obj(c), jv_undef(), jv_undef());
    return vm->ctl ? -1 : 0;
}

/* the byte source of Blob.stream and Response.body: [buffer, offset,
 * parts, part index]; one chunk per blob part (the part byte lengths
 * wf_jsblob.c keeps in the buffer's x2, as node gives one chunk per
 * part), at most 1 MiB, then close */
static jv bytes_pull(js_vm_t *vm, uint32_t st, uint32_t c) {
    jv buf = js_array_get(vm, st, 0), pv = js_array_get(vm, st, 2);
    uint32_t off = (uint32_t)js_to_int32(vm, js_array_get(vm, st, 1)), len, n, idx, parts = pv.t == JT_OBJ ? pv.a : 0;
    js_buffer_bytes(vm, buf, &len);
    idx = (uint32_t)js_to_int32(vm, js_array_get(vm, st, 3));
    if (off < len) {
        n = len - off;
        while (parts && idx < JOBJ(vm, parts)->alen) {
            uint32_t pl = (uint32_t)js_to_int32(vm, js_array_get(vm, parts, idx));
            if (pl) {
                if (pl < n) n = pl;
                break;
            }
            idx++;
        }
        if (n > BYTES_CHUNK) n = BYTES_CHUNK;
        js_array_set(vm, st, 1, jv_int((int32_t)(off + n)));
        js_array_set(vm, st, 3, jv_int((int32_t)(idx + 1)));
        if (bc_enqueue(vm, c, buf.a, off, n, 0) < 0) return jv_obj(prejected(vm, take_exc(vm)));
        off += n;
    }
    if (off >= len && bc_close(vm, c) < 0) return jv_obj(prejected(vm, take_exc(vm)));
    return jv_obj(presolved(vm, jv_undef()));
}

/* a byte stream of the bytes of an ArrayBuffer (Blob.stream,
 * Response.body); 0 after a throw */
uint32_t js_rstream_of_bytes(js_vm_t *vm, jv buffer) {
    uint32_t st = js_array_new(vm, 4), s, parts = 0;
    if (!st) return 0;
    if (buffer.t == JT_OBJ && JOBJ(vm, buffer.a)->cls == JS_CLASS_ABUF) parts = JOBJ(vm, buffer.a)->x2;
    js_array_push(vm, st, buffer);
    js_array_push(vm, st, jv_int(0));
    js_array_push(vm, st, parts ? jv_obj(parts) : jv_undef());
    js_array_push(vm, st, jv_int(0));
    s = rs_alloc(vm, 0);
    if (!s) return 0;
    if (bc_setup(vm, s, jv_undef(), jv_undef(), nalg(vm, NA_BYTES_PULL, jv_obj(st), jv_undef()), jv_undef(),
                 jf_from_i32(0), 0) < 0) return 0;
    return s;
}

/* AcquireReadableStreamBYOBReader: 0 after a throw */
static uint32_t byob_reader_new(js_vm_t *vm, uint32_t s, uint32_t proto) {
    uint32_t r;
    if (GO(vm, s, RS_READER)) { js_throw_err(vm, JE_TYPE, "Invalid state: ReadableStream is locked"); return 0; }
    if (!is_bctrl(vm, rs_ctrl(vm, s))) {
        int st = GI(vm, s, RS_STATE);
        char m[200];
        int k = 0;
        const char *a;
        for (a = "The argument 'stream' must be a byte stream. Received ReadableStream { locked: false, state: '"; *a; a++) m[k++] = *a;
        for (a = st == ST_READABLE ? "readable" : st == ST_CLOSED ? "closed" : "errored"; *a; a++) m[k++] = *a;
        for (a = "', supportsBYOB: false }"; *a; a++) m[k++] = *a;
        m[k] = 0;
        js_throw_err(vm, JE_TYPE, m);
        return 0;
    }
    r = reader_new(vm, s, 0);
    if (!r) return 0;
    JOBJ(vm, r)->cls = JS_CLASS_BYOBREADER;
    JOBJ(vm, r)->proto = proto ? proto : vm->p_byobreader;
    return r;
}

/* "The "<what>" argument must be an instance of Buffer, TypedArray, or
 * DataView. Received ..." in node's words for the usual values */
static jv not_view(js_vm_t *vm, const char *what, jv v) {
    char m[200];
    int k = 0, j;
    const char *a;
    for (a = "The \""; *a; a++) m[k++] = *a;
    for (a = what; *a; a++) m[k++] = *a;
    for (a = "\" argument must be an instance of Buffer, TypedArray, or DataView. Received "; *a; a++) m[k++] = *a;
    if (v.t == JT_UNDEF) a = "undefined";
    else if (v.t == JT_NULL) a = "null";
    else if (v.t == JT_OBJ && JOBJ(vm, v.a)->cls == JS_CLASS_ABUF) a = "an instance of ArrayBuffer";
    else if (v.t == JT_OBJ && JOBJ(vm, v.a)->cls == JS_CLASS_ARRAY) a = "an instance of Array";
    else if (v.t == JT_OBJ) a = "an instance of Object";
    else if (v.t == JT_STR) {
        for (a = "type string ('"; *a; a++) m[k++] = *a;
        for (j = 0; j < (int)JSTR(vm, v.a)->len && j < 28; j++) m[k++] = JSTR(vm, v.a)->s[j];
        a = "')";
    } else if (v.t == JT_BOOL) a = v.a ? "type boolean (true)" : "type boolean (false)";
    else {
        uint32_t ns = js_to_string(vm, v);
        for (a = "type number ("; *a; a++) m[k++] = *a;
        for (j = 0; ns && j < (int)JSTR(vm, ns)->len && j < 24; j++) m[k++] = JSTR(vm, ns)->s[j];
        a = ")";
    }
    for (; *a; a++) m[k++] = *a;
    m[k] = 0;
    return js_throw_err(vm, JE_TYPE, m);
}

/* the BYOB reader: read 0, releaseLock 1, cancel 2, closed 3 */
static jv byob_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t r, s, p, buf, off, len, mn = 1, req;
    int kind;
    jv view = JARG(0), opt = JARG(1);
    if (!is_cls(vm, thisv, JS_CLASS_BYOBREADER)) {
        if (m == 1) return this_err(vm, "ReadableStreamBYOBReader");
        return rejected_this(vm, "ReadableStreamBYOBReader");
    }
    r = thisv.a;
    s = GO(vm, r, RR_STREAM);
    if (m == 3) return G(vm, r, RR_CLOSED);
    if (m == 1) {
        if (s) reader_release(vm, r);
        return jv_undef();
    }
    if (m == 2) {
        if (!s) return jv_obj(prejected(vm, type_error(vm, "Invalid state: The reader is not attached to a stream")));
        return jv_obj(rs_cancel(vm, s, JARG(0)));
    }
    p = pnew(vm);
    if (!p) return jv_undef();
    if (!js_view_parts(vm, view, &buf, &off, &len, &kind)) {
        not_view(vm, "view", view);
        prej(vm, p, take_exc(vm));
        return jv_obj(p);
    }
    if (len == 0 || abuf_len(vm, buf) == 0) {
        prej(vm, p, type_error(vm, "Invalid state: View or Viewed ArrayBuffer is zero-length or detached"));
        return jv_obj(p);
    }
    if (opt.t == JT_OBJ) {
        jv mv = js_get_c(vm, opt, "min");
        if (vm->ctl) { prej(vm, p, take_exc(vm)); return jv_obj(p); }
        if (mv.t != JT_UNDEF) {
            jf64 f = js_to_number(vm, mv);
            char t[140];
            int k = 0, j;
            const char *a;
            uint32_t ns;
            if (vm->ctl) { prej(vm, p, take_exc(vm)); return jv_obj(p); }
            ns = js_num_to_str(vm, f);
            if (!jf_lt(jf_from_i32(0), f)) {
                for (a = "The property 'options.min' must be greater than 0. Received "; *a; a++) t[k++] = *a;
                for (j = 0; ns && j < (int)JSTR(vm, ns)->len && j < 24; j++) t[k++] = JSTR(vm, ns)->s[j];
                t[k] = 0;
                prej(vm, p, type_error(vm, t));
                return jv_obj(p);
            }
            mn = js_to_uint32(vm, jv_num(f));
            if (jf_lt(jf_from_u32(kind >= 0 ? len / (uint32_t)js_view_esize(kind) : len), f)) {
                for (a = kind >= 0 ? "The value of \"options.min\" is out of range. It must be <= view.length. Received "
                                   : "The value of \"options.min\" is out of range. It must be <= view.byteLength. Received "; *a; a++) t[k++] = *a;
                for (j = 0; ns && j < (int)JSTR(vm, ns)->len && j < 24; j++) t[k++] = JSTR(vm, ns)->s[j];
                t[k] = 0;
                prej(vm, p, jv_obj(js_error_new(vm, JE_RANGE, js_str_c(vm, t))));
                return jv_obj(p);
            }
        }
    }
    if (!s) {
        prej(vm, p, type_error(vm, "Invalid state: The reader is not attached to a stream"));
        return jv_obj(p);
    }
    req = rec4(vm, RQ_BYOB, jv_obj(p), jv_undef(), jv_undef());
    if (!req) return jv_undef();
    S(vm, s, RS_DIST, jv_bool(1));
    if (GI(vm, s, RS_STATE) == ST_ERRORED) rr_handle(vm, req, 2, G(vm, s, RS_ERR));
    else bc_pull_into(vm, rs_ctrl(vm, s), view, mn, req);
    {
        /* node's read(view) is an async method returning the read-into
         * promise: the caller's promise adopts it (two more microtask
         * steps, so a closed rejection is seen first after releaseLock);
         * the argument errors above reject at once, as its throws do */
        uint32_t outer = pnew(vm);
        if (!outer) return jv_undef();
        pres(vm, outer, jv_obj(p));
        return jv_obj(outer);
    }
}

static jv byob_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t r;
    (void)thisv; (void)m;
    if (!vm->in_new && !vm->super_this) return need_new(vm, "ReadableStreamBYOBReader");
    if (!js_is_rstream(vm, JARG(0))) return js_throw_err(vm, JE_TYPE, "The \"stream\" argument must be an instance of ReadableStream.");
    r = byob_reader_new(vm, argv[0].a, new_proto(vm, vm->p_byobreader));
    return r ? jv_obj(r) : jv_undef();
}

/* the byte controller: byobRequest 0, desiredSize 1, close 2, enqueue 3, error 4 */
static jv bctrl_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t c, s, buf, off, len;
    int kind;
    if (!is_cls(vm, thisv, JS_CLASS_RBCTRL)) return this_err(vm, "ReadableByteStreamController");
    c = thisv.a;
    s = GO(vm, c, BC_STREAM);
    switch (m) {
    case 0: return bc_byob_request(vm, c);
    case 1: return bc_desired(vm, c);
    case 4: bc_error(vm, c, JARG(0)); return jv_undef();
    case 2:
        if (GI(vm, c, BC_CLOSEREQ) || GI(vm, s, RS_STATE) != ST_READABLE)
            return js_throw_err(vm, JE_TYPE, "Invalid state: ReadableStream is already closed");
        bc_close(vm, c);
        return jv_undef();
    }
    if (!js_view_parts(vm, JARG(0), &buf, &off, &len, &kind)) return not_view(vm, "buffer", JARG(0));
    if (len == 0 || abuf_len(vm, buf) == 0) return js_throw_err(vm, JE_TYPE, "Invalid state: chunk ArrayBuffer is zero-length or detached");
    if (GI(vm, c, BC_CLOSEREQ) || GI(vm, s, RS_STATE) != ST_READABLE)
        return js_throw_err(vm, JE_TYPE, "Invalid state: ReadableStream is already closed");
    bc_enqueue(vm, c, buf, off, len, 1);
    return jv_undef();
}

static jv bad_arg(js_vm_t *vm, int code, const char *name, jv v) {
    char m[120];
    int k = 0, j;
    const char *a;
    uint32_t ns = js_to_string(vm, v);
    for (a = "The argument '"; *a; a++) m[k++] = *a;
    for (a = name; *a; a++) m[k++] = *a;
    for (a = "' is invalid. Received "; *a; a++) m[k++] = *a;
    for (j = 0; ns && j < (int)JSTR(vm, ns)->len && j < 24; j++) m[k++] = JSTR(vm, ns)->s[j];
    m[k] = 0;
    return js_throw_err(vm, code, m);
}

/* the BYOB request: view 0, respond 1, respondWithNewView 2 */
static jv byobreq_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t q, c, s, first;
    if (!is_cls(vm, thisv, JS_CLASS_BYOBREQ)) return this_err(vm, "ReadableStreamBYOBRequest");
    q = thisv.a;
    if (m == 0) return G(vm, q, BQ_VIEW);
    c = GO(vm, q, BQ_CTRL);
    if (!c) return js_throw_err(vm, JE_TYPE, "Invalid state: This BYOB request has been invalidated");
    s = GO(vm, c, BC_STREAM);
    first = pend_first(vm, c);
    if (m == 1) {
        jf64 f = js_to_number(vm, JARG(0));
        uint32_t w, fb;
        JCK(vm);
        fb = js_array_get(vm, first, D_BUF).a;
        if (js_abuf_detached(vm, fb)) return js_throw_err(vm, JE_TYPE, "Invalid state: Viewed ArrayBuffer is detached");
        if (jf_isnan(f) || jf_signbit(f) || jf_isinf(f)) return bad_arg(vm, JE_RANGE, "bytesWritten", JARG(0));
        w = js_to_uint32(vm, jv_num(f));
        if (GI(vm, s, RS_STATE) == ST_CLOSED) {
            if (w != 0) return bad_arg(vm, JE_TYPE, "bytesWritten", JARG(0));
        } else {
            if (w == 0) return bad_arg(vm, JE_TYPE, "bytesWritten", JARG(0));
            if ((uint32_t)DG(vm, first, D_FILLED) + w > (uint32_t)DG(vm, first, D_LEN)) return bad_arg(vm, JE_RANGE, "bytesWritten", JARG(0));
        }
        fb = js_abuf_transfer(vm, fb);      /* Lot 153: the request's view is detached */
        if (!fb) return jv_undef();
        js_array_set(vm, first, D_BUF, jv_obj(fb));
        bc_respond_internal(vm, c, w);
        return jv_undef();
    }
    {
        uint32_t buf, off, len;
        int kind;
        if (!js_view_parts(vm, JARG(0), &buf, &off, &len, &kind)) return not_view(vm, "view", JARG(0));
        if (js_abuf_detached(vm, buf)) return js_throw_err(vm, JE_TYPE, "Invalid state: Viewed ArrayBuffer is detached");
        if (GI(vm, s, RS_STATE) == ST_CLOSED) {
            if (len != 0) return js_throw_err(vm, JE_TYPE, "The view's length must be 0 when calling respondWithNewView() on a closed stream");
        } else if (len == 0) return js_throw_err(vm, JE_TYPE, "The view's length must be greater than 0 when calling respondWithNewView() on a readable stream");
        if ((int)off != DG(vm, first, D_OFF) + DG(vm, first, D_FILLED) ||
            abuf_len(vm, buf) != abuf_len(vm, js_array_get(vm, first, D_BUF).a) ||
            (uint32_t)DG(vm, first, D_FILLED) + len > (uint32_t)DG(vm, first, D_LEN))
            return js_throw_err(vm, JE_RANGE, "The argument 'view' is invalid.");
        buf = js_abuf_transfer(vm, buf);    /* Lot 153 */
        if (!buf) return jv_undef();
        js_array_set(vm, first, D_BUF, jv_obj(buf));
        bc_respond_internal(vm, c, len);
        return jv_undef();
    }
}


/* ================= Lot 153: the tee of a byte stream =================
 *
 * ReadableByteStreamTee (Streams Standard 4.9.2): two byte streams; a
 * branch with a BYOB request pulls with a BYOB reader on the source (its
 * view is filled in place and handed back with respondWithNewView, the
 * other branch gets a copy), else with a default reader (the second
 * branch gets a copy of each chunk: CloneAsUint8Array). The source's
 * reader is swapped between the two kinds as the branches ask. */

enum { BT_STREAM, BT_READER, BT_READING, BT_AGAIN1, BT_AGAIN2, BT_C1, BT_C2, BT_R1, BT_R2, BT_B1, BT_B2, BT_CANCELP, BT_N };

static uint32_t clone_u8(js_vm_t *vm, jv chunk) {
    uint32_t buf, off, len, b, i, v;
    int kind;
    uint8_t *s, *d;
    if (!js_view_parts(vm, chunk, &buf, &off, &len, &kind)) return 0;
    b = js_abuf_new(vm, len);
    if (!b) return 0;
    s = abuf_bytes(vm, buf);
    d = abuf_bytes(vm, b);
    for (i = 0; i < len; i++) d[i] = s[off + i];
    v = js_view_make(vm, JS_TA_UINT8, b, 0, len);
    return v;
}

static uint32_t bt_ctrl(js_vm_t *vm, uint32_t bt, int which) { return rs_ctrl(vm, GO(vm, bt, which == 1 ? BT_B1 : BT_B2)); }

/* ReadableByteStreamControllerEnqueue of a view (the checks of enqueue()) */
static void bt_enqueue(js_vm_t *vm, uint32_t c, jv view) {
    uint32_t buf, off, len;
    int kind;
    if (!js_view_parts(vm, view, &buf, &off, &len, &kind) || len == 0) return;
    if (bc_enqueue(vm, c, buf, off, len, 1) < 0) take_exc(vm);
}

/* ReadableByteStreamControllerRespond(c, 0) after a close, when a pull-into waits */
static void bt_respond_zero(js_vm_t *vm, uint32_t c) {
    uint32_t first, fb;
    if (pend_len(vm, c) == 0) return;
    first = pend_first(vm, c);
    fb = js_array_get(vm, first, D_BUF).a;
    if (!js_abuf_detached(vm, fb)) {
        uint32_t nb = js_abuf_transfer(vm, fb);
        if (!nb) { take_exc(vm); return; }
        js_array_set(vm, first, D_BUF, jv_obj(nb));
    }
    bc_respond_internal(vm, c, 0);
}

/* ReadableByteStreamControllerRespondWithNewView(c, view) */
static void bt_respond_view(js_vm_t *vm, uint32_t c, jv view) {
    uint32_t buf, off, len, first;
    int kind;
    if (pend_len(vm, c) == 0 || !js_view_parts(vm, view, &buf, &off, &len, &kind)) return;
    first = pend_first(vm, c);
    buf = js_abuf_transfer(vm, buf);
    if (!buf) { take_exc(vm); return; }
    js_array_set(vm, first, D_BUF, jv_obj(buf));
    bc_respond_internal(vm, c, len);
}

static void bt_error_both(js_vm_t *vm, uint32_t bt, jv e) {
    bc_error(vm, bt_ctrl(vm, bt, 1), e);
    bc_error(vm, bt_ctrl(vm, bt, 2), e);
    js_promise_resolve(vm, GO(vm, bt, BT_CANCELP), jv_obj(rs_cancel(vm, GO(vm, bt, BT_STREAM), e)));
}

static jv bt_pull(js_vm_t *vm, uint32_t bt, int which);

static void bt_after_chunk(js_vm_t *vm, uint32_t bt) {
    S(vm, bt, BT_READING, jv_bool(0));
    if (GI(vm, bt, BT_AGAIN1)) (void)bt_pull(vm, bt, 1);
    else if (GI(vm, bt, BT_AGAIN2)) (void)bt_pull(vm, bt, 2);
}

/* the chunk steps (in a microtask): which 0 for the default reader, 1 or
 * 2 the branch whose BYOB request was used */
static void bt_chunk(js_vm_t *vm, uint32_t bt, int which, jv chunk) {
    int c1 = GI(vm, bt, BT_C1), c2 = GI(vm, bt, BT_C2);
    S(vm, bt, BT_AGAIN1, jv_bool(0));
    S(vm, bt, BT_AGAIN2, jv_bool(0));
    if (which == 0) {
        jv chunk2 = chunk;
        if (!c1 && !c2) {
            uint32_t cl = clone_u8(vm, chunk);
            if (!cl) { bt_error_both(vm, bt, take_exc(vm)); return; }
            chunk2 = jv_obj(cl);
        }
        if (!c1) bt_enqueue(vm, bt_ctrl(vm, bt, 1), chunk);
        if (!c2) bt_enqueue(vm, bt_ctrl(vm, bt, 2), chunk2);
    } else {
        int other = which == 1 ? 2 : 1, bc = which == 1 ? c1 : c2, oc = which == 1 ? c2 : c1;
        if (!oc) {
            uint32_t cl = clone_u8(vm, chunk);
            if (!cl) { bt_error_both(vm, bt, take_exc(vm)); return; }
            if (!bc) bt_respond_view(vm, bt_ctrl(vm, bt, which), chunk);
            bt_enqueue(vm, bt_ctrl(vm, bt, other), jv_obj(cl));
        } else if (!bc) bt_respond_view(vm, bt_ctrl(vm, bt, which), chunk);
    }
    bt_after_chunk(vm, bt);
}

static void bt_close(js_vm_t *vm, uint32_t bt, int which, jv chunk) {
    int c1 = GI(vm, bt, BT_C1), c2 = GI(vm, bt, BT_C2);
    S(vm, bt, BT_READING, jv_bool(0));
    if (which == 0) {
        if (!c1) { if (bc_close(vm, bt_ctrl(vm, bt, 1)) < 0) take_exc(vm); }
        if (!c2) { if (bc_close(vm, bt_ctrl(vm, bt, 2)) < 0) take_exc(vm); }
        if (!c1) bt_respond_zero(vm, bt_ctrl(vm, bt, 1));
        if (!c2) bt_respond_zero(vm, bt_ctrl(vm, bt, 2));
        if (!c1 || !c2) pres(vm, GO(vm, bt, BT_CANCELP), jv_undef());
        return;
    }
    {
        int other = which == 1 ? 2 : 1, bc = which == 1 ? c1 : c2, oc = which == 1 ? c2 : c1;
        if (!bc) { if (bc_close(vm, bt_ctrl(vm, bt, which)) < 0) take_exc(vm); }
        if (!oc) { if (bc_close(vm, bt_ctrl(vm, bt, other)) < 0) take_exc(vm); }
        if (chunk.t != JT_UNDEF) {
            if (!bc) bt_respond_view(vm, bt_ctrl(vm, bt, which), chunk);
            if (!oc) bt_respond_zero(vm, bt_ctrl(vm, bt, other));
        }
        if (!bc || !oc) pres(vm, GO(vm, bt, BT_CANCELP), jv_undef());
    }
}

/* the read results: RQ_BTEE records [RQ_BTEE, tee, which] */
static void bt_read_result(js_vm_t *vm, uint32_t bt, int which, int what, jv v) {
    if (what == 0) {
        react(vm, presolved(vm, jv_undef()), SP_BT_CHUNK, -1, jv_obj(bt), v, jv_int(which));
        return;
    }
    if (what == 1) { bt_close(vm, bt, which, v); return; }
    S(vm, bt, BT_READING, jv_bool(0));
}

/* forwardReaderError: the reader's closed promise rejected while it is current */
static void bt_forward_error(js_vm_t *vm, uint32_t bt) {
    uint32_t r = GO(vm, bt, BT_READER);
    react(vm, GO(vm, r, RR_CLOSED), -1, SP_BT_READER_ERR, jv_obj(bt), jv_obj(r), jv_undef());
}

static void bt_reader_error(js_vm_t *vm, uint32_t bt, uint32_t r, jv e) {
    if (r != GO(vm, bt, BT_READER)) return;
    bc_error(vm, bt_ctrl(vm, bt, 1), e);
    bc_error(vm, bt_ctrl(vm, bt, 2), e);
    if (!GI(vm, bt, BT_C1) || !GI(vm, bt, BT_C2)) pres(vm, GO(vm, bt, BT_CANCELP), jv_undef());
}

static jv bt_pull(js_vm_t *vm, uint32_t bt, int which) {
    uint32_t s = GO(vm, bt, BT_STREAM), r = GO(vm, bt, BT_READER), req;
    jv q;
    if (GI(vm, bt, BT_READING)) {
        S(vm, bt, which == 1 ? BT_AGAIN1 : BT_AGAIN2, jv_bool(1));
        return jv_obj(presolved(vm, jv_undef()));
    }
    S(vm, bt, BT_READING, jv_bool(1));
    q = bc_byob_request(vm, bt_ctrl(vm, bt, which));
    if (q.t != JT_OBJ) {
        /* pullWithDefaultReader */
        if (is_byob_reader(vm, r)) {
            reader_release(vm, r);
            r = reader_new(vm, s, 0);
            if (!r) return jv_obj(prejected(vm, take_exc(vm)));
            S(vm, bt, BT_READER, jv_obj(r));
            bt_forward_error(vm, bt);
        }
        req = rec4(vm, RQ_BTEE, jv_obj(bt), jv_int(0), jv_undef());
        if (req) reader_read(vm, r, req);
    } else {
        /* pullWithBYOBReader */
        jv view = G(vm, q.a, BQ_VIEW);
        if (!is_byob_reader(vm, r)) {
            reader_release(vm, r);
            r = byob_reader_new(vm, s, 0);
            if (!r) return jv_obj(prejected(vm, take_exc(vm)));
            S(vm, bt, BT_READER, jv_obj(r));
            bt_forward_error(vm, bt);
        }
        req = rec4(vm, RQ_BTEE, jv_obj(bt), jv_int(which), jv_undef());
        if (req) {
            S(vm, s, RS_DIST, jv_bool(1));
            if (GI(vm, s, RS_STATE) == ST_ERRORED) rr_handle(vm, req, 2, G(vm, s, RS_ERR));
            else bc_pull_into(vm, rs_ctrl(vm, s), view, 1, req);
        }
    }
    return jv_obj(presolved(vm, jv_undef()));
}

static jv bt_cancel(js_vm_t *vm, uint32_t bt, int which, jv reason) {
    S(vm, bt, which == 1 ? BT_C1 : BT_C2, jv_bool(1));
    S(vm, bt, which == 1 ? BT_R1 : BT_R2, reason);
    if (GI(vm, bt, which == 1 ? BT_C2 : BT_C1)) {
        uint32_t comp = js_array_new(vm, 2), res;
        if (!comp) return jv_undef();
        js_array_push(vm, comp, G(vm, bt, BT_R1));
        js_array_push(vm, comp, G(vm, bt, BT_R2));
        res = rs_cancel(vm, GO(vm, bt, BT_STREAM), jv_obj(comp));
        js_promise_resolve(vm, GO(vm, bt, BT_CANCELP), jv_obj(res));
    }
    return G(vm, bt, BT_CANCELP);
}

static uint32_t rs_byte_tee(js_vm_t *vm, uint32_t s) {
    uint32_t bt = slots_new(vm, JS_CLASS_OBJECT, 0, BT_N), r, b1, b2, out;
    int i;
    if (!bt) return 0;
    r = reader_new(vm, s, 0);
    if (!r) return 0;
    S(vm, bt, BT_STREAM, jv_obj(s));
    S(vm, bt, BT_READER, jv_obj(r));
    for (i = BT_READING; i <= BT_C2; i++) S(vm, bt, i, jv_bool(0));
    S(vm, bt, BT_CANCELP, jv_obj(pnew(vm)));
    b1 = rs_alloc(vm, 0);
    b2 = rs_alloc(vm, 0);
    if (!b1 || !b2) return 0;
    S(vm, bt, BT_B1, jv_obj(b1));
    S(vm, bt, BT_B2, jv_obj(b2));
    if (bc_setup(vm, b1, jv_undef(), jv_undef(), nalg(vm, NA_BTEE_PULL1, jv_obj(bt), jv_undef()),
                 nalg(vm, NA_BTEE_CANCEL1, jv_obj(bt), jv_undef()), jf_from_i32(0), 0) < 0) return 0;
    if (bc_setup(vm, b2, jv_undef(), jv_undef(), nalg(vm, NA_BTEE_PULL2, jv_obj(bt), jv_undef()),
                 nalg(vm, NA_BTEE_CANCEL2, jv_obj(bt), jv_undef()), jf_from_i32(0), 0) < 0) return 0;
    bt_forward_error(vm, bt);
    out = js_array_new(vm, 2);
    if (!out) return 0;
    js_array_push(vm, out, jv_obj(b1));
    js_array_push(vm, out, jv_obj(b2));
    return out;
}

/* ================= text streams ================= */

/* TextEncoderStream: a lone high surrogate at the end of a chunk waits
 * for the next chunk (the Encoding Standard's "leading surrogate") */
static jv tenc_transform(js_vm_t *vm, uint32_t t, jv chunk, uint32_t tc, int flush) {
    uint32_t s, pend = GO(vm, t, TS_EXTRA), units, b, len, cap;
    jv held = G(vm, t, TS_EXTRA);
    (void)pend;
    if (flush) {
        if (held.t == JT_STR) {
            uint32_t o = js_typed_new(vm, JS_TA_UINT8, 3);
            uint8_t *q;
            if (!o) return jv_obj(prejected(vm, take_exc(vm)));
            q = js_buffer_bytes(vm, jv_obj(o), &cap);
            q[0] = 0xEF; q[1] = 0xBF; q[2] = 0xBD;
            S(vm, t, TS_EXTRA, jv_undef());
            if (tc_enqueue(vm, tc, jv_obj(o)) < 0) return jv_obj(prejected(vm, take_exc(vm)));
        }
        return jv_obj(presolved(vm, jv_undef()));
    }
    s = js_to_string(vm, chunk);
    if (vm->ctl) return jv_obj(prejected(vm, take_exc(vm)));
    if (held.t == JT_STR) s = js_u16_join(vm, held.a, s);
    S(vm, t, TS_EXTRA, jv_undef());
    units = js_str_units(vm, s);
    if (units) {
        int last = js_u16_at(vm, s, units - 1);
        if (last >= 0xD800 && last <= 0xDBFF) {
            S(vm, t, TS_EXTRA, jv_str(js_u16_sub(vm, s, units - 1, units)));
            s = js_u16_sub(vm, s, 0, units - 1);
            units--;
        }
    }
    if (!units) return jv_obj(presolved(vm, jv_undef()));
    len = js_text_utf8(vm, s, 0, 0);
    b = js_typed_new(vm, JS_TA_UINT8, len);
    if (!b) return jv_obj(prejected(vm, take_exc(vm)));
    js_text_utf8(vm, s, js_buffer_bytes(vm, jv_obj(b), &cap), len);
    if (tc_enqueue(vm, tc, jv_obj(b)) < 0) return jv_obj(prejected(vm, take_exc(vm)));
    return jv_obj(presolved(vm, jv_undef()));
}

/* TextDecoderStream: the decoder of the realm with {stream: true} */
static jv tdec_transform(js_vm_t *vm, uint32_t t, jv chunk, uint32_t tc, int flush) {
    jv dec = G(vm, t, TS_EXTRA), fn, r, a[2];
    uint32_t opt;
    fn = js_get_c(vm, dec, "decode");
    if (vm->ctl) return jv_obj(prejected(vm, take_exc(vm)));
    if (flush) r = js_call(vm, fn, dec, 0, 0);
    else {
        opt = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
        if (!opt) return jv_undef();
        js_define(vm, opt, KEY(vm, "stream"), jv_bool(1), P_DEFAULT);
        if (!js_is_buffer_source(vm, chunk)) {
            return jv_obj(prejected(vm, type_error(vm, "The \"input\" argument must be an instance of ArrayBuffer, SharedArrayBuffer, or ArrayBufferView.")));
        }
        a[0] = chunk;
        a[1] = jv_obj(opt);
        r = js_call(vm, fn, dec, a, 2);
    }
    if (vm->ctl == CTL_THROW) return jv_obj(prejected(vm, take_exc(vm)));
    if (vm->ctl) return jv_undef();
    if (r.t == JT_STR && JSTR(vm, r.a)->len) {
        if (tc_enqueue(vm, tc, r) < 0) return jv_obj(prejected(vm, take_exc(vm)));
    }
    return jv_obj(presolved(vm, jv_undef()));
}


/* ================= compression streams (Lot 153) ================= */

/* CompressionStream and DecompressionStream over wf_deflate.c and
 * wf_zstream.c. The state (TS_EXTRA) is an array [kind, codec, done,
 * out, pend, ppos]: kind is the format plus 8 for a decompressor, codec
 * a Uint8Array holding the streaming encoder (wf_zenc_t) or decoder
 * (wf_zinf_t), made at the first chunk and dropped at the end, done 1
 * once the compressed stream has ended, out a scratch buffer of
 * Z_SCRATCH bytes the codec writes into, and pend/ppos the chunk being
 * worked on and how far, while the transform waits for the reader.
 *
 * Lot 154: both directions stream. A compressor emits the compressed
 * bytes of every full 32 KiB segment while the input arrives and the
 * rest at close; a decompressor decodes every chunk at once and
 * enqueues its output in pieces of at most Z_SCRATCH bytes. Between two
 * pieces, when the readable side has backpressure (nobody reads), the
 * transform pauses and goes on when the reader pulls, so one small
 * chunk that inflates to megabytes does not fill the realm. Neither
 * the input nor the output is kept: the Lot 153 bounds (512 KiB in,
 * 1 MiB out) are gone. The codec state holds no pointer, so the
 * collector may run between and inside the calls. The errors of a
 * broken stream follow node v24: a TypeError with an empty message and
 * code Z_DATA_ERROR, Z_BUF_ERROR or ERR_TRAILING_JUNK_AFTER_STREAM_END. */
#define Z_SCRATCH 65536u
enum { ZS_KIND, ZS_CODEC, ZS_DONE, ZS_OUT, ZS_PEND, ZS_PPOS, ZS_N };
enum { Z_DONE = 0, Z_PAUSED = 1, Z_FAILED = -1 };

static jv z_error(js_vm_t *vm, const char *code, const char *msg) {
    jv e = type_error(vm, msg);
    if (e.t == JT_OBJ) js_define(vm, e.a, KEY(vm, "code"), jv_str(KEY(vm, code)), P_DEFAULT);
    return e;
}

static jv z_junk(js_vm_t *vm) {
    return z_error(vm, "ERR_TRAILING_JUNK_AFTER_STREAM_END", "Trailing junk found after the end of the compressed stream");
}

static jv z_reject(js_vm_t *vm, jv e) { return jv_obj(prejected(vm, e)); }

static int zs_int(js_vm_t *vm, uint32_t st, int i) { return js_to_int32(vm, js_array_get(vm, st, (uint32_t)i)); }

/* the bytes of the Uint8Array in slot i of the state, made with n bytes
 * when missing; 0 when the realm is full (the exception is pending) */
static uint8_t *zs_buf(js_vm_t *vm, uint32_t st, int i, uint32_t n) {
    jv b = js_array_get(vm, st, (uint32_t)i);
    uint32_t cap = 0;
    if (b.t != JT_OBJ) {
        uint32_t o = js_typed_new(vm, JS_TA_UINT8, n);
        if (!o) return 0;
        b = jv_obj(o);
        js_array_set(vm, st, (uint32_t)i, b);
    }
    return js_buffer_bytes(vm, b, &cap);
}

/* enqueues a copy of p[0..n) as a Uint8Array */
static int z_enqueue(js_vm_t *vm, uint32_t tc, const uint8_t *p, uint32_t n) {
    uint32_t o = js_typed_new(vm, JS_TA_UINT8, n), cap, k;
    uint8_t *q;
    if (!o) return -1;
    q = js_buffer_bytes(vm, jv_obj(o), &cap);
    for (k = 0; k < n; k++) q[k] = p[k];
    return tc_enqueue(vm, tc, jv_obj(o));
}

/* drops the codec, the scratch buffer and the pending chunk */
static void zs_release(js_vm_t *vm, uint32_t st) {
    js_array_set(vm, st, ZS_CODEC, jv_undef());
    js_array_set(vm, st, ZS_OUT, jv_undef());
    js_array_set(vm, st, ZS_PEND, jv_undef());
}

/* the codec of the state, made (and initialized) at the first use */
static void *zs_codec(js_vm_t *vm, uint32_t st, int fmt, int dec) {
    int fresh = js_array_get(vm, st, ZS_CODEC).t != JT_OBJ;
    uint8_t *c = zs_buf(vm, st, ZS_CODEC, dec ? (uint32_t)sizeof(wf_zinf_t) : (uint32_t)sizeof(wf_zenc_t));
    if (!c) return 0;
    if (fresh) {
        if (dec) wf_zinf_init((wf_zinf_t *)c, fmt);
        else wf_zenc_init((wf_zenc_t *)c, fmt);
    }
    return c;
}

/* 1 when the readable side has backpressure: the next piece waits */
static int z_blocked(js_vm_t *vm, uint32_t tc) {
    uint32_t t = GO(vm, tc, TC_STREAM);
    return G(vm, t, TS_BP).t == JT_BOOL && GI(vm, t, TS_BP);
}

/* enqueues one piece; pauses (Z_PAUSED) when the reader is behind and
 * more is to come, recording the chunk and the position */
static int z_emit(js_vm_t *vm, uint32_t st, uint32_t tc, const uint8_t *out, int got, jv chunk, uint32_t pos, int more, jv *err) {
    if (got > 0 && z_enqueue(vm, tc, out, (uint32_t)got) < 0) { *err = take_exc(vm); return Z_FAILED; }
    if (vm->ctl) { *err = take_exc(vm); return Z_FAILED; }
    if (more && got > 0 && z_blocked(vm, tc)) {
        js_array_set(vm, st, ZS_PEND, chunk);
        js_array_set(vm, st, ZS_PPOS, jv_int((int32_t)pos));
        return Z_PAUSED;
    }
    return Z_DONE;
}

/* decodes chunk from byte pos (final: the writable side closed);
 * enqueues the output. Z_DONE, Z_PAUSED, or Z_FAILED with *err */
static int z_decode(js_vm_t *vm, uint32_t st, uint32_t tc, int fmt, jv chunk, uint32_t pos, int final, jv *err) {
    wf_zinf_t *z;
    uint8_t *out;
    const uint8_t *p = 0;
    uint32_t n = 0;
    int rc = WF_ZI_MORE, r;
    if (chunk.t == JT_OBJ) p = js_buffer_bytes(vm, chunk, &n);
    if (zs_int(vm, st, ZS_DONE)) {
        if (n > pos) { *err = z_junk(vm); return Z_FAILED; }
        return Z_DONE;
    }
    if (n <= pos && !final) return Z_DONE;
    z = (wf_zinf_t *)zs_codec(vm, st, fmt, 1);
    out = z ? zs_buf(vm, st, ZS_OUT, Z_SCRATCH) : 0;
    if (!z || !out) { *err = take_exc(vm); return Z_FAILED; }
    for (;;) {
        int used = 0, got = 0;
        rc = wf_zinf_run(z, p + pos, (int)(n - pos), &used, out, (int)Z_SCRATCH, &got);
        pos += (uint32_t)used;
        if (rc == WF_ZI_ERR) { *err = z_error(vm, "Z_DATA_ERROR", ""); return Z_FAILED; }
        /* the collector does not move blocks, so z, out and p stay put
         * while the piece is made and enqueued */
        r = z_emit(vm, st, tc, out, got, chunk, pos, rc == WF_ZI_FULL, err);
        if (r != Z_DONE) return r;
        if (rc != WF_ZI_FULL) break;
    }
    if (rc == WF_ZI_END) {
        int junk = pos < n || z->junk;
        js_array_set(vm, st, ZS_DONE, jv_int(1));
        zs_release(vm, st);
        if (junk) { *err = z_junk(vm); return Z_FAILED; }
        return Z_DONE;
    }
    js_array_set(vm, st, ZS_PEND, jv_undef());
    if (final) { *err = z_error(vm, "Z_BUF_ERROR", ""); return Z_FAILED; }
    return Z_DONE;
}

/* compresses chunk from byte pos; at the end (final) closes the stream.
 * Enqueues the bytes of every finished segment. As z_decode. */
static int z_encode(js_vm_t *vm, uint32_t st, uint32_t tc, int fmt, jv chunk, uint32_t pos, int final, jv *err) {
    wf_zenc_t *z = (wf_zenc_t *)zs_codec(vm, st, fmt, 0);
    uint8_t *out = z ? zs_buf(vm, st, ZS_OUT, Z_SCRATCH) : 0;
    const uint8_t *p = 0;
    uint32_t n = 0;
    int got, r;
    if (!z || !out) { *err = take_exc(vm); return Z_FAILED; }
    if (chunk.t == JT_OBJ) p = js_buffer_bytes(vm, chunk, &n);
    while (pos < n) {
        int used = 0;
        got = wf_zenc_write(z, p + pos, (int)(n - pos), &used, out, (int)Z_SCRATCH);
        if (got < 0) { *err = type_error(vm, "CompressionStream: the encoder failed"); return Z_FAILED; }
        pos += (uint32_t)used;
        r = z_emit(vm, st, tc, out, got, chunk, pos, pos < n, err);
        if (r != Z_DONE) return r;
    }
    js_array_set(vm, st, ZS_PEND, jv_undef());
    if (!final) return Z_DONE;
    got = wf_zenc_finish(z, out, (int)Z_SCRATCH);
    if (got < 0) { *err = type_error(vm, "CompressionStream: the encoder failed"); return Z_FAILED; }
    if (got > 0 && z_enqueue(vm, tc, out, (uint32_t)got) < 0) { *err = take_exc(vm); return Z_FAILED; }
    js_array_set(vm, st, ZS_DONE, jv_int(1));
    zs_release(vm, st);
    return Z_DONE;
}

/* a paused transform resumes once the reader pulls (the backpressure
 * promise settles); done is the promise the write waits for */
static void z_wait(js_vm_t *vm, uint32_t t, uint32_t done) {
    react(vm, GO(vm, t, TS_BPCP), SP_Z_RESUME, SP_REJECT_B, jv_obj(t), jv_obj(done), jv_undef());
}

/* runs the codec over chunk from pos; settles done (0: make one) and
 * returns it. A broken compressed stream resolves the write and errors
 * the stream, as node; an encoder failure rejects the write. */
static jv z_work(js_vm_t *vm, uint32_t t, jv chunk, uint32_t pos, uint32_t done) {
    uint32_t st = GO(vm, t, TS_EXTRA), tc = GO(vm, t, TS_CTRL);
    int kind = zs_int(vm, st, ZS_KIND), fmt = kind & 7, dec = kind >> 3, r;
    jv err = jv_undef();
    r = dec ? z_decode(vm, st, tc, fmt, chunk, pos, 0, &err) : z_encode(vm, st, tc, fmt, chunk, pos, 0, &err);
    if (r == Z_PAUSED) {
        if (!done) done = pnew(vm);
        if (!done) return jv_undef();
        z_wait(vm, t, done);
        return jv_obj(done);
    }
    if (r == Z_FAILED) {
        js_array_set(vm, st, ZS_PEND, jv_undef());
        if (vm->ctl) return jv_undef();
        if (dec) {
            ts_error(vm, t, err);
            if (done) { pres(vm, done, jv_undef()); return jv_obj(done); }
            return jv_obj(presolved(vm, jv_undef()));
        }
        if (done) { prej(vm, done, err); return jv_obj(done); }
        return z_reject(vm, err);
    }
    if (done) { pres(vm, done, jv_undef()); return jv_obj(done); }
    return jv_obj(presolved(vm, jv_undef()));
}

/* SP_Z_RESUME: the reader pulled; go on with the pending chunk unless
 * the stream was errored or cancelled meanwhile */
static void z_resume(js_vm_t *vm, uint32_t t, uint32_t done) {
    uint32_t st = GO(vm, t, TS_EXTRA);
    jv chunk = js_array_get(vm, st, ZS_PEND);
    if (!rc_can_close_or_enqueue(vm, ts_rctrl(vm, t))) {
        zs_release(vm, st);
        pres(vm, done, jv_undef());
        return;
    }
    if (z_blocked(vm, GO(vm, t, TS_CTRL))) { z_wait(vm, t, done); return; }
    (void)z_work(vm, t, chunk, (uint32_t)zs_int(vm, st, ZS_PPOS), done);
}

static jv z_transform(js_vm_t *vm, uint32_t t, jv chunk, uint32_t tc, int flush) {
    uint32_t st = GO(vm, t, TS_EXTRA);
    int kind = zs_int(vm, st, ZS_KIND), fmt = kind & 7, dec = kind >> 3;
    jv err = jv_undef();
    (void)tc;
    if (!flush) {
        if (chunk.t == JT_STR) {
            /* node takes a string as its UTF-8 bytes */
            uint32_t len = js_text_utf8(vm, chunk.a, 0, 0), o = js_typed_new(vm, JS_TA_UINT8, len), cap;
            if (!o) return z_reject(vm, take_exc(vm));
            js_text_utf8(vm, chunk.a, js_buffer_bytes(vm, jv_obj(o), &cap), len);
            chunk = jv_obj(o);
        } else if (chunk.t == JT_NULL) {
            /* node's zlib stream refuses null before the type check */
            return z_reject(vm, z_error(vm, "ERR_STREAM_NULL_VALUES", "May not write null values to stream"));
        } else if (!js_is_buffer_source(vm, chunk)) {
            js_throw_received(vm, "The \"chunk\" argument must be of type string or an instance of Buffer, TypedArray, or DataView. Received ", chunk);
            return z_reject(vm, take_exc(vm));
        }
        if (dec && zs_int(vm, st, ZS_DONE)) {
            uint32_t n = 0;
            (void)js_buffer_bytes(vm, chunk, &n);
            /* as node: the write itself succeeds, the stream errors */
            if (n) ts_error(vm, t, z_junk(vm));
            return jv_obj(presolved(vm, jv_undef()));
        }
        /* chunk (a local, found by the stack scan of an in-run
         * collection, then the pend slot while paused) keeps the bytes
         * alive while the codec allocates */
        return z_work(vm, t, chunk, 0, 0);
    }
    if (zs_int(vm, st, ZS_DONE) && !dec) return jv_obj(presolved(vm, jv_undef()));
    if ((dec ? z_decode(vm, st, GO(vm, t, TS_CTRL), fmt, jv_undef(), 0, 1, &err)
             : z_encode(vm, st, GO(vm, t, TS_CTRL), fmt, jv_undef(), 0, 1, &err)) != Z_DONE)
        return z_reject(vm, err);
    return jv_obj(presolved(vm, jv_undef()));
}

/* ================= dispatch ================= */

static void rr_handle(js_vm_t *vm, uint32_t req, int what, jv v) {
    js_obj_t *o = JOBJ(vm, req);
    int id;
    jv a, b;
    if (o->cls == JS_CLASS_PROMISE) {
        if (what == 0) pres(vm, req, iter_result(vm, v, 0));
        else if (what == 1) pres(vm, req, iter_result(vm, jv_undef(), 1));
        else prej(vm, req, v);
        return;
    }
    id = js_to_int32(vm, js_array_get(vm, req, 0));
    a = js_array_get(vm, req, 1);
    b = js_array_get(vm, req, 2);
    if (id == RQ_TEE) tee_read_result(vm, a.a, what, v);
    else if (id == RQ_ITER) iter_read_result(vm, a.a, b.a, what, v);
    else if (id == RQ_PIPE) pipe_read_result(vm, a.a, what, v);
    else if (id == RQ_COLLECT) collect_read_result(vm, a.a, what, v);
    else if (id == RQ_EACH) each_read_result(vm, a.a, what, v);
    else if (id == RQ_BTEE) bt_read_result(vm, a.a, js_to_int32(vm, b), what, v);
    else if (id == RQ_BYOB) {
        /* a read(view): the chunk steps and the close steps carry a view */
        if (what == 2) prej(vm, a.a, v);
        else pres(vm, a.a, iter_result(vm, v, what == 1));
    }
}

static jv native_alg(js_vm_t *vm, int kind, jv ctx, jv extra, jv *argv, int argc) {
    uint32_t x = ctx.t == JT_OBJ ? ctx.a : 0;
    (void)extra;
    switch (kind) {
    case NA_TEE_PULL: return tee_pull(vm, x);
    case NA_TEE_CANCEL1: return tee_cancel(vm, x, 1, JARG(0));
    case NA_TEE_CANCEL2: return tee_cancel(vm, x, 2, JARG(0));
    case NA_BTEE_PULL1: return bt_pull(vm, x, 1);
    case NA_BTEE_PULL2: return bt_pull(vm, x, 2);
    case NA_BTEE_CANCEL1: return bt_cancel(vm, x, 1, JARG(0));
    case NA_BTEE_CANCEL2: return bt_cancel(vm, x, 2, JARG(0));
    case NA_TS_SINK_WRITE: case NA_TS_SINK_CLOSE: case NA_TS_SINK_ABORT: case NA_TS_SRC_PULL: case NA_TS_SRC_CANCEL:
        return ts_alg(vm, kind, x, argv, argc);
    case NA_FROM_PULL: return from_pull(vm, x);
    case NA_FROM_CANCEL: return from_cancel(vm, x, JARG(0));
    case NA_BYTES_PULL: return bytes_pull(vm, x, JARG(0).a);
    case NA_TENC_TRANSFORM: return tenc_transform(vm, x, JARG(0), JARG(1).a, 0);
    case NA_TENC_FLUSH: return tenc_transform(vm, x, jv_undef(), JARG(0).a, 1);
    case NA_TDEC_TRANSFORM: return tdec_transform(vm, x, JARG(0), JARG(1).a, 0);
    case NA_TDEC_FLUSH: return tdec_transform(vm, x, jv_undef(), JARG(0).a, 1);
    case NA_Z_TRANSFORM: return z_transform(vm, x, JARG(0), JARG(1).a, 0);
    case NA_Z_FLUSH: return z_transform(vm, x, jv_undef(), JARG(0).a, 1);
    }
    return jv_undef();
}

static jv step_native(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    int id = js_to_int32(vm, js_array_get(vm, m, 0));
    jv a = js_array_get(vm, m, 1), b = js_array_get(vm, m, 2), c = js_array_get(vm, m, 3), v = JARG(0);
    uint32_t x = a.t == JT_OBJ ? a.a : 0;
    (void)thisv;
    switch (id) {
    case SP_RS_START_OK:
        S(vm, x, RC_STARTED, jv_bool(1));
        rc_pull_if_needed(vm, x);
        break;
    case SP_RS_START_ERR: case SP_RS_PULL_ERR:
        rc_error(vm, x, v);
        break;
    case SP_RS_PULL_OK:
        S(vm, x, RC_PULLING, jv_bool(0));
        if (GI(vm, x, RC_PULLAGAIN)) {
            S(vm, x, RC_PULLAGAIN, jv_bool(0));
            rc_pull_if_needed(vm, x);
        }
        break;
    case SP_RS_CANCEL_DONE: pres(vm, x, jv_undef()); break;
    case SP_BC_START_OK:
        S(vm, x, BC_STARTED, jv_bool(1));
        bc_pull_if_needed(vm, x);
        break;
    case SP_BC_START_ERR: case SP_BC_PULL_ERR:
        bc_error(vm, x, v);
        break;
    case SP_BC_PULL_OK:
        S(vm, x, BC_PULLING, jv_bool(0));
        if (GI(vm, x, BC_PULLAGAIN)) {
            S(vm, x, BC_PULLAGAIN, jv_bool(0));
            bc_pull_if_needed(vm, x);
        }
        break;
    case SP_RS_CANCEL_FAIL: prej(vm, x, v); break;
    case SP_WS_START_OK:
        S(vm, x, WC_STARTED, jv_bool(1));
        wc_advance(vm, x);
        break;
    case SP_WS_START_ERR:
        S(vm, x, WC_STARTED, jv_bool(1));
        ws_deal_with_rejection(vm, GO(vm, x, WC_STREAM), v);
        break;
    case SP_WS_WRITE_OK: {
        uint32_t w = GO(vm, x, WC_STREAM);
        pres(vm, GO(vm, w, WS_INFLW), jv_undef());
        S(vm, w, WS_INFLW, jv_undef());
        (void)dequeue(vm, x, WC_Q, WC_QS, WC_QH, WC_QTOTAL);
        if (!ws_close_queued_or_inflight(vm, w) && ws_state(vm, w) == WST_WRITABLE) ws_update_bp(vm, w, wc_backpressure(vm, x));
        wc_advance(vm, x);
        break;
    }
    case SP_WS_WRITE_ERR: {
        uint32_t w = GO(vm, x, WC_STREAM);
        if (ws_state(vm, w) == WST_WRITABLE) wc_clear(vm, x);
        prej(vm, GO(vm, w, WS_INFLW), v);
        S(vm, w, WS_INFLW, jv_undef());
        ws_deal_with_rejection(vm, w, v);
        break;
    }
    case SP_WS_CLOSE_OK: {
        uint32_t ab = GO(vm, x, WS_PABORT), wr;
        pres(vm, GO(vm, x, WS_INFLC), jv_undef());
        S(vm, x, WS_INFLC, jv_undef());
        if (ws_state(vm, x) == WST_ERRORING) {
            S(vm, x, WS_ERR, jv_undef());
            if (ab) {
                pres(vm, js_array_get(vm, ab, 0).a, jv_undef());
                S(vm, x, WS_PABORT, jv_undef());
            }
        }
        S(vm, x, WS_STATE, jv_int(WST_CLOSED));
        wr = GO(vm, x, WS_WRITER);
        if (wr) pres(vm, GO(vm, wr, WW_CLOSED), jv_undef());
        break;
    }
    case SP_WS_CLOSE_ERR: {
        uint32_t ab = GO(vm, x, WS_PABORT);
        prej(vm, GO(vm, x, WS_INFLC), v);
        S(vm, x, WS_INFLC, jv_undef());
        if (ab) {
            prej(vm, js_array_get(vm, ab, 0).a, v);
            S(vm, x, WS_PABORT, jv_undef());
        }
        ws_deal_with_rejection(vm, x, v);
        break;
    }
    case SP_WS_ABORT_OK:
        pres(vm, b.a, jv_undef());
        ws_reject_close_and_closed(vm, x);
        break;
    case SP_WS_ABORT_ERR:
        prej(vm, b.a, v);
        ws_reject_close_and_closed(vm, x);
        break;
    case SP_TEE_CLOSED_ERR:
        rc_error(vm, rs_ctrl(vm, GO(vm, x, T_B1)), v);
        rc_error(vm, rs_ctrl(vm, GO(vm, x, T_B2)), v);
        if (!GI(vm, x, T_C1) || !GI(vm, x, T_C2)) pres(vm, GO(vm, x, T_CANCELP), jv_undef());
        break;
    case SP_TEE_CHUNK:
        S(vm, x, T_READAGAIN, jv_bool(0));
        if (!GI(vm, x, T_C1)) { rc_enqueue(vm, rs_ctrl(vm, GO(vm, x, T_B1)), b); if (vm->ctl == CTL_THROW) (void)take_exc(vm); }
        if (!GI(vm, x, T_C2)) { rc_enqueue(vm, rs_ctrl(vm, GO(vm, x, T_B2)), b); if (vm->ctl == CTL_THROW) (void)take_exc(vm); }
        S(vm, x, T_READING, jv_bool(0));
        if (GI(vm, x, T_READAGAIN)) (void)tee_pull(vm, x);
        break;
    case SP_TS_START:
        return a;
    case SP_TS_WRITE_AFTER_BP: {
        uint32_t w = GO(vm, x, TS_WRITABLE);
        if (ws_state(vm, w) == WST_ERRORING) prej(vm, b.a, G(vm, w, WS_ERR));
        else js_promise_resolve(vm, b.a, jv_obj(ts_perform_transform(vm, x, c)));
        break;
    }
    case SP_TS_TRANSFORM_ERR:
        ts_error(vm, x, v);
        prej(vm, b.a, v);
        break;
    case SP_REJECT_B:
        prej(vm, b.a, v);
        break;
    case SP_Z_RESUME:
        z_resume(vm, x, b.a);
        break;
    case SP_TS_FLUSH_OK:
        if (js_to_int32(vm, c) == -1) { pres(vm, b.a, jv_undef()); break; }
        {
            uint32_t r = GO(vm, x, TS_READABLE);
            if (GI(vm, r, RS_STATE) == ST_ERRORED) prej(vm, b.a, G(vm, r, RS_ERR));
            else {
                rc_close(vm, rs_ctrl(vm, r));
                pres(vm, b.a, jv_undef());
            }
        }
        break;
    case SP_TS_FLUSH_ERR:
        rc_error(vm, ts_rctrl(vm, x), v);
        prej(vm, b.a, v);
        break;
    case SP_TS_ABORT_OK: {
        uint32_t r = GO(vm, x, TS_READABLE);
        if (GI(vm, r, RS_STATE) == ST_ERRORED) prej(vm, b.a, G(vm, r, RS_ERR));
        else {
            rc_error(vm, rs_ctrl(vm, r), c);
            pres(vm, b.a, jv_undef());
        }
        break;
    }
    case SP_TS_ABORT_ERR:
        rc_error(vm, ts_rctrl(vm, x), v);
        prej(vm, b.a, v);
        break;
    case SP_TS_CANCEL_OK: {
        uint32_t w = GO(vm, x, TS_WRITABLE);
        if (ws_state(vm, w) == WST_ERRORED) prej(vm, b.a, G(vm, w, WS_ERR));
        else {
            wc_error_if_needed(vm, ws_ctrl(vm, w), c);
            ts_unblock_write(vm, x);
            pres(vm, b.a, jv_undef());
        }
        break;
    }
    case SP_TS_CANCEL_ERR:
        wc_error_if_needed(vm, ts_wctrl(vm, x), v);
        ts_unblock_write(vm, x);
        prej(vm, b.a, v);
        break;
    case SP_ITER_NEXT:
        js_promise_resolve(vm, b.a, jv_obj(iter_next_steps(vm, x)));
        break;
    case SP_ITER_RETURN:
        js_promise_resolve(vm, b.a, jv_obj(iter_return_steps(vm, x, c)));
        break;
    case SP_ITER_RETURN_DONE:
        pres(vm, x, iter_result(vm, b, 1));
        break;
    case SP_PIPE_READY: {
        uint32_t req;
        if (GI(vm, x, P_SHUT)) break;
        req = rec4(vm, RQ_PIPE, a, jv_undef(), jv_undef());
        if (req) reader_read(vm, GO(vm, x, P_READER), req);
        break;
    }
    case SP_PIPE_SRC_CLOSED_ERR:
        /* the reader's closed promise: fulfilled (closed) or rejected; a
         * released reader's rejection is the pipe's own finalize */
        if (GI(vm, x, P_SHUT)) break;
        pipe_source_state(vm, x, GI(vm, GO(vm, x, P_SRC), RS_STATE) == ST_ERRORED, v);
        break;
    case SP_PIPE_DEST_CLOSED_ERR:
        if (GI(vm, x, P_SHUT)) break;
        pipe_dest_errored(vm, x, v);
        break;
    case SP_PIPE_WRITES_DONE:
        pipe_do_action(vm, x);
        break;
    case SP_PIPE_WRITES_FAILED:
        pipe_finalize(vm, x, 1, v);
        break;
    case SP_PIPE_WOK: case SP_PIPE_WERR:
        pipe_write_settled(vm, x, id == SP_PIPE_WERR, v);
        break;
    case SP_PIPE_ABORT: {       /* the signal's abort algorithm: v is its reason */
        jv why = v;
        uint32_t sg = GO(vm, x, P_SIGNAL);
        if (sg) js_signal_aborted(vm, jv_obj(sg), &why);
        pipe_shutdown(vm, x, PA_SIGNAL, 1, why);
        break;
    }
    case SP_BT_CHUNK:
        bt_chunk(vm, x, js_to_int32(vm, c), b);
        break;
    case SP_BT_READER_ERR:
        bt_reader_error(vm, x, b.a, v);
        break;
    case SP_PIPE_FORWARD:
        pipe_forward(vm, x, b);
        break;
    case SP_PIPE_ALL_OK:
        if (GI(vm, x, P_FAILED)) break;
        S(vm, x, P_WAIT, jv_int(GI(vm, x, P_WAIT) - 1));
        if (GI(vm, x, P_WAIT) == 0) pipe_finalize(vm, x, 1, G(vm, x, P_ERR));
        break;
    case SP_PIPE_ALL_ERR:
        if (GI(vm, x, P_FAILED)) break;
        S(vm, x, P_FAILED, jv_bool(1));
        pipe_finalize(vm, x, 1, v);
        break;
    case SP_PIPE_FINAL_OK:
        pipe_finalize(vm, x, GI(vm, x, P_HASERR), G(vm, x, P_ERR));
        break;
    case SP_PIPE_FINAL_ERR:
        pipe_finalize(vm, x, 1, v);
        break;
    case SP_FROM_NEXT_OK: {
        uint32_t ctrl = rs_ctrl(vm, GO(vm, x, F_STREAM));
        int mode = js_to_int32(vm, c);
        if (mode == -1) {       /* an async iterator result */
            jv done, val;
            if (v.t != JT_OBJ) { prej(vm, b.a, type_error(vm, "The promise returned by the iterator.next() method must fulfill with an object")); break; }
            done = js_get_c(vm, v, "done");
            if (vm->ctl == CTL_THROW) { prej(vm, b.a, take_exc(vm)); break; }
            if (js_truthy(vm, done)) rc_close(vm, ctrl);
            else {
                val = js_get_c(vm, v, "value");
                if (vm->ctl == CTL_THROW) { prej(vm, b.a, take_exc(vm)); break; }
                rc_enqueue(vm, ctrl, val);
                if (vm->ctl == CTL_THROW) (void)take_exc(vm);
            }
        } else if (mode == 1) rc_close(vm, ctrl);
        else {
            rc_enqueue(vm, ctrl, v);
            if (vm->ctl == CTL_THROW) (void)take_exc(vm);
        }
        pres(vm, b.a, jv_undef());
        break;
    }
    case SP_FROM_NEXT_ERR:
        prej(vm, b.a, v);
        break;
    case SP_FROM_RETURN_OK:
        if (v.t != JT_OBJ) prej(vm, x, type_error(vm, "The promise returned by the iterator.return() method must fulfill with an object"));
        else pres(vm, x, jv_undef());
        break;
    case SP_NATIVE_ALG:
        return native_alg(vm, js_to_int32(vm, a), b, c, argv, argc);
    }
    return jv_undef();
}

/* ================= the JavaScript interface ================= */

static jv this_err(js_vm_t *vm, const char *cls) {
    char m[80];
    int k = 0;
    const char *a;
    for (a = "Value of \"this\" must be of type "; *a; a++) m[k++] = *a;
    for (a = cls; *a; a++) m[k++] = *a;
    m[k] = 0;
    return js_throw_err(vm, JE_TYPE, m);
}

static jv rejected_this(js_vm_t *vm, const char *cls) {
    uint32_t p = pnew(vm);
    this_err(vm, cls);
    if (p) prej(vm, p, take_exc(vm));
    return jv_obj(p);
}

static jv need_new(js_vm_t *vm, const char *name) {
    char m[120];
    int k = 0;
    const char *a;
    for (a = "Class constructor "; *a; a++) m[k++] = *a;
    for (a = name; *a; a++) m[k++] = *a;
    for (a = " cannot be invoked without 'new'"; *a; a++) m[k++] = *a;
    m[k] = 0;
    return js_throw_err(vm, JE_TYPE, m);
}

static uint32_t new_proto(js_vm_t *vm, uint32_t dflt) {
    return vm->super_this ? JOBJ(vm, vm->super_this)->proto : dflt;
}

/* a member that must be a function or undefined */
static int method_of(js_vm_t *vm, jv o, const char *name, const char *dict, jv *out) {
    *out = jv_undef();
    if (o.t != JT_OBJ) return 1;
    *out = js_get_c(vm, o, name);
    if (vm->ctl) return 0;
    if (out->t != JT_UNDEF && !js_is_callable(vm, *out)) {
        char m[120];
        int k = 0;
        const char *a;
        for (a = "The \""; *a; a++) m[k++] = *a;
        for (a = dict; *a; a++) m[k++] = *a;
        m[k++] = '.';
        for (a = name; *a; a++) m[k++] = *a;
        for (a = "\" property must be of type function."; *a; a++) m[k++] = *a;
        m[k] = 0;
        js_throw_err(vm, JE_TYPE, m);
        return 0;
    }
    return 1;
}

static jv rs_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    jv src = JARG(0), strat = JARG(1), start, pull, cancel, size, type;
    jf64 hwm;
    uint32_t s;
    int bytes = 0, autoa = 0;
    (void)thisv; (void)m;
    if (!vm->in_new && !vm->super_this) return need_new(vm, "ReadableStream");
    if (src.t != JT_UNDEF && src.t != JT_NULL && src.t != JT_OBJ)
        return js_throw_err(vm, JE_TYPE, "The \"source\" argument must be of type object.");
    if (src.t == JT_OBJ) {
        type = js_get_c(vm, src, "type");
        JCK(vm);
        if (type.t != JT_UNDEF) {
            uint32_t ts = js_to_string(vm, type);
            JCK(vm);
            if (JSTR(vm, ts)->len == 5 && JSTR(vm, ts)->s[0] == 'b' && JSTR(vm, ts)->s[1] == 'y' && JSTR(vm, ts)->s[2] == 't' &&
                JSTR(vm, ts)->s[3] == 'e' && JSTR(vm, ts)->s[4] == 's') bytes = 1;
            else {
                char msg[120];
                int k = 0, j;
                const char *a;
                for (a = "The property 'source.type' is invalid. Received '"; *a; a++) msg[k++] = *a;
                for (j = 0; j < (int)JSTR(vm, ts)->len && j < 40; j++) msg[k++] = JSTR(vm, ts)->s[j];
                msg[k++] = '\'';
                msg[k] = 0;
                return js_throw_err(vm, JE_TYPE, msg);
            }
        }
    } else src = jv_undef();
    if (bytes) {
        /* Lot 152: a byte stream (no size function, highWaterMark 0 by
         * default, autoAllocateChunkSize a positive integer) */
        jv aa = js_get_c(vm, src, "autoAllocateChunkSize");
        JCK(vm);
        if (aa.t != JT_UNDEF) {
            jf64 f = js_to_number(vm, aa);
            JCK(vm);
            if (jf_isnan(f) || !jf_lt(jf_from_i32(0), f) || jf_lt(jf_from_u32(BYTES_CHUNK), f)) {
                char msg[120];
                int k = 0, j;
                const char *a;
                uint32_t ns = js_num_to_str(vm, f);
                for (a = "The property 'source.autoAllocateChunkSize' is invalid. Received "; *a; a++) msg[k++] = *a;
                for (j = 0; ns && j < (int)JSTR(vm, ns)->len && j < 24; j++) msg[k++] = JSTR(vm, ns)->s[j];
                msg[k] = 0;
                return js_throw_err(vm, JE_TYPE, msg);
            }
            autoa = (int)js_to_uint32(vm, jv_num(jf_trunc(f)));
        }
        if (strat.t == JT_OBJ) {
            jv sz = js_get_c(vm, strat, "size");
            JCK(vm);
            if (sz.t != JT_UNDEF) {
                char msg[160];
                int k = 0, j;
                const char *a;
                jv nm = js_is_callable(vm, sz) ? js_get_c(vm, sz, "name") : jv_undef();
                JCK(vm);
                for (a = "The property 'strategy.size' is invalid. Received "; *a; a++) msg[k++] = *a;
                if (nm.t == JT_STR && JSTR(vm, nm.a)->len) {
                    for (a = "[Function: "; *a; a++) msg[k++] = *a;
                    for (j = 0; j < (int)JSTR(vm, nm.a)->len && j < 40; j++) msg[k++] = JSTR(vm, nm.a)->s[j];
                    msg[k++] = ']';
                } else for (a = js_is_callable(vm, sz) ? "[Function (anonymous)]" : "a value"; *a; a++) msg[k++] = *a;
                msg[k] = 0;
                return js_throw_err(vm, JE_RANGE, msg);
            }
        }
        if (!extract_hwm(vm, strat, jf_from_i32(0), &hwm)) return jv_undef();
    } else if (!extract_size(vm, strat, &size) || !extract_hwm(vm, strat, jf_from_i32(1), &hwm)) return jv_undef();
    if (!method_of(vm, src, "start", "source", &start) || !method_of(vm, src, "pull", "source", &pull) ||
        !method_of(vm, src, "cancel", "source", &cancel)) return jv_undef();
    s = rs_alloc(vm, new_proto(vm, vm->p_rstream));
    if (!s) return jv_undef();
    if (bytes) {
        if (bc_setup(vm, s, src, start, pull, cancel, hwm, autoa) < 0) return jv_undef();
    } else if (rc_setup(vm, s, src, start, pull, cancel, hwm, size) < 0) return jv_undef();
    return jv_obj(s);
}

/* locked 0, cancel 1, getReader 2, tee 3, pipeTo 4, pipeThrough 5, values 6 */
static jv rs_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t s;
    if (!js_is_rstream(vm, thisv)) {
        if (m == 1 || m == 4) return rejected_this(vm, "ReadableStream");
        return this_err(vm, "ReadableStream");
    }
    s = thisv.a;
    switch (m) {
    case 0: return jv_bool(GO(vm, s, RS_READER) != 0);
    case 1:
        if (GO(vm, s, RS_READER)) return jv_obj(prejected(vm, type_error(vm, "Invalid state: ReadableStream is locked")));
        return jv_obj(rs_cancel(vm, s, JARG(0)));
    case 2: {
        jv opt = JARG(0), mode = jv_undef();
        uint32_t r;
        if (opt.t == JT_OBJ) {
            mode = js_get_c(vm, opt, "mode");
            JCK(vm);
        } else if (opt.t != JT_UNDEF && opt.t != JT_NULL) return js_throw_err(vm, JE_TYPE, "The \"options\" argument must be of type object.");
        if (mode.t != JT_UNDEF) {
            uint32_t ms = js_to_string(vm, mode);
            char msg[120];
            int k = 0, j;
            const char *a;
            JCK(vm);
            if (JSTR(vm, ms)->len == 4 && JSTR(vm, ms)->s[0] == 'b' && JSTR(vm, ms)->s[1] == 'y' && JSTR(vm, ms)->s[2] == 'o' &&
                JSTR(vm, ms)->s[3] == 'b') {
                r = byob_reader_new(vm, s, 0);
                return r ? jv_obj(r) : jv_undef();
            }
            for (a = "The property 'options.mode' is invalid. Received '"; *a; a++) msg[k++] = *a;
            for (j = 0; j < (int)JSTR(vm, ms)->len && j < 40; j++) msg[k++] = JSTR(vm, ms)->s[j];
            msg[k++] = '\'';
            msg[k] = 0;
            return js_throw_err(vm, JE_TYPE, msg);
        }
        r = reader_new(vm, s, 0);
        return r ? jv_obj(r) : jv_undef();
    }
    case 3: {
        uint32_t out;
        if (GO(vm, s, RS_READER)) return js_throw_err(vm, JE_TYPE, "Invalid state: ReadableStream is locked");
        out = is_bctrl(vm, rs_ctrl(vm, s)) ? rs_byte_tee(vm, s) : rs_tee(vm, s);    /* Lot 153: the byte tee */
        return out ? jv_obj(out) : jv_undef();
    }
    case 4: case 5: {
        jv dest = JARG(0), opt = JARG(1), readable = jv_undef();
        int pc = 0, pa = 0, pn = 0;
        jv signal = jv_undef();
        uint32_t p;
        if (m == 5) {
            if (dest.t != JT_OBJ) return js_throw_err(vm, JE_TYPE, "The \"transform\" argument must be of type object.");
            readable = js_get_c(vm, dest, "readable");
            JCK(vm);
            if (!js_is_rstream(vm, readable)) return js_throw_err(vm, JE_TYPE, "The property 'transform.readable' must be a ReadableStream");
            dest = js_get_c(vm, dest, "writable");
            JCK(vm);
            if (!is_cls(vm, dest, JS_CLASS_WSTREAM)) return js_throw_err(vm, JE_TYPE, "The property 'transform.writable' must be a WritableStream");
        } else if (!is_cls(vm, dest, JS_CLASS_WSTREAM)) {
            return jv_obj(prejected(vm, type_error(vm, "The \"destination\" argument must be an instance of WritableStream.")));
        }
        if (opt.t == JT_OBJ) {
            jv v = js_get_c(vm, opt, "preventAbort"); JCK(vm); pa = js_truthy(vm, v);
            v = js_get_c(vm, opt, "preventCancel"); JCK(vm); pn = js_truthy(vm, v);
            v = js_get_c(vm, opt, "preventClose"); JCK(vm); pc = js_truthy(vm, v);
            signal = js_get_c(vm, opt, "signal"); JCK(vm);       /* Lot 153 */
            if (signal.t != JT_UNDEF && !js_signal_is(vm, signal)) {
                jv e;
                js_throw_received(vm, "The \"options.signal\" property must be an instance of AbortSignal. Received ", signal);
                if (m == 5) return jv_undef();
                e = take_exc(vm);
                return jv_obj(prejected(vm, e));
            }
        }
        if (GO(vm, s, RS_READER)) {
            if (m == 5) return js_throw_err(vm, JE_TYPE, "Invalid state: The ReadableStream is locked");
            return jv_obj(prejected(vm, type_error(vm, "Invalid state: The ReadableStream is locked")));
        }
        if (GO(vm, dest.a, WS_WRITER)) {
            if (m == 5) return js_throw_err(vm, JE_TYPE, "Invalid state: The WritableStream is locked");
            return jv_obj(prejected(vm, type_error(vm, "Invalid state: The WritableStream is locked")));
        }
        p = rs_pipe_to(vm, s, dest.a, pc, pa, pn, signal);
        if (!p) return jv_undef();
        if (m == 5) {
            js_promise_handled(vm, p);
            return readable;
        }
        return jv_obj(p);
    }
    case 6: {
        jv opt = JARG(0);
        int prevent = 0;
        uint32_t r, it;
        if (opt.t == JT_OBJ) {
            jv v = js_get_c(vm, opt, "preventCancel");
            JCK(vm);
            prevent = js_truthy(vm, v);
        }
        r = reader_new(vm, s, 0);
        if (!r) return jv_undef();
        it = slots_new(vm, JS_CLASS_RITER, vm->p_riter, RI_N);
        if (!it) return jv_undef();
        S(vm, it, RI_READER, jv_obj(r));
        S(vm, it, RI_PREVENT, jv_bool(prevent));
        S(vm, it, RI_DONE, jv_bool(0));
        return jv_obj(it);
    }
    }
    return jv_undef();
}

static jv rs_static_from(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t s;
    (void)thisv; (void)m;
    s = rs_from(vm, JARG(0));
    return s ? jv_obj(s) : jv_undef();
}

/* next 0, return 1, [Symbol.asyncIterator] 2 */
static jv riter_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t it, p, on;
    if (m == 2) return thisv;
    if (!is_cls(vm, thisv, JS_CLASS_RITER)) {
        p = pnew(vm);
        if (p) prej(vm, p, type_error(vm, "Value of \"this\" must be of type ReadableStreamAsyncIterator"));
        return jv_obj(p);
    }
    it = thisv.a;
    on = GO(vm, it, RI_ONGOING);
    if (m == 0) {
        if (on && ppending(vm, on)) {
            p = pnew(vm);
            react(vm, on, SP_ITER_NEXT, SP_ITER_NEXT, jv_obj(it), jv_obj(p), jv_undef());
        } else p = iter_next_steps(vm, it);
        S(vm, it, RI_ONGOING, jv_obj(p));
        return jv_obj(p);
    }
    if (on && ppending(vm, on)) {
        p = pnew(vm);
        react(vm, on, SP_ITER_RETURN, SP_ITER_RETURN, jv_obj(it), jv_obj(p), JARG(0));
    } else p = iter_return_steps(vm, it, JARG(0));
    S(vm, it, RI_ONGOING, jv_obj(p));
    return jv_obj(p);
}

/* the default reader: constructor */
static jv reader_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t r;
    (void)thisv; (void)m;
    if (!vm->in_new && !vm->super_this) return need_new(vm, "ReadableStreamDefaultReader");
    if (!js_is_rstream(vm, JARG(0))) return js_throw_err(vm, JE_TYPE, "The \"stream\" argument must be an instance of ReadableStream.");
    r = reader_new(vm, argv[0].a, new_proto(vm, vm->p_rreader));
    return r ? jv_obj(r) : jv_undef();
}

/* read 0, releaseLock 1, cancel 2, closed 3 */
static jv reader_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t r, s, p;
    if (!is_cls(vm, thisv, JS_CLASS_RREADER)) {
        if (m == 1) return this_err(vm, "ReadableStreamDefaultReader");
        return rejected_this(vm, "ReadableStreamDefaultReader");
    }
    r = thisv.a;
    s = GO(vm, r, RR_STREAM);
    if (m == 3) return G(vm, r, RR_CLOSED);
    if (m == 1) {
        if (s) reader_release(vm, r);
        return jv_undef();
    }
    if (!s) return jv_obj(prejected(vm, type_error(vm, "Invalid state: The reader is not attached to a stream")));
    if (m == 2) return jv_obj(rs_cancel(vm, s, JARG(0)));
    p = pnew(vm);
    if (!p) return jv_undef();
    reader_read(vm, r, p);
    return jv_obj(p);
}

/* desiredSize 0, close 1, enqueue 2, error 3 */
static jv rctrl_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t c;
    if (!is_cls(vm, thisv, JS_CLASS_RCTRL)) return this_err(vm, "ReadableStreamDefaultController");
    c = thisv.a;
    if (m == 0) return rc_desired(vm, c);
    if (m == 3) { rc_error(vm, c, JARG(0)); return jv_undef(); }
    if (!rc_can_close_or_enqueue(vm, c)) return js_throw_err(vm, JE_TYPE, "Invalid state: Controller is already closed");
    if (m == 1) rc_close(vm, c);
    else rc_enqueue(vm, c, JARG(0));
    return jv_undef();
}

static jv ws_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    jv sink = JARG(0), strat = JARG(1), start, write, close, abort, size, type;
    jf64 hwm;
    uint32_t w;
    (void)thisv; (void)m;
    if (!vm->in_new && !vm->super_this) return need_new(vm, "WritableStream");
    if (sink.t != JT_UNDEF && sink.t != JT_NULL && sink.t != JT_OBJ)
        return js_throw_err(vm, JE_TYPE, "The \"sink\" argument must be of type object.");
    if (sink.t != JT_OBJ) sink = jv_undef();
    if (sink.t == JT_OBJ) {
        type = js_get_c(vm, sink, "type");
        JCK(vm);
        if (type.t != JT_UNDEF) return js_throw_err(vm, JE_RANGE, "The property 'sink.type' is invalid. Received an unexpected value");
    }
    if (!extract_size(vm, strat, &size) || !extract_hwm(vm, strat, jf_from_i32(1), &hwm)) return jv_undef();
    if (!method_of(vm, sink, "start", "sink", &start) || !method_of(vm, sink, "write", "sink", &write) ||
        !method_of(vm, sink, "close", "sink", &close) || !method_of(vm, sink, "abort", "sink", &abort)) return jv_undef();
    w = ws_alloc(vm, new_proto(vm, vm->p_wstream));
    if (!w) return jv_undef();
    if (wc_setup(vm, w, sink, start, write, close, abort, hwm, size) < 0) return jv_undef();
    return jv_obj(w);
}

/* locked 0, abort 1, close 2, getWriter 3 */
static jv ws_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t w, wr;
    if (!is_cls(vm, thisv, JS_CLASS_WSTREAM)) {
        if (m == 1 || m == 2) return rejected_this(vm, "WritableStream");
        return this_err(vm, "WritableStream");
    }
    w = thisv.a;
    if (m == 0) return jv_bool(GO(vm, w, WS_WRITER) != 0);
    if (m == 3) {
        wr = writer_new(vm, w, 0);
        return wr ? jv_obj(wr) : jv_undef();
    }
    if (GO(vm, w, WS_WRITER)) return jv_obj(prejected(vm, type_error(vm, "Invalid state: WritableStream is locked")));
    if (m == 1) return jv_obj(ws_abort(vm, w, JARG(0)));
    if (ws_close_queued_or_inflight(vm, w)) return jv_obj(prejected(vm, type_error(vm, "Invalid state: Failure closing WritableStream")));
    return jv_obj(ws_close(vm, w));
}

static jv writer_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t wr;
    (void)thisv; (void)m;
    if (!vm->in_new && !vm->super_this) return need_new(vm, "WritableStreamDefaultWriter");
    if (!is_cls(vm, JARG(0), JS_CLASS_WSTREAM)) return js_throw_err(vm, JE_TYPE, "The \"stream\" argument must be an instance of WritableStream.");
    wr = writer_new(vm, argv[0].a, new_proto(vm, vm->p_wwriter));
    return wr ? jv_obj(wr) : jv_undef();
}

/* closed 0, ready 1, desiredSize 2, abort 3, close 4, releaseLock 5, write 6 */
static jv writer_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t wr, w;
    int st;
    if (!is_cls(vm, thisv, JS_CLASS_WWRITER)) {
        if (m == 2 || m == 5) return this_err(vm, "WritableStreamDefaultWriter");
        return rejected_this(vm, "WritableStreamDefaultWriter");
    }
    wr = thisv.a;
    w = GO(vm, wr, WW_STREAM);
    switch (m) {
    case 0: return G(vm, wr, WW_CLOSED);
    case 1: return G(vm, wr, WW_READY);
    case 2:
        if (!w) return js_throw_err(vm, JE_TYPE, "Invalid state: Writer is not bound to a WritableStream");
        st = ws_state(vm, w);
        if (st == WST_ERRORED || st == WST_ERRORING) return jv_null();
        if (st == WST_CLOSED) return jv_int(0);
        return wc_desired(vm, ws_ctrl(vm, w));
    case 5:
        if (w) writer_release(vm, wr);
        return jv_undef();
    case 6: return jv_obj(writer_write(vm, wr, JARG(0)));
    }
    if (!w) return jv_obj(prejected(vm, type_error(vm, "Invalid state: Writer is not bound to a WritableStream")));
    if (m == 3) return jv_obj(ws_abort(vm, w, JARG(0)));
    if (ws_close_queued_or_inflight(vm, w)) return jv_obj(prejected(vm, type_error(vm, "Invalid state: Failure to close WritableStream")));
    return jv_obj(ws_close(vm, w));
}

/* error 0 */
/* error 0, signal 1 (Lot 153) */
static jv wctrl_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    if (!is_cls(vm, thisv, JS_CLASS_WCTRL)) return this_err(vm, "WritableStreamDefaultController");
    if (m == 1) return G(vm, thisv.a, WC_SIGNAL);
    if (ws_state(vm, GO(vm, thisv.a, WC_STREAM)) != WST_WRITABLE) return jv_undef();
    wc_error(vm, thisv.a, JARG(0));
    return jv_undef();
}

static jv ts_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    jv tr = JARG(0), wst = JARG(1), rst = JARG(2), start, transform, flush, cancel, wsize, rsize, rt, wt;
    jf64 whwm, rhwm;
    uint32_t t;
    (void)thisv; (void)m;
    if (!vm->in_new && !vm->super_this) return need_new(vm, "TransformStream");
    if (tr.t != JT_OBJ) tr = jv_undef();
    if (tr.t == JT_OBJ) {
        rt = js_get_c(vm, tr, "readableType");
        JCK(vm);
        if (rt.t != JT_UNDEF) return js_throw_err(vm, JE_RANGE, "The property 'transformer.readableType' is invalid. Received an unexpected value");
        wt = js_get_c(vm, tr, "writableType");
        JCK(vm);
        if (wt.t != JT_UNDEF) return js_throw_err(vm, JE_RANGE, "The property 'transformer.writableType' is invalid. Received an unexpected value");
    }
    if (!extract_size(vm, rst, &rsize) || !extract_hwm(vm, rst, jf_from_i32(0), &rhwm)) return jv_undef();
    if (!extract_size(vm, wst, &wsize) || !extract_hwm(vm, wst, jf_from_i32(1), &whwm)) return jv_undef();
    if (!method_of(vm, tr, "start", "transformer", &start) || !method_of(vm, tr, "transform", "transformer", &transform) ||
        !method_of(vm, tr, "flush", "transformer", &flush) || !method_of(vm, tr, "cancel", "transformer", &cancel)) return jv_undef();
    if (transform.t == JT_UNDEF) transform = jv_null();
    t = slots_new(vm, JS_CLASS_TSTREAM, new_proto(vm, vm->p_tstream), TS_N);
    if (!t) return jv_undef();
    if (!ts_build(vm, t, tr, start, transform, flush, cancel, whwm, wsize, rhwm, rsize)) return jv_undef();
    return jv_obj(t);
}

/* readable 0, writable 1 */
static jv ts_get(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)argv; (void)argc;
    if (!is_cls(vm, thisv, JS_CLASS_TSTREAM)) return this_err(vm, "TransformStream");
    return G(vm, thisv.a, m ? TS_WRITABLE : TS_READABLE);
}

/* desiredSize 0, enqueue 1, error 2, terminate 3 */
static jv tctrl_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t tc;
    if (!is_cls(vm, thisv, JS_CLASS_TCTRL)) return this_err(vm, "TransformStreamDefaultController");
    tc = thisv.a;
    if (m == 0) return rc_desired(vm, ts_rctrl(vm, GO(vm, tc, TC_STREAM)));
    if (m == 1) { tc_enqueue(vm, tc, JARG(0)); return jv_undef(); }
    if (m == 2) { ts_error(vm, GO(vm, tc, TC_STREAM), JARG(0)); return jv_undef(); }
    tc_terminate(vm, tc);
    return jv_undef();
}

/* the queuing strategies: ctor (m 0 count, 1 bytes), highWaterMark and size getters */
static jv qs_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    jv init = JARG(0), h;
    uint32_t o;
    (void)thisv;
    if (!vm->in_new && !vm->super_this) return need_new(vm, m ? "ByteLengthQueuingStrategy" : "CountQueuingStrategy");
    if (init.t != JT_OBJ) return js_throw_err(vm, JE_TYPE, "The \"init\" argument must be of type object.");
    h = js_get_c(vm, init, "highWaterMark");
    JCK(vm);
    if (h.t == JT_UNDEF) return js_throw_err(vm, JE_TYPE, "The \"init.highWaterMark\" property must be of type number.");
    h = jv_num(js_to_number(vm, h));
    JCK(vm);
    o = js_obj_new(vm, JS_CLASS_QSTRAT, new_proto(vm, m ? vm->p_bqs : vm->p_cqs));
    if (!o) return jv_undef();
    JOBJ(vm, o)->x0 = m;
    js_define(vm, o, KEY(vm, " hwm"), h, P_HIDDEN);
    return jv_obj(o);
}

static uint32_t g_size_fn[2];

static jv qs_size_fn(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)thisv;
    if (m == 0) return jv_int(1);
    if (JARG(0).t != JT_OBJ && JARG(0).t != JT_STR) return js_throw_err(vm, JE_TYPE, "Cannot read properties of undefined (reading 'byteLength')");
    return js_get_c(vm, JARG(0), "byteLength");
}

/* highWaterMark 0, size 1 (m bit 1: byte length) */
static jv qs_get(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)argv; (void)argc;
    if (!is_cls(vm, thisv, JS_CLASS_QSTRAT) || JOBJ(vm, thisv.a)->x0 != (m >> 1))
        return this_err(vm, (m >> 1) ? "ByteLengthQueuingStrategy" : "CountQueuingStrategy");
    if ((m & 1u) == 0) return js_get_c(vm, thisv, " hwm");
    return jv_obj(g_size_fn[m >> 1]);
}

/* TextEncoderStream (m 0) and TextDecoderStream (m 1) */
static jv textstream_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t t;
    jv tr, fl, dec = jv_undef();
    (void)thisv;
    if (!vm->in_new && !vm->super_this) return need_new(vm, m ? "TextDecoderStream" : "TextEncoderStream");
    if (m) {
        jv ctor = js_get_c(vm, jv_obj(vm->global), "TextDecoder"), a[2];
        JCK(vm);
        a[0] = JARG(0);
        a[1] = JARG(1);
        dec = js_construct(vm, ctor, a, 2, ctor);
        JCK(vm);
    }
    t = slots_new(vm, JS_CLASS_TSTREAM, new_proto(vm, m ? vm->p_textdecs : vm->p_textencs), TS_N);
    if (!t) return jv_undef();
    S(vm, t, TS_EXTRA, dec);
    tr = nalg(vm, m ? NA_TDEC_TRANSFORM : NA_TENC_TRANSFORM, jv_obj(t), jv_undef());
    fl = nalg(vm, m ? NA_TDEC_FLUSH : NA_TENC_FLUSH, jv_obj(t), jv_undef());
    if (!ts_build(vm, t, jv_undef(), jv_undef(), tr, fl, jv_undef(), jf_from_i32(1), jv_undef(), jf_from_i32(0), jv_undef()))
        return jv_undef();
    return jv_obj(t);
}

/* encoding 0, fatal 1, ignoreBOM 2 (the decoder's) */
static jv textstream_get(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)argv; (void)argc;
    if (!is_cls(vm, thisv, JS_CLASS_TSTREAM)) return this_err(vm, "TextDecoderStream");
    if (m == 3) return jv_str(KEY(vm, "utf-8"));          /* TextEncoderStream.encoding */
    if (G(vm, thisv.a, TS_EXTRA).t != JT_OBJ) return this_err(vm, "TextDecoderStream");
    return js_get_c(vm, G(vm, thisv.a, TS_EXTRA), m == 0 ? "encoding" : m == 1 ? "fatal" : "ignoreBOM");
}

/* CompressionStream (m 0) and DecompressionStream (m 1), Lot 153 */
static jv zstream_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    const char *name = m ? "DecompressionStream" : "CompressionStream";
    uint32_t t, st, s;
    int fmt;
    jv tr, fl;
    (void)thisv;
    if (!vm->in_new && !vm->super_this) return need_new(vm, name);
    s = js_to_string(vm, JARG(0));
    JCK(vm);
    fmt = wf_z_format((const char *)JSTR(vm, s)->s, (int)JSTR(vm, s)->len);
    if (fmt < 0) {
        js_sb_t b;
        js_sb_init(vm, &b);
        static const char *const part[3] = { "Failed to construct '", "': 1st argument '", "' is not a valid enum value of type CompressionFormat." };
        js_sb_put(vm, &b, part[0], cslen(part[0]));
        js_sb_put(vm, &b, name, cslen(name));
        js_sb_put(vm, &b, part[1], cslen(part[1]));
        js_sb_str(vm, &b, s);
        js_sb_put(vm, &b, part[2], cslen(part[2]));
        return js_throw(vm, jv_obj(js_error_new(vm, JE_TYPE, js_sb_finish(vm, &b))));
    }
    t = slots_new(vm, JS_CLASS_TSTREAM, new_proto(vm, m ? vm->p_zdecomp : vm->p_zcomp), TS_N);
    if (!t) return jv_undef();
    st = js_array_new(vm, ZS_N);
    if (!st) return jv_undef();
    js_array_set(vm, st, ZS_KIND, jv_int(fmt | (int)(m << 3)));
    js_array_set(vm, st, ZS_CODEC, jv_undef());
    js_array_set(vm, st, ZS_DONE, jv_int(0));
    js_array_set(vm, st, ZS_OUT, jv_undef());
    js_array_set(vm, st, ZS_PEND, jv_undef());
    js_array_set(vm, st, ZS_PPOS, jv_int(0));
    S(vm, t, TS_EXTRA, jv_obj(st));
    tr = nalg(vm, NA_Z_TRANSFORM, jv_obj(t), jv_undef());
    fl = nalg(vm, NA_Z_FLUSH, jv_obj(t), jv_undef());
    if (!ts_build(vm, t, jv_undef(), jv_undef(), tr, fl, jv_undef(), jf_from_i32(1), jv_undef(), jf_from_i32(0), jv_undef()))
        return jv_undef();
    return jv_obj(t);
}

/* readable 0, writable 1 of a (de)compression stream (m bit 1: decompress) */
static jv zstream_get(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)argv; (void)argc;
    if (!is_cls(vm, thisv, JS_CLASS_TSTREAM) || G(vm, thisv.a, TS_EXTRA).t != JT_OBJ ||
        JOBJ(vm, G(vm, thisv.a, TS_EXTRA).a)->cls != JS_CLASS_ARRAY ||
        (zs_int(vm, G(vm, thisv.a, TS_EXTRA).a, ZS_KIND) >> 3) != (int)(m >> 1))
        return js_throw_err(vm, JE_TYPE, "Cannot read private member #transform from an object whose class did not declare it");
    return G(vm, thisv.a, (m & 1u) ? TS_WRITABLE : TS_READABLE);
}

/* ---- setup ---- */

static jv illegal(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)thisv; (void)argv; (void)argc; (void)m;
    return js_throw_err(vm, JE_TYPE, "Illegal constructor");
}

static uint32_t cls_ctor(js_vm_t *vm, const char *name, js_native_fn fn, int nargs, uint32_t m, uint32_t proto) {
    uint32_t c = js_native_new(vm, name, fn, nargs, m);
    if (!c) return 0;
    js_define(vm, c, vm->s_prototype, jv_obj(proto), 0);
    js_define(vm, proto, vm->s_constructor, jv_obj(c), P_HIDDEN);
    js_define(vm, proto, vm->sym_to_string_tag, jv_str(KEY(vm, name)), P_CONF);
    js_define(vm, vm->global, KEY(vm, name), jv_obj(c), P_HIDDEN);
    return c;
}

static int getter(js_vm_t *vm, uint32_t proto, const char *name, js_native_fn fn, uint32_t m) {
    uint32_t g = js_native_new(vm, name, fn, 0, m);
    return g && js_define_accessor(vm, proto, KEY(vm, name), g, 0, P_CONF | P_ENUM) ? 0 : -1;
}

static uint32_t proto_new(js_vm_t *vm) { return js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object); }

int js_stream_init(js_vm_t *vm) {
    uint32_t c;
    int i;
    static const char *const rsm[7] = { "locked", "cancel", "getReader", "tee", "pipeTo", "pipeThrough", "values" };
    static const char *const rdm[4] = { "read", "releaseLock", "cancel", "closed" };
    static const char *const wrm[7] = { "closed", "ready", "desiredSize", "abort", "close", "releaseLock", "write" };
    vm->p_rstream = proto_new(vm); vm->p_rreader = proto_new(vm); vm->p_rctrl = proto_new(vm);
    vm->p_wstream = proto_new(vm); vm->p_wwriter = proto_new(vm); vm->p_wctrl = proto_new(vm);
    vm->p_tstream = proto_new(vm); vm->p_tctrl = proto_new(vm); vm->p_riter = proto_new(vm);
    vm->p_cqs = proto_new(vm); vm->p_bqs = proto_new(vm); vm->p_textencs = proto_new(vm); vm->p_textdecs = proto_new(vm);
    vm->p_rbctrl = proto_new(vm); vm->p_byobreader = proto_new(vm); vm->p_byobreq = proto_new(vm);
    vm->p_zcomp = proto_new(vm); vm->p_zdecomp = proto_new(vm);
    if (!vm->p_textdecs || !vm->p_byobreq || !vm->p_zdecomp) return -1;
    /* ReadableStream */
    c = cls_ctor(vm, "ReadableStream", rs_ctor, 0, 0, vm->p_rstream);
    if (!c) return -1;
    js_def_native(vm, c, "from", rs_static_from, 1, 0);
    if (getter(vm, vm->p_rstream, "locked", rs_method, 0)) return -1;
    for (i = 1; i < 7; i++) js_def_native(vm, vm->p_rstream, rsm[i], rs_method, i == 4 || i == 5 ? 1 : 0, (uint32_t)i);
    js_define(vm, vm->p_rstream, vm->sym_async_iterator, js_get_c(vm, jv_obj(vm->p_rstream), "values"), P_HIDDEN);
    if (!cls_ctor(vm, "ReadableStreamDefaultReader", reader_ctor, 1, 0, vm->p_rreader)) return -1;
    for (i = 0; i < 3; i++) js_def_native(vm, vm->p_rreader, rdm[i], reader_method, 0, (uint32_t)i);
    if (getter(vm, vm->p_rreader, "closed", reader_method, 3)) return -1;
    if (!cls_ctor(vm, "ReadableStreamDefaultController", illegal, 0, 0, vm->p_rctrl)) return -1;
    if (getter(vm, vm->p_rctrl, "desiredSize", rctrl_method, 0)) return -1;
    js_def_native(vm, vm->p_rctrl, "close", rctrl_method, 0, 1);
    js_def_native(vm, vm->p_rctrl, "enqueue", rctrl_method, 0, 2);
    js_def_native(vm, vm->p_rctrl, "error", rctrl_method, 0, 3);
    /* Lot 152: byte streams */
    if (!cls_ctor(vm, "ReadableStreamBYOBReader", byob_ctor, 1, 0, vm->p_byobreader)) return -1;
    js_def_native(vm, vm->p_byobreader, "read", byob_method, 1, 0);
    js_def_native(vm, vm->p_byobreader, "releaseLock", byob_method, 0, 1);
    js_def_native(vm, vm->p_byobreader, "cancel", byob_method, 0, 2);
    if (getter(vm, vm->p_byobreader, "closed", byob_method, 3)) return -1;
    if (!cls_ctor(vm, "ReadableByteStreamController", illegal, 0, 0, vm->p_rbctrl)) return -1;
    if (getter(vm, vm->p_rbctrl, "byobRequest", bctrl_method, 0) || getter(vm, vm->p_rbctrl, "desiredSize", bctrl_method, 1)) return -1;
    js_def_native(vm, vm->p_rbctrl, "close", bctrl_method, 0, 2);
    js_def_native(vm, vm->p_rbctrl, "enqueue", bctrl_method, 1, 3);
    js_def_native(vm, vm->p_rbctrl, "error", bctrl_method, 0, 4);
    if (!cls_ctor(vm, "ReadableStreamBYOBRequest", illegal, 0, 0, vm->p_byobreq)) return -1;
    if (getter(vm, vm->p_byobreq, "view", byobreq_method, 0)) return -1;
    js_def_native(vm, vm->p_byobreq, "respond", byobreq_method, 1, 1);
    js_def_native(vm, vm->p_byobreq, "respondWithNewView", byobreq_method, 1, 2);
    /* the async iterator: its prototype has next, return and [Symbol.asyncIterator] */
    js_def_native(vm, vm->p_riter, "next", riter_method, 0, 0);
    js_def_native(vm, vm->p_riter, "return", riter_method, 0, 1);
    js_define(vm, vm->p_riter, vm->sym_async_iterator, jv_obj(js_native_new(vm, "[Symbol.asyncIterator]", riter_method, 0, 2)), P_HIDDEN);
    /* WritableStream */
    if (!cls_ctor(vm, "WritableStream", ws_ctor, 0, 0, vm->p_wstream)) return -1;
    if (getter(vm, vm->p_wstream, "locked", ws_method, 0)) return -1;
    js_def_native(vm, vm->p_wstream, "abort", ws_method, 0, 1);
    js_def_native(vm, vm->p_wstream, "close", ws_method, 0, 2);
    js_def_native(vm, vm->p_wstream, "getWriter", ws_method, 0, 3);
    if (!cls_ctor(vm, "WritableStreamDefaultWriter", writer_ctor, 1, 0, vm->p_wwriter)) return -1;
    for (i = 0; i < 3; i++) if (getter(vm, vm->p_wwriter, wrm[i], writer_method, (uint32_t)i)) return -1;
    for (i = 3; i < 7; i++) js_def_native(vm, vm->p_wwriter, wrm[i], writer_method, 0, (uint32_t)i);
    if (!cls_ctor(vm, "WritableStreamDefaultController", illegal, 0, 0, vm->p_wctrl)) return -1;
    if (getter(vm, vm->p_wctrl, "signal", wctrl_method, 1)) return -1;
    js_def_native(vm, vm->p_wctrl, "error", wctrl_method, 0, 0);
    /* TransformStream */
    if (!cls_ctor(vm, "TransformStream", ts_ctor, 0, 0, vm->p_tstream)) return -1;
    if (getter(vm, vm->p_tstream, "readable", ts_get, 0) || getter(vm, vm->p_tstream, "writable", ts_get, 1)) return -1;
    if (!cls_ctor(vm, "TransformStreamDefaultController", illegal, 0, 0, vm->p_tctrl)) return -1;
    if (getter(vm, vm->p_tctrl, "desiredSize", tctrl_method, 0)) return -1;
    js_def_native(vm, vm->p_tctrl, "enqueue", tctrl_method, 0, 1);
    js_def_native(vm, vm->p_tctrl, "error", tctrl_method, 0, 2);
    js_def_native(vm, vm->p_tctrl, "terminate", tctrl_method, 0, 3);
    /* queuing strategies */
    g_size_fn[0] = js_native_new(vm, "size", qs_size_fn, 0, 0);
    g_size_fn[1] = js_native_new(vm, "size", qs_size_fn, 1, 1);
    if (!g_size_fn[0] || !g_size_fn[1]) return -1;
    js_define(vm, vm->p_cqs, KEY(vm, " sizefn"), jv_obj(g_size_fn[0]), P_HIDDEN);   /* keeps it alive */
    js_define(vm, vm->p_bqs, KEY(vm, " sizefn"), jv_obj(g_size_fn[1]), P_HIDDEN);
    if (!cls_ctor(vm, "CountQueuingStrategy", qs_ctor, 1, 0, vm->p_cqs) || !cls_ctor(vm, "ByteLengthQueuingStrategy", qs_ctor, 1, 1, vm->p_bqs))
        return -1;
    if (getter(vm, vm->p_cqs, "highWaterMark", qs_get, 0) || getter(vm, vm->p_cqs, "size", qs_get, 1) ||
        getter(vm, vm->p_bqs, "highWaterMark", qs_get, 2) || getter(vm, vm->p_bqs, "size", qs_get, 3)) return -1;
    /* text streams */
    if (!cls_ctor(vm, "TextEncoderStream", textstream_ctor, 0, 0, vm->p_textencs) ||
        !cls_ctor(vm, "TextDecoderStream", textstream_ctor, 0, 1, vm->p_textdecs)) return -1;
    if (getter(vm, vm->p_textencs, "encoding", textstream_get, 3) || getter(vm, vm->p_textencs, "readable", ts_get, 0) ||
        getter(vm, vm->p_textencs, "writable", ts_get, 1)) return -1;
    if (getter(vm, vm->p_textdecs, "encoding", textstream_get, 0) || getter(vm, vm->p_textdecs, "fatal", textstream_get, 1) ||
        getter(vm, vm->p_textdecs, "ignoreBOM", textstream_get, 2) || getter(vm, vm->p_textdecs, "readable", ts_get, 0) ||
        getter(vm, vm->p_textdecs, "writable", ts_get, 1)) return -1;
    if (!cls_ctor(vm, "CompressionStream", zstream_ctor, 1, 0, vm->p_zcomp) ||
        !cls_ctor(vm, "DecompressionStream", zstream_ctor, 1, 1, vm->p_zdecomp)) return -1;
    if (getter(vm, vm->p_zcomp, "readable", zstream_get, 0) || getter(vm, vm->p_zcomp, "writable", zstream_get, 1) ||
        getter(vm, vm->p_zdecomp, "readable", zstream_get, 2) || getter(vm, vm->p_zdecomp, "writable", zstream_get, 3)) return -1;
    return 0;
}
