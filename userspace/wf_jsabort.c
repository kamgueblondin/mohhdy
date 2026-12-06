/* wf_jsabort.c - Lot 153 (US-031): AbortController, AbortSignal and
 * DOMException in the engine itself.
 *
 * Why: Lot 114 put AbortController in the page runtime (wf_jsapi.c) as a
 * plain object with hidden properties, good enough for fetch(url,
 * {signal}). Streams need more: pipeTo(dest, {signal}) and
 * WritableStreamDefaultController.signal are abort signals that run
 * internal steps ("abort algorithms" in the DOM Standard) before any
 * listener, and AbortSignal.any() follows sources that abort later.
 * The streams live in the engine (wf_jsstream.c, also used without a
 * page), so the signal moved here with a real internal model.
 *
 * What is here, after the DOM Standard 3.1-3.2 and WebIDL 2.8:
 * - DOMException(message, name): name, message, code (the legacy table),
 *   the 25 constants on the constructor and the prototype,
 *   [object DOMException].
 * - AbortController: signal, abort(reason).
 * - AbortSignal: aborted, reason, onabort (accessors on the prototype),
 *   throwIfAborted(), addEventListener / removeEventListener with
 *   {once, signal} and the capture flag as the key, dispatchEvent(event)
 *   for any event type; AbortSignal.abort(reason), AbortSignal.timeout(ms)
 *   (a TimeoutError through the page timers; without a page the timer
 *   never fires) and AbortSignal.any(signals) with dependent signals: a
 *   dependent signal keeps the non-dependent sources, each source keeps
 *   its dependents, and "signal abort" sets every dependent's reason
 *   before any event runs, as the standard orders it.
 * - The internal API for the engine: js_signal_new, js_signal_is,
 *   js_signal_aborted, js_signal_add / js_signal_remove (an abort
 *   algorithm is a callable run with the reason before the events),
 *   js_signal_abort.
 *
 * Model: a signal is a JS_CLASS_ASIGNAL object whose x0 is a slots array
 * (AS_*), so the collector sees every reference. The dependent and
 * source lists of the standard are weak; here they are strong arrays
 * (a dependent signal lives as long as one of its sources). The default
 * reason is a DOMException AbortError "signal is aborted without reason"
 * (the browser message; node says "This operation was aborted").
 *
 * Bounds: at most 256 listeners and 256 abort algorithms per signal, at
 * most 256 sources in AbortSignal.any. Freestanding C, no libc. */
#include "wf_jsi.h"

#define AS_MAXL 256u

static int alen(const char *s) { int n = 0; while (s[n]) n++; return n; }
#define KEY(vm, s) js_intern((vm), (s), alen(s))

enum { AS_ABORTED, AS_REASON, AS_LISTENERS, AS_ONABORT, AS_ALGS, AS_SOURCES, AS_DEPS, AS_DEPENDENT, AS_TIMER, AS_N };
/* a listener: [type, callback, capture, once, removed] */
enum { LI_TYPE, LI_CB, LI_CAPTURE, LI_ONCE, LI_REMOVED, LI_N };

static uint32_t g_p_domexc;     /* kept on the vm too, see js_abort_gc */

/* ================= DOMException ================= */

static const struct { const char *name, *cname; int code; } k_codes[] = {
    { "IndexSizeError", "INDEX_SIZE_ERR", 1 },
    { 0, "DOMSTRING_SIZE_ERR", 2 },
    { "HierarchyRequestError", "HIERARCHY_REQUEST_ERR", 3 },
    { "WrongDocumentError", "WRONG_DOCUMENT_ERR", 4 },
    { "InvalidCharacterError", "INVALID_CHARACTER_ERR", 5 },
    { 0, "NO_DATA_ALLOWED_ERR", 6 },
    { "NoModificationAllowedError", "NO_MODIFICATION_ALLOWED_ERR", 7 },
    { "NotFoundError", "NOT_FOUND_ERR", 8 },
    { "NotSupportedError", "NOT_SUPPORTED_ERR", 9 },
    { "InUseAttributeError", "INUSE_ATTRIBUTE_ERR", 10 },
    { "InvalidStateError", "INVALID_STATE_ERR", 11 },
    { "SyntaxError", "SYNTAX_ERR", 12 },
    { "InvalidModificationError", "INVALID_MODIFICATION_ERR", 13 },
    { "NamespaceError", "NAMESPACE_ERR", 14 },
    { "InvalidAccessError", "INVALID_ACCESS_ERR", 15 },
    { 0, "VALIDATION_ERR", 16 },
    { "TypeMismatchError", "TYPE_MISMATCH_ERR", 17 },
    { "SecurityError", "SECURITY_ERR", 18 },
    { "NetworkError", "NETWORK_ERR", 19 },
    { "AbortError", "ABORT_ERR", 20 },
    { "URLMismatchError", "URL_MISMATCH_ERR", 21 },
    { "QuotaExceededError", "QUOTA_EXCEEDED_ERR", 22 },
    { "TimeoutError", "TIMEOUT_ERR", 23 },
    { "InvalidNodeTypeError", "INVALID_NODE_TYPE_ERR", 24 },
    { "DataCloneError", "DATA_CLONE_ERR", 25 },
    { 0, 0, 0 }
};

static int str_is(js_vm_t *vm, uint32_t s, const char *c) {
    const js_str_t *p = JSTR(vm, s);
    uint32_t i;
    for (i = 0; i < p->len; i++) if (!c[i] || (uint8_t)p->s[i] != (uint8_t)c[i]) return 0;
    return c[i] == 0;
}

int js_domexc_code(js_vm_t *vm, uint32_t name) {
    int i;
    for (i = 0; k_codes[i].cname; i++)
        if (k_codes[i].name && str_is(vm, name, k_codes[i].name)) return k_codes[i].code;
    return 0;
}

uint32_t js_domexc_new(js_vm_t *vm, uint32_t msg, uint32_t name) {
    uint32_t e = js_obj_new(vm, JS_CLASS_ERROR, g_p_domexc ? g_p_domexc : vm->p_err[JE_ERROR]);
    if (!e) return 0;
    js_define(vm, e, vm->s_message, jv_str(msg ? msg : vm->s_empty), P_HIDDEN);
    js_define(vm, e, vm->s_name, jv_str(name), P_HIDDEN);
    js_define_c(vm, e, "code", jv_int(js_domexc_code(vm, name)), P_HIDDEN);
    return e;
}

uint32_t js_domexc_c(js_vm_t *vm, const char *msg, const char *name) {
    return js_domexc_new(vm, js_str_c(vm, msg), js_str_c(vm, name));
}

static jv domexc_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    uint32_t msg = vm->s_empty, name, e;
    (void)thisv; (void)magic;
    if (!vm->in_new && !vm->super_this) return js_throw_err(vm, JE_TYPE, "Failed to construct 'DOMException': Please use the 'new' operator");
    if (argc > 0 && argv[0].t != JT_UNDEF) { msg = js_to_string(vm, argv[0]); JCK(vm); }
    if (argc > 1 && argv[1].t != JT_UNDEF) { name = js_to_string(vm, argv[1]); JCK(vm); }
    else name = js_str_c(vm, "Error");
    e = js_domexc_new(vm, msg, name);
    if (!e) return jv_undef();
    if (vm->super_this) { JOBJ(vm, e)->proto = JOBJ(vm, vm->super_this)->proto; vm->super_this = 0; }
    return jv_obj(e);
}

/* ================= node's "Received ..." ================= */

/* throw a TypeError: pre followed by node's description of v ("type
 * number (5)", "an instance of Object", "undefined", "type string ('x')") */
jv js_throw_received(js_vm_t *vm, const char *pre, jv v) {
    js_sb_t b;
    js_sb_init(vm, &b);
    js_sb_put(vm, &b, pre, alen(pre));
    if (v.t == JT_UNDEF) js_sb_put(vm, &b, "undefined", 9);
    else if (v.t == JT_NULL) js_sb_put(vm, &b, "null", 4);
    else if (v.t == JT_OBJ) {
        jv ctor = js_get_c(vm, v, "constructor"), nm = jv_undef();
        if (!vm->ctl && ctor.t == JT_OBJ) nm = js_get_c(vm, ctor, "name");
        vm->ctl = CTL_NONE;
        vm->exc = jv_undef();
        if (js_is_callable(vm, v)) {
            nm = js_get_c(vm, v, "name");
            vm->ctl = CTL_NONE;
            js_sb_put(vm, &b, "function ", 9);
            if (nm.t == JT_STR) js_sb_str(vm, &b, nm.a);
        } else {
            js_sb_put(vm, &b, "an instance of ", 15);
            if (nm.t == JT_STR && JSTR(vm, nm.a)->len) js_sb_str(vm, &b, nm.a);
            else js_sb_put(vm, &b, "Object", 6);
        }
    } else {
        uint32_t t = js_typeof(vm, v), str = js_to_string(vm, v);
        if (vm->ctl) { vm->ctl = CTL_NONE; vm->exc = jv_undef(); str = 0; }
        js_sb_put(vm, &b, "type ", 5);
        js_sb_str(vm, &b, t);
        js_sb_put(vm, &b, " (", 2);
        if (v.t == JT_STR) js_sb_ch(vm, &b, '\'');
        if (str) {
            if (JSTR(vm, str)->len > 28) {
                js_sb_put(vm, &b, (const char *)JSTR(vm, str)->s, 25);
                js_sb_put(vm, &b, "...", 3);
            } else js_sb_str(vm, &b, str);
        }
        if (v.t == JT_STR) js_sb_ch(vm, &b, '\'');
        js_sb_ch(vm, &b, ')');
    }
    return js_throw(vm, jv_obj(js_error_new(vm, JE_TYPE, js_sb_finish(vm, &b))));
}

/* ================= slots ================= */

static jv G(js_vm_t *vm, uint32_t o, int i) { return js_array_get(vm, JOBJ(vm, o)->x0, (uint32_t)i); }
static void S(js_vm_t *vm, uint32_t o, int i, jv v) { js_array_set(vm, JOBJ(vm, o)->x0, (uint32_t)i, v); }
static uint32_t GO(js_vm_t *vm, uint32_t o, int i) { jv v = G(vm, o, i); return v.t == JT_OBJ ? v.a : 0; }
static int GB(js_vm_t *vm, uint32_t o, int i) { jv v = G(vm, o, i); return v.t == JT_BOOL ? (int)v.a : 0; }

static uint32_t arr_len(js_vm_t *vm, uint32_t a) { return a ? JOBJ(vm, a)->alen : 0; }

static void arr_remove(js_vm_t *vm, uint32_t a, uint32_t i) {
    uint32_t n = JOBJ(vm, a)->alen, k;
    for (k = i; k + 1 < n; k++) js_array_set(vm, a, k, js_array_get(vm, a, k + 1));
    js_array_set_len(vm, a, n - 1);
}

int js_signal_is(js_vm_t *vm, jv v) { return v.t == JT_OBJ && JOBJ(vm, v.a)->cls == JS_CLASS_ASIGNAL; }

uint32_t js_signal_new(js_vm_t *vm) {
    uint32_t s = js_obj_new(vm, JS_CLASS_ASIGNAL, vm->p_asignal), a, l, al, src, dep;
    int i;
    if (!s) return 0;
    a = js_array_new(vm, AS_N);
    if (!a) return 0;
    for (i = 0; i < AS_N; i++) js_array_push(vm, a, jv_undef());
    JOBJ(vm, s)->x0 = a;
    l = js_array_new(vm, 2);
    al = js_array_new(vm, 2);
    src = js_array_new(vm, 0);
    dep = js_array_new(vm, 0);
    if (!l || !al || !src || !dep) return 0;
    S(vm, s, AS_ABORTED, jv_bool(0));
    S(vm, s, AS_LISTENERS, jv_obj(l));
    S(vm, s, AS_ONABORT, jv_null());
    S(vm, s, AS_ALGS, jv_obj(al));
    S(vm, s, AS_SOURCES, jv_obj(src));
    S(vm, s, AS_DEPS, jv_obj(dep));
    S(vm, s, AS_DEPENDENT, jv_bool(0));
    return s;
}

int js_signal_aborted(js_vm_t *vm, jv sig, jv *reason) {
    if (!js_signal_is(vm, sig) || !GB(vm, sig.a, AS_ABORTED)) return 0;
    if (reason) *reason = G(vm, sig.a, AS_REASON);
    return 1;
}

/* add an abort algorithm (a callable, called with the reason); 0, or -1
 * when the bound is reached (a RangeError is pending) */
int js_signal_add(js_vm_t *vm, uint32_t s, jv fn) {
    uint32_t al = GO(vm, s, AS_ALGS);
    if (GB(vm, s, AS_ABORTED)) return 0;
    if (arr_len(vm, al) >= AS_MAXL) {
        js_throw_err(vm, JE_RANGE, "too many abort algorithms on one AbortSignal (the guest keeps 256)");
        return -1;
    }
    js_array_push(vm, al, fn);
    return 0;
}

void js_signal_remove(js_vm_t *vm, uint32_t s, jv fn) {
    uint32_t al = GO(vm, s, AS_ALGS), i, n = arr_len(vm, al);
    for (i = 0; i < n; i++)
        if (js_strict_eq(vm, js_array_get(vm, al, i), fn)) { arr_remove(vm, al, i); return; }
}

/* ================= events and EventTarget ================= */

/* the listener list of a target: a signal's slot, else the hidden " evl"
 * property (any object: new EventTarget(), a subclass instance) */
static uint32_t et_list(js_vm_t *vm, uint32_t t, int create) {
    jv v;
    uint32_t l;
    if (JOBJ(vm, t)->cls == JS_CLASS_ASIGNAL) return GO(vm, t, AS_LISTENERS);
    v = js_get(vm, jv_obj(t), KEY(vm, " evl"));
    if (vm->ctl) return 0;
    if (v.t == JT_OBJ) return v.a;
    if (!create) return 0;
    l = js_array_new(vm, 2);
    if (!l) return 0;
    js_define(vm, t, KEY(vm, " evl"), jv_obj(l), P_HIDDEN);
    return l;
}

static int et_ok(js_vm_t *vm, jv t) {
    jv v;
    if (js_signal_is(vm, t)) return 1;
    if (t.t != JT_OBJ) return 0;
    if (JOBJ(vm, t.a)->cls == JS_CLASS_ETARGET) return 1;
    v = js_get(vm, t, KEY(vm, " evl"));
    if (vm->ctl) { vm->ctl = CTL_NONE; vm->exc = jv_undef(); return 0; }
    return v.t == JT_OBJ;
}

/* an Event made here (trusted events of a signal, new Event in the engine
 * realm): the page realm's Event.prototype when there is one */
static uint32_t event_make(js_vm_t *vm, uint32_t proto, uint32_t type, int bubbles, int cancelable, int composed, int trusted) {
    uint32_t ev = js_obj_new(vm, JS_CLASS_OBJECT, proto ? proto : vm->p_object);
    if (!ev) return 0;
    js_define_c(vm, ev, "type", jv_str(type), P_DEFAULT);
    js_define_c(vm, ev, "target", jv_null(), P_DEFAULT);
    js_define_c(vm, ev, "currentTarget", jv_null(), P_DEFAULT);
    js_define_c(vm, ev, "srcElement", jv_null(), P_DEFAULT);
    js_define_c(vm, ev, "isTrusted", jv_bool(trusted), P_DEFAULT);
    js_define_c(vm, ev, "bubbles", jv_bool(bubbles), P_DEFAULT);
    js_define_c(vm, ev, "cancelable", jv_bool(cancelable), P_DEFAULT);
    js_define_c(vm, ev, "composed", jv_bool(composed), P_DEFAULT);
    js_define_c(vm, ev, "defaultPrevented", jv_bool(0), P_DEFAULT);
    js_define_c(vm, ev, "returnValue", jv_bool(1), P_DEFAULT);
    js_define_c(vm, ev, "cancelBubble", jv_bool(0), P_DEFAULT);
    js_define_c(vm, ev, "eventPhase", jv_int(0), P_DEFAULT);
    js_define_c(vm, ev, "timeStamp", jv_int(0), P_DEFAULT);
    return ev;
}

static uint32_t event_proto(js_vm_t *vm) {
    jv ctor, proto = jv_undef();
    int ctl = vm->ctl;
    jv exc = vm->exc;
    ctor = js_get_c(vm, jv_obj(vm->global), "Event");
    if (!vm->ctl && ctor.t == JT_OBJ) proto = js_get_c(vm, ctor, "prototype");
    vm->ctl = ctl;
    vm->exc = exc;
    return proto.t == JT_OBJ ? proto.a : vm->p_event;
}

/* report an exception of a listener (the event loop does this) and go on */
static void report_listener_error(js_vm_t *vm) {
    jv e;
    uint32_t m;
    if (vm->ctl != CTL_THROW) return;
    e = vm->exc;
    vm->ctl = CTL_NONE;
    vm->exc = jv_undef();
    m = js_to_string(vm, e);
    if (vm->ctl) { vm->ctl = CTL_NONE; vm->exc = jv_undef(); return; }
    js_log_put(vm, "Uncaught ", 9);
    js_log_put(vm, (const char *)JSTR(vm, m)->s, (int)JSTR(vm, m)->len);
    js_log_put(vm, "\n", 1);
}

static void put_c(js_vm_t *vm, uint32_t o, const char *k, jv v) {
    int ctl = vm->ctl;
    js_put(vm, jv_obj(o), KEY(vm, k), v);
    if (!ctl && vm->ctl) { vm->ctl = CTL_NONE; vm->exc = jv_undef(); }
}

static void list_drop(js_vm_t *vm, uint32_t l, uint32_t li) {
    uint32_t k, m = arr_len(vm, l);
    js_array_set(vm, li, LI_REMOVED, jv_bool(1));
    for (k = 0; k < m; k++) if (js_array_get(vm, l, k).a == li) { arr_remove(vm, l, k); break; }
}

/* dispatch at a target (no tree: the target phase only): the listeners of
 * the type in order, the ones added during the dispatch not run, a once
 * listener removed before its call, stopImmediatePropagation honoured */
static void et_dispatch(js_vm_t *vm, uint32_t t, uint32_t ev, uint32_t type) {
    uint32_t l = et_list(vm, t, 0), snap, i, n = arr_len(vm, l);
    jv a = jv_obj(ev);
    put_c(vm, ev, "target", jv_obj(t));
    put_c(vm, ev, "srcElement", jv_obj(t));
    put_c(vm, ev, "currentTarget", jv_obj(t));
    put_c(vm, ev, "eventPhase", jv_int(2));
    snap = js_array_new(vm, n ? n : 1);
    if (!snap) return;
    for (i = 0; i < n; i++) js_array_push(vm, snap, js_array_get(vm, l, i));
    for (i = 0; i < n && vm->ctl != CTL_ABORT; i++) {
        uint32_t li = js_array_get(vm, snap, i).a;
        jv cb, imm;
        if (js_truthy(vm, js_array_get(vm, li, LI_REMOVED))) continue;
        if (js_str_cmp(vm, js_array_get(vm, li, LI_TYPE).a, type) != 0) continue;
        imm = js_get_c(vm, a, "__imm");
        if (vm->ctl) { vm->ctl = CTL_NONE; vm->exc = jv_undef(); imm = jv_undef(); }
        if (js_truthy(vm, imm)) break;      /* stopImmediatePropagation (the page Event uses the same key) */
        if (js_truthy(vm, js_array_get(vm, li, LI_ONCE))) list_drop(vm, l, li);
        cb = js_array_get(vm, li, LI_CB);
        if (js_is_callable(vm, cb)) js_call(vm, cb, jv_obj(t), &a, 1);
        else if (jv_is_obj(cb)) {
            jv h = js_get_c(vm, cb, "handleEvent");
            if (!vm->ctl && js_is_callable(vm, h)) js_call(vm, h, cb, &a, 1);
            else if (!vm->ctl) js_throw_err(vm, JE_TYPE, "'handleEvent' property of event listener should be a function");
        }
        report_listener_error(vm);
    }
    put_c(vm, ev, "currentTarget", jv_null());
    put_c(vm, ev, "eventPhase", jv_int(0));
}

/* fire a trusted event of type at s */
static void fire(js_vm_t *vm, uint32_t s, const char *type) {
    uint32_t t = js_str_c(vm, type), ev = t ? event_make(vm, event_proto(vm), t, 0, 0, 0, 1) : 0;
    if (!ev) return;
    et_dispatch(vm, s, ev, t);
}

/* the onabort handler: a listener record kept in AS_ONABORT and in the list */
static jv onabort_get(js_vm_t *vm, uint32_t s) {
    uint32_t li = GO(vm, s, AS_ONABORT);
    return li ? js_array_get(vm, li, LI_CB) : jv_null();
}

static void onabort_set(js_vm_t *vm, uint32_t s, jv fn) {
    uint32_t li = GO(vm, s, AS_ONABORT), l = GO(vm, s, AS_LISTENERS);
    if (!js_is_callable(vm, fn) && !jv_is_obj(fn)) fn = jv_null();
    if (fn.t == JT_NULL) {
        if (li) {
            uint32_t k, m = arr_len(vm, l);
            js_array_set(vm, li, LI_REMOVED, jv_bool(1));
            for (k = 0; k < m; k++) if (js_array_get(vm, l, k).a == li) { arr_remove(vm, l, k); break; }
            S(vm, s, AS_ONABORT, jv_null());
        }
        return;
    }
    if (li) { js_array_set(vm, li, LI_CB, fn); return; }   /* same place in the list */
    li = js_array_new(vm, LI_N);
    if (!li) return;
    js_array_push(vm, li, jv_str(js_str_c(vm, "abort")));
    js_array_push(vm, li, fn);
    js_array_push(vm, li, jv_bool(0));
    js_array_push(vm, li, jv_bool(0));
    js_array_push(vm, li, jv_bool(0));
    js_array_push(vm, l, jv_obj(li));
    S(vm, s, AS_ONABORT, jv_obj(li));
}

/* ================= signal abort ================= */

/* run the abort steps: the algorithms (then emptied), then the event */
static void abort_steps(js_vm_t *vm, uint32_t s) {
    uint32_t al = GO(vm, s, AS_ALGS), n = arr_len(vm, al), i, copy = js_array_new(vm, n ? n : 1);
    jv r = G(vm, s, AS_REASON);
    if (!copy) return;
    for (i = 0; i < n; i++) js_array_push(vm, copy, js_array_get(vm, al, i));
    js_array_set_len(vm, al, 0);
    for (i = 0; i < n && vm->ctl != CTL_ABORT; i++) {
        jv f = js_array_get(vm, copy, i);
        if (js_is_callable(vm, f)) js_call(vm, f, jv_undef(), &r, 1);
        report_listener_error(vm);
    }
    fire(vm, s, "abort");
}

static jv default_reason(js_vm_t *vm) {
    uint32_t e = js_domexc_c(vm, "signal is aborted without reason", "AbortError");
    return e ? jv_obj(e) : jv_undef();
}

/* signal abort (DOM 3.2): s, then its dependents, reasons first */
void js_signal_abort(js_vm_t *vm, uint32_t s, jv reason) {
    uint32_t deps, todo, i, n;
    if (GB(vm, s, AS_ABORTED)) return;
    if (reason.t == JT_UNDEF) reason = default_reason(vm);
    S(vm, s, AS_ABORTED, jv_bool(1));
    S(vm, s, AS_REASON, reason);
    deps = GO(vm, s, AS_DEPS);
    n = arr_len(vm, deps);
    todo = js_array_new(vm, n ? n : 1);
    if (!todo) return;
    for (i = 0; i < n; i++) {
        uint32_t d = js_array_get(vm, deps, i).a;
        if (GB(vm, d, AS_ABORTED)) continue;
        S(vm, d, AS_ABORTED, jv_bool(1));
        S(vm, d, AS_REASON, reason);
        js_array_push(vm, todo, jv_obj(d));
    }
    abort_steps(vm, s);
    n = arr_len(vm, todo);
    for (i = 0; i < n; i++) abort_steps(vm, js_array_get(vm, todo, i).a);
}

/* ================= AbortSignal ================= */

static jv not_signal(js_vm_t *vm) { return js_throw_err(vm, JE_TYPE, "Value of \"this\" must be of type AbortSignal"); }

static jv listener_remove(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t rec);

/* aborted 0, reason 1, onabort get 2, onabort set 3, throwIfAborted 4 */
static jv signal_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t s;
    if (!js_signal_is(vm, thisv)) return not_signal(vm);
    s = thisv.a;
    switch (m) {
    case 0: return jv_bool(GB(vm, s, AS_ABORTED));
    case 1: return G(vm, s, AS_REASON);
    case 2: return onabort_get(vm, s);
    case 3: onabort_set(vm, s, JARG(0)); return jv_undef();
    case 4:
        if (GB(vm, s, AS_ABORTED)) return js_throw(vm, G(vm, s, AS_REASON));
        return jv_undef();
    default: return jv_undef();
    }
}

/* the remove algorithm of {signal} (magic: the record [target, listener]) */
static jv listener_remove(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t rec) {
    (void)thisv; (void)argv; (void)argc;
    if (!rec) return jv_undef();
    list_drop(vm, js_array_get(vm, rec, 0).a, js_array_get(vm, rec, 1).a);
    return jv_undef();
}

/* the timeout task: [signal] */
static jv timeout_fire(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    jv s = JARG(0);
    uint32_t e;
    (void)thisv; (void)m;
    if (!js_signal_is(vm, s)) return jv_undef();
    e = js_domexc_c(vm, "signal timed out", "TimeoutError");
    js_signal_abort(vm, s.a, e ? jv_obj(e) : jv_undef());
    return jv_undef();
}

/* AbortSignal() 0 (refused), abort 1, timeout 2, any 3 */
static jv signal_static(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t s;
    (void)thisv;
    if (m == 0) return js_throw_err(vm, JE_TYPE, "Illegal constructor");
    if (m == 1) {
        s = js_signal_new(vm);
        if (!s) return jv_undef();
        js_signal_abort(vm, s, JARG(0));
        return jv_obj(s);
    }
    if (m == 2) {
        jv d = JARG(0);
        jf64 ms;
        uint32_t f;
        if (!jv_is_num(d)) return js_throw_err(vm, JE_TYPE, "The \"delay\" argument must be of type number.");
        ms = jv_f64(d);
        if (jf_isnan(ms) || jf_lt(ms, jf_from_i32(0)) || jf_lt(jf_from_u32(4294967295u), ms)) {
            js_sb_t b;
            static const char pre[] = "The value of \"delay\" is out of range. It must be >= 0 && <= 4294967295. Received ";
            js_sb_init(vm, &b);
            js_sb_put(vm, &b, pre, (int)sizeof(pre) - 1);
            js_sb_str(vm, &b, js_to_string(vm, d));
            return js_throw(vm, jv_obj(js_error_new(vm, JE_RANGE, js_sb_finish(vm, &b))));
        }
        s = js_signal_new(vm);
        if (!s) return jv_undef();
        f = js_native_new(vm, "", timeout_fire, 1, 0);
        if (!f) return jv_undef();
        S(vm, s, AS_TIMER, jv_obj(f));
        if (vm->timer_hook) vm->timer_hook(vm, jv_obj(f), jv_obj(s), jf_to_u32(jf_trunc(ms)));
        return jv_obj(s);
    }
    {   /* any: create a dependent abort signal */
        jv list = JARG(0), r;
        uint32_t i, n, src, k, m2;
        if (!jv_is_obj(list) || !js_is_array(vm, list)) {
            uint32_t arr = 0;
            jv it = jv_is_obj(list) ? js_get(vm, list, vm->sym_iterator) : jv_undef();
            JCK(vm);
            if (!js_is_callable(vm, it)) return js_throw_err(vm, JE_TYPE, "signals cannot be converted to sequence.");
            js_iter_values(vm, list, &arr);
            JCK(vm);
            if (!arr) return jv_undef();
            list = jv_obj(arr);
        }
        n = JOBJ(vm, list.a)->alen;
        if (n > AS_MAXL) return js_throw_err(vm, JE_RANGE, "AbortSignal.any: too many signals (the guest keeps 256)");
        for (i = 0; i < n; i++) {
            if (!js_signal_is(vm, js_array_get(vm, list.a, i))) {
                char msg[64];
                int p = 0, q;
                const char *a = "signals[";
                char d[12];
                uint32_t v = i;
                int dn = 0;
                while (*a) msg[p++] = *a++;
                do { d[dn++] = (char)('0' + v % 10); v /= 10; } while (v);
                while (dn) msg[p++] = d[--dn];
                a = "] is not of type AbortSignal.";
                for (q = 0; a[q]; q++) msg[p++] = a[q];
                msg[p] = 0;
                return js_throw_err(vm, JE_TYPE, msg);
            }
        }
        s = js_signal_new(vm);
        if (!s) return jv_undef();
        for (i = 0; i < n; i++) {
            if (js_signal_aborted(vm, js_array_get(vm, list.a, i), &r)) {
                S(vm, s, AS_ABORTED, jv_bool(1));
                S(vm, s, AS_REASON, r);
                return jv_obj(s);
            }
        }
        S(vm, s, AS_DEPENDENT, jv_bool(1));
        src = GO(vm, s, AS_SOURCES);
        for (i = 0; i < n; i++) {
            uint32_t x = js_array_get(vm, list.a, i).a;
            if (!GB(vm, x, AS_DEPENDENT)) {
                js_array_push(vm, src, jv_obj(x));
                js_array_push(vm, GO(vm, x, AS_DEPS), jv_obj(s));
            } else {
                uint32_t xs = GO(vm, x, AS_SOURCES);
                m2 = arr_len(vm, xs);
                for (k = 0; k < m2; k++) {
                    uint32_t y = js_array_get(vm, xs, k).a, j, dup = 0;
                    for (j = 0; j < arr_len(vm, src); j++) if (js_array_get(vm, src, j).a == y) dup = 1;
                    if (dup) continue;
                    js_array_push(vm, src, jv_obj(y));
                    js_array_push(vm, GO(vm, y, AS_DEPS), jv_obj(s));
                }
            }
        }
        return jv_obj(s);
    }
}


/* ================= EventTarget, Event, CustomEvent ================= */

/* new EventTarget() 0, addEventListener 1, removeEventListener 2, dispatchEvent 3 */
static jv et_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t t, l, type, i, n;
    if (m == 0) {
        uint32_t o;
        if (!vm->in_new && !vm->super_this) return js_throw_err(vm, JE_TYPE, "Class constructor EventTarget cannot be invoked without 'new'");
        if (vm->super_this) {
            o = vm->super_this;
            vm->super_this = 0;
        } else {
            o = js_obj_new(vm, JS_CLASS_ETARGET, vm->p_etarget);
            if (!o) return jv_undef();
        }
        if (!et_list(vm, o, 1)) return jv_undef();
        return jv_obj(o);
    }
    if (thisv.t == JT_UNDEF || thisv.t == JT_NULL) thisv = jv_obj(vm->global);    /* addEventListener(...) on the global */
    if (!et_ok(vm, thisv) && !(thisv.t == JT_OBJ && thisv.a == vm->global))
        return js_throw_err(vm, JE_TYPE, "Value of \"this\" must be of type EventTarget");
    t = thisv.a;
    if (m == 3) {
        jv ev = JARG(0), ty;
        if (!jv_is_obj(ev) || js_get_c(vm, ev, "type").t != JT_STR) {
            js_sb_t b;
            static const char pre[] = "The \"event\" argument must be an instance of Event. Received ";
            JCK(vm);
            js_sb_init(vm, &b);
            js_sb_put(vm, &b, pre, (int)sizeof(pre) - 1);
            if (jv_is_obj(ev)) js_sb_put(vm, &b, "an instance of Object", 21);
            else {
                js_sb_put(vm, &b, "type ", 5);
                js_sb_str(vm, &b, js_typeof(vm, ev));
                if (ev.t != JT_UNDEF && ev.t != JT_NULL) {
                    js_sb_put(vm, &b, " (", 2);
                    js_sb_str(vm, &b, js_to_string(vm, ev));
                    js_sb_put(vm, &b, ")", 1);
                }
            }
            return js_throw(vm, jv_obj(js_error_new(vm, JE_TYPE, js_sb_finish(vm, &b))));
        }
        ty = js_get_c(vm, ev, "type");
        JCK(vm);
        put_c(vm, ev.a, "isTrusted", jv_bool(0));
        put_c(vm, ev.a, "__imm", jv_bool(0));
        et_dispatch(vm, t, ev.a, ty.a);
        JCK(vm);
        return jv_bool(!js_truthy(vm, js_get_c(vm, ev, "defaultPrevented")));
    }
    {
        int capture = 0, once = 0;
        jv cb = JARG(1), opt = JARG(2), osig = jv_undef();
        if (argc < 2) {
            if (argc < 1) return js_throw_err(vm, JE_TYPE, "The \"type\" argument must be specified");
            return js_throw_err(vm, JE_TYPE, "The \"listener\" argument must be specified");
        }
        type = js_to_string(vm, argv[0]);
        JCK(vm);
        if (opt.t == JT_OBJ) {
            jv v = js_get_c(vm, opt, "capture");
            JCK(vm);
            capture = js_truthy(vm, v);
            if (m == 1) {
                v = js_get_c(vm, opt, "once");
                JCK(vm);
                once = js_truthy(vm, v);
                osig = js_get_c(vm, opt, "signal");
                JCK(vm);
                if (osig.t != JT_UNDEF && !js_signal_is(vm, osig))
                    return js_throw_err(vm, JE_TYPE, "The \"options.signal\" property must be an instance of AbortSignal.");
            }
        } else capture = js_truthy(vm, opt);
        if (!jv_is_obj(cb)) return jv_undef();       /* a null listener: nothing */
        l = et_list(vm, t, 1);
        if (!l) return jv_undef();
        n = arr_len(vm, l);
        for (i = 0; i < n; i++) {
            uint32_t li = js_array_get(vm, l, i).a;
            if (JOBJ(vm, t)->cls == JS_CLASS_ASIGNAL && li == GO(vm, t, AS_ONABORT)) continue;
            if (js_str_cmp(vm, js_array_get(vm, li, LI_TYPE).a, type) == 0 &&
                js_strict_eq(vm, js_array_get(vm, li, LI_CB), cb) &&
                js_truthy(vm, js_array_get(vm, li, LI_CAPTURE)) == capture) {
                if (m == 2) list_drop(vm, l, li);
                return jv_undef();
            }
        }
        if (m == 2) return jv_undef();
        if (js_signal_aborted(vm, osig, 0)) return jv_undef();   /* the option signal is aborted: not added */
        if (n >= AS_MAXL) return js_throw_err(vm, JE_RANGE, "too many listeners on one EventTarget (the guest keeps 256)");
        {
            uint32_t li = js_array_new(vm, LI_N);
            if (!li) return jv_undef();
            js_array_push(vm, li, jv_str(type));
            js_array_push(vm, li, cb);
            js_array_push(vm, li, jv_bool(capture));
            js_array_push(vm, li, jv_bool(once));
            js_array_push(vm, li, jv_bool(0));
            js_array_push(vm, l, jv_obj(li));
            if (js_signal_is(vm, osig)) {
                /* the option signal removes it: an algorithm on the record [list, listener] */
                uint32_t rec = js_array_new(vm, 2), f;
                if (!rec) return jv_undef();
                js_array_push(vm, rec, jv_obj(l));
                js_array_push(vm, rec, jv_obj(li));
                f = js_native_new(vm, "", listener_remove, 1, rec);
                if (!f) return jv_undef();
                js_signal_add(vm, osig.a, jv_obj(f));
            }
        }
        return jv_undef();
    }
}

/* new Event 0, new CustomEvent 1, preventDefault 2, stopPropagation 3,
 * stopImmediatePropagation 4, composedPath 5, initEvent 6 */
static jv event_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    if (m <= 1) {
        uint32_t type, ev;
        int b = 0, c = 0, cm = 0;
        jv opt = JARG(1), d = jv_null();
        if (!vm->in_new && !vm->super_this)
            return js_throw_err(vm, JE_TYPE, m ? "Class constructor CustomEvent cannot be invoked without 'new'"
                                               : "Class constructor Event cannot be invoked without 'new'");
        if (argc < 1) return js_throw_err(vm, JE_TYPE, "The \"type\" argument must be specified");
        type = js_to_string(vm, argv[0]);
        JCK(vm);
        if (opt.t == JT_OBJ) {
            jv v = js_get_c(vm, opt, "bubbles"); JCK(vm); b = js_truthy(vm, v);
            v = js_get_c(vm, opt, "cancelable"); JCK(vm); c = js_truthy(vm, v);
            v = js_get_c(vm, opt, "composed"); JCK(vm); cm = js_truthy(vm, v);
            if (m == 1) { d = js_get_c(vm, opt, "detail"); JCK(vm); if (d.t == JT_UNDEF) d = jv_null(); }
        }
        ev = event_make(vm, m ? vm->p_cevent : vm->p_event, type, b, c, cm, 0);
        if (!ev) return jv_undef();
        if (m == 1) js_define_c(vm, ev, "detail", d, P_DEFAULT);
        if (vm->super_this) { JOBJ(vm, ev)->proto = JOBJ(vm, vm->super_this)->proto; vm->super_this = 0; }
        return jv_obj(ev);
    }
    if (!jv_is_obj(thisv)) return js_throw_err(vm, JE_TYPE, "Value of \"this\" must be of type Event");
    switch (m) {
    case 2:
        if (js_truthy(vm, js_get_c(vm, thisv, "cancelable"))) {
            put_c(vm, thisv.a, "defaultPrevented", jv_bool(1));
            put_c(vm, thisv.a, "returnValue", jv_bool(0));
        }
        return jv_undef();
    case 3:
        put_c(vm, thisv.a, "cancelBubble", jv_bool(1));
        return jv_undef();
    case 4:
        put_c(vm, thisv.a, "cancelBubble", jv_bool(1));
        put_c(vm, thisv.a, "__imm", jv_bool(1));
        return jv_undef();
    case 5: {
        uint32_t a = js_array_new(vm, 1);
        jv ct = js_get_c(vm, thisv, "currentTarget");
        JCK(vm);
        if (!a) return jv_undef();
        if (jv_is_obj(ct)) js_array_push(vm, a, ct);
        return jv_obj(a);
    }
    case 6: {
        uint32_t type = js_to_string(vm, JARG(0));
        JCK(vm);
        put_c(vm, thisv.a, "type", jv_str(type));
        put_c(vm, thisv.a, "bubbles", jv_bool(js_truthy(vm, JARG(1))));
        put_c(vm, thisv.a, "cancelable", jv_bool(js_truthy(vm, JARG(2))));
        return jv_undef();
    }
    default: return jv_undef();
    }
}

/* ================= AbortController ================= */

/* new AbortController() 0, signal 1, abort 2 */
static jv ctrl_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    if (m == 0) {
        uint32_t c, s;
        if (!vm->in_new && !vm->super_this) return js_throw_err(vm, JE_TYPE, "Failed to construct 'AbortController': Please use the 'new' operator");
        c = js_obj_new(vm, JS_CLASS_ACTRL, vm->p_actrl);
        s = js_signal_new(vm);
        if (!c || !s) return jv_undef();
        JOBJ(vm, c)->x0 = s;
        if (vm->super_this) { JOBJ(vm, c)->proto = JOBJ(vm, vm->super_this)->proto; vm->super_this = 0; }
        return jv_obj(c);
    }
    if (thisv.t != JT_OBJ || JOBJ(vm, thisv.a)->cls != JS_CLASS_ACTRL)
        return js_throw_err(vm, JE_TYPE, "Value of \"this\" must be of type AbortController");
    if (m == 1) return jv_obj(JOBJ(vm, thisv.a)->x0);
    js_signal_abort(vm, JOBJ(vm, thisv.a)->x0, JARG(0));
    (void)argc;
    return jv_undef();
}

/* ================= setup ================= */

static uint32_t mk_ctor(js_vm_t *vm, const char *name, js_native_fn fn, int nargs, uint32_t m, uint32_t proto) {
    uint32_t c = js_native_new(vm, name, fn, nargs, m);
    if (!c) return 0;
    js_define(vm, c, vm->s_prototype, jv_obj(proto), 0);
    js_define(vm, proto, vm->s_constructor, jv_obj(c), P_HIDDEN);
    js_define(vm, proto, vm->sym_to_string_tag, jv_str(KEY(vm, name)), P_CONF);
    js_define(vm, vm->global, KEY(vm, name), jv_obj(c), P_HIDDEN);
    return c;
}

static int accessor(js_vm_t *vm, uint32_t proto, const char *name, js_native_fn fn, uint32_t mg, uint32_t ms) {
    uint32_t g = js_native_new(vm, name, fn, 0, mg), s = ms ? js_native_new(vm, name, fn, 1, ms) : 0;
    if (!g || (ms && !s)) return -1;
    return js_define_accessor(vm, proto, KEY(vm, name), g, s, P_CONF | P_ENUM) ? 0 : -1;
}

int js_abort_init(js_vm_t *vm) {
    uint32_t c;
    int i;
    g_p_domexc = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_err[JE_ERROR]);
    vm->p_domexc = g_p_domexc;
    vm->p_etarget = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    vm->p_event = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    vm->p_cevent = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_event);
    if (!vm->p_etarget || !vm->p_cevent) return -1;
    vm->p_asignal = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_etarget);
    vm->p_actrl = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    if (!g_p_domexc || !vm->p_asignal || !vm->p_actrl) return -1;
    /* DOMException */
    c = mk_ctor(vm, "DOMException", domexc_ctor, 0, 0, g_p_domexc);
    if (!c) return -1;
    js_define(vm, g_p_domexc, vm->s_name, jv_str(js_str_c(vm, "Error")), P_HIDDEN);
    js_define(vm, g_p_domexc, vm->s_message, jv_str(vm->s_empty), P_HIDDEN);
    js_define_c(vm, g_p_domexc, "code", jv_int(0), P_HIDDEN);
    for (i = 0; k_codes[i].cname; i++) {
        js_define_c(vm, c, k_codes[i].cname, jv_int(k_codes[i].code), P_ENUM);
        js_define_c(vm, g_p_domexc, k_codes[i].cname, jv_int(k_codes[i].code), P_ENUM);
    }
    /* EventTarget, Event, CustomEvent (a page replaces Event and CustomEvent with its DOM events) */
    if (!mk_ctor(vm, "EventTarget", et_method, 0, 0, vm->p_etarget)) return -1;
    js_def_native(vm, vm->p_etarget, "addEventListener", et_method, 2, 1);
    js_def_native(vm, vm->p_etarget, "removeEventListener", et_method, 2, 2);
    js_def_native(vm, vm->p_etarget, "dispatchEvent", et_method, 1, 3);
    if (!mk_ctor(vm, "Event", event_method, 1, 0, vm->p_event) || !mk_ctor(vm, "CustomEvent", event_method, 1, 1, vm->p_cevent)) return -1;
    {
        static const char *const em[] = { "preventDefault", "stopPropagation", "stopImmediatePropagation", "composedPath", "initEvent", 0 };
        for (i = 0; em[i]; i++) js_def_native(vm, vm->p_event, em[i], event_method, i == 4 ? 1 : 0, (uint32_t)(2 + i));
        js_define_c(vm, vm->p_event, "NONE", jv_int(0), P_ENUM);
        js_define_c(vm, vm->p_event, "CAPTURING_PHASE", jv_int(1), P_ENUM);
        js_define_c(vm, vm->p_event, "AT_TARGET", jv_int(2), P_ENUM);
        js_define_c(vm, vm->p_event, "BUBBLING_PHASE", jv_int(3), P_ENUM);
    }
    /* AbortSignal */
    c = mk_ctor(vm, "AbortSignal", signal_static, 0, 0, vm->p_asignal);
    if (!c) return -1;
    js_def_native(vm, c, "abort", signal_static, 0, 1);
    js_def_native(vm, c, "timeout", signal_static, 1, 2);
    js_def_native(vm, c, "any", signal_static, 1, 3);
    if (accessor(vm, vm->p_asignal, "aborted", signal_method, 0, 0) || accessor(vm, vm->p_asignal, "reason", signal_method, 1, 0)) return -1;
    js_def_native(vm, vm->p_asignal, "throwIfAborted", signal_method, 0, 4);
    if (accessor(vm, vm->p_asignal, "onabort", signal_method, 2, 3)) return -1;
    /* AbortController */
    c = mk_ctor(vm, "AbortController", ctrl_method, 0, 0, vm->p_actrl);
    if (!c) return -1;
    if (accessor(vm, vm->p_actrl, "signal", ctrl_method, 1, 0)) return -1;
    js_def_native(vm, vm->p_actrl, "abort", ctrl_method, 0, 2);
    return 0;
}
