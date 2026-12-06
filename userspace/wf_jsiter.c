/* wf_jsiter.c - Lot 153 (US-031): %IteratorPrototype%, the Iterator
 * global and the iterator helpers of ES2025 (27.1.3-27.1.4), with V8's
 * (node 24) messages.
 *
 * Why: the guest's built-in iterators shared one prototype (p_iter,
 * tagged "Array Iterator") whose parent was Object.prototype, so there
 * was no %IteratorPrototype%: no Iterator global, no helpers
 * (it.map(...).toArray()), generators did not inherit [Symbol.iterator]
 * from a common parent, and a web API iterator (URLSearchParams, Lot
 * 153 wf_jsapi.c) had nothing to inherit from.
 *
 * What is here:
 * - vm->p_iterproto: %IteratorPrototype% with [Symbol.iterator]()
 *   returning this, the Symbol.toStringTag and constructor accessors
 *   ("SetterThatIgnoresPrototypeProperties"), the lazy helpers map,
 *   filter, take, drop, flatMap and the eager ones reduce, toArray,
 *   forEach, some, every, find.
 * - p_iter (the built-in iterators), the Map, Set and String iterator
 *   prototypes (new: their own tags, under p_iter) and the generator
 *   prototype now inherit it.
 * - Iterator: an abstract class (new Iterator() throws, a subclass is
 *   fine), Iterator.from(o) (an iterator that inherits Iterator.prototype
 *   is returned as is, others are wrapped).
 * - %IteratorHelperPrototype% (next, return, "Iterator Helper"): a helper
 *   is a small state machine instead of the standard's abstract closure:
 *   [iterated, next method, kind, fn, counter, remaining, state, inner
 *   iterator, inner next]; state 0 not started, 1 suspended, 2 running
 *   (a re-entrant next() throws "Generator is already running"), 3 done.
 *   A throw from the callback closes the underlying iterator first
 *   (IteratorClose with a throw completion: the return() error is
 *   dropped), return() closes the inner then the outer iterator.
 *
 * Not here: the async iterator helpers (not in the standard yet),
 * Iterator.concat / zip (stage 3/2.7). Freestanding C, no libc. */
#include "wf_jsi.h"

static int ilen(const char *s) { int n = 0; while (s[n]) n++; return n; }
#define KEY(vm, s) js_intern((vm), (s), ilen(s))

enum { H_ITER, H_NEXT, H_KIND, H_FN, H_COUNT, H_REMAIN, H_STATE, H_INNER, H_INEXT, H_N };
enum { HK_MAP, HK_FILTER, HK_TAKE, HK_DROP, HK_FLATMAP };
enum { HS_START, HS_SUSPENDED, HS_RUNNING, HS_DONE };
enum { EG_REDUCE, EG_TOARRAY, EG_FOREACH, EG_SOME, EG_EVERY, EG_FIND };

/* the prototypes live on the vm (scanned as roots): p_ithelper, p_itwrap, c_iterator */
#define g_p_helper (vm->p_ithelper)
#define g_p_wrap (vm->p_itwrap)
#define g_c_iterator (vm->c_iterator)

/* ---- small helpers ---- */

static jv result(js_vm_t *vm, jv v, int done) {
    uint32_t r = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    if (!r) return jv_undef();
    js_define(vm, r, vm->s_value, v, P_DEFAULT);
    js_define(vm, r, vm->s_done, jv_bool(done), P_DEFAULT);
    return jv_obj(r);
}

static void sb_cstr(js_vm_t *vm, js_sb_t *b, const char *s) { js_sb_put(vm, b, s, ilen(s)); }

/* V8's description of a value in "X is not a function" */
static void describe(js_vm_t *vm, js_sb_t *b, jv v) {
    switch (v.t) {
    case JT_UNDEF: sb_cstr(vm, b, "undefined"); return;
    case JT_NULL: sb_cstr(vm, b, "null"); return;
    case JT_BOOL: sb_cstr(vm, b, "boolean "); sb_cstr(vm, b, v.a ? "true" : "false"); return;
    case JT_STR:
        sb_cstr(vm, b, "string \"");
        js_sb_str(vm, b, v.a);
        sb_cstr(vm, b, "\"");
        return;
    case JT_OBJ: {
        jv c = js_get(vm, v, vm->s_constructor), n = jv_undef();
        if (!vm->ctl && c.t == JT_OBJ) n = js_get(vm, c, vm->s_name);
        if (vm->ctl) { vm->ctl = CTL_NONE; vm->exc = jv_undef(); n = jv_undef(); }
        sb_cstr(vm, b, "#<");
        if (n.t == JT_STR && JSTR(vm, n.a)->len) js_sb_str(vm, b, n.a);
        else sb_cstr(vm, b, "Object");
        sb_cstr(vm, b, ">");
        return;
    }
    default: {
        uint32_t s;
        if (v.t != JT_SYM) sb_cstr(vm, b, "number ");
        s = v.t == JT_SYM ? 0 : js_to_string(vm, v);
        if (s) js_sb_str(vm, b, s);
        else sb_cstr(vm, b, "Symbol()");
        if (vm->ctl) { vm->ctl = CTL_NONE; vm->exc = jv_undef(); }
        return;
    }
    }
}

/* V8's receiver in "called on incompatible receiver X": #<Ctor> for an
 * object, the string of a primitive */
static void describe_receiver(js_vm_t *vm, js_sb_t *b, jv v) {
    uint32_t s;
    if (v.t == JT_OBJ || v.t == JT_SYM) { describe(vm, b, v); return; }
    s = js_to_string(vm, v);
    if (vm->ctl) { vm->ctl = CTL_NONE; vm->exc = jv_undef(); return; }
    js_sb_str(vm, b, s);
}

static jv throw_not_fn(js_vm_t *vm, jv v) {
    js_sb_t b;
    js_sb_init(vm, &b);
    describe(vm, &b, v);
    sb_cstr(vm, &b, " is not a function");
    return js_throw(vm, jv_obj(js_error_new(vm, JE_TYPE, js_sb_finish(vm, &b))));
}

static jv throw_non_object(js_vm_t *vm, const char *method) {
    js_sb_t b;
    js_sb_init(vm, &b);
    sb_cstr(vm, &b, method);
    sb_cstr(vm, &b, " called on non-object");
    return js_throw(vm, jv_obj(js_error_new(vm, JE_TYPE, js_sb_finish(vm, &b))));
}

static int is_obj(jv v) { return v.t == JT_OBJ; }

/* IteratorStep: 1 a value in *out, 0 done, -1 a throw */
static int step(js_vm_t *vm, jv iter, jv next, jv *out) {
    jv r, d;
    if (!js_is_callable(vm, next)) { throw_not_fn(vm, next); return -1; }
    r = js_call(vm, next, iter, 0, 0);
    if (vm->ctl) return -1;
    if (!is_obj(r)) {
        js_sb_t b;
        js_sb_init(vm, &b);
        sb_cstr(vm, &b, "Iterator result ");
        if (r.t == JT_SYM) sb_cstr(vm, &b, "Symbol()");
        else {
            uint32_t rs = js_to_string(vm, r);
            if (vm->ctl) return -1;
            js_sb_str(vm, &b, rs);
        }
        sb_cstr(vm, &b, " is not an object");
        js_throw(vm, jv_obj(js_error_new(vm, JE_TYPE, js_sb_finish(vm, &b))));
        return -1;
    }
    d = js_get(vm, r, vm->s_done);
    if (vm->ctl) return -1;
    if (js_truthy(vm, d)) return 0;
    *out = js_get(vm, r, vm->s_value);
    return vm->ctl ? -1 : 1;
}

/* IteratorClose with a normal completion: return()'s errors propagate;
 * -1 after a throw */
static int close_normal(js_vm_t *vm, jv iter) {
    jv ret, r;
    if (!is_obj(iter)) return 0;
    ret = js_get(vm, iter, KEY(vm, "return"));
    if (vm->ctl) return -1;
    if (ret.t == JT_UNDEF || ret.t == JT_NULL) return 0;
    if (!js_is_callable(vm, ret)) { throw_not_fn(vm, ret); return -1; }
    r = js_call(vm, ret, iter, 0, 0);
    if (vm->ctl) return -1;
    if (!is_obj(r)) {
        js_throw_err(vm, JE_TYPE, "iterator.return() did not return an object");
        return -1;
    }
    return 0;
}

/* IteratorClose with a throw completion: the pending exception wins, an
 * error of return() is dropped */
static void close_throw(js_vm_t *vm, jv iter) {
    int ctl = vm->ctl;
    jv exc = vm->exc, ret;
    if (!is_obj(iter) || ctl == CTL_ABORT) return;
    vm->ctl = CTL_NONE;
    vm->exc = jv_undef();
    ret = js_get(vm, iter, KEY(vm, "return"));
    if (!vm->ctl && js_is_callable(vm, ret)) (void)js_call(vm, ret, iter, 0, 0);
    if (vm->ctl == CTL_ABORT) return;
    vm->ctl = ctl;
    vm->exc = exc;
}

/* 1 when o inherits Iterator.prototype */
static int inherits_iterproto(js_vm_t *vm, jv o) {
    uint32_t p, guard = 0;
    if (!is_obj(o)) return 0;
    for (p = JOBJ(vm, o.a)->proto; p && guard < 4096; p = JOBJ(vm, p)->proto, guard++)
        if (p == vm->p_iterproto) return 1;
    return 0;
}

/* ---- the lazy helpers ---- */

static uint32_t helper_state(js_vm_t *vm, jv h) {
    jv s;
    if (!is_obj(h) || JOBJ(vm, h.a)->proto != g_p_helper) return 0;
    s = js_get(vm, h, KEY(vm, " ih"));
    return s.t == JT_OBJ ? s.a : 0;
}

static jv hget(js_vm_t *vm, uint32_t st, int i) { return js_array_get(vm, st, (uint32_t)i); }
static void hset(js_vm_t *vm, uint32_t st, int i, jv v) { js_array_set(vm, st, (uint32_t)i, v); }
static int hint(js_vm_t *vm, uint32_t st, int i) { return js_to_int32(vm, hget(vm, st, i)); }

/* call fn(value, counter); the counter moves on */
static jv call_fn(js_vm_t *vm, uint32_t st, jv v) {
    jv a[2], fn = hget(vm, st, H_FN);
    jf64 c = js_to_number(vm, hget(vm, st, H_COUNT));
    a[0] = v;
    a[1] = jv_num(c);
    hset(vm, st, H_COUNT, jv_num(jf_add(c, JF_ONE)));
    return js_call(vm, fn, jv_undef(), a, 2);
}

/* GetIteratorFlattenable(v, reject-primitives) for flatMap: 0 after a throw */
static int flattenable(js_vm_t *vm, jv v, jv *it, jv *next) {
    jv m;
    if (!is_obj(v)) { throw_non_object(vm, "Iterator.prototype.flatMap"); return 0; }
    m = js_get(vm, v, vm->sym_iterator);
    if (vm->ctl) return 0;
    if (m.t == JT_UNDEF || m.t == JT_NULL) *it = v;
    else {
        if (!js_is_callable(vm, m)) { throw_not_fn(vm, m); return 0; }
        *it = js_call(vm, m, v, 0, 0);
        if (vm->ctl) return 0;
        if (!is_obj(*it)) { throw_non_object(vm, "Iterator.prototype.flatMap"); return 0; }
    }
    *next = js_get(vm, *it, vm->s_next);
    return vm->ctl ? 0 : 1;
}

/* one step of a helper: 1 a value in *out, 0 done, -1 a throw */
static int helper_step(js_vm_t *vm, uint32_t st, jv *out) {
    jv iter = hget(vm, st, H_ITER), next = hget(vm, st, H_NEXT), v = jv_undef();
    int kind = hint(vm, st, H_KIND), r;
    switch (kind) {
    case HK_MAP:
        r = step(vm, iter, next, &v);
        if (r <= 0) return r;
        *out = call_fn(vm, st, v);
        if (vm->ctl) { close_throw(vm, iter); return -1; }
        return 1;
    case HK_FILTER:
        for (;;) {
            jv keep;
            r = step(vm, iter, next, &v);
            if (r <= 0) return r;
            keep = call_fn(vm, st, v);
            if (vm->ctl) { close_throw(vm, iter); return -1; }
            if (js_truthy(vm, keep)) { *out = v; return 1; }
        }
    case HK_TAKE: {
        jf64 rem = js_to_number(vm, hget(vm, st, H_REMAIN));
        if (jf_iszero(rem)) return close_normal(vm, iter) < 0 ? -1 : 0;
        if (!jf_isinf(rem)) hset(vm, st, H_REMAIN, jv_num(jf_sub(rem, JF_ONE)));
        return step(vm, iter, next, out);
    }
    case HK_DROP: {
        jf64 rem = js_to_number(vm, hget(vm, st, H_REMAIN));
        while (!jf_iszero(rem)) {
            if (!jf_isinf(rem)) rem = jf_sub(rem, JF_ONE);
            hset(vm, st, H_REMAIN, jv_num(rem));
            r = step(vm, iter, next, &v);
            if (r <= 0) return r;
        }
        return step(vm, iter, next, out);
    }
    case HK_FLATMAP:
        for (;;) {
            jv inner = hget(vm, st, H_INNER), mapped, it, inx;
            if (is_obj(inner)) {
                r = step(vm, inner, hget(vm, st, H_INEXT), &v);
                if (r < 0) { close_throw(vm, iter); return -1; }
                if (r > 0) { *out = v; return 1; }
                hset(vm, st, H_INNER, jv_undef());
                hset(vm, st, H_INEXT, jv_undef());
                continue;
            }
            r = step(vm, iter, next, &v);
            if (r <= 0) return r;
            mapped = call_fn(vm, st, v);
            if (vm->ctl) { close_throw(vm, iter); return -1; }
            if (!flattenable(vm, mapped, &it, &inx)) { close_throw(vm, iter); return -1; }
            hset(vm, st, H_INNER, it);
            hset(vm, st, H_INEXT, inx);
        }
    default:
        return 0;
    }
}

static jv helper_next(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t st = helper_state(vm, thisv);
    int s, r;
    jv v = jv_undef();
    (void)argv; (void)argc; (void)m;
    if (!st) {
        js_sb_t b;
        js_sb_init(vm, &b);
        sb_cstr(vm, &b, "Method Iterator Helper.prototype.next called on incompatible receiver ");
        describe_receiver(vm, &b, thisv);
        return js_throw(vm, jv_obj(js_error_new(vm, JE_TYPE, js_sb_finish(vm, &b))));
    }
    s = hint(vm, st, H_STATE);
    if (s == HS_RUNNING) return js_throw_err(vm, JE_TYPE, "Generator is already running");
    if (s == HS_DONE) return result(vm, jv_undef(), 1);
    hset(vm, st, H_STATE, jv_int(HS_RUNNING));
    r = helper_step(vm, st, &v);
    hset(vm, st, H_STATE, jv_int(r > 0 ? HS_SUSPENDED : HS_DONE));
    if (r < 0) return jv_undef();
    return result(vm, r > 0 ? v : jv_undef(), r == 0);
}

static jv helper_return(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t st = helper_state(vm, thisv);
    int s;
    (void)argv; (void)argc; (void)m;
    if (!st) {
        js_sb_t b;
        js_sb_init(vm, &b);
        sb_cstr(vm, &b, "Method Iterator Helper.prototype.return called on incompatible receiver ");
        describe_receiver(vm, &b, thisv);
        return js_throw(vm, jv_obj(js_error_new(vm, JE_TYPE, js_sb_finish(vm, &b))));
    }
    s = hint(vm, st, H_STATE);
    if (s == HS_RUNNING) return js_throw_err(vm, JE_TYPE, "Generator is already running");
    if (s == HS_DONE) return result(vm, jv_undef(), 1);
    hset(vm, st, H_STATE, jv_int(HS_DONE));
    if (is_obj(hget(vm, st, H_INNER))) {
        /* flatMap: the inner iterator first, then the outer one */
        if (close_normal(vm, hget(vm, st, H_INNER)) < 0) { close_throw(vm, hget(vm, st, H_ITER)); return jv_undef(); }
    }
    if (close_normal(vm, hget(vm, st, H_ITER)) < 0) return jv_undef();
    return result(vm, jv_undef(), 1);
}

static const char *const k_lazy[] = { "Iterator.prototype.map", "Iterator.prototype.filter", "Iterator.prototype.take",
                                      "Iterator.prototype.drop", "Iterator.prototype.flatMap" };

/* "<arg> must be positive" for take and drop */
static jv throw_positive(js_vm_t *vm, jv arg) {
    js_sb_t b;
    uint32_t s = arg.t == JT_SYM ? 0 : js_to_string(vm, arg);
    if (vm->ctl) return jv_undef();
    js_sb_init(vm, &b);
    if (s) js_sb_str(vm, &b, s);
    sb_cstr(vm, &b, " must be positive");
    return js_throw(vm, jv_obj(js_error_new(vm, JE_RANGE, js_sb_finish(vm, &b))));
}

static jv lazy_fn(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    jv fn = JARG(0), next, remain = jv_undef();
    uint32_t h, st;
    int i;
    if (!is_obj(thisv)) return throw_non_object(vm, k_lazy[m]);
    if (m == HK_TAKE || m == HK_DROP) {
        jf64 n;
        if (fn.t == JT_SYM) return js_throw_err(vm, JE_TYPE, "Cannot convert a Symbol value to a number");
        n = js_to_number(vm, fn);
        JCK(vm);
        if (jf_isnan(n)) return throw_positive(vm, fn);
        if (!jf_isinf(n)) n = jf_trunc(n);
        if (jf_signbit(n) && !jf_iszero(n)) return throw_positive(vm, fn);
        if (jf_iszero(n)) n = JF_ZERO;
        remain = jv_num(n);
    } else if (!js_is_callable(vm, fn)) return throw_not_fn(vm, fn);
    next = js_get(vm, thisv, vm->s_next);
    JCK(vm);
    h = js_obj_new(vm, JS_CLASS_OBJECT, g_p_helper);
    st = js_array_new(vm, H_N);
    if (!h || !st) return jv_undef();
    for (i = 0; i < H_N; i++) js_array_push(vm, st, jv_undef());
    hset(vm, st, H_ITER, thisv);
    hset(vm, st, H_NEXT, next);
    hset(vm, st, H_KIND, jv_int((int32_t)m));
    hset(vm, st, H_FN, m == HK_TAKE || m == HK_DROP ? jv_undef() : fn);
    hset(vm, st, H_COUNT, jv_int(0));
    hset(vm, st, H_REMAIN, remain);
    hset(vm, st, H_STATE, jv_int(HS_START));
    js_define(vm, h, KEY(vm, " ih"), jv_obj(st), P_HIDDEN);
    return jv_obj(h);
}

/* ---- the eager methods ---- */

static const char *const k_eager[] = { "Iterator.prototype.reduce", "Iterator.prototype.toArray",
                                       "Iterator.prototype.forEach", "Iterator.prototype.some",
                                       "Iterator.prototype.every", "Iterator.prototype.find" };

static jv eager_fn(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    jv fn = JARG(0), next, acc = jv_undef(), v;
    uint32_t out = 0;
    jf64 counter = JF_ZERO;
    int r, have_acc = 0;
    if (!is_obj(thisv)) return throw_non_object(vm, k_eager[m]);
    if (m != EG_TOARRAY && !js_is_callable(vm, fn)) return throw_not_fn(vm, fn);
    next = js_get(vm, thisv, vm->s_next);
    JCK(vm);
    if (m == EG_TOARRAY) {
        out = js_array_new(vm, 4);
        if (!out) return jv_undef();
    }
    if (m == EG_REDUCE) {
        if (argc >= 2) { acc = argv[1]; have_acc = 1; }
        else {
            r = step(vm, thisv, next, &acc);
            if (r < 0) return jv_undef();
            if (r == 0) return js_throw_err(vm, JE_TYPE, "Reduce of a done iterator with no initial value");
            have_acc = 1;
            counter = JF_ONE;
        }
    }
    (void)have_acc;
    for (;;) {
        jv a[3], res;
        r = step(vm, thisv, next, &v);
        if (r < 0) return jv_undef();
        if (r == 0) break;
        if (m == EG_TOARRAY) {
            if (!js_array_push(vm, out, v)) return jv_undef();
            continue;
        }
        if (m == EG_REDUCE) {
            a[0] = acc;
            a[1] = v;
            a[2] = jv_num(counter);
            res = js_call(vm, fn, jv_undef(), a, 3);
        } else {
            a[0] = v;
            a[1] = jv_num(counter);
            res = js_call(vm, fn, jv_undef(), a, 2);
        }
        if (vm->ctl) { close_throw(vm, thisv); return jv_undef(); }
        counter = jf_add(counter, JF_ONE);
        switch (m) {
        case EG_REDUCE: acc = res; break;
        case EG_SOME:
            if (js_truthy(vm, res)) return close_normal(vm, thisv) < 0 ? jv_undef() : jv_bool(1);
            break;
        case EG_EVERY:
            if (!js_truthy(vm, res)) return close_normal(vm, thisv) < 0 ? jv_undef() : jv_bool(0);
            break;
        case EG_FIND:
            if (js_truthy(vm, res)) return close_normal(vm, thisv) < 0 ? jv_undef() : v;
            break;
        default: break;
        }
    }
    switch (m) {
    case EG_REDUCE: return acc;
    case EG_TOARRAY: return jv_obj(out);
    case EG_SOME: return jv_bool(0);
    case EG_EVERY: return jv_bool(1);
    default: return jv_undef();
    }
}

/* ---- Iterator.prototype: [Symbol.iterator], the accessors ---- */

static jv self_fn(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)vm; (void)argv; (void)argc; (void)m;
    return thisv;
}

/* Symbol.toStringTag (m 0) and constructor (m 1): the getter gives
 * "Iterator" / Iterator; the setter (SetterThatIgnoresPrototypeProperties)
 * refuses Iterator.prototype itself and defines an own property on
 * anything else */
static jv proto_acc(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t k = (m & 1) ? vm->s_constructor : vm->sym_to_string_tag;
    if (!(m & 2)) return (m & 1) ? jv_obj(g_c_iterator) : jv_str(KEY(vm, "Iterator"));
    if (!is_obj(thisv)) return js_throw_err(vm, JE_TYPE, "Iterator.prototype setter called on non-object");
    if (thisv.a == vm->p_iterproto)
        return js_throw_err(vm, JE_TYPE, (m & 1) ? "Cannot assign to read only property 'constructor' of object '[object Iterator]'"
                                                 : "Cannot assign to read only property 'Symbol(Symbol.toStringTag)' of object '[object Object]'");
    if (!js_own_prop(vm, thisv.a, k)) js_define(vm, thisv.a, k, JARG(0), P_DEFAULT);
    else js_put(vm, thisv, k, JARG(0));
    return jv_undef();
}

/* ---- Iterator, Iterator.from ---- */

static jv iterator_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)thisv; (void)argv; (void)argc; (void)m;
    if (vm->super_this) {           /* class X extends Iterator */
        uint32_t o = vm->super_this;
        vm->super_this = 0;
        return jv_obj(o);
    }
    if (vm->in_new) return js_throw_err(vm, JE_TYPE, "Abstract class Iterator not directly constructable");
    return js_throw_err(vm, JE_TYPE, "Constructor Iterator requires 'new'");
}

static jv wrap_fn(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    jv st = is_obj(thisv) && JOBJ(vm, thisv.a)->proto == g_p_wrap ? js_get(vm, thisv, KEY(vm, " iw")) : jv_undef();
    jv iter, f;
    (void)argv; (void)argc;
    if (!is_obj(st)) return js_throw_err(vm, JE_TYPE, "Method %WrapForValidIteratorPrototype% called on incompatible receiver");
    iter = js_array_get(vm, st.a, 0);
    if (m == 0) {
        f = js_array_get(vm, st.a, 1);
        if (!js_is_callable(vm, f)) return throw_not_fn(vm, f);
        return js_call(vm, f, iter, 0, 0);
    }
    f = js_get(vm, iter, KEY(vm, "return"));
    JCK(vm);
    if (f.t == JT_UNDEF || f.t == JT_NULL) return result(vm, jv_undef(), 1);
    if (!js_is_callable(vm, f)) return throw_not_fn(vm, f);
    return js_call(vm, f, iter, 0, 0);
}

static jv from_fn(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    jv o = JARG(0), meth, iter, next;
    uint32_t w, st;
    (void)thisv; (void)m;
    if (o.t == JT_STR) {
        jv sm = js_get(vm, jv_obj(vm->p_string), vm->sym_iterator);
        JCK(vm);
        iter = js_call(vm, sm, o, 0, 0);
        JCK(vm);
    } else {
        if (!is_obj(o)) return throw_non_object(vm, "Iterator.from");
        meth = js_get(vm, o, vm->sym_iterator);
        JCK(vm);
        if (meth.t == JT_UNDEF || meth.t == JT_NULL) iter = o;
        else {
            if (!js_is_callable(vm, meth)) return throw_not_fn(vm, meth);
            iter = js_call(vm, meth, o, 0, 0);
            JCK(vm);
            if (!is_obj(iter)) return throw_non_object(vm, "Iterator.from");
        }
    }
    next = js_get(vm, iter, vm->s_next);
    JCK(vm);
    if (inherits_iterproto(vm, iter)) return iter;
    w = js_obj_new(vm, JS_CLASS_OBJECT, g_p_wrap);
    st = js_array_new(vm, 2);
    if (!w || !st) return jv_undef();
    js_array_push(vm, st, iter);
    js_array_push(vm, st, next);
    js_define(vm, w, KEY(vm, " iw"), jv_obj(st), P_HIDDEN);
    return jv_obj(w);
}

/* ---- init ---- */

int js_iterh_init(js_vm_t *vm) {
    static const char *const lazy[] = { "map", "filter", "take", "drop", "flatMap", 0 };
    static const char *const eager[] = { "reduce", "toArray", "forEach", "some", "every", "find", 0 };
    static const uint8_t eager_len[] = { 1, 0, 1, 1, 1, 1 };
    uint32_t ip = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object), f, g, s, c;
    int i;
    if (!ip) return -1;
    vm->p_iterproto = ip;
    f = js_native_new(vm, "[Symbol.iterator]", self_fn, 0, 0);
    if (!f) return -1;
    js_define(vm, ip, vm->sym_iterator, jv_obj(f), P_HIDDEN);
    for (i = 0; lazy[i]; i++) js_def_native(vm, ip, lazy[i], lazy_fn, 1, (uint32_t)i);
    for (i = 0; eager[i]; i++) js_def_native(vm, ip, eager[i], eager_fn, eager_len[i], (uint32_t)i);
    /* the built-in iterators and the generators inherit it */
    if (vm->p_iter) JOBJ(vm, vm->p_iter)->proto = ip;
    if (vm->p_gen) JOBJ(vm, vm->p_gen)->proto = ip;
    {
        static const char *const tags[] = { "Map Iterator", "Set Iterator", "String Iterator" };
        uint32_t *dst[3];
        dst[0] = &vm->p_mapiter;
        dst[1] = &vm->p_setiter;
        dst[2] = &vm->p_striter;
        for (i = 0; i < 3; i++) {
            /* siblings of p_iter under %IteratorPrototype%, with the same next and
             * return (the snapshot iterators of wf_jssym.c) */
            uint32_t p = js_obj_new(vm, JS_CLASS_OBJECT, ip);
            if (!p) return -1;
            if (vm->p_iter) {
                js_define(vm, p, vm->s_next, js_get(vm, jv_obj(vm->p_iter), vm->s_next), P_HIDDEN);
                js_define(vm, p, KEY(vm, "return"), js_get(vm, jv_obj(vm->p_iter), KEY(vm, "return")), P_HIDDEN);
                js_define(vm, p, vm->sym_iterator, js_get(vm, jv_obj(vm->p_iter), vm->sym_iterator), P_HIDDEN);
            }
            js_define(vm, p, vm->sym_to_string_tag, jv_str(KEY(vm, tags[i])), P_CONF);
            *dst[i] = p;
        }
    }
    /* Iterator */
    c = js_ctor_new(vm, "Iterator", iterator_ctor, 0, ip);
    if (!c) return -1;
    g_c_iterator = c;
    js_def_native(vm, c, "from", from_fn, 1, 0);
    g = js_native_new(vm, "get [Symbol.toStringTag]", proto_acc, 0, 0);
    s = js_native_new(vm, "set [Symbol.toStringTag]", proto_acc, 1, 2);
    if (!g || !s || !js_define_accessor(vm, ip, vm->sym_to_string_tag, g, s, P_CONF)) return -1;
    g = js_native_new(vm, "get constructor", proto_acc, 0, 1);
    s = js_native_new(vm, "set constructor", proto_acc, 1, 3);
    if (!g || !s || !js_define_accessor(vm, ip, vm->s_constructor, g, s, P_CONF)) return -1;
    /* %IteratorHelperPrototype% and %WrapForValidIteratorPrototype% */
    g_p_helper = js_obj_new(vm, JS_CLASS_OBJECT, ip);
    g_p_wrap = js_obj_new(vm, JS_CLASS_OBJECT, ip);
    if (!g_p_helper || !g_p_wrap) return -1;
    js_def_native(vm, g_p_helper, "next", helper_next, 0, 0);
    js_def_native(vm, g_p_helper, "return", helper_return, 0, 0);
    js_define(vm, g_p_helper, vm->sym_to_string_tag, jv_str(KEY(vm, "Iterator Helper")), P_CONF);
    js_def_native(vm, g_p_wrap, "next", wrap_fn, 0, 0);
    js_def_native(vm, g_p_wrap, "return", wrap_fn, 0, 1);
    return vm->ctl == CTL_ABORT ? -1 : 0;
}
