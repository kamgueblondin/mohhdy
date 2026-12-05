/* wf_jsblob.c - Lot 150 (US-031): Blob, File, FileReader and blob: URLs
 * for the JavaScript subset.
 *
 * Why: pages build downloads, previews and uploads from Blob and File
 * (new Blob([json], {type}), URL.createObjectURL, FileReader for a
 * preview, fetch(url).then(r => r.blob())); Lot 114 had none of them and
 * Response.arrayBuffer() / blob() were refused.
 *
 * Blob (File API): new Blob(parts, {type}) with strings (as UTF-8, a
 * lone surrogate becomes U+FFFD), BufferSources and other blobs; the
 * type is lowercased and dropped when it holds a character outside
 * U+0020..U+007E. size, type, slice(start, end, contentType) with
 * relative indices, text() (UTF-8, never fatal), arrayBuffer() and
 * bytes() (promises). The bytes live in an ArrayBuffer of the arena
 * (x0), so a blob is collected like any object.
 *
 * File: new File(bits, name, {type, lastModified}); name, lastModified
 * (default: the realm clock) and webkitRelativePath (""); a File is a
 * Blob (instanceof, slice gives a Blob).
 *
 * FileReader: readAsArrayBuffer, readAsBinaryString, readAsText(blob,
 * label) (BOM sniffing, then the label, then UTF-8) and readAsDataURL;
 * readyState, result, error, abort(); the six on* handlers and
 * addEventListener / removeEventListener (once is honoured). As in
 * the spec the read starts with readyState LOADING and its events come
 * later: loadstart, progress (one, loaded == total), load and loadend,
 * with ProgressEvent-like objects. A read while LOADING is an
 * InvalidStateError; abort() cancels the queued events and fires abort
 * and loadend at once.
 *
 * blob: URLs: js_blob_url_create / revoke / lookup back
 * URL.createObjectURL and revokeObjectURL (wf_jsapi.c, page realm) and
 * fetch() / XMLHttpRequest of a blob: URL (wf_jsnet.c).
 *
 * Differences kept (honest, docs/lot150_plan.md): the FileReader events
 * are delivered as one microtask after the call, not as tasks of the
 * file reading task source (a promise reaction queued in the same
 * script runs before them in browsers only when it is queued first);
 * Blob.stream() is a byte stream with one Uint8Array chunk per
 * blob part, as node gives (Lot 152; the part lengths ride on the
 * blob's buffer, see parts_of; wf_jsstream.c); endings: "native"
 * is accepted and leaves line ends as they are (the guest is a Unix).
 *
 * Bounds: a blob is one ArrayBuffer (1 MiB, wf_jstyped.c), at most 256
 * parts per constructor, 64 listeners per reader, 256 live blob: URLs.
 * Freestanding C, no libc. */
#include "wf_jsi.h"

#define BLOB_PARTS 256
#define FR_LISTENERS 64
#define BLOB_URLS 256

static int cslen(const char *s) { int n = 0; while (s[n]) n++; return n; }
#define KEY(vm, s) js_intern((vm), (s), cslen(s))

enum { FR_EMPTY = 0, FR_LOADING = 1, FR_DONE = 2 };
enum { RD_ABUF = 0, RD_BINARY, RD_TEXT, RD_DATAURL };

static uint32_t g_url_count;

/* ---- helpers ---- */

int js_is_blob(js_vm_t *vm, jv v) { return v.t == JT_OBJ && JOBJ(vm, v.a)->cls == JS_CLASS_BLOB; }

uint8_t *js_blob_bytes(js_vm_t *vm, jv v, uint32_t *len, uint32_t *type) {
    js_obj_t *o;
    *len = 0;
    if (type) *type = vm->s_empty;
    if (!js_is_blob(vm, v)) return 0;
    o = JOBJ(vm, v.a);
    if (type) *type = o->x1 ? o->x1 : vm->s_empty;
    return js_buffer_bytes(vm, jv_obj(o->x0), len);
}

/* the type rule of the File API: any char outside U+0020..U+007E gives
 * "", else the ASCII lowercase */
static uint32_t norm_type(js_vm_t *vm, const char *s, int n) {
    char b[256];
    int i;
    if (n > (int)sizeof(b)) return vm->s_empty;
    for (i = 0; i < n; i++) {
        char c = s[i];
        if ((unsigned char)c < 0x20 || (unsigned char)c > 0x7E) return vm->s_empty;
        b[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
    }
    return n ? js_str_new(vm, b, n) : vm->s_empty;
}

static uint32_t type_of_opt(js_vm_t *vm, jv opts) {
    jv t;
    uint32_t s;
    if (opts.t == JT_UNDEF || opts.t == JT_NULL) return vm->s_empty;
    if (opts.t != JT_OBJ) {
        js_throw_err(vm, JE_TYPE, "The provided value is not of type 'BlobPropertyBag'.");
        return 0;
    }
    t = js_get_c(vm, opts, "type");
    if (vm->ctl) return 0;
    if (t.t == JT_UNDEF) return vm->s_empty;
    s = js_to_string(vm, t);
    if (vm->ctl) return 0;
    return norm_type(vm, JSTR(vm, s)->s, (int)JSTR(vm, s)->len);
}

uint32_t js_blob_new(js_vm_t *vm, const uint8_t *d, uint32_t n, const char *type, int tl) {
    uint32_t b, o, len, i;
    uint8_t *p;
    b = js_abuf_new(vm, n);
    if (!b) return 0;
    o = js_obj_new(vm, JS_CLASS_BLOB, vm->p_blob);
    if (!o) return 0;
    p = js_buffer_bytes(vm, jv_obj(b), &len);
    for (i = 0; i < n && p; i++) p[i] = d[i];
    JOBJ(vm, o)->x0 = b;
    JOBJ(vm, o)->x1 = type ? norm_type(vm, type, tl) : vm->s_empty;
    JOBJ(vm, o)->x2 = 0;
    return o;
}

/* Lot 151: a File of the bytes of a blob (shared: blobs are immutable)
 * with a name and a type string ref (FormData entries, multipart
 * parts); lastModified is now; 0 after a throw */
uint32_t js_file_new(js_vm_t *vm, jv blob, uint32_t name, uint32_t type) {
    uint32_t o, rec;
    if (!js_is_blob(vm, blob)) return 0;
    rec = js_obj_new(vm, JS_CLASS_OBJECT, 0);
    if (!rec) return 0;
    js_define(vm, rec, KEY(vm, "name"), jv_str(name), P_DEFAULT);
    js_define(vm, rec, KEY(vm, "lastModified"), jv_num(jf_from_u64(((uint64_t)vm->date_now_hi << 32) | vm->date_now_lo)), P_DEFAULT);
    o = js_obj_new(vm, JS_CLASS_BLOB, vm->p_file);
    if (!o) return 0;
    JOBJ(vm, o)->x0 = JOBJ(vm, blob.a)->x0;
    JOBJ(vm, o)->x1 = type ? type : vm->s_empty;
    JOBJ(vm, o)->x2 = rec;
    return o;
}

/* Lot 153: structuredClone of a Blob or File: a new object over the
 * same bytes (blobs are immutable), the same type, name and
 * lastModified (a File keeps the File prototype); 0 after a throw */
uint32_t js_blob_clone(js_vm_t *vm, uint32_t b) {
    js_obj_t *src = JOBJ(vm, b);
    uint32_t o = js_obj_new(vm, JS_CLASS_BLOB, src->x2 ? vm->p_file : vm->p_blob);
    if (!o) return 0;
    JOBJ(vm, o)->x0 = JOBJ(vm, b)->x0;
    JOBJ(vm, o)->x1 = JOBJ(vm, b)->x1;
    JOBJ(vm, o)->x2 = JOBJ(vm, b)->x2;
    return o;
}

/* Lot 151: the name of a File, 0 for a plain Blob */
uint32_t js_file_name(js_vm_t *vm, jv v) {
    jv n;
    if (!js_is_blob(vm, v) || !JOBJ(vm, v.a)->x2) return 0;
    n = js_get_c(vm, jv_obj(JOBJ(vm, v.a)->x2), "name");
    return n.t == JT_STR ? n.a : 0;
}

/* Lot 152: the byte lengths of a blob's parts, for Blob.stream (one
 * chunk per part, as node gives): an array of numbers kept in the x2 of
 * the blob's ArrayBuffer (no script reaches that buffer), 0 for one
 * part. Nested blobs give their own parts; empty parts are left out;
 * at most PARTS_MAX entries (the rest joins the last one). */
#define PARTS_MAX 1024u

static uint32_t parts_of(js_vm_t *vm, jv blob) {
    uint32_t b = JOBJ(vm, blob.a)->x0;
    return b && JOBJ(vm, b)->cls == JS_CLASS_ABUF ? JOBJ(vm, b)->x2 : 0;
}

static void parts_push(js_vm_t *vm, uint32_t list, uint32_t len) {
    uint32_t n = JOBJ(vm, list)->alen;
    if (!len) return;
    if (n >= PARTS_MAX) {
        js_array_set(vm, list, n - 1, jv_int(js_to_int32(vm, js_array_get(vm, list, n - 1)) + (int32_t)len));
        return;
    }
    js_array_push(vm, list, jv_int((int32_t)len));
}

/* keep list on the buffer b when it has two parts or more */
static void parts_attach(js_vm_t *vm, uint32_t b, uint32_t list) {
    if (b && list && JOBJ(vm, list)->alen > 1) JOBJ(vm, b)->x2 = list;
}

/* the parts of [a, z) of a blob with the part list src */
static uint32_t parts_slice(js_vm_t *vm, uint32_t src, uint32_t a, uint32_t z) {
    uint32_t list, i, n, at = 0;
    if (!src || z <= a) return 0;
    list = js_array_new(vm, 4);
    if (!list) return 0;
    n = JOBJ(vm, src)->alen;
    for (i = 0; i < n && at < z; i++) {
        uint32_t pl = (uint32_t)js_to_int32(vm, js_array_get(vm, src, i)), s0 = at, s1 = at + pl;
        at = s1;
        if (s1 <= a) continue;
        if (s0 < a) s0 = a;
        if (s1 > z) s1 = z;
        parts_push(vm, list, s1 - s0);
    }
    return list;
}

/* the bytes of the parts (strings as UTF-8, BufferSources, blobs) into
 * a new ArrayBuffer; 0 after a throw */
static uint32_t gather(js_vm_t *vm, jv parts, const char *who) {
    uint32_t arr = 0, n, i, total = 0, b, len, at = 0;
    uint8_t *dst;
    if (parts.t == JT_UNDEF) return js_abuf_new(vm, 0);
    if (parts.t != JT_OBJ) {
        char m[120];
        int k = 0, j;
        const char *a = "Failed to construct '", *z = "': The provided value cannot be converted to a sequence.";
        for (j = 0; a[j]; j++) m[k++] = a[j];
        for (j = 0; who[j]; j++) m[k++] = who[j];
        for (j = 0; z[j]; j++) m[k++] = z[j];
        m[k] = 0;
        js_throw_err(vm, JE_TYPE, m);
        return 0;
    }
    js_iter_values(vm, parts, &arr);
    if (vm->ctl || !arr) return 0;
    n = JOBJ(vm, arr)->alen;
    if (n > BLOB_PARTS) {
        js_throw_err(vm, JE_RANGE, "Blob: too many parts (the guest keeps 256)");
        return 0;
    }
    /* strings become their UTF-8 here, once (a part's toString runs once) */
    for (i = 0; i < n; i++) {
        jv v = js_array_get(vm, arr, i);
        if (js_is_blob(vm, v) || js_is_buffer_source(vm, v)) continue;
        if (v.t != JT_STR) {
            uint32_t s = js_to_string(vm, v);
            if (vm->ctl) return 0;
            js_array_set(vm, arr, i, jv_str(s));
        }
    }
    for (i = 0; i < n; i++) {
        jv v = js_array_get(vm, arr, i);
        if (js_is_blob(vm, v)) js_blob_bytes(vm, v, &len, 0);
        else if (js_is_buffer_source(vm, v)) js_buffer_bytes(vm, v, &len);
        else len = js_text_utf8(vm, v.a, 0, 0);
        total += len;
        if (total > (1u << 20)) break;
    }
    b = js_abuf_new(vm, total);
    if (!b) return 0;
    {
        /* Lot 152: the part lengths (Blob.stream chunks) */
        uint32_t list = js_array_new(vm, n ? n : 1u), sum = 0;
        if (!list) return 0;
        for (i = 0; i < n && sum < total; i++) {
            jv v = js_array_get(vm, arr, i);
            uint32_t sub = js_is_blob(vm, v) ? parts_of(vm, v) : 0, k;
            if (js_is_blob(vm, v)) js_blob_bytes(vm, v, &len, 0);
            else if (js_is_buffer_source(vm, v)) js_buffer_bytes(vm, v, &len);
            else len = js_text_utf8(vm, v.a, 0, 0);
            if (len > total - sum) len = total - sum;
            if (sub) {
                uint32_t left = len;
                for (k = 0; k < JOBJ(vm, sub)->alen && left; k++) {
                    uint32_t pl = (uint32_t)js_to_int32(vm, js_array_get(vm, sub, k));
                    if (pl > left) pl = left;
                    parts_push(vm, list, pl);
                    left -= pl;
                }
            } else parts_push(vm, list, len);
            sum += len;
        }
        parts_attach(vm, b, list);
    }
    dst = js_buffer_bytes(vm, jv_obj(b), &len);
    for (i = 0; i < n && at < total; i++) {
        jv v = js_array_get(vm, arr, i);
        uint8_t *src;
        uint32_t k;
        if (js_is_blob(vm, v) || js_is_buffer_source(vm, v)) {
            src = js_is_blob(vm, v) ? js_blob_bytes(vm, v, &len, 0) : js_buffer_bytes(vm, v, &len);
            for (k = 0; k < len && at < total; k++) dst[at++] = src[k];
        } else {
            at += js_text_utf8(vm, v.a, dst + at, total - at);
        }
    }
    return b;
}

/* ---- Blob and File ---- */

static jv blob_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t o, b, t, rec = 0;
    (void)thisv;
    if (!vm->in_new && !vm->super_this)
        return js_throw_err(vm, JE_TYPE, m ? "Failed to construct 'File': Please use the 'new' operator, this DOM object constructor cannot be called as a function."
                                           : "Failed to construct 'Blob': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    if (m && argc < 2) {
        char msg[96];
        const char *a = "Failed to construct 'File': 2 arguments required, but only ";
        int k = 0, j;
        for (j = 0; a[j]; j++) msg[k++] = a[j];
        msg[k++] = (char)('0' + argc);
        for (a = " present."; *a; a++) msg[k++] = *a;
        msg[k] = 0;
        return js_throw_err(vm, JE_TYPE, msg);
    }
    b = gather(vm, JARG(0), m ? "File" : "Blob");
    if (!b) return jv_undef();
    t = type_of_opt(vm, m ? JARG(2) : JARG(1));
    if (!t) return jv_undef();
    if (m) {        /* File: the name and lastModified */
        jv opts = JARG(2), lm = jv_undef();
        uint32_t name = js_to_string(vm, argv[1]);
        jf64 when;
        if (vm->ctl) return jv_undef();
        if (opts.t == JT_OBJ) {
            lm = js_get_c(vm, opts, "lastModified");
            if (vm->ctl) return jv_undef();
        }
        if (lm.t != JT_UNDEF) {
            when = js_to_integer(vm, lm);
            if (vm->ctl) return jv_undef();
        } else when = jf_from_u64(((uint64_t)vm->date_now_hi << 32) | vm->date_now_lo);
        rec = js_obj_new(vm, JS_CLASS_OBJECT, 0);
        if (!rec) return jv_undef();
        js_define(vm, rec, KEY(vm, "name"), jv_str(name), P_DEFAULT);
        js_define(vm, rec, KEY(vm, "lastModified"), jv_num(when), P_DEFAULT);
    }
    o = js_obj_new(vm, JS_CLASS_BLOB, vm->super_this ? JOBJ(vm, vm->super_this)->proto : (m ? vm->p_file : vm->p_blob));
    if (!o) return jv_undef();
    JOBJ(vm, o)->x0 = b;
    JOBJ(vm, o)->x1 = t;
    JOBJ(vm, o)->x2 = rec;
    return jv_obj(o);
}

/* the getters: size 0, type 1, name 2, lastModified 3, webkitRelativePath 4 */
static jv blob_get(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t len, rec;
    (void)argv; (void)argc;
    if (!js_is_blob(vm, thisv) || (m >= 2 && !JOBJ(vm, thisv.a)->x2)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    if (m == 0) { js_blob_bytes(vm, thisv, &len, 0); return jv_num(jf_from_u32(len)); }
    if (m == 1) return jv_str(JOBJ(vm, thisv.a)->x1 ? JOBJ(vm, thisv.a)->x1 : vm->s_empty);
    if (m == 4) return jv_str(vm->s_empty);
    rec = JOBJ(vm, thisv.a)->x2;
    return js_get_c(vm, jv_obj(rec), m == 2 ? "name" : "lastModified");
}

static int64_t rel(js_vm_t *vm, jv v, int64_t len, int64_t dflt) {
    jf64 n;
    int64_t k;
    if (v.t == JT_UNDEF) return dflt;
    n = js_to_integer(vm, v);
    if (vm->ctl) return 0;
    if (!jf_to_i64(n, &k)) k = jf_signbit(n) ? -len - 1 : len + 1;      /* the infinities */
    if (k < 0) { k += len; return k < 0 ? 0 : k; }
    return k > len ? len : k;
}

/* slice 0, text 1, arrayBuffer 2, bytes 3 */
static jv blob_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t len, p, i;
    uint8_t *d;
    if (!js_is_blob(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    d = js_blob_bytes(vm, thisv, &len, 0);
    if (m == 0) {
        int64_t a = rel(vm, JARG(0), len, 0), b;
        uint32_t t = vm->s_empty, o;
        if (vm->ctl) return jv_undef();
        b = rel(vm, JARG(1), len, len);
        if (vm->ctl) return jv_undef();
        if (b < a) b = a;
        if (argc > 2 && argv[2].t != JT_UNDEF) {
            uint32_t s = js_to_string(vm, argv[2]);
            if (vm->ctl) return jv_undef();
            t = norm_type(vm, JSTR(vm, s)->s, (int)JSTR(vm, s)->len);
        }
        o = js_blob_new(vm, d ? d + a : (const uint8_t *)"", (uint32_t)(b - a), 0, 0);
        if (!o) return jv_undef();
        JOBJ(vm, o)->x1 = t;
        parts_attach(vm, JOBJ(vm, o)->x0, parts_slice(vm, parts_of(vm, thisv), (uint32_t)a, (uint32_t)b));
        return jv_obj(o);
    }
    if (m == 4) {                                   /* Lot 151: stream() */
        uint32_t st = js_rstream_of_bytes(vm, jv_obj(JOBJ(vm, thisv.a)->x0));
        return st ? jv_obj(st) : jv_undef();
    }
    p = js_promise_new(vm);
    if (!p) return jv_undef();
    if (m == 1) {
        uint32_t s = js_text_decode(vm, d ? d : (const uint8_t *)"", len, 0, 0);
        if (!s) return jv_undef();
        js_promise_resolve(vm, p, jv_str(s));
    } else {
        uint32_t o = m == 2 ? js_abuf_new(vm, len) : js_typed_new(vm, JS_TA_UINT8, len), cap;
        uint8_t *q;
        if (!o) {
            jv e = vm->exc;
            vm->ctl = 0;
            js_promise_reject(vm, p, e);
            return jv_obj(p);
        }
        q = js_buffer_bytes(vm, jv_obj(o), &cap);
        d = js_blob_bytes(vm, thisv, &len, 0);
        for (i = 0; i < len && q; i++) q[i] = d[i];
        js_promise_resolve(vm, p, jv_obj(o));
    }
    return jv_obj(p);
}

/* ---- FileReader ---- */

static const char *const k_events[6] = { "loadstart", "progress", "load", "abort", "error", "loadend" };
static const char *const k_on[6] = { "onloadstart", "onprogress", "onload", "onabort", "onerror", "onloadend" };
static const char *const k_read_names[4] = { "readAsArrayBuffer", "readAsBinaryString", "readAsText", "readAsDataURL" };

static int is_reader(js_vm_t *vm, jv v) { return v.t == JT_OBJ && JOBJ(vm, v.a)->cls == JS_CLASS_FREADER; }
static jv rec_get(js_vm_t *vm, jv r, const char *k) { return js_get_c(vm, jv_obj(JOBJ(vm, r.a)->x2), k); }
static void rec_set(js_vm_t *vm, jv r, const char *k, jv v) { js_put(vm, jv_obj(JOBJ(vm, r.a)->x2), KEY(vm, k), v); }

static jv freader_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t o, rec, l;
    int i;
    (void)thisv; (void)argv; (void)argc; (void)m;
    if (!vm->in_new && !vm->super_this)
        return js_throw_err(vm, JE_TYPE, "Failed to construct 'FileReader': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    o = js_obj_new(vm, JS_CLASS_FREADER, vm->super_this ? JOBJ(vm, vm->super_this)->proto : vm->p_freader);
    rec = js_obj_new(vm, JS_CLASS_OBJECT, 0);
    l = js_array_new(vm, 4);
    if (!o || !rec || !l) return jv_undef();
    js_define(vm, rec, KEY(vm, "result"), jv_null(), P_DEFAULT);
    js_define(vm, rec, KEY(vm, "error"), jv_null(), P_DEFAULT);
    js_define(vm, rec, KEY(vm, "l"), jv_obj(l), P_DEFAULT);
    for (i = 0; i < 6; i++) js_define(vm, rec, KEY(vm, k_on[i]), jv_null(), P_DEFAULT);
    JOBJ(vm, o)->x0 = FR_EMPTY;
    JOBJ(vm, o)->x1 = 0;
    JOBJ(vm, o)->x2 = rec;
    return jv_obj(o);
}

/* log an exception of a handler and go on, as browsers report it */
static void report(js_vm_t *vm) {
    char b[200];
    int n;
    jv e;
    if (vm->ctl != CTL_THROW) return;
    e = vm->exc;
    vm->ctl = CTL_NONE;
    n = js_display(vm, e, b, (int)sizeof(b) - 1, 1);
    if (vm->ctl) { vm->ctl = CTL_NONE; n = 0; }
    js_log_put(vm, "error: Uncaught ", 16);
    js_log_put(vm, b, n);
    js_log_put(vm, "\n", 1);
}

static void fire(js_vm_t *vm, jv r, int ev, uint32_t loaded, uint32_t total) {
    uint32_t e = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_progress), snap, n, i;
    jv h, l, a[1];
    if (!e || vm->ctl) return;
    js_define(vm, e, KEY(vm, "type"), jv_str(KEY(vm, k_events[ev])), P_DEFAULT);
    js_define(vm, e, KEY(vm, "target"), r, P_DEFAULT);
    js_define(vm, e, KEY(vm, "currentTarget"), r, P_DEFAULT);
    js_define(vm, e, KEY(vm, "lengthComputable"), jv_bool(1), P_DEFAULT);
    js_define(vm, e, KEY(vm, "loaded"), jv_num(jf_from_u32(loaded)), P_DEFAULT);
    js_define(vm, e, KEY(vm, "total"), jv_num(jf_from_u32(total)), P_DEFAULT);
    a[0] = jv_obj(e);
    l = rec_get(vm, r, "l");
    if (l.t != JT_OBJ) return;
    n = JOBJ(vm, l.a)->alen;
    snap = js_array_new(vm, n ? n : 1u);           /* listeners added by a listener wait for the next event */
    if (!snap) return;
    for (i = 0; i < n; i++) js_array_push(vm, snap, js_array_get(vm, l.a, i));
    for (i = 0; i < n && !vm->ctl; i++) {
        jv ent = js_array_get(vm, snap, i), fn, once;
        uint32_t k, live;
        int still = 0;
        if (ent.t != JT_OBJ || js_array_get(vm, ent.a, 0).a != KEY(vm, k_events[ev])) continue;
        live = rec_get(vm, r, "l").a;
        for (k = 0; k < JOBJ(vm, live)->alen; k++) if (js_array_get(vm, live, k).a == ent.a) still = 1;
        if (!still) continue;                       /* removed by an earlier listener */
        fn = js_array_get(vm, ent.a, 1);
        once = js_array_get(vm, ent.a, 2);
        if (js_truthy(vm, once)) {
            for (k = 0; k < JOBJ(vm, live)->alen; k++)
                if (js_array_get(vm, live, k).a == ent.a) {
                    uint32_t q;
                    for (q = k; q + 1 < JOBJ(vm, live)->alen; q++) js_array_set(vm, live, q, js_array_get(vm, live, q + 1));
                    js_array_set_len(vm, live, JOBJ(vm, live)->alen - 1);
                    break;
                }
        }
        if (fn.t == JT_STR) {                       /* the on* handler, at the place it was first set */
            h = rec_get(vm, r, k_on[ev]);
            if (!vm->ctl && js_is_callable(vm, h)) js_call(vm, h, r, a, 1);
        } else if (js_is_callable(vm, fn)) js_call(vm, fn, r, a, 1);
        else if (fn.t == JT_OBJ) {
            jv he = js_get_c(vm, fn, "handleEvent");
            if (!vm->ctl && js_is_callable(vm, he)) js_call(vm, he, fn, a, 1);
        }
        report(vm);
    }
}

static const char k_b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static jv read_result(js_vm_t *vm, jv blob, int mode, uint32_t label) {
    uint32_t len, i, o, cap;
    uint8_t *d = js_blob_bytes(vm, blob, &len, 0), *q;
    js_sb_t b;
    if (mode == RD_ABUF) {
        o = js_abuf_new(vm, len);
        if (!o) return jv_undef();
        q = js_buffer_bytes(vm, jv_obj(o), &cap);
        d = js_blob_bytes(vm, blob, &len, 0);
        for (i = 0; i < len && q; i++) q[i] = d[i];
        return jv_obj(o);
    }
    if (mode == RD_TEXT) {
        o = js_text_decode(vm, d ? d : (const uint8_t *)"", len, label ? JSTR(vm, label)->s : 0, label ? (int)JSTR(vm, label)->len : 0);
        return o ? jv_str(o) : jv_undef();
    }
    js_sb_init(vm, &b);
    if (mode == RD_BINARY) {
        for (i = 0; i < len; i++) {
            uint8_t c = d[i];
            if (c < 0x80) js_sb_ch(vm, &b, (char)c);
            else { js_sb_ch(vm, &b, (char)(0xC0 | (c >> 6))); js_sb_ch(vm, &b, (char)(0x80 | (c & 63u))); }
            d = js_blob_bytes(vm, blob, &len, 0);       /* the buffer never moves; read again for clarity */
        }
        return jv_str(js_sb_finish(vm, &b));
    }
    {   /* data:[type];base64,... */
        uint32_t t = JOBJ(vm, blob.a)->x1;
        js_sb_put(vm, &b, "data:", 5);
        if (t && JSTR(vm, t)->len) js_sb_put(vm, &b, JSTR(vm, t)->s, (int)JSTR(vm, t)->len);
        else js_sb_put(vm, &b, "application/octet-stream", 24);
        js_sb_put(vm, &b, ";base64,", 8);
        d = js_blob_bytes(vm, blob, &len, 0);
        for (i = 0; i + 2 < len; i += 3) {
            uint32_t v = ((uint32_t)d[i] << 16) | ((uint32_t)d[i + 1] << 8) | d[i + 2];
            js_sb_ch(vm, &b, k_b64[v >> 18]); js_sb_ch(vm, &b, k_b64[(v >> 12) & 63u]);
            js_sb_ch(vm, &b, k_b64[(v >> 6) & 63u]); js_sb_ch(vm, &b, k_b64[v & 63u]);
            d = js_blob_bytes(vm, blob, &len, 0);
        }
        if (len - i == 1) {
            uint32_t v = (uint32_t)d[i] << 16;
            js_sb_ch(vm, &b, k_b64[v >> 18]); js_sb_ch(vm, &b, k_b64[(v >> 12) & 63u]); js_sb_put(vm, &b, "==", 2);
        } else if (len - i == 2) {
            uint32_t v = ((uint32_t)d[i] << 16) | ((uint32_t)d[i + 1] << 8);
            js_sb_ch(vm, &b, k_b64[v >> 18]); js_sb_ch(vm, &b, k_b64[(v >> 12) & 63u]);
            js_sb_ch(vm, &b, k_b64[(v >> 6) & 63u]); js_sb_ch(vm, &b, '=');
        }
        return jv_str(js_sb_finish(vm, &b));
    }
}

/* remove r from the pending list; 1 when it was there */
static int unpend(js_vm_t *vm, uint32_t r) {
    uint32_t l = vm->fr_pending, n, k, q;
    if (!l) return 0;
    n = JOBJ(vm, l)->alen;
    for (k = 0; k < n; k++)
        if (js_array_get(vm, l, k).a == r) {
            for (q = k; q + 1 < n; q++) js_array_set(vm, l, q, js_array_get(vm, l, q + 1));
            js_array_set_len(vm, l, JOBJ(vm, l)->alen - 1);
            return 1;
        }
    return 0;
}

/* the queued part of a read: magic is the reader (kept alive by
 * vm->fr_pending until this runs or abort() drops it) */
static jv fr_task(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    jv r = jv_obj(m), blob, res;
    uint32_t len, label;
    int mode;
    (void)thisv; (void)argv; (void)argc;
    if (!unpend(vm, m)) return jv_undef();          /* aborted, or a new read took over */
    blob = rec_get(vm, r, "blob");
    mode = js_to_int32(vm, rec_get(vm, r, "mode"));
    label = rec_get(vm, r, "label").t == JT_STR ? rec_get(vm, r, "label").a : 0;
    if (vm->ctl || !js_is_blob(vm, blob)) return jv_undef();
    js_blob_bytes(vm, blob, &len, 0);
    fire(vm, r, 0, 0, len);
    if (JOBJ(vm, m)->x0 != FR_LOADING) return jv_undef();      /* abort() in loadstart */
    fire(vm, r, 1, len, len);
    if (JOBJ(vm, m)->x0 != FR_LOADING) return jv_undef();
    res = read_result(vm, blob, mode, label);
    if (vm->ctl == CTL_THROW) {                     /* out of memory: the error path */
        jv e = vm->exc;
        vm->ctl = CTL_NONE;
        JOBJ(vm, m)->x0 = FR_DONE;
        rec_set(vm, r, "error", e);
        fire(vm, r, 4, 0, len);
        if (JOBJ(vm, m)->x0 != FR_LOADING) fire(vm, r, 5, 0, len);
        return jv_undef();
    }
    JOBJ(vm, m)->x0 = FR_DONE;
    rec_set(vm, r, "result", res);
    rec_set(vm, r, "blob", jv_null());
    fire(vm, r, 2, len, len);
    if (JOBJ(vm, m)->x0 != FR_LOADING) fire(vm, r, 5, len, len);
    return jv_undef();
}

/* readAs* 0..3, abort 4, addEventListener 5, removeEventListener 6 */
static jv freader_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    char msg[160];
    if (!is_reader(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    if (m <= 3) {
        jv blob = JARG(0);
        uint32_t f;
        int k = 0, j;
        const char *a = "Failed to execute '";
        for (j = 0; a[j]; j++) msg[k++] = a[j];
        for (j = 0; k_read_names[m][j]; j++) msg[k++] = k_read_names[m][j];
        if (!js_is_blob(vm, blob)) {
            for (a = "' on 'FileReader': parameter 1 is not of type 'Blob'."; *a; a++) msg[k++] = *a;
            msg[k] = 0;
            return js_throw_err(vm, JE_TYPE, msg);
        }
        if (JOBJ(vm, thisv.a)->x0 == FR_LOADING) {
            for (a = "' on 'FileReader': The object is already busy reading Blobs."; *a; a++) msg[k++] = *a;
            msg[k] = 0;
            return js_throw_dom(vm, msg, "InvalidStateError", 11);
        }
        rec_set(vm, thisv, "blob", blob);
        rec_set(vm, thisv, "mode", jv_int((int32_t)m));
        if (m == RD_TEXT && argc > 1 && argv[1].t != JT_UNDEF) {
            uint32_t s = js_to_string(vm, argv[1]);
            if (vm->ctl) return jv_undef();
            rec_set(vm, thisv, "label", jv_str(s));
        } else rec_set(vm, thisv, "label", jv_undef());
        rec_set(vm, thisv, "result", jv_null());
        rec_set(vm, thisv, "error", jv_null());
        JOBJ(vm, thisv.a)->x0 = FR_LOADING;
        JOBJ(vm, thisv.a)->x1++;
        unpend(vm, thisv.a);
        f = js_native_new(vm, "", fr_task, 0, thisv.a);
        if (!f || !js_array_push(vm, vm->fr_pending, thisv) || js_queue_microtask(vm, jv_obj(f)) != 0) return jv_undef();
        return jv_undef();
    }
    if (m == 4) {
        if (JOBJ(vm, thisv.a)->x0 != FR_LOADING) {
            rec_set(vm, thisv, "result", jv_null());
            return jv_undef();
        }
        JOBJ(vm, thisv.a)->x0 = FR_DONE;
        JOBJ(vm, thisv.a)->x1++;
        unpend(vm, thisv.a);
        rec_set(vm, thisv, "result", jv_null());
        rec_set(vm, thisv, "blob", jv_null());
        fire(vm, thisv, 3, 0, 0);
        if (JOBJ(vm, thisv.a)->x0 != FR_LOADING) fire(vm, thisv, 5, 0, 0);
        return jv_undef();
    }
    {   /* the listener list: [type, callback, once] entries */
        jv l = rec_get(vm, thisv, "l"), fn = JARG(1), opt = JARG(2);
        uint32_t type, n, k, ent;
        int once = 0;
        if (argc < 2) return js_throw_err(vm, JE_TYPE, m == 5 ? "Failed to execute 'addEventListener' on 'EventTarget': 2 arguments required."
                                                              : "Failed to execute 'removeEventListener' on 'EventTarget': 2 arguments required.");
        type = js_to_string(vm, argv[0]);
        if (vm->ctl) return jv_undef();
        type = js_intern_str(vm, type);
        if (fn.t != JT_OBJ || l.t != JT_OBJ) return jv_undef();
        if (m == 5 && opt.t == JT_OBJ) {
            once = js_truthy(vm, js_get_c(vm, opt, "once"));
            if (vm->ctl) return jv_undef();
        }
        n = JOBJ(vm, l.a)->alen;
        for (k = 0; k < n; k++) {
            jv e = js_array_get(vm, l.a, k);
            if (e.t == JT_OBJ && js_array_get(vm, e.a, 0).a == type && js_array_get(vm, e.a, 1).a == fn.a) break;
        }
        if (m == 6) {
            if (k < n) {
                uint32_t q;
                for (q = k; q + 1 < n; q++) js_array_set(vm, l.a, q, js_array_get(vm, l.a, q + 1));
                js_array_set_len(vm, l.a, JOBJ(vm, l.a)->alen - 1);
            }
            return jv_undef();
        }
        if (k < n) return jv_undef();               /* the same pair again: ignored */
        if (n >= FR_LISTENERS) return js_throw_err(vm, JE_RANGE, "FileReader: too many listeners (the guest keeps 64)");
        ent = js_array_new(vm, 3);
        if (!ent) return jv_undef();
        js_array_push(vm, ent, jv_str(type));
        js_array_push(vm, ent, fn);
        js_array_push(vm, ent, jv_bool(once));
        js_array_push(vm, l.a, jv_obj(ent));
        return jv_undef();
    }
}

/* readyState 0, result 1, error 2; the on* handlers 10..15 (get) and
 * 20..25 (set) */
static jv freader_acc(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    if (!is_reader(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    if (m == 0) return jv_int((int32_t)JOBJ(vm, thisv.a)->x0);
    if (m == 1) return rec_get(vm, thisv, "result");
    if (m == 2) return rec_get(vm, thisv, "error");
    if (m >= 10 && m < 16) return rec_get(vm, thisv, k_on[m - 10]);
    if (m >= 20 && m < 26) {
        /* an event handler takes its place among the listeners when it
         * goes from null to a value, and leaves when set back to null
         * (HTML, event handler attributes) */
        jv v = JARG(0), old = rec_get(vm, thisv, k_on[m - 20]), l = rec_get(vm, thisv, "l");
        int ev = (int)m - 20, on = js_is_callable(vm, v) || v.t == JT_OBJ;
        uint32_t k, n;
        if (vm->ctl || l.t != JT_OBJ) return jv_undef();
        n = JOBJ(vm, l.a)->alen;
        if (on && old.t == JT_NULL) {
            uint32_t ent = js_array_new(vm, 3);
            if (n >= FR_LISTENERS) return js_throw_err(vm, JE_RANGE, "FileReader: too many listeners (the guest keeps 64)");
            if (!ent) return jv_undef();
            js_array_push(vm, ent, jv_str(KEY(vm, k_events[ev])));
            js_array_push(vm, ent, jv_str(KEY(vm, k_on[ev])));
            js_array_push(vm, ent, jv_bool(0));
            js_array_push(vm, l.a, jv_obj(ent));
        } else if (!on && old.t != JT_NULL) {
            for (k = 0; k < n; k++) {
                jv e = js_array_get(vm, l.a, k);
                if (e.t == JT_OBJ && js_array_get(vm, e.a, 1).t == JT_STR && js_array_get(vm, e.a, 0).a == KEY(vm, k_events[ev])) {
                    uint32_t q;
                    for (q = k; q + 1 < n; q++) js_array_set(vm, l.a, q, js_array_get(vm, l.a, q + 1));
                    js_array_set_len(vm, l.a, n - 1);
                    break;
                }
            }
        }
        rec_set(vm, thisv, k_on[ev], on ? v : jv_null());
        return jv_undef();
    }
    (void)argc;
    return jv_undef();
}

/* ---- blob: URLs ---- */

uint32_t js_blob_url_create(js_vm_t *vm, jv blob, const char *origin) {
    static const char hx[] = "0123456789abcdef";
    uint8_t r[16];
    char s[300];
    int k = 0, i;
    uint32_t url;
    if (!js_is_blob(vm, blob)) {
        js_throw_err(vm, JE_TYPE, "Failed to execute 'createObjectURL' on 'URL': Overload resolution failed.");
        return 0;
    }
    if (g_url_count >= BLOB_URLS) {
        js_throw_err(vm, JE_RANGE, "URL.createObjectURL: too many live blob URLs (the guest keeps 256)");
        return 0;
    }
    js_crypto_random(vm, r, 16);
    r[6] = (uint8_t)((r[6] & 0x0F) | 0x40);
    r[8] = (uint8_t)((r[8] & 0x3F) | 0x80);
    for (i = 0; "blob:"[i]; i++) s[k++] = "blob:"[i];
    if (origin && origin[0]) for (i = 0; origin[i] && k < 240; i++) s[k++] = origin[i];
    else for (i = 0; "null"[i]; i++) s[k++] = "null"[i];
    s[k++] = '/';
    for (i = 0; i < 16; i++) {
        if (i == 4 || i == 6 || i == 8 || i == 10) s[k++] = '-';
        s[k++] = hx[r[i] >> 4];
        s[k++] = hx[r[i] & 15];
    }
    url = js_intern(vm, s, k);
    if (!url || !js_define(vm, vm->blob_urls, url, blob, P_DEFAULT)) return 0;
    g_url_count++;
    return url;
}

void js_blob_url_revoke(js_vm_t *vm, jv url) {
    uint32_t s;
    if (url.t != JT_STR) return;
    s = js_intern_str(vm, url.a);
    if (js_get(vm, jv_obj(vm->blob_urls), s).t == JT_UNDEF) return;
    if (js_delete_own(vm, vm->blob_urls, s) && g_url_count) g_url_count--;
}

int js_blob_url_lookup(js_vm_t *vm, uint32_t url, jv *blob) {
    uint32_t s = js_intern_str(vm, url), n = JSTR(vm, url)->len, i;
    jv b;
    for (i = 0; i < n && JSTR(vm, url)->s[i] != '#'; i++) {}
    if (i < n) s = js_intern(vm, JSTR(vm, url)->s, (int)i);     /* the fragment is not part of the key */
    b = js_get(vm, jv_obj(vm->blob_urls), s);
    if (vm->ctl || !js_is_blob(vm, b)) { vm->ctl = 0; return 0; }
    *blob = b;
    return 1;
}

/* ---- the realm ---- */

static int getter(js_vm_t *vm, uint32_t proto, const char *name, js_native_fn fn, uint32_t m) {
    uint32_t g = js_native_new(vm, name, fn, 0, m);
    return g && js_define_accessor(vm, proto, KEY(vm, name), g, 0, P_CONF | P_ENUM) ? 0 : -1;
}

static uint32_t ctor(js_vm_t *vm, const char *name, js_native_fn fn, int nargs, uint32_t m, uint32_t proto) {
    uint32_t c = js_native_new(vm, name, fn, nargs, m);
    if (!c) return 0;
    js_define(vm, c, vm->s_prototype, jv_obj(proto), 0);
    js_define(vm, proto, vm->s_constructor, jv_obj(c), P_HIDDEN);
    js_define(vm, proto, vm->sym_to_string_tag, jv_str(KEY(vm, name)), P_CONF);
    js_define(vm, vm->global, KEY(vm, name), jv_obj(c), P_HIDDEN);
    return c;
}

int js_blob_init(js_vm_t *vm) {
    uint32_t c;
    int i;
    g_url_count = 0;
    vm->p_blob = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    vm->p_file = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_blob);
    vm->p_freader = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    vm->p_progress = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    vm->fr_pending = js_array_new(vm, 4);
    vm->blob_urls = js_obj_new(vm, JS_CLASS_OBJECT, 0);
    if (!vm->p_blob || !vm->p_file || !vm->p_freader || !vm->p_progress || !vm->fr_pending || !vm->blob_urls) return -1;
    if (!ctor(vm, "Blob", blob_ctor, 0, 0, vm->p_blob) || !ctor(vm, "File", blob_ctor, 2, 1, vm->p_file)) return -1;
    if (getter(vm, vm->p_blob, "size", blob_get, 0) || getter(vm, vm->p_blob, "type", blob_get, 1) ||
        getter(vm, vm->p_file, "name", blob_get, 2) || getter(vm, vm->p_file, "lastModified", blob_get, 3) ||
        getter(vm, vm->p_file, "webkitRelativePath", blob_get, 4)) return -1;
    js_def_native(vm, vm->p_blob, "slice", blob_method, 0, 0);
    js_def_native(vm, vm->p_blob, "text", blob_method, 0, 1);
    js_def_native(vm, vm->p_blob, "arrayBuffer", blob_method, 0, 2);
    js_def_native(vm, vm->p_blob, "bytes", blob_method, 0, 3);
    js_def_native(vm, vm->p_blob, "stream", blob_method, 0, 4);
    c = ctor(vm, "FileReader", freader_ctor, 0, 0, vm->p_freader);
    if (!c) return -1;
    {
        static const char *const st[3] = { "EMPTY", "LOADING", "DONE" };
        for (i = 0; i < 3; i++) {
            js_define(vm, c, KEY(vm, st[i]), jv_int(i), P_ENUM);
            js_define(vm, vm->p_freader, KEY(vm, st[i]), jv_int(i), P_ENUM);
        }
    }
    for (i = 0; i < 4; i++) js_def_native(vm, vm->p_freader, k_read_names[i], freader_method, 1, (uint32_t)i);
    js_def_native(vm, vm->p_freader, "abort", freader_method, 0, 4);
    js_def_native(vm, vm->p_freader, "addEventListener", freader_method, 2, 5);
    js_def_native(vm, vm->p_freader, "removeEventListener", freader_method, 2, 6);
    if (getter(vm, vm->p_freader, "readyState", freader_acc, 0) || getter(vm, vm->p_freader, "result", freader_acc, 1) ||
        getter(vm, vm->p_freader, "error", freader_acc, 2)) return -1;
    for (i = 0; i < 6; i++) {
        uint32_t g = js_native_new(vm, k_on[i], freader_acc, 0, 10u + (uint32_t)i);
        uint32_t s = js_native_new(vm, k_on[i], freader_acc, 1, 20u + (uint32_t)i);
        if (!g || !s || !js_define_accessor(vm, vm->p_freader, KEY(vm, k_on[i]), g, s, P_CONF | P_ENUM)) return -1;
    }
    js_define(vm, vm->p_progress, vm->sym_to_string_tag, jv_str(KEY(vm, "ProgressEvent")), P_CONF);
    return 0;
}
