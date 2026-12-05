/* wf_jstyped.c - Lot 150 (US-031): ArrayBuffer, the typed arrays and
 * DataView for the JavaScript subset.
 *
 * Why: page scripts that hash, decode images or fonts, read binary
 * fetch bodies or pack WebGL-free canvases use Uint8Array and DataView
 * first; Lot 113..115 refused them ("no typed arrays" in wf_js.h).
 *
 * Model. An ArrayBuffer (JS_CLASS_ABUF) keeps its bytes in one JK_LEAF
 * block of the arena (x0, 0 for an empty buffer) and its byte length in
 * x1. A typed array (JS_CLASS_TYPED) is a view: x0 the buffer object,
 * x1 the byte offset, x2 the length in elements (low 24 bits) and the
 * element kind (bits 24..27). A DataView (JS_CLASS_DVIEW) is x0 the
 * buffer, x1 the byte offset and x2 the byte length. Views share the
 * bytes of their buffer, as the language asks; blocks never move (the
 * collector of wf_jsgc.c does not compact), so a view reads the bytes
 * in place.
 *
 * Elements are little-endian (the guest is i386). Int8 .. Uint32 use
 * ToInt32 / ToUint32 modulo 2^n, Uint8Clamped rounds half to even and
 * clamps, Float32 rounds binary64 to binary32 (nearest, ties to even,
 * subnormals and overflow to infinity) with integer operations only,
 * Float64 stores the 8 bytes of the jf64 pattern. No FPU instruction is
 * used.
 *
 * The integer-indexed exotic behaviour lives in wf_jsrt.c (js_get,
 * js_put, js_has, js_delete, js_own_keys, js_length_of) through
 * js_typed_key / js_typed_get / js_typed_put below: a canonical numeric
 * key reads the element or undefined, never the prototype chain, and a
 * write out of range is dropped.
 *
 * Not done (honest, docs/lot150_plan.md): BigInt64Array and
 * BigUint64Array (no BigInt), Float16Array, resizable and transferable
 * buffers (no detach), SharedArrayBuffer and Atomics, Symbol.species
 * (map, filter, slice and subarray always build the receiver's kind),
 * Object.defineProperty and Object.freeze on elements. keys(), values()
 * and entries() iterate a snapshot taken when the iterator is made.
 *
 * Bounds: TA_MAX_BYTES per buffer (and never more than the free arena
 * minus a margin, a RangeError instead of an abort). Freestanding C. */
#include "wf_jsi.h"

#define TA_MAX_BYTES (1u << 20)
#define TA_MARGIN (64u * 1024u)
#define TA_LEN_MASK 0x00FFFFFFu
#define TA_KIND_SHIFT 24
/* Lot 153: detach, resizable buffers, length-tracking views.
 * ArrayBuffer x2: AB_DETACHED, AB_RESIZABLE and the maxByteLength (low
 * 24 bits; a resizable buffer owns maxByteLength bytes from the start,
 * so resize never moves the bytes). A typed array whose x2 has TA_TRACK
 * follows the length of its resizable buffer; a DataView whose x2 has
 * DV_TRACK does the same (its byte length is the rest of x2). */
#define AB_DETACHED 0x80000000u
#define AB_RESIZABLE 0x40000000u
#define AB_MAX_MASK 0x00FFFFFFu
#define TA_TRACK 0x10000000u
#define DV_TRACK 0x80000000u
#define DV_LEN_MASK 0x7FFFFFFFu

enum { TK_I8 = 0, TK_U8, TK_U8C, TK_I16, TK_U16, TK_I32, TK_U32, TK_F32, TK_F64, TK_COUNT };

static const char *const k_ta_names[TK_COUNT] = {
    "Int8Array", "Uint8Array", "Uint8ClampedArray", "Int16Array", "Uint16Array",
    "Int32Array", "Uint32Array", "Float32Array", "Float64Array"
};
static const uint8_t k_ta_size[TK_COUNT] = { 1, 1, 1, 2, 2, 4, 4, 4, 8 };

static int cslen(const char *s) { int n = 0; while (s[n]) n++; return n; }
#define KEY(vm, s) js_intern((vm), (s), cslen(s))

/* ---- binary32 <-> binary64 with integer operations ---- */

uint32_t js_f64_to_f32(jf64 a) {
    uint32_t sign = (uint32_t)(a >> 63) << 31;
    int exp = (int)((a >> 52) & 0x7FFu);
    uint64_t mant = a & 0x000FFFFFFFFFFFFFULL, m, rem, half;
    int e, shift;
    uint32_t r;
    if (exp == 0x7FF) return mant ? 0x7FC00000u : (sign | 0x7F800000u);
    if (exp == 0) return sign;                 /* zero or a binary64 subnormal: below half the smallest binary32 */
    m = mant | 0x0010000000000000ULL;
    e = exp - 1023 + 127;                      /* the binary32 biased exponent */
    if (e >= 255) return sign | 0x7F800000u;
    if (e >= 1) {
        r = (uint32_t)(m >> 29);
        rem = m & 0x1FFFFFFFULL;
        half = 0x10000000ULL;
        if (rem > half || (rem == half && (r & 1u))) r++;
        if (r == 0x01000000u) { r >>= 1; e++; }
        if (e >= 255) return sign | 0x7F800000u;
        return sign | ((uint32_t)e << 23) | (r & 0x007FFFFFu);
    }
    shift = 29 + (1 - e);
    if (shift >= 64) return sign;
    r = (uint32_t)(m >> shift);
    rem = m & ((1ULL << shift) - 1u);
    half = 1ULL << (shift - 1);
    if (rem > half || (rem == half && (r & 1u))) r++;
    return sign | r;                           /* r == 1 << 23 is the smallest normal: still right */
}

jf64 js_f32_to_f64(uint32_t b) {
    uint64_t sign = (uint64_t)(b >> 31) << 63;
    int e = (int)((b >> 23) & 0xFFu);
    uint32_t m = b & 0x007FFFFFu;
    if (e == 255) return m ? (sign | 0x7FF8000000000000ULL | ((uint64_t)m << 29)) : (sign | 0x7FF0000000000000ULL);
    if (e == 0) {
        int ex = -126;
        if (!m) return sign;
        while (!(m & 0x00800000u)) { m <<= 1; ex--; }
        m &= 0x007FFFFFu;
        return sign | ((uint64_t)(ex + 1023) << 52) | ((uint64_t)m << 29);
    }
    return sign | ((uint64_t)(e - 127 + 1023) << 52) | ((uint64_t)m << 29);
}

/* ---- small helpers ---- */

static int64_t clampi(jf64 n, int64_t lo, int64_t hi) {
    int64_t v;
    if (jf_isnan(n)) return 0;
    if (jf_lt(n, jf_from_i64(lo))) return lo;
    if (jf_lt(jf_from_i64(hi), n)) return hi;
    if (!jf_to_i64(jf_trunc(n), &v)) return 0;
    return v;
}

/* a relative index (slice, fill, subarray ...): undefined is dflt */
static int64_t rel_index(js_vm_t *vm, jv v, int64_t len, int64_t dflt) {
    jf64 n;
    int64_t k;
    if (v.t == JT_UNDEF) return dflt;
    n = js_to_integer(vm, v);
    if (vm->ctl) return 0;
    k = clampi(n, -((int64_t)1 << 53), (int64_t)1 << 53);
    if (k < 0) { k += len; return k < 0 ? 0 : k; }
    return k > len ? len : k;
}

/* ToIndex: RangeError for a negative or too large value; *ok 0 on error */
static uint32_t to_index(js_vm_t *vm, jv v, const char *what, int *ok) {
    jf64 n;
    int64_t k;
    *ok = 0;
    if (v.t == JT_UNDEF) { *ok = 1; return 0; }
    n = js_to_integer(vm, v);
    if (vm->ctl) return 0;
    k = clampi(n, -1, (int64_t)1 << 53);
    if (k < 0 || k > 0x7FFFFFFFLL) {
        js_throw_err2(vm, JE_RANGE, what, js_num_to_str(vm, n));
        return 0;
    }
    *ok = 1;
    return (uint32_t)k;
}

/* ---- buffers ---- */

static uint8_t *buf_bytes(js_vm_t *vm, uint32_t buf) {
    uint32_t d = JOBJ(vm, buf)->x0;
    return d ? (uint8_t *)JPTR(vm, d) : 0;
}

static int room_for(js_vm_t *vm, uint32_t n) {
    uint32_t free_b = js_mem_free(vm);
    if (n > TA_MAX_BYTES || n + TA_MARGIN > free_b) {
        js_throw_err(vm, JE_RANGE, n > TA_MAX_BYTES ? "Array buffer allocation failed (the guest keeps 1 MiB per buffer)"
                                                    : "Array buffer allocation failed");
        return 0;
    }
    return 1;
}

/* a new zero-filled ArrayBuffer of n bytes; 0 after a RangeError */
static uint32_t abuf_new(js_vm_t *vm, uint32_t n) {
    uint32_t o, d = 0;
    if (!room_for(vm, n)) return 0;
    o = js_obj_new(vm, JS_CLASS_ABUF, vm->p_abuf);
    if (!o) return 0;
    if (n) {
        d = js_alloc_k(vm, n, JK_LEAF);
        if (!d) return 0;
    }
    JOBJ(vm, o)->x0 = d;
    JOBJ(vm, o)->x1 = n;
    return o;
}

static int ta_kind(js_vm_t *vm, uint32_t o) { return (int)((JOBJ(vm, o)->x2 >> TA_KIND_SHIFT) & 0xFu); }
int js_typed_kind(js_vm_t *vm, uint32_t o) { return ta_kind(vm, o); }
uint32_t js_abuf_new(js_vm_t *vm, uint32_t n) { return abuf_new(vm, n); }

/* ---- Lot 153: detached buffers and out-of-bounds views ---- */

int js_abuf_detached(js_vm_t *vm, uint32_t b) { return (JOBJ(vm, b)->x2 & AB_DETACHED) != 0; }
static int ab_resizable(js_vm_t *vm, uint32_t b) { return (JOBJ(vm, b)->x2 & AB_RESIZABLE) != 0; }
static uint32_t ab_max(js_vm_t *vm, uint32_t b) { return ab_resizable(vm, b) ? JOBJ(vm, b)->x2 & AB_MAX_MASK : JOBJ(vm, b)->x1; }

/* a typed array is out of bounds when its buffer is detached or (a
 * resizable buffer) shrank below its end; it then reads as length 0 */
static int ta_oob(js_vm_t *vm, uint32_t o) {
    js_obj_t *t = JOBJ(vm, o);
    uint32_t b = t->x0, bl, esz = k_ta_size[ta_kind(vm, o)];
    if (js_abuf_detached(vm, b)) return 1;
    bl = JOBJ(vm, b)->x1;
    if (t->x2 & TA_TRACK) return t->x1 > bl;
    return t->x1 > bl || (t->x2 & TA_LEN_MASK) > (bl - t->x1) / esz;
}

uint32_t js_typed_len(js_vm_t *vm, uint32_t o) {
    js_obj_t *t = JOBJ(vm, o);
    if (ta_oob(vm, o)) return 0;
    if (t->x2 & TA_TRACK) return (JOBJ(vm, t->x0)->x1 - t->x1) / k_ta_size[ta_kind(vm, o)];
    return t->x2 & TA_LEN_MASK;
}

static uint32_t ta_off(js_vm_t *vm, uint32_t o) { return ta_oob(vm, o) ? 0 : JOBJ(vm, o)->x1; }

static int dv_oob(js_vm_t *vm, uint32_t o) {
    js_obj_t *v = JOBJ(vm, o);
    uint32_t b = v->x0, bl;
    if (js_abuf_detached(vm, b)) return 1;
    bl = JOBJ(vm, b)->x1;
    if (v->x2 & DV_TRACK) return v->x1 > bl;
    return v->x1 > bl || (v->x2 & DV_LEN_MASK) > bl - v->x1;
}

static uint32_t dv_len(js_vm_t *vm, uint32_t o) {
    js_obj_t *v = JOBJ(vm, o);
    if (dv_oob(vm, o)) return 0;
    if (v->x2 & DV_TRACK) return JOBJ(vm, v->x0)->x1 - v->x1;
    return v->x2 & DV_LEN_MASK;
}

static jv detached_err(js_vm_t *vm, const char *what) {
    js_sb_t b;
    js_sb_init(vm, &b);
    js_sb_put(vm, &b, "Cannot perform ", 15);
    js_sb_put(vm, &b, what, cslen(what));
    js_sb_put(vm, &b, " on a detached ArrayBuffer", 26);
    return js_throw(vm, jv_obj(js_error_new(vm, JE_TYPE, js_sb_finish(vm, &b))));
}

static jv ta_detached_err(js_vm_t *vm, const char *method) {
    char m[64];
    int k = 0, j;
    const char *a = "%TypedArray%.prototype.";
    for (j = 0; a[j]; j++) m[k++] = a[j];
    for (j = 0; method[j] && k < 62; j++) m[k++] = method[j];
    m[k] = 0;
    return detached_err(vm, m);
}

static uint8_t *ta_ptr(js_vm_t *vm, uint32_t o) {
    uint8_t *b = buf_bytes(vm, JOBJ(vm, o)->x0);
    return b ? b + JOBJ(vm, o)->x1 : 0;
}

static uint32_t ta_view(js_vm_t *vm, int kind, uint32_t buf, uint32_t off, uint32_t len) {
    uint32_t o = js_obj_new(vm, JS_CLASS_TYPED, vm->p_ta[kind]);
    if (!o) return 0;
    JOBJ(vm, o)->x0 = buf;
    JOBJ(vm, o)->x1 = off;
    JOBJ(vm, o)->x2 = ((uint32_t)kind << TA_KIND_SHIFT) | (len & TA_LEN_MASK);
    return o;
}

/* a new typed array of len zero elements */
uint32_t js_typed_new(js_vm_t *vm, int kind, uint32_t len) {
    uint32_t bytes, buf;
    if (kind < 0 || kind >= TK_COUNT) return 0;
    if (len > TA_MAX_BYTES / k_ta_size[kind]) {
        js_throw_err(vm, JE_RANGE, "Array buffer allocation failed (the guest keeps 1 MiB per buffer)");
        return 0;
    }
    bytes = len * k_ta_size[kind];
    buf = abuf_new(vm, bytes);
    if (!buf) return 0;
    return ta_view(vm, kind, buf, 0, len);
}

/* ---- element read and write ---- */

static uint32_t rd_le(const uint8_t *p, int n) {
    uint32_t v = 0;
    int i;
    for (i = n - 1; i >= 0; i--) v = (v << 8) | p[i];
    return v;
}

static void wr_le(uint8_t *p, uint32_t v, int n) {
    int i;
    for (i = 0; i < n; i++) { p[i] = (uint8_t)v; v >>= 8; }
}

static jv elem_read(int kind, const uint8_t *p) {
    uint32_t v;
    switch (kind) {
    case TK_I8: return jv_int((int8_t)p[0]);
    case TK_U8: case TK_U8C: return jv_int(p[0]);
    case TK_I16: return jv_int((int16_t)rd_le(p, 2));
    case TK_U16: return jv_int((int32_t)rd_le(p, 2));
    case TK_I32: return jv_int((int32_t)rd_le(p, 4));
    case TK_U32:
        v = rd_le(p, 4);
        return v <= 0x7FFFFFFFu ? jv_int((int32_t)v) : jv_num(jf_from_u32(v));
    case TK_F32: return jv_num(js_f32_to_f64(rd_le(p, 4)));
    default: return jv_num((jf64)rd_le(p, 4) | ((jf64)rd_le(p + 4, 4) << 32));
    }
}

/* Uint8Clamped: ToUint8Clamp (round half to even, clamp) */
static uint32_t clamp_u8(jf64 d) {
    jf64 f, half;
    if (jf_isnan(d) || jf_le(d, JF_ZERO)) return 0;
    if (jf_le(jf_from_u32(255), d)) return 255;
    f = jf_floor(d);
    half = jf_add(f, 0x3FE0000000000000ULL);
    if (jf_lt(half, d)) return jf_to_u32(f) + 1u;
    if (jf_lt(d, half)) return jf_to_u32(f);
    return (jf_to_u32(f) & 1u) ? jf_to_u32(f) + 1u : jf_to_u32(f);
}

static void elem_write(int kind, uint8_t *p, jf64 d) {
    switch (kind) {
    case TK_I8: case TK_U8: p[0] = (uint8_t)jf_to_u32(d); return;
    case TK_U8C: p[0] = (uint8_t)clamp_u8(d); return;
    case TK_I16: case TK_U16: wr_le(p, jf_to_u32(d), 2); return;
    case TK_I32: case TK_U32: wr_le(p, jf_to_u32(d), 4); return;
    case TK_F32: wr_le(p, js_f64_to_f32(d), 4); return;
    default: wr_le(p, (uint32_t)d, 4); wr_le(p + 4, (uint32_t)(d >> 32), 4); return;
    }
}

jv js_typed_get(js_vm_t *vm, uint32_t o, uint32_t idx) {
    int kind = ta_kind(vm, o);
    uint8_t *p;
    if (idx >= js_typed_len(vm, o)) return jv_undef();
    p = ta_ptr(vm, o);
    if (!p) return jv_undef();
    return elem_read(kind, p + idx * k_ta_size[kind]);
}

static jf64 elem_f64(js_vm_t *vm, uint32_t o, uint32_t idx) {
    return jv_f64(js_typed_get(vm, o, idx));
}

/* o[idx] = v: ToNumber first (it may run a valueOf), then the bound */
int js_typed_put(js_vm_t *vm, uint32_t o, uint32_t idx, jv v) {
    jf64 d = jv_is_num(v) ? jv_f64(v) : js_to_number(vm, v);
    int kind;
    uint8_t *p;
    if (vm->ctl) return 0;
    if (idx >= js_typed_len(vm, o)) return 1;
    kind = ta_kind(vm, o);
    p = ta_ptr(vm, o);
    if (p) elem_write(kind, p + idx * k_ta_size[kind], d);
    return 1;
}

/* is key a canonical numeric string? 0 no; 1 yes, *idx the index or
 * 0xFFFFFFFF when it is not a valid one (negative, fraction, -0, too big) */
int js_typed_key(js_vm_t *vm, uint32_t o, uint32_t key, uint32_t *idx) {
    js_str_t *s;
    char c;
    jf64 n;
    uint32_t back;
    if (JS_KEY_IS_SYM(vm, key)) return 0;
    if (js_str_index_key(vm, key, idx)) {
        if (*idx >= js_typed_len(vm, o)) *idx = 0xFFFFFFFFu;
        return 1;
    }
    s = JSTR(vm, key);
    if (!s->len) return 0;
    c = s->s[0];
    if (!((c >= '0' && c <= '9') || c == '-' || c == 'I' || c == 'N')) return 0;
    if (s->len == 2 && s->s[0] == '-' && s->s[1] == '0') { *idx = 0xFFFFFFFFu; return 1; }
    n = js_str_to_num(vm, key);
    back = js_num_to_str(vm, n);
    if (!back || !js_str_eq(vm, back, key)) return 0;
    *idx = 0xFFFFFFFFu;
    return 1;
}

static int is_typed(js_vm_t *vm, jv v) { return v.t == JT_OBJ && JOBJ(vm, v.a)->cls == JS_CLASS_TYPED; }

/* the bytes behind an ArrayBuffer, a typed array or a DataView (TextDecoder, fetch) */
uint8_t *js_buffer_bytes(js_vm_t *vm, jv v, uint32_t *len) {
    js_obj_t *o;
    *len = 0;
    if (v.t != JT_OBJ) return 0;
    o = JOBJ(vm, v.a);
    if (o->cls == JS_CLASS_ABUF) { *len = o->x1; return buf_bytes(vm, v.a); }
    if (o->cls == JS_CLASS_TYPED) {
        *len = js_typed_len(vm, v.a) * k_ta_size[ta_kind(vm, v.a)];
        return *len ? ta_ptr(vm, v.a) : 0;
    }
    if (o->cls == JS_CLASS_DVIEW) {
        uint8_t *b = buf_bytes(vm, o->x0);
        *len = dv_len(vm, v.a);
        return b && *len ? b + o->x1 : 0;
    }
    return 0;
}

/* Lot 152: the parts of an ArrayBufferView (byte streams, wf_jsstream.c):
 * its buffer, byte offset, byte length and kind (-1 for a DataView);
 * 0 when v is no view */
int js_view_parts(js_vm_t *vm, jv v, uint32_t *buf, uint32_t *off, uint32_t *blen, int *kind) {
    js_obj_t *o;
    if (v.t != JT_OBJ) return 0;
    o = JOBJ(vm, v.a);
    if (o->cls == JS_CLASS_TYPED) {
        *kind = ta_kind(vm, v.a);
        *buf = o->x0;
        *off = ta_off(vm, v.a);
        *blen = js_typed_len(vm, v.a) * k_ta_size[*kind];
        return 1;
    }
    if (o->cls == JS_CLASS_DVIEW) {
        *kind = -1;
        *buf = o->x0;
        *off = dv_oob(vm, v.a) ? 0 : o->x1;
        *blen = dv_len(vm, v.a);
        return 1;
    }
    return 0;
}

/* the element size of a view kind (1 for a DataView) */
int js_view_esize(int kind) { return kind >= 0 && kind < TK_COUNT ? k_ta_size[kind] : 1; }

/* a new view of kind over buf: count elements from the byte offset off
 * (bytes for a DataView); the caller checks the bounds */
uint32_t js_view_make(js_vm_t *vm, int kind, uint32_t buf, uint32_t off, uint32_t count) {
    uint32_t o;
    if (kind >= 0) return kind < TK_COUNT ? ta_view(vm, kind, buf, off, count) : 0;
    o = js_obj_new(vm, JS_CLASS_DVIEW, vm->p_dview);
    if (!o) return 0;
    JOBJ(vm, o)->x0 = buf;
    JOBJ(vm, o)->x1 = off;
    JOBJ(vm, o)->x2 = count;
    return o;
}

int js_is_buffer_source(js_vm_t *vm, jv v) {
    int c;
    if (v.t != JT_OBJ) return 0;
    c = JOBJ(vm, v.a)->cls;
    return c == JS_CLASS_ABUF || c == JS_CLASS_TYPED || c == JS_CLASS_DVIEW;
}

/* ---- construction ---- */

static jv need_new(js_vm_t *vm, const char *name) {
    js_sb_t sb;
    js_sb_init(vm, &sb);
    js_sb_put(vm, &sb, "Constructor ", 12);
    js_sb_put(vm, &sb, name, cslen(name));
    js_sb_put(vm, &sb, " requires 'new'", 15);
    return js_throw_err2(vm, JE_TYPE, "", js_sb_finish(vm, &sb));
}

/* the object a constructor returns: o, or the this of a subclass's super() */
static uint32_t adopt(js_vm_t *vm, uint32_t o) {
    uint32_t s = vm->super_this;
    if (o && s && JOBJ(vm, s)->cls == JS_CLASS_OBJECT) {
        js_obj_t *d = JOBJ(vm, s), *f = JOBJ(vm, o);
        d->cls = f->cls;
        d->x0 = f->x0;
        d->x1 = f->x1;
        d->x2 = f->x2;
        vm->super_this = 0;
        return s;
    }
    return o;
}

static jv msg2(js_vm_t *vm, int kind, const char *a, const char *b, const char *c) {
    js_sb_t sb;
    js_sb_init(vm, &sb);
    js_sb_put(vm, &sb, a, cslen(a));
    js_sb_put(vm, &sb, b, cslen(b));
    js_sb_put(vm, &sb, c, cslen(c));
    return js_throw_err2(vm, kind, "", js_sb_finish(vm, &sb));
}

/* copy the values of an array (jv) into a fresh typed array */
static uint32_t ta_from_values(js_vm_t *vm, int kind, uint32_t arr) {
    uint32_t len = JOBJ(vm, arr)->alen, o, i;
    o = js_typed_new(vm, kind, len);
    for (i = 0; o && i < len && !vm->ctl; i++) {
        jv x = js_array_get(vm, arr, i);
        js_typed_put(vm, o, i, x.t == JT_EMPTY ? jv_undef() : x);
    }
    return vm->ctl ? 0 : o;
}

static jv ta_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t kind) {
    int in_new = vm->in_new || vm->super_this, ok, size = k_ta_size[kind];
    const char *name = k_ta_names[kind];
    jv a0 = JARG(0);
    uint32_t o = 0;
    (void)thisv;
    if (!in_new) return need_new(vm, name);
    if (a0.t != JT_OBJ) {
        uint32_t len = to_index(vm, a0, "Invalid typed array length: ", &ok);
        if (!ok) return jv_undef();
        o = js_typed_new(vm, (int)kind, len);
    } else if (JOBJ(vm, a0.a)->cls == JS_CLASS_ABUF) {
        uint32_t blen, off, len = 0;
        off = to_index(vm, JARG(1), "Start offset is outside the bounds of the buffer: ", &ok);
        if (!ok) return jv_undef();
        if (JARG(2).t != JT_UNDEF) {
            len = to_index(vm, JARG(2), "Invalid typed array length: ", &ok);
            if (!ok) return jv_undef();
        }
        if (js_abuf_detached(vm, a0.a)) return detached_err(vm, "Construct");
        blen = JOBJ(vm, a0.a)->x1;
        if (ab_resizable(vm, a0.a) && JARG(2).t == JT_UNDEF) {      /* Lot 153: a length-tracking view */
            if (off % (uint32_t)size) return msg2(vm, JE_RANGE, "start offset of ", name, size == 2 ? " should be a multiple of 2" : size == 4 ? " should be a multiple of 4" : " should be a multiple of 8");
            if (off > blen) return js_throw_err2(vm, JE_RANGE, "Start offset ", js_str_cat(vm, js_num_to_str(vm, jf_from_u32(off)), js_str_c(vm, " is outside the bounds of the buffer")));
            o = ta_view(vm, (int)kind, a0.a, off, 0);
            if (!o) return jv_undef();
            JOBJ(vm, o)->x2 |= TA_TRACK;
            return jv_obj(adopt(vm, o));
        }
        if (off % (uint32_t)size) return msg2(vm, JE_RANGE, "start offset of ", name, size == 2 ? " should be a multiple of 2" : size == 4 ? " should be a multiple of 4" : " should be a multiple of 8");
        if (JARG(2).t == JT_UNDEF) {
            if (blen % (uint32_t)size) return msg2(vm, JE_RANGE, "byte length of ", name, size == 2 ? " should be a multiple of 2" : size == 4 ? " should be a multiple of 4" : " should be a multiple of 8");
            if (off > blen) return js_throw_err2(vm, JE_RANGE, "Start offset ", js_str_cat(vm, js_num_to_str(vm, jf_from_u32(off)), js_str_c(vm, " is outside the bounds of the buffer")));
            len = (blen - off) / (uint32_t)size;
        } else {
            if (off % (uint32_t)size) return msg2(vm, JE_RANGE, "start offset of ", name, size == 2 ? " should be a multiple of 2" : size == 4 ? " should be a multiple of 4" : " should be a multiple of 8");
            if (off > blen || len > (blen - off) / (uint32_t)size)
                return js_throw_err2(vm, JE_RANGE, "Invalid typed array length: ", js_num_to_str(vm, jf_from_u32(len)));
        }
        o = ta_view(vm, (int)kind, a0.a, off, len);
    } else if (is_typed(vm, a0)) {
        uint32_t len = js_typed_len(vm, a0.a), i;
        if (ta_oob(vm, a0.a)) return detached_err(vm, "Construct");
        o = js_typed_new(vm, (int)kind, len);
        for (i = 0; o && i < len; i++) {
            uint8_t *p = ta_ptr(vm, o);
            elem_write((int)kind, p + i * (uint32_t)size, elem_f64(vm, a0.a, i));
        }
    } else {
        uint32_t arr = 0;
        jv itf = js_get(vm, a0, vm->sym_iterator);
        if (vm->ctl) return jv_undef();
        if (!jv_is_nullish(itf)) {
            js_iter_values(vm, a0, &arr);
            if (vm->ctl || !arr) return jv_undef();
            o = ta_from_values(vm, (int)kind, arr);
        } else {
            uint32_t len = 0, i;
            js_length_of(vm, a0, &len);
            if (vm->ctl) return jv_undef();
            o = js_typed_new(vm, (int)kind, len);
            for (i = 0; o && i < len && !vm->ctl; i++) {
                jv x = js_get_v(vm, a0, jv_int((int32_t)i));
                if (vm->ctl) break;
                js_typed_put(vm, o, i, x);
            }
        }
    }
    if (!o || vm->ctl) return jv_undef();
    return jv_obj(adopt(vm, o));
}

static jv typed_abstract(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)thisv; (void)argv; (void)argc; (void)m;
    return js_throw_err(vm, JE_TYPE, "Abstract class TypedArray not directly constructable");
}

/* ---- %TypedArray%.prototype methods ---- */

enum {
    TM_AT = 0, TM_COPYWITHIN, TM_ENTRIES, TM_EVERY, TM_FILL, TM_FILTER, TM_FIND, TM_FINDINDEX, TM_FINDLAST,
    TM_FINDLASTINDEX, TM_FOREACH, TM_INCLUDES, TM_INDEXOF, TM_JOIN, TM_KEYS, TM_LASTINDEXOF, TM_MAP, TM_REDUCE,
    TM_REDUCERIGHT, TM_REVERSE, TM_SET, TM_SLICE, TM_SOME, TM_SORT, TM_SUBARRAY, TM_TOLOCALE, TM_TOREVERSED,
    TM_TOSORTED, TM_TOSTRING, TM_VALUES, TM_WITH, TM_COUNT
};
static const char *const k_tm_names[TM_COUNT] = {
    "at", "copyWithin", "entries", "every", "fill", "filter", "find", "findIndex", "findLast",
    "findLastIndex", "forEach", "includes", "indexOf", "join", "keys", "lastIndexOf", "map", "reduce",
    "reduceRight", "reverse", "set", "slice", "some", "sort", "subarray", "toLocaleString", "toReversed",
    "toSorted", "toString", "values", "with"
};
static const uint8_t k_tm_len[TM_COUNT] = {
    1, 2, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 0, 1, 2, 1, 1, 2, 0, 0, 1, 0, 0, 2
};

static int ta_this(js_vm_t *vm, jv thisv, const char *method) {
    if (is_typed(vm, thisv)) {
        if (!ta_oob(vm, thisv.a)) return 1;
        /* Lot 153: ValidateTypedArray (subarray builds a view: Construct) */
        if (method[0] == 's' && method[1] == 'u' && method[2] == 'b') detached_err(vm, "Construct");
        else ta_detached_err(vm, method);
        return 0;
    }
    js_throw_err2(vm, JE_TYPE, "this is not a typed array: ", js_str_c(vm, method));
    return 0;
}

static jv need_fn(js_vm_t *vm, jv f) {
    uint32_t s = f.t == JT_SYM ? js_sym_descr(vm, f.a) : js_to_string(vm, f);
    if (vm->ctl) return jv_undef();
    return js_throw_err2(vm, JE_TYPE, "", js_str_cat(vm, s, js_str_c(vm, " is not a function")));
}

/* default sort order: numbers ascending, -0 before +0, NaN last */
static int num_cmp(jf64 a, jf64 b) {
    int an = jf_isnan(a), bn = jf_isnan(b);
    if (an || bn) return an - bn;
    if (jf_lt(a, b)) return -1;
    if (jf_lt(b, a)) return 1;
    if (jf_iszero(a) && jf_iszero(b)) return jf_signbit(b) - jf_signbit(a);
    return 0;
}

/* stable merge sort of n jf64 in v (tmp: n more); cmp 0 for the default order */
static int sort_vals(js_vm_t *vm, jf64 *v, jf64 *tmp, uint32_t n, jv cmp) {
    uint32_t width, i;
    for (width = 1; width < n; width *= 2u) {
        for (i = 0; i < n; i += 2u * width) {
            uint32_t lo = i, mid = i + width < n ? i + width : n, hi = i + 2u * width < n ? i + 2u * width : n;
            uint32_t a = lo, b = mid, k = lo;
            while (a < mid && b < hi) {
                int c;
                if (cmp.t == JT_UNDEF) {
                    c = num_cmp(v[b], v[a]) < 0 ? 1 : 0;
                } else {
                    jv args[2], r;
                    jf64 d;
                    args[0] = jv_num(v[b]);
                    args[1] = jv_num(v[a]);
                    r = js_call(vm, cmp, jv_undef(), args, 2);
                    if (vm->ctl) return 0;
                    d = js_to_number(vm, r);
                    if (vm->ctl) return 0;
                    c = jf_lt(d, JF_ZERO) ? 1 : 0;   /* b strictly before a */
                }
                tmp[k++] = c ? v[b++] : v[a++];
            }
            while (a < mid) tmp[k++] = v[a++];
            while (b < hi) tmp[k++] = v[b++];
        }
        for (i = 0; i < n; i++) v[i] = tmp[i];
    }
    return 1;
}

/* the elements of o as jf64 in a fresh leaf block (2 * len for sort scratch) */
static jf64 *snapshot(js_vm_t *vm, uint32_t o, uint32_t len, int twice, uint32_t *ref) {
    uint32_t r, i;
    jf64 *v;
    *ref = 0;
    if (!len) return 0;
    r = js_alloc_k(vm, len * 8u * (twice ? 2u : 1u), JK_LEAF);
    if (!r) return 0;
    v = (jf64 *)JPTR(vm, r);
    for (i = 0; i < len; i++) v[i] = elem_f64(vm, o, i);
    *ref = r;
    return v;
}

static uint32_t ta_copy(js_vm_t *vm, uint32_t o) {
    uint32_t len = js_typed_len(vm, o), r;
    int kind = ta_kind(vm, o);
    r = js_typed_new(vm, kind, len);
    if (r && len) {
        uint8_t *s = ta_ptr(vm, o), *d = ta_ptr(vm, r);
        uint32_t i, n = len * k_ta_size[kind];
        for (i = 0; i < n; i++) d[i] = s[i];
    }
    return r;
}

static jv ta_join(js_vm_t *vm, uint32_t o, uint32_t sep, int locale) {
    js_sb_t sb;
    uint32_t len = js_typed_len(vm, o), i;
    js_sb_init(vm, &sb);
    for (i = 0; i < len && !vm->ctl; i++) {
        jv x = js_typed_get(vm, o, i);
        if (i) js_sb_str(vm, &sb, sep);
        if (locale) {
            jv f = js_get_c(vm, x, "toLocaleString"), s;
            if (vm->ctl) return jv_undef();
            s = js_call(vm, f, x, 0, 0);
            if (vm->ctl) return jv_undef();
            js_sb_str(vm, &sb, js_to_string(vm, s));
        } else {
            js_sb_str(vm, &sb, js_num_to_str(vm, jv_f64(x)));
        }
    }
    if (vm->ctl) return jv_undef();
    return jv_str(js_sb_finish(vm, &sb));
}

/* snapshot arrays for keys() / values() / entries() */
static jv ta_iter(js_vm_t *vm, uint32_t o, int what) {
    uint32_t len = js_typed_len(vm, o), arr = js_array_new(vm, len ? len : 1u), i, it;
    for (i = 0; arr && i < len && !vm->ctl; i++) {
        jv x = what == 0 ? jv_int((int32_t)i) : js_typed_get(vm, o, i);
        if (what == 2) {
            uint32_t pair = js_array_new(vm, 2);
            if (!pair) return jv_undef();
            js_array_push(vm, pair, jv_int((int32_t)i));
            js_array_push(vm, pair, js_typed_get(vm, o, i));
            x = jv_obj(pair);
        }
        js_array_push(vm, arr, x);
    }
    if (!arr || vm->ctl) return jv_undef();
    it = js_iter_over(vm, arr);
    return it ? jv_obj(it) : jv_undef();
}

static jv ta_set(js_vm_t *vm, uint32_t o, jv src, jv offv) {
    uint32_t len = js_typed_len(vm, o), slen = 0, i, ref;
    jf64 n = offv.t == JT_UNDEF ? JF_ZERO : js_to_integer(vm, offv);
    int64_t off;
    if (vm->ctl) return jv_undef();
    if (jf_lt(n, JF_ZERO)) return js_throw_err(vm, JE_RANGE, "offset is out of bounds");
    off = clampi(n, 0, (int64_t)1 << 53);
    if (ta_oob(vm, o)) return ta_detached_err(vm, "set");       /* Lot 153: the offset's valueOf may detach */
    len = js_typed_len(vm, o);
    if (is_typed(vm, src)) {
        jf64 *v;
        if (ta_oob(vm, src.a)) return ta_detached_err(vm, "set");
        slen = js_typed_len(vm, src.a);
        if ((int64_t)slen + off > (int64_t)len) return js_throw_err(vm, JE_RANGE, "offset is out of bounds");
        v = snapshot(vm, src.a, slen, 0, &ref);      /* the source may share the bytes */
        if (slen && !v) return jv_undef();
        for (i = 0; i < slen; i++) {
            int kind = ta_kind(vm, o);
            elem_write(kind, ta_ptr(vm, o) + ((uint32_t)off + i) * k_ta_size[kind], v[i]);
        }
        return jv_undef();
    }
    if (src.t != JT_OBJ) {
        uint32_t so = js_to_object(vm, src);
        if (vm->ctl) return jv_undef();
        src = jv_obj(so);
    }
    js_length_of(vm, src, &slen);
    if (vm->ctl) return jv_undef();
    if ((int64_t)slen + off > (int64_t)len) return js_throw_err(vm, JE_RANGE, "offset is out of bounds");
    for (i = 0; i < slen && !vm->ctl; i++) {
        jv x = js_get_v(vm, src, jv_int((int32_t)i));
        if (vm->ctl) break;
        js_typed_put(vm, o, (uint32_t)off + i, x);
    }
    return jv_undef();
}

static jv ta_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t o, len, i, ref = 0, r;
    int kind, size;
    jv f = JARG(0), targ = JARG(1);
    if (!ta_this(vm, thisv, k_tm_names[m])) return jv_undef();
    o = thisv.a;
    len = js_typed_len(vm, o);
    kind = ta_kind(vm, o);
    size = k_ta_size[kind];
    switch (m) {
    case TM_AT: {
        int64_t k;
        jf64 n = js_to_integer(vm, JARG(0));
        if (vm->ctl) return jv_undef();
        k = clampi(n, -((int64_t)1 << 53), (int64_t)1 << 53);
        if (k < 0) k += len;
        if (k < 0 || k >= (int64_t)len) return jv_undef();
        return js_typed_get(vm, o, (uint32_t)k);
    }
    case TM_COPYWITHIN: {
        int64_t to = rel_index(vm, JARG(0), len, 0), from = rel_index(vm, JARG(1), len, 0), fin, cnt;
        uint8_t *p;
        fin = rel_index(vm, JARG(2), len, len);
        if (vm->ctl) return jv_undef();
        if (ta_oob(vm, o)) return ta_detached_err(vm, "copyWithin");    /* Lot 153: user code may detach */
        len = js_typed_len(vm, o);
        if (to > (int64_t)len) to = len;
        if (fin > (int64_t)len) fin = len;
        cnt = fin - from;
        if (cnt > (int64_t)len - to) cnt = (int64_t)len - to;
        if (cnt > 0) {
            uint32_t bs = (uint32_t)cnt * (uint32_t)size, d = (uint32_t)to * (uint32_t)size, s = (uint32_t)from * (uint32_t)size;
            p = ta_ptr(vm, o);
            if (d < s) for (i = 0; i < bs; i++) p[d + i] = p[s + i];
            else for (i = bs; i > 0; i--) p[d + i - 1] = p[s + i - 1];
        }
        return thisv;
    }
    case TM_ENTRIES: return ta_iter(vm, o, 2);
    case TM_KEYS: return ta_iter(vm, o, 0);
    case TM_VALUES: return ta_iter(vm, o, 1);
    case TM_EVERY: case TM_SOME: case TM_FIND: case TM_FINDINDEX: case TM_FOREACH:
    case TM_FINDLAST: case TM_FINDLASTINDEX: {
        int back = m == TM_FINDLAST || m == TM_FINDLASTINDEX;
        if (!js_is_callable(vm, f)) return need_fn(vm, f);
        for (i = 0; i < len && !vm->ctl; i++) {
            uint32_t k = back ? len - 1u - i : i;
            jv args[3], res;
            int t;
            args[0] = js_typed_get(vm, o, k);
            args[1] = jv_int((int32_t)k);
            args[2] = thisv;
            res = js_call(vm, f, targ, args, 3);
            if (vm->ctl) return jv_undef();
            if (m == TM_FOREACH) continue;
            t = js_truthy(vm, res);
            if (m == TM_EVERY && !t) return jv_bool(0);
            if (m == TM_SOME && t) return jv_bool(1);
            if ((m == TM_FIND || m == TM_FINDLAST) && t) return args[0];
            if ((m == TM_FINDINDEX || m == TM_FINDLASTINDEX) && t) return jv_int((int32_t)k);
        }
        if (vm->ctl) return jv_undef();
        if (m == TM_EVERY) return jv_bool(1);
        if (m == TM_SOME) return jv_bool(0);
        if (m == TM_FINDINDEX || m == TM_FINDLASTINDEX) return jv_int(-1);
        return jv_undef();
    }
    case TM_FILL: {
        jf64 d = js_to_number(vm, JARG(0));
        int64_t a, b;
        if (vm->ctl) return jv_undef();
        a = rel_index(vm, JARG(1), len, 0);
        b = rel_index(vm, JARG(2), len, len);
        if (vm->ctl) return jv_undef();
        if (ta_oob(vm, o)) return ta_detached_err(vm, "fill");
        if (b > (int64_t)js_typed_len(vm, o)) b = js_typed_len(vm, o);
        for (; a < b; a++) elem_write(kind, ta_ptr(vm, o) + (uint32_t)a * (uint32_t)size, d);
        return thisv;
    }
    case TM_FILTER: case TM_MAP: {
        uint32_t keep;
        if (!js_is_callable(vm, f)) return need_fn(vm, f);
        keep = js_array_new(vm, len ? len : 1u);
        for (i = 0; keep && i < len && !vm->ctl; i++) {
            jv args[3], res;
            args[0] = js_typed_get(vm, o, i);
            args[1] = jv_int((int32_t)i);
            args[2] = thisv;
            res = js_call(vm, f, targ, args, 3);
            if (vm->ctl) return jv_undef();
            if (m == TM_MAP) js_array_push(vm, keep, res);
            else if (js_truthy(vm, res)) js_array_push(vm, keep, args[0]);
        }
        if (!keep || vm->ctl) return jv_undef();
        r = ta_from_values(vm, kind, keep);
        return r ? jv_obj(r) : jv_undef();
    }
    case TM_INCLUDES: case TM_INDEXOF: case TM_LASTINDEXOF: {
        jv x = JARG(0);
        int64_t k;
        if (!len) return m == TM_INCLUDES ? jv_bool(0) : jv_int(-1);
        if (m == TM_LASTINDEXOF) {
            k = (int64_t)len - 1;
            if (argc > 1) {
                jf64 n = js_to_integer(vm, argv[1]);
                int64_t q;
                if (vm->ctl) return jv_undef();
                q = clampi(n, -((int64_t)1 << 53), (int64_t)1 << 53);
                k = q < 0 ? (int64_t)len + q : (q > (int64_t)len - 1 ? (int64_t)len - 1 : q);
            }
            if (!jv_is_num(x)) return jv_int(-1);
            for (; k >= 0; k--) if (jf_eq(elem_f64(vm, o, (uint32_t)k), jv_f64(x))) return jv_int((int32_t)k);
            return jv_int(-1);
        }
        k = rel_index(vm, JARG(1), len, 0);
        if (vm->ctl) return jv_undef();
        if (!jv_is_num(x)) return m == TM_INCLUDES ? jv_bool(0) : jv_int(-1);
        for (; k < (int64_t)len; k++) {
            jf64 e = elem_f64(vm, o, (uint32_t)k), want = jv_f64(x);
            if (m == TM_INCLUDES ? (jf_eq(e, want) || (jf_isnan(e) && jf_isnan(want))) : jf_eq(e, want))
                return m == TM_INCLUDES ? jv_bool(1) : jv_int((int32_t)k);
        }
        return m == TM_INCLUDES ? jv_bool(0) : jv_int(-1);
    }
    case TM_JOIN: {
        uint32_t sep = JARG(0).t == JT_UNDEF ? js_str_c(vm, ",") : js_to_string(vm, argv[0]);
        if (vm->ctl) return jv_undef();
        return ta_join(vm, o, sep, 0);
    }
    case TM_TOSTRING: return ta_join(vm, o, js_str_c(vm, ","), 0);
    case TM_TOLOCALE: return ta_join(vm, o, js_str_c(vm, ","), 1);
    case TM_REDUCE: case TM_REDUCERIGHT: {
        jv acc;
        uint32_t k = 0;
        int back = m == TM_REDUCERIGHT;
        if (!js_is_callable(vm, f)) return need_fn(vm, f);
        if (argc > 1) acc = argv[1];
        else {
            if (!len) return js_throw_err(vm, JE_TYPE, "Reduce of empty array with no initial value");
            acc = js_typed_get(vm, o, back ? len - 1u : 0u);
            k = 1;
        }
        for (; k < len && !vm->ctl; k++) {
            uint32_t idx = back ? len - 1u - k : k;
            jv args[4];
            args[0] = acc;
            args[1] = js_typed_get(vm, o, idx);
            args[2] = jv_int((int32_t)idx);
            args[3] = thisv;
            acc = js_call(vm, f, jv_undef(), args, 4);
        }
        return vm->ctl ? jv_undef() : acc;
    }
    case TM_REVERSE: case TM_TOREVERSED: {
        uint32_t t = m == TM_REVERSE ? o : ta_copy(vm, o);
        uint8_t *p, tmp[8];
        int b;
        if (!t) return jv_undef();
        p = ta_ptr(vm, t);
        for (i = 0; p && i < len / 2u; i++) {
            uint8_t *x = p + i * (uint32_t)size, *y = p + (len - 1u - i) * (uint32_t)size;
            for (b = 0; b < size; b++) { tmp[b] = x[b]; x[b] = y[b]; y[b] = tmp[b]; }
        }
        return jv_obj(t);
    }
    case TM_SET: return ta_set(vm, o, JARG(0), JARG(1));
    case TM_SLICE: {
        int64_t a = rel_index(vm, JARG(0), len, 0), b, n;
        uint8_t *s, *d;
        b = rel_index(vm, JARG(1), len, len);
        if (vm->ctl) return jv_undef();
        n = b > a ? b - a : 0;
        r = js_typed_new(vm, kind, (uint32_t)n);
        if (!r) return jv_undef();
        if (n > 0 && ta_oob(vm, o)) return ta_detached_err(vm, "slice");
        if (a + n > (int64_t)js_typed_len(vm, o)) n = (int64_t)js_typed_len(vm, o) > a ? (int64_t)js_typed_len(vm, o) - a : 0;
        s = ta_ptr(vm, o);
        d = ta_ptr(vm, r);
        for (i = 0; i < (uint32_t)n * (uint32_t)size; i++) d[i] = s[(uint32_t)a * (uint32_t)size + i];
        return jv_obj(r);
    }
    case TM_SORT: case TM_TOSORTED: {
        jf64 *v;
        uint32_t t;
        if (f.t != JT_UNDEF && !js_is_callable(vm, f))
            return js_throw_err(vm, JE_TYPE, "The comparison function must be either a function or undefined");
        t = m == TM_SORT ? o : ta_copy(vm, o);
        if (!t) return jv_undef();
        v = snapshot(vm, t, len, 1, &ref);
        if (len && !v) return jv_undef();
        if (!sort_vals(vm, v, v + len, len, f)) return jv_undef();
        v = len ? (jf64 *)JPTR(vm, ref) : 0;
        for (i = 0; i < len && i < js_typed_len(vm, t); i++) elem_write(kind, ta_ptr(vm, t) + i * (uint32_t)size, v[i]);
        return jv_obj(t);
    }
    case TM_SUBARRAY: {
        int64_t a = rel_index(vm, JARG(0), len, 0), b, n;
        b = rel_index(vm, JARG(1), len, len);
        if (vm->ctl) return jv_undef();
        n = b > a ? b - a : 0;
        if (js_abuf_detached(vm, JOBJ(vm, o)->x0)) return detached_err(vm, "Construct");
        if ((JOBJ(vm, o)->x2 & TA_TRACK) && JARG(1).t == JT_UNDEF) {     /* Lot 153: subarray of a tracking view tracks */
            r = ta_view(vm, kind, JOBJ(vm, o)->x0, JOBJ(vm, o)->x1 + (uint32_t)a * (uint32_t)size, 0);
            if (r) JOBJ(vm, r)->x2 |= TA_TRACK;
            return r ? jv_obj(r) : jv_undef();
        }
        r = ta_view(vm, kind, JOBJ(vm, o)->x0, JOBJ(vm, o)->x1 + (uint32_t)a * (uint32_t)size, (uint32_t)n);
        return r ? jv_obj(r) : jv_undef();
    }
    case TM_WITH: {
        jf64 n = js_to_integer(vm, JARG(0)), d;
        int64_t k = clampi(n, -((int64_t)1 << 53), (int64_t)1 << 53);
        if (vm->ctl) return jv_undef();
        if (k < 0) k += len;
        d = js_to_number(vm, JARG(1));
        if (vm->ctl) return jv_undef();
        if (k < 0 || k >= (int64_t)js_typed_len(vm, o)) return js_throw_err(vm, JE_RANGE, "Invalid typed array index");
        r = ta_copy(vm, o);
        if (!r) return jv_undef();
        elem_write(kind, ta_ptr(vm, r) + (uint32_t)k * (uint32_t)size, d);
        return jv_obj(r);
    }
    default: return jv_undef();
    }
}

/* getters: buffer 0, byteLength 1, byteOffset 2, length 3, toStringTag 4 */
static jv ta_getter(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    (void)argv; (void)argc;
    if (!is_typed(vm, thisv)) {
        if (m == 4) return jv_undef();
        return js_throw_err(vm, JE_TYPE, "receiver is not a typed array");
    }
    switch (m) {
    case 0: return jv_obj(JOBJ(vm, thisv.a)->x0);
    case 1: return jv_num(jf_from_u32(js_typed_len(vm, thisv.a) * k_ta_size[ta_kind(vm, thisv.a)]));
    case 2: return jv_num(jf_from_u32(ta_off(vm, thisv.a)));
    case 3: return jv_num(jf_from_u32(js_typed_len(vm, thisv.a)));
    default: return jv_str(KEY(vm, k_ta_names[ta_kind(vm, thisv.a)]));
    }
}

/* Uint8Array.from / of on each constructor: magic kind | 0x100 for of */
static jv ta_static(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    int kind = (int)(m & 0xFFu), i;
    uint32_t arr = 0, o;
    (void)thisv;
    if (m & 0x100u) {
        o = js_typed_new(vm, kind, (uint32_t)argc);
        for (i = 0; o && i < argc && !vm->ctl; i++) js_typed_put(vm, o, (uint32_t)i, argv[i]);
        return o && !vm->ctl ? jv_obj(o) : jv_undef();
    }
    if (JARG(1).t != JT_UNDEF && !js_is_callable(vm, argv[1])) return need_fn(vm, argv[1]);
    if (jv_is_nullish(JARG(0))) return js_throw_err(vm, JE_TYPE, "Cannot convert undefined or null to object");
    if (JARG(0).t == JT_STR || (argv[0].t == JT_OBJ && !jv_is_nullish(js_get(vm, argv[0], vm->sym_iterator)))) {
        if (vm->ctl) return jv_undef();
        js_iter_values(vm, argv[0], &arr);
        if (vm->ctl || !arr) return jv_undef();
    } else {
        uint32_t len = 0, k;
        jv src = argv[0];
        if (vm->ctl) return jv_undef();
        if (src.t != JT_OBJ) { arr = js_array_new(vm, 1); goto mapped; }
        js_length_of(vm, src, &len);
        if (vm->ctl) return jv_undef();
        arr = js_array_new(vm, len ? len : 1u);
        for (k = 0; arr && k < len && !vm->ctl; k++) js_array_push(vm, arr, js_get_v(vm, src, jv_int((int32_t)k)));
        if (!arr || vm->ctl) return jv_undef();
    }
mapped:
    if (!arr) return jv_undef();
    if (JARG(1).t != JT_UNDEF) {
        uint32_t k;
        for (k = 0; k < JOBJ(vm, arr)->alen && !vm->ctl; k++) {
            jv args[2];
            args[0] = js_array_get(vm, arr, k);
            args[1] = jv_int((int32_t)k);
            js_array_set(vm, arr, k, js_call(vm, argv[1], JARG(2), args, 2));
        }
        if (vm->ctl) return jv_undef();
    }
    o = ta_from_values(vm, kind, arr);
    return o ? jv_obj(o) : jv_undef();
}

/* ---- ArrayBuffer ---- */

static jv abuf_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    int ok;
    uint32_t n, o, max = 0;
    int resizable = 0;
    (void)thisv; (void)m;
    if (!vm->in_new && !vm->super_this) return need_new(vm, "ArrayBuffer");
    n = to_index(vm, JARG(0), "Invalid array buffer length: ", &ok);
    if (!ok) return jv_undef();
    if (JARG(1).t == JT_OBJ) {          /* Lot 153: {maxByteLength} makes a resizable buffer */
        jv mx = js_get_c(vm, argv[1], "maxByteLength");
        if (vm->ctl) return jv_undef();
        if (mx.t != JT_UNDEF) {
            max = to_index(vm, mx, "Invalid array buffer max length: ", &ok);
            if (!ok) return jv_undef();
            if (n > max) return js_throw_err(vm, JE_RANGE, "Invalid array buffer max length");
            resizable = 1;
        }
    }
    o = abuf_new(vm, resizable ? max : n);
    if (!o) return jv_undef();
    if (resizable) {
        JOBJ(vm, o)->x1 = n;
        JOBJ(vm, o)->x2 = AB_RESIZABLE | (max & AB_MAX_MASK);
    }
    return jv_obj(adopt(vm, o));
}

static void abuf_detach(js_vm_t *vm, uint32_t b) {
    JOBJ(vm, b)->x0 = 0;
    JOBJ(vm, b)->x1 = 0;
    JOBJ(vm, b)->x2 = AB_DETACHED;
}

/* Lot 153: ArrayBufferCopyAndDetach. The new buffer takes the bytes
 * block when it is big enough (no copy: the old object only loses its
 * reference), else gets a copy; the old buffer is detached. keep 1
 * keeps the resizability. 0 after a throw. */
static uint32_t abuf_transfer(js_vm_t *vm, uint32_t b, uint32_t nlen, int keep) {
    js_obj_t *o = JOBJ(vm, b);
    uint32_t len = o->x1, cap = ab_max(vm, b), r, max = 0, i;
    int res = keep && ab_resizable(vm, b);
    if (res) {
        max = o->x2 & AB_MAX_MASK;
        if (nlen > max) {
            js_throw_err(vm, JE_RANGE, "ArrayBuffer.prototype.transfer: Invalid length parameter");
            return 0;
        }
    }
    if (nlen <= cap && (!res || max <= cap)) {
        r = js_obj_new(vm, JS_CLASS_ABUF, vm->p_abuf);
        if (!r) return 0;
        JOBJ(vm, r)->x0 = JOBJ(vm, b)->x0;
        JOBJ(vm, r)->x1 = nlen;
        JOBJ(vm, r)->x2 = res ? (AB_RESIZABLE | max) : 0;
        if (nlen > len) {
            uint8_t *p = buf_bytes(vm, r);
            for (i = len; p && i < nlen; i++) p[i] = 0;
        }
        if (nlen == 0 && !res) JOBJ(vm, r)->x0 = 0;
    } else {
        uint8_t *s, *d;
        r = abuf_new(vm, res ? max : nlen);
        if (!r) return 0;
        s = buf_bytes(vm, b);
        d = buf_bytes(vm, r);
        for (i = 0; i < len && i < nlen; i++) d[i] = s[i];
        JOBJ(vm, r)->x1 = nlen;
        if (res) JOBJ(vm, r)->x2 = AB_RESIZABLE | max;
    }
    abuf_detach(vm, b);
    return r;
}

/* for the engine (byte streams, structuredClone): transfer b keeping
 * its length and resizability; 0 after a throw (detached) */
uint32_t js_abuf_transfer(js_vm_t *vm, uint32_t b) {
    if (js_abuf_detached(vm, b)) {
        js_throw_err(vm, JE_TYPE, "Cannot transfer a detached ArrayBuffer");
        return 0;
    }
    return abuf_transfer(vm, b, JOBJ(vm, b)->x1, 1);
}

/* Lot 153: structured clone helpers (wf_jshist.c). A copy of buffer b
 * (resizable stays resizable with the same maxByteLength); 0 after a
 * throw, a DataCloneError-worthy detached buffer gives 0 with no throw */
uint32_t js_abuf_clone(js_vm_t *vm, uint32_t b) {
    uint32_t r, i, len = JOBJ(vm, b)->x1, cap = ab_max(vm, b);
    uint8_t *s, *d;
    if (js_abuf_detached(vm, b)) return 0;
    r = abuf_new(vm, cap);
    if (!r) return 0;
    s = buf_bytes(vm, b);
    d = buf_bytes(vm, r);
    for (i = 0; i < len; i++) d[i] = s[i];
    JOBJ(vm, r)->x1 = len;
    if (ab_resizable(vm, b)) JOBJ(vm, r)->x2 = AB_RESIZABLE | (cap & AB_MAX_MASK);
    return r;
}

/* an empty placeholder buffer (a transfer target) */
uint32_t js_abuf_placeholder(js_vm_t *vm) { return js_obj_new(vm, JS_CLASS_ABUF, vm->p_abuf); }

/* move the bytes of src into the placeholder dst; src is detached */
void js_abuf_move(js_vm_t *vm, uint32_t dst, uint32_t src) {
    JOBJ(vm, dst)->x0 = JOBJ(vm, src)->x0;
    JOBJ(vm, dst)->x1 = JOBJ(vm, src)->x1;
    JOBJ(vm, dst)->x2 = JOBJ(vm, src)->x2 & (AB_RESIZABLE | AB_MAX_MASK);
    if (!(JOBJ(vm, dst)->x2 & AB_RESIZABLE)) JOBJ(vm, dst)->x2 = 0;
    abuf_detach(vm, src);
}

/* the same view (kind, offset, length, tracking) over the buffer nb;
 * 0 when v's buffer is detached or v is out of bounds */
uint32_t js_view_clone(js_vm_t *vm, uint32_t v, uint32_t nb) {
    js_obj_t *o = JOBJ(vm, v);
    uint32_t r;
    if (o->cls == JS_CLASS_TYPED) {
        if (ta_oob(vm, v)) return 0;
        r = ta_view(vm, ta_kind(vm, v), nb, o->x1, 0);
        if (r) JOBJ(vm, r)->x2 = JOBJ(vm, v)->x2;
        return r;
    }
    if (dv_oob(vm, v)) return 0;
    r = js_obj_new(vm, JS_CLASS_DVIEW, vm->p_dview);
    if (!r) return 0;
    JOBJ(vm, r)->x0 = nb;
    JOBJ(vm, r)->x1 = o->x1;
    JOBJ(vm, r)->x2 = o->x2;
    return r;
}

/* byteLength 0, slice 1, isView 2 (static), resizable 3, maxByteLength 4,
 * Lot 153: detached 5, resize 6, transfer 7, transferToFixedLength 8 */
static jv abuf_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    static const char *const names[9] = { "byteLength", "slice", "isView", "resizable", "maxByteLength", "detached",
                                          "resize", "transfer", "transferToFixedLength" };
    uint32_t len, r, i;
    int64_t a, b, n;
    uint8_t *s, *d;
    if (m == 2) {
        jv v = JARG(0);
        return jv_bool(v.t == JT_OBJ && (JOBJ(vm, v.a)->cls == JS_CLASS_TYPED || JOBJ(vm, v.a)->cls == JS_CLASS_DVIEW));
    }
    if (thisv.t != JT_OBJ || JOBJ(vm, thisv.a)->cls != JS_CLASS_ABUF) {
        js_sb_t sb;
        if (m == 0 || m == 1 || (m >= 3 && m <= 5)) return js_throw_err(vm, JE_TYPE, "receiver is not an ArrayBuffer");
        js_sb_init(vm, &sb);
        js_sb_put(vm, &sb, "Method ArrayBuffer.prototype.", 29);
        js_sb_put(vm, &sb, names[m], cslen(names[m]));
        js_sb_put(vm, &sb, " called on incompatible receiver ", 33);
        js_sb_str(vm, &sb, js_to_string(vm, thisv));
        vm->ctl = CTL_NONE;
        return js_throw(vm, jv_obj(js_error_new(vm, JE_TYPE, js_sb_finish(vm, &sb))));
    }
    len = JOBJ(vm, thisv.a)->x1;
    switch (m) {
    case 0: return jv_num(jf_from_u32(len));
    case 4: return jv_num(jf_from_u32(ab_max(vm, thisv.a)));
    case 3: return jv_bool(ab_resizable(vm, thisv.a));
    case 5: return jv_bool(js_abuf_detached(vm, thisv.a));
    case 6: {
        int ok;
        uint32_t nl;
        if (!ab_resizable(vm, thisv.a))
            return js_throw_err(vm, JE_TYPE, "Method ArrayBuffer.prototype.resize called on incompatible receiver #<ArrayBuffer>");
        nl = to_index(vm, JARG(0), "ArrayBuffer.prototype.resize: Invalid length parameter ", &ok);
        if (!ok) return jv_undef();
        if (js_abuf_detached(vm, thisv.a)) return detached_err(vm, "ArrayBuffer.prototype.resize");
        if (nl > ab_max(vm, thisv.a)) return js_throw_err(vm, JE_RANGE, "ArrayBuffer.prototype.resize: Invalid length parameter");
        s = buf_bytes(vm, thisv.a);
        for (i = nl; s && i < len; i++) s[i] = 0;      /* a later growth reads zeros */
        JOBJ(vm, thisv.a)->x1 = nl;
        return jv_undef();
    }
    case 7: case 8: {
        int ok = 1;
        uint32_t nl = len;
        if (JARG(0).t != JT_UNDEF) {
            nl = to_index(vm, argv[0], "Invalid array buffer length: ", &ok);
            if (!ok) return jv_undef();
        }
        if (js_abuf_detached(vm, thisv.a)) return detached_err(vm, m == 7 ? "ArrayBuffer.prototype.transfer" : "ArrayBuffer.prototype.transferToFixedLength");
        if (nl > TA_MAX_BYTES) return js_throw_err(vm, JE_RANGE, "Array buffer allocation failed (the guest keeps 1 MiB per buffer)");
        r = abuf_transfer(vm, thisv.a, nl, m == 7);
        return r ? jv_obj(r) : jv_undef();
    }
    default: break;
    }
    a = rel_index(vm, JARG(0), len, 0);
    b = rel_index(vm, JARG(1), len, len);
    if (vm->ctl) return jv_undef();
    if (js_abuf_detached(vm, thisv.a)) return detached_err(vm, "ArrayBuffer.prototype.slice");
    n = b > a ? b - a : 0;
    r = abuf_new(vm, (uint32_t)n);
    if (!r) return jv_undef();
    len = JOBJ(vm, thisv.a)->x1;       /* a valueOf may have shrunk it */
    s = buf_bytes(vm, thisv.a);
    d = buf_bytes(vm, r);
    for (i = 0; i < (uint32_t)n && (uint32_t)a + i < len; i++) d[i] = s[(uint32_t)a + i];
    return jv_obj(r);
}

/* ---- DataView ---- */

static jv dview_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    jv b = JARG(0);
    uint32_t blen, off, len, o;
    int ok;
    (void)thisv; (void)m;
    if (!vm->in_new && !vm->super_this) return need_new(vm, "DataView");
    if (b.t != JT_OBJ || JOBJ(vm, b.a)->cls != JS_CLASS_ABUF)
        return js_throw_err(vm, JE_TYPE, "First argument to DataView constructor must be an ArrayBuffer");
    off = to_index(vm, JARG(1), "Start offset is outside the bounds of the buffer: ", &ok);
    if (!ok) return jv_undef();
    if (js_abuf_detached(vm, b.a)) return detached_err(vm, "DataView constructor");
    blen = JOBJ(vm, b.a)->x1;
    if (ab_resizable(vm, b.a) && JARG(2).t == JT_UNDEF) {       /* Lot 153: a length-tracking DataView */
        if (off > blen)
            return js_throw_err2(vm, JE_RANGE, "Start offset ", js_str_cat(vm, js_num_to_str(vm, jf_from_u32(off)), js_str_c(vm, " is outside the bounds of the buffer")));
        o = js_obj_new(vm, JS_CLASS_DVIEW, vm->p_dview);
        if (!o) return jv_undef();
        JOBJ(vm, o)->x0 = b.a;
        JOBJ(vm, o)->x1 = off;
        JOBJ(vm, o)->x2 = DV_TRACK;
        return jv_obj(adopt(vm, o));
    }
    if (off > blen)
        return js_throw_err2(vm, JE_RANGE, "Start offset ", js_str_cat(vm, js_num_to_str(vm, jf_from_u32(off)), js_str_c(vm, " is outside the bounds of the buffer")));
    if (JARG(2).t == JT_UNDEF) len = blen - off;
    else {
        len = to_index(vm, argv[2], "Invalid DataView length ", &ok);
        if (!ok) return jv_undef();
        if (len > blen - off) return js_throw_err2(vm, JE_RANGE, "Invalid DataView length ", js_num_to_str(vm, jf_from_u32(len)));
    }
    o = js_obj_new(vm, JS_CLASS_DVIEW, vm->p_dview);
    if (!o) return jv_undef();
    JOBJ(vm, o)->x0 = b.a;
    JOBJ(vm, o)->x1 = off;
    JOBJ(vm, o)->x2 = len;
    return jv_obj(adopt(vm, o));
}

/* the eight element kinds of DataView in method order */
static const int k_dv_kind[8] = { TK_I8, TK_U8, TK_I16, TK_U16, TK_I32, TK_U32, TK_F32, TK_F64 };
static const char *const k_dv_names[8] = { "Int8", "Uint8", "Int16", "Uint16", "Int32", "Uint32", "Float32", "Float64" };

/* magic: kind index | 0x10 for set; 0x100.. getters buffer, byteLength, byteOffset */
static jv dview_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    js_obj_t *o;
    int kind, size, little, i, set = (m & 0x10u) != 0, ok;
    uint32_t idx;
    jf64 d = JF_ZERO;
    uint8_t *p, tmp[8];
    if (thisv.t != JT_OBJ || JOBJ(vm, thisv.a)->cls != JS_CLASS_DVIEW)
        return js_throw_err(vm, JE_TYPE, "receiver is not a DataView");
    if (m >= 0x100u) {
        o = JOBJ(vm, thisv.a);
        if (m == 0x100u) return jv_obj(o->x0);
        if (dv_oob(vm, thisv.a))
            return detached_err(vm, m == 0x101u ? "get DataView.prototype.byteLength" : "get DataView.prototype.byteOffset");
        return jv_num(jf_from_u32(m == 0x101u ? dv_len(vm, thisv.a) : o->x1));
    }
    kind = k_dv_kind[m & 0xFu];
    size = k_ta_size[kind];
    idx = to_index(vm, JARG(0), "Offset is outside the bounds of the DataView: ", &ok);
    if (!ok) return jv_undef();
    if (set) {
        d = js_to_number(vm, JARG(1));
        if (vm->ctl) return jv_undef();
    }
    little = js_truthy(vm, JARG(set ? 2 : 1));
    o = JOBJ(vm, thisv.a);
    if (dv_oob(vm, thisv.a)) {      /* Lot 153 */
        char w[48];
        int k = 0, j;
        const char *a = "DataView.prototype.";
        for (j = 0; a[j]; j++) w[k++] = a[j];
        a = set ? "set" : "get";
        for (j = 0; a[j]; j++) w[k++] = a[j];
        for (j = 0; k_dv_names[m & 0xFu][j]; j++) w[k++] = k_dv_names[m & 0xFu][j];
        w[k] = 0;
        return detached_err(vm, w);
    }
    {
        uint32_t dl = dv_len(vm, thisv.a);
        if (idx > dl || (uint32_t)size > dl - idx) return js_throw_err(vm, JE_RANGE, "Offset is outside the bounds of the DataView");
    }
    p = buf_bytes(vm, o->x0) + o->x1 + idx;
    if (set) {
        elem_write(kind, tmp, d);
        for (i = 0; i < size; i++) p[i] = little ? tmp[i] : tmp[size - 1 - i];
        return jv_undef();
    }
    for (i = 0; i < size; i++) tmp[i] = little ? p[i] : p[size - 1 - i];
    return elem_read(kind, tmp);
}

/* ---- console display, as node prints them ---- */

typedef struct { char *out; int n, max; } td_t;

static void tput(td_t *d, const char *s, int n) {
    int i;
    for (i = 0; i < n; i++) {
        if (d->n < d->max - 1) d->out[d->n] = s[i];
        d->n++;
    }
}
static void tputs(td_t *d, const char *s) { tput(d, s, cslen(s)); }
static void tnum(td_t *d, uint32_t v) {
    char b[12];
    int i = 11;
    b[i] = 0;
    do { b[--i] = (char)('0' + v % 10u); v /= 10u; } while (v);
    tputs(d, b + i);
}

static void tbytes(js_vm_t *vm, td_t *d, uint32_t buf) {
    static const char hx[] = "0123456789abcdef";
    uint32_t n = JOBJ(vm, buf)->x1, i, show = n > 50u ? 50u : n;
    const uint8_t *p = buf_bytes(vm, buf);
    if (js_abuf_detached(vm, buf)) { tputs(d, "ArrayBuffer { (detached), byteLength: 0 }"); return; }
    tputs(d, "ArrayBuffer { [Uint8Contents]: <");
    for (i = 0; i < show; i++) {
        char h[3];
        h[0] = hx[p[i] >> 4];
        h[1] = hx[p[i] & 15u];
        h[2] = 0;
        if (i) tputs(d, " ");
        tputs(d, h);
    }
    if (n > show) { tputs(d, " ... "); tnum(d, n - show); tputs(d, " more byte"); if (n - show > 1u) tputs(d, "s"); }
    tputs(d, ">, [byteLength]: ");
    tnum(d, n);
    tputs(d, " }");
}

int js_typed_disp(js_vm_t *vm, jv v, char *out, int max) {
    td_t d;
    js_obj_t *o;
    d.out = out;
    d.n = 0;
    d.max = max;
    if (v.t != JT_OBJ) return 0;
    o = JOBJ(vm, v.a);
    if (o->cls == JS_CLASS_ABUF) tbytes(vm, &d, v.a);
    else if (o->cls == JS_CLASS_DVIEW) {
        tputs(&d, "DataView { [byteLength]: ");
        tnum(&d, dv_len(vm, v.a));
        tputs(&d, ", [byteOffset]: ");
        tnum(&d, dv_oob(vm, v.a) ? 0 : o->x1);
        tputs(&d, ", [buffer]: ");
        tbytes(vm, &d, o->x0);
        tputs(&d, " }");
    } else if (o->cls == JS_CLASS_TYPED) {
        uint32_t len = js_typed_len(vm, v.a), i, show = len > 100u ? 100u : len;
        tputs(&d, k_ta_names[ta_kind(vm, v.a)]);
        tputs(&d, "(");
        tnum(&d, len);
        tputs(&d, ") [");
        for (i = 0; i < show; i++) {
            char b[40];
            jv x = js_typed_get(vm, v.a, i);
            jf64 f = jv_f64(x);
            tputs(&d, i ? ", " : " ");
            if (jf_iszero(f) && jf_signbit(f)) tputs(&d, "-0");
            else tput(&d, b, jf_format(f, b, (int)sizeof(b)));
        }
        if (len > show) { tputs(&d, ", ... "); tnum(&d, len - show); tputs(&d, " more item"); if (len - show > 1u) tputs(&d, "s"); }
        tputs(&d, len ? " ]" : "]");
    } else {
        return 0;
    }
    if (d.max > 0) out[d.n < d.max ? d.n : d.max - 1] = 0;
    return d.n < d.max ? d.n : d.max - 1;
}

/* ---- realm setup ---- */

static uint32_t getter_fn(js_vm_t *vm, const char *name, js_native_fn fn, uint32_t magic) {
    return js_native_new(vm, name, fn, 0, magic);
}

static void def_getter(js_vm_t *vm, uint32_t obj, uint32_t key, js_native_fn fn, uint32_t magic, const char *name) {
    uint32_t g = getter_fn(vm, name, fn, magic);
    if (g) js_define_accessor(vm, obj, key, g, 0, P_CONF);
}

static uint32_t new_class(js_vm_t *vm, const char *name, js_native_fn fn, int nargs, uint32_t magic, uint32_t proto_parent,
                          uint32_t *ctor_out) {
    uint32_t proto = js_obj_new(vm, JS_CLASS_OBJECT, proto_parent), c;
    if (!proto) return 0;
    c = js_native_new(vm, name, fn, nargs, magic);
    if (!c) return 0;
    js_define(vm, c, vm->s_prototype, jv_obj(proto), 0);
    js_define(vm, proto, vm->s_constructor, jv_obj(c), P_HIDDEN);
    *ctor_out = c;
    return proto;
}

int js_typed_init(js_vm_t *vm) {
    uint32_t c, tctor, values = 0;
    int i;
    static const char *const ag[] = { "buffer", "byteLength", "byteOffset", "length" };
    /* ArrayBuffer */
    vm->p_abuf = new_class(vm, "ArrayBuffer", abuf_ctor, 1, 0, vm->p_object, &c);
    if (!vm->p_abuf) return -1;
    js_define(vm, vm->global, KEY(vm, "ArrayBuffer"), jv_obj(c), P_HIDDEN);
    js_def_native(vm, c, "isView", abuf_method, 1, 2);
    def_getter(vm, vm->p_abuf, KEY(vm, "byteLength"), abuf_method, 0, "byteLength");
    def_getter(vm, vm->p_abuf, KEY(vm, "maxByteLength"), abuf_method, 4, "maxByteLength");
    def_getter(vm, vm->p_abuf, KEY(vm, "resizable"), abuf_method, 3, "resizable");
    def_getter(vm, vm->p_abuf, KEY(vm, "detached"), abuf_method, 5, "detached");     /* Lot 153 */
    js_def_native(vm, vm->p_abuf, "resize", abuf_method, 1, 6);
    js_def_native(vm, vm->p_abuf, "transfer", abuf_method, 0, 7);
    js_def_native(vm, vm->p_abuf, "transferToFixedLength", abuf_method, 0, 8);
    js_def_native(vm, vm->p_abuf, "slice", abuf_method, 2, 1);
    js_define(vm, vm->p_abuf, vm->sym_to_string_tag, jv_str(KEY(vm, "ArrayBuffer")), P_CONF);
    /* %TypedArray% */
    vm->p_typed = new_class(vm, "TypedArray", typed_abstract, 0, 0, vm->p_object, &tctor);
    if (!vm->p_typed) return -1;
    for (i = 0; i < TM_COUNT; i++) {
        uint32_t f = js_def_native(vm, vm->p_typed, k_tm_names[i], ta_method, k_tm_len[i], (uint32_t)i);
        if (i == TM_VALUES) values = f;
    }
    if (values) js_define(vm, vm->p_typed, vm->sym_iterator, jv_obj(values), P_HIDDEN);
    for (i = 0; i < 4; i++) def_getter(vm, vm->p_typed, KEY(vm, ag[i]), ta_getter, (uint32_t)i, ag[i]);
    def_getter(vm, vm->p_typed, vm->sym_to_string_tag, ta_getter, 4, "[Symbol.toStringTag]");
    js_def_native(vm, tctor, "from", ta_static, 1, TK_U8);
    js_def_native(vm, tctor, "of", ta_static, 0, 0x100u | TK_U8);
    for (i = 0; i < TK_COUNT; i++) {
        uint32_t p = new_class(vm, k_ta_names[i], ta_ctor, 3, (uint32_t)i, vm->p_typed, &c);
        if (!p) return -1;
        vm->p_ta[i] = p;
        JOBJ(vm, c)->proto = tctor;
        js_define(vm, c, KEY(vm, "BYTES_PER_ELEMENT"), jv_int(k_ta_size[i]), 0);
        js_define(vm, p, KEY(vm, "BYTES_PER_ELEMENT"), jv_int(k_ta_size[i]), 0);
        js_def_native(vm, c, "from", ta_static, 1, (uint32_t)i);
        js_def_native(vm, c, "of", ta_static, 0, 0x100u | (uint32_t)i);
        js_define(vm, vm->global, KEY(vm, k_ta_names[i]), jv_obj(c), P_HIDDEN);
    }
    /* DataView */
    vm->p_dview = new_class(vm, "DataView", dview_ctor, 1, 0, vm->p_object, &c);
    if (!vm->p_dview) return -1;
    js_define(vm, vm->global, KEY(vm, "DataView"), jv_obj(c), P_HIDDEN);
    for (i = 0; i < 8; i++) {
        char nm[16];
        int k = 0, j;
        const char *s = k_dv_names[i];
        nm[k++] = 'g'; nm[k++] = 'e'; nm[k++] = 't';
        for (j = 0; s[j]; j++) nm[k++] = s[j];
        nm[k] = 0;
        js_def_native(vm, vm->p_dview, nm, dview_method, 1, (uint32_t)i);
        nm[0] = 's';
        js_def_native(vm, vm->p_dview, nm, dview_method, 2, 0x10u | (uint32_t)i);
    }
    def_getter(vm, vm->p_dview, KEY(vm, "buffer"), dview_method, 0x100u, "buffer");
    def_getter(vm, vm->p_dview, KEY(vm, "byteLength"), dview_method, 0x101u, "byteLength");
    def_getter(vm, vm->p_dview, KEY(vm, "byteOffset"), dview_method, 0x102u, "byteOffset");
    js_define(vm, vm->p_dview, vm->sym_to_string_tag, jv_str(KEY(vm, "DataView")), P_CONF);
    return vm->ctl == CTL_ABORT ? -1 : 0;
}
