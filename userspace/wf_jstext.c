/* wf_jstext.c - Lot 150 (US-031): TextEncoder and TextDecoder for the
 * JavaScript subset (WHATWG Encoding, the parts pages use).
 *
 * TextEncoder: encode(string) gives a Uint8Array of UTF-8 (a lone
 * surrogate, kept as WTF-8 by wf_jsu16.c, becomes U+FFFD, EF BF BD; a
 * stray byte that counts as one unit becomes the UTF-8 of U+00xx), and
 * encodeInto(string, uint8array) writes as many whole characters as fit
 * and answers { read (UTF-16 units), written (bytes) }.
 *
 * TextDecoder: the utf-8, utf-16le, utf-16be and windows-1252 decoders
 * (the WHATWG labels map latin1, iso-8859-1, ascii and us-ascii to
 * windows-1252). Malformed input becomes U+FFFD per maximal subpart (the
 * WHATWG UTF-8 decoder), or a TypeError with { fatal: true }. A leading
 * BOM is dropped unless ignoreBOM. decode(input, { stream: true }) keeps
 * an incomplete trailing sequence (at most 3 bytes, in x2) for the next
 * call. Other encodings (Shift_JIS, GBK, the ISO-8859 family beyond -1)
 * are refused with a RangeError: no tables in the guest.
 *
 * Bounds: input up to the 1 MiB of one buffer (wf_jstyped.c). */
#include "wf_jsi.h"

enum { ENC_UTF8 = 0, ENC_UTF16LE, ENC_UTF16BE, ENC_W1252 };
static const char *const k_enc_names[] = { "utf-8", "utf-16le", "utf-16be", "windows-1252" };

#define TD_FATAL   0x100u
#define TD_NOBOM   0x200u    /* ignoreBOM */
#define TD_STARTED 0x400u    /* the BOM check is done for this stream */

static int cslen(const char *s) { int n = 0; while (s[n]) n++; return n; }
#define KEY(vm, s) js_intern((vm), (s), cslen(s))

/* windows-1252 0x80..0x9F (0 where the byte maps to the C1 control) */
static const uint16_t k_w1252[32] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
};

static void put_cp(js_vm_t *vm, js_sb_t *b, uint32_t cp) {
    char t[4];
    int n;
    if (cp < 0x80) { t[0] = (char)cp; n = 1; }
    else if (cp < 0x800) { t[0] = (char)(0xC0 | (cp >> 6)); t[1] = (char)(0x80 | (cp & 63u)); n = 2; }
    else if (cp < 0x10000) {
        t[0] = (char)(0xE0 | (cp >> 12)); t[1] = (char)(0x80 | ((cp >> 6) & 63u)); t[2] = (char)(0x80 | (cp & 63u)); n = 3;
    } else {
        t[0] = (char)(0xF0 | (cp >> 18)); t[1] = (char)(0x80 | ((cp >> 12) & 63u));
        t[2] = (char)(0x80 | ((cp >> 6) & 63u)); t[3] = (char)(0x80 | (cp & 63u)); n = 4;
    }
    js_sb_put(vm, b, t, n);
}

/* ---- the label ---- */

static int lc_eq(const char *s, int n, const char *w) {
    int i;
    for (i = 0; i < n; i++) {
        char c = s[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (!w[i] || c != w[i]) return 0;
    }
    return w[n] == 0;
}

static int enc_of_label(const char *s, int n) {
    static const char *const u8[] = { "utf-8", "utf8", "unicode-1-1-utf-8", "unicode11utf8", "unicode20utf8", "x-unicode20utf8", 0 };
    static const char *const le[] = { "utf-16le", "utf-16", "ucs-2", "unicode", "unicodefeff", "csunicode", "iso-10646-ucs-2", 0 };
    static const char *const be[] = { "utf-16be", "unicodefffe", 0 };
    static const char *const w[] = { "windows-1252", "latin1", "iso-8859-1", "iso8859-1", "iso_8859-1", "iso88591", "ascii",
                                     "us-ascii", "cp1252", "cp819", "l1", "x-cp1252", "ansi_x3.4-1968", "ibm819", "csisolatin1", 0 };
    int i;
    while (n > 0 && (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r' || *s == '\f')) { s++; n--; }
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == '\f')) n--;
    for (i = 0; u8[i]; i++) if (lc_eq(s, n, u8[i])) return ENC_UTF8;
    for (i = 0; le[i]; i++) if (lc_eq(s, n, le[i])) return ENC_UTF16LE;
    for (i = 0; be[i]; i++) if (lc_eq(s, n, be[i])) return ENC_UTF16BE;
    for (i = 0; w[i]; i++) if (lc_eq(s, n, w[i])) return ENC_W1252;
    return -1;
}

/* ---- decoders: append to b; 0 on a fatal error. pend/npend: bytes kept
 * from the previous chunk on entry, the incomplete tail on exit ---- */

static int dec_utf8(js_vm_t *vm, js_sb_t *b, const uint8_t *in, uint32_t n, int fatal, int stream, uint8_t *tail, int *ntail) {
    uint32_t i = 0;
    *ntail = 0;
    while (i < n) {
        uint8_t c = in[i];
        int need, k;
        uint8_t lo = 0x80, hi = 0xBF;
        if (c < 0x80) { js_sb_ch(vm, b, (char)c); i++; continue; }
        if (c >= 0xC2 && c <= 0xDF) need = 1;
        else if (c >= 0xE0 && c <= 0xEF) { need = 2; if (c == 0xE0) lo = 0xA0; if (c == 0xED) hi = 0x9F; }
        else if (c >= 0xF0 && c <= 0xF4) { need = 3; if (c == 0xF0) lo = 0x90; if (c == 0xF4) hi = 0x8F; }
        else {
            if (fatal) return 0;
            put_cp(vm, b, 0xFFFD);
            i++;
            continue;
        }
        for (k = 1; k <= need; k++) {
            uint8_t x;
            if (i + (uint32_t)k >= n) {          /* the input ends inside the sequence */
                if (stream) {
                    int j;
                    for (j = 0; i + (uint32_t)j < n; j++) tail[j] = in[i + (uint32_t)j];
                    *ntail = j;
                    return 1;
                }
                if (fatal) return 0;
                put_cp(vm, b, 0xFFFD);
                return 1;
            }
            x = in[i + (uint32_t)k];
            if (x < (k == 1 ? lo : 0x80) || x > (k == 1 ? hi : 0xBF)) break;
        }
        if (k <= need) {                          /* a bad continuation: one U+FFFD, the byte is read again */
            if (fatal) return 0;
            put_cp(vm, b, 0xFFFD);
            i += (uint32_t)k;
            continue;
        }
        js_sb_put(vm, b, (const char *)in + i, need + 1);
        i += (uint32_t)need + 1u;
    }
    return 1;
}

static int dec_utf16(js_vm_t *vm, js_sb_t *b, const uint8_t *in, uint32_t n, int be, int fatal, int stream, uint8_t *tail, int *ntail) {
    uint32_t i = 0;
    *ntail = 0;
    while (i + 1u < n) {
        uint32_t u = be ? ((uint32_t)in[i] << 8 | in[i + 1]) : ((uint32_t)in[i + 1] << 8 | in[i]);
        if (u >= 0xD800 && u <= 0xDBFF) {
            uint32_t v;
            if (i + 3u >= n) {
                if (stream) {
                    int j;
                    for (j = 0; i + (uint32_t)j < n; j++) tail[j] = in[i + (uint32_t)j];
                    *ntail = j;
                    return 1;
                }
                if (fatal) return 0;
                put_cp(vm, b, 0xFFFD);
                i += 2u;
                continue;
            }
            v = be ? ((uint32_t)in[i + 2] << 8 | in[i + 3]) : ((uint32_t)in[i + 3] << 8 | in[i + 2]);
            if (v >= 0xDC00 && v <= 0xDFFF) {
                put_cp(vm, b, 0x10000u + ((u - 0xD800u) << 10) + (v - 0xDC00u));
                i += 4u;
                continue;
            }
            if (fatal) return 0;
            put_cp(vm, b, 0xFFFD);
            i += 2u;
            continue;
        }
        if (u >= 0xDC00 && u <= 0xDFFF) {
            if (fatal) return 0;
            put_cp(vm, b, 0xFFFD);
        } else {
            put_cp(vm, b, u);
        }
        i += 2u;
    }
    if (i < n) {
        if (stream) { tail[0] = in[i]; *ntail = 1; return 1; }
        if (fatal) return 0;
        put_cp(vm, b, 0xFFFD);
    }
    return 1;
}

static void dec_w1252(js_vm_t *vm, js_sb_t *b, const uint8_t *in, uint32_t n) {
    uint32_t i;
    for (i = 0; i < n; i++) {
        uint8_t c = in[i];
        if (c < 0x80) js_sb_ch(vm, b, (char)c);
        else if (c < 0xA0) put_cp(vm, b, k_w1252[c - 0x80]);
        else put_cp(vm, b, c);
    }
}

/* ---- TextDecoder ---- */

static jv textdec_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    int enc = ENC_UTF8;
    uint32_t o, flags = 0;
    jv opt = JARG(1);
    (void)thisv; (void)m;
    if (!vm->in_new && !vm->super_this) return js_throw_err(vm, JE_TYPE, "Constructor TextDecoder requires 'new'");
    if (JARG(0).t != JT_UNDEF) {
        uint32_t s = js_to_string(vm, argv[0]);
        if (vm->ctl) return jv_undef();
        enc = enc_of_label(JSTR(vm, s)->s, (int)JSTR(vm, s)->len);
        if (enc < 0)
            return js_throw_err2(vm, JE_RANGE, "The \"", js_str_cat(vm, s, js_str_c(vm, "\" encoding is not supported")));
    }
    if (opt.t == JT_OBJ) {
        jv f = js_get_c(vm, opt, "fatal"), ib;
        if (vm->ctl) return jv_undef();
        ib = js_get_c(vm, opt, "ignoreBOM");
        if (vm->ctl) return jv_undef();
        if (js_truthy(vm, f)) flags |= TD_FATAL;
        if (js_truthy(vm, ib)) flags |= TD_NOBOM;
    } else if (!jv_is_nullish(opt)) {
        return js_throw_err(vm, JE_TYPE, "The \"options\" argument must be of type object");
    }
    o = js_obj_new(vm, JS_CLASS_TEXTDEC, vm->p_textdec);
    if (!o) return jv_undef();
    JOBJ(vm, o)->x0 = (uint32_t)enc | flags;
    JOBJ(vm, o)->x2 = 0;
    return jv_obj(o);
}

/* decode 0, encoding 1, fatal 2, ignoreBOM 3 */
static jv textdec_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t st, n = 0, total, i, pend, s;
    uint8_t tail[4];
    const uint8_t *in;
    int enc, stream = 0, ntail = 0, ok = 1, npend;
    js_sb_t sb;
    if (thisv.t != JT_OBJ || JOBJ(vm, thisv.a)->cls != JS_CLASS_TEXTDEC)
        return js_throw_err(vm, JE_TYPE, "receiver is not a TextDecoder");
    st = JOBJ(vm, thisv.a)->x0;
    enc = (int)(st & 0xFFu);
    switch (m) {
    case 1: return jv_str(KEY(vm, k_enc_names[enc]));
    case 2: return jv_bool((st & TD_FATAL) != 0);
    case 3: return jv_bool((st & TD_NOBOM) != 0);
    default: break;
    }
    if (JARG(1).t == JT_OBJ) {
        jv sv = js_get_c(vm, argv[1], "stream");
        if (vm->ctl) return jv_undef();
        stream = js_truthy(vm, sv);
    }
    in = 0;
    if (JARG(0).t != JT_UNDEF) {
        if (!js_is_buffer_source(vm, argv[0]))
            return js_throw_err(vm, JE_TYPE, "The \"input\" argument must be an instance of ArrayBuffer or ArrayBufferView");
        in = js_buffer_bytes(vm, argv[0], &n);
    }
    pend = JOBJ(vm, thisv.a)->x2;
    npend = (int)(pend >> 24);
    js_sb_init(vm, &sb);
    total = (uint32_t)npend + n;
    if (npend) {
        /* the kept tail goes in front of the new chunk, in one block */
        uint32_t r = js_alloc_k(vm, total, JK_LEAF);
        uint8_t *all;
        if (!r) return jv_undef();
        all = (uint8_t *)JPTR(vm, r);
        if (JARG(0).t != JT_UNDEF) in = js_buffer_bytes(vm, argv[0], &n);
        for (i = 0; i < (uint32_t)npend; i++) all[i] = (uint8_t)(pend >> (16 - 8 * i));
        for (i = 0; i < n; i++) all[(uint32_t)npend + i] = in[i];
        in = all;
        n = total;
    }
    if (enc == ENC_UTF8) ok = dec_utf8(vm, &sb, in, n, (st & TD_FATAL) != 0, stream, tail, &ntail);
    else if (enc == ENC_W1252) dec_w1252(vm, &sb, in, n);
    else ok = dec_utf16(vm, &sb, in, n, enc == ENC_UTF16BE, (st & TD_FATAL) != 0, stream, tail, &ntail);
    if (!ok) goto bad;
    pend = (uint32_t)ntail << 24;
    for (i = 0; i < (uint32_t)ntail; i++) pend |= (uint32_t)tail[i] << (16 - 8 * i);
    JOBJ(vm, thisv.a)->x2 = pend;
    s = js_sb_finish(vm, &sb);
    if (!s) return jv_undef();
    if (!(st & TD_STARTED) && !(st & TD_NOBOM) && JSTR(vm, s)->len >= 3 &&
        (uint8_t)JSTR(vm, s)->s[0] == 0xEF && (uint8_t)JSTR(vm, s)->s[1] == 0xBB && (uint8_t)JSTR(vm, s)->s[2] == 0xBF)
        s = js_str_new(vm, JSTR(vm, s)->s + 3, (int)JSTR(vm, s)->len - 3);
    if (JSTR(vm, s)->len || ntail) st |= TD_STARTED;
    if (!stream) st &= ~TD_STARTED;              /* the next decode() is a new stream */
    JOBJ(vm, thisv.a)->x0 = st;
    return jv_str(s);
bad:
    JOBJ(vm, thisv.a)->x2 = 0;
    JOBJ(vm, thisv.a)->x0 = st & ~TD_STARTED;
    return js_throw_err2(vm, JE_TYPE, "The encoded data was not valid for encoding ", KEY(vm, k_enc_names[enc]));
}

/* ---- TextEncoder ---- */

static jv textenc_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t o;
    (void)thisv; (void)argv; (void)argc; (void)m;
    if (!vm->in_new && !vm->super_this) return js_throw_err(vm, JE_TYPE, "Constructor TextEncoder requires 'new'");
    o = js_obj_new(vm, JS_CLASS_TEXTENC, vm->p_textenc);
    return o ? jv_obj(o) : jv_undef();
}

/* one source sequence at i: its UTF-8 output in out (up to 4), the
 * bytes it takes in the source and its UTF-16 units */
static int enc_seq(const uint8_t *s, uint32_t n, uint32_t i, uint8_t *out, int *src_len, int *units) {
    uint8_t c = s[i];
    int l, k;
    uint32_t cp;
    *units = 1;
    if (c < 0x80) { out[0] = c; *src_len = 1; return 1; }
    if (c >= 0xC2 && c <= 0xDF) l = 2;
    else if (c >= 0xE0 && c <= 0xEF) l = 3;
    else if (c >= 0xF0 && c <= 0xF4) l = 4;
    else l = 0;
    if (l && i + (uint32_t)l <= n) {
        for (k = 1; k < l; k++) if ((s[i + (uint32_t)k] & 0xC0) != 0x80) break;
        if (k == l) {
            cp = (uint32_t)c & (0x7Fu >> l);
            for (k = 1; k < l; k++) cp = (cp << 6) | (s[i + (uint32_t)k] & 63u);
            *src_len = l;
            if (l == 3 && cp >= 0xD800 && cp <= 0xDFFF) {     /* a lone surrogate (WTF-8) */
                out[0] = 0xEF; out[1] = 0xBF; out[2] = 0xBD;
                return 3;
            }
            if (l == 4) *units = 2;
            for (k = 0; k < l; k++) out[k] = s[i + (uint32_t)k];
            return l;
        }
    }
    /* a stray byte is one unit of value c: U+00xx */
    *src_len = 1;
    out[0] = (uint8_t)(0xC0 | (c >> 6));
    out[1] = (uint8_t)(0x80 | (c & 63u));
    return 2;
}

/* encode 0, encodeInto 1, encoding 2 */
static jv textenc_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t s, n, i, total = 0, o, read = 0, written = 0, cap;
    uint8_t out[4], *d;
    int sl, un, k, w;
    if (thisv.t != JT_OBJ || JOBJ(vm, thisv.a)->cls != JS_CLASS_TEXTENC)
        return js_throw_err(vm, JE_TYPE, "receiver is not a TextEncoder");
    if (m == 2) return jv_str(KEY(vm, "utf-8"));
    s = JARG(0).t == JT_UNDEF ? vm->s_empty : js_to_string(vm, argv[0]);
    if (vm->ctl) return jv_undef();
    n = JSTR(vm, s)->len;
    if (m == 0) {
        for (i = 0; i < n; i += (uint32_t)sl) total += (uint32_t)enc_seq((const uint8_t *)JSTR(vm, s)->s, n, i, out, &sl, &un);
        o = js_typed_new(vm, JS_TA_UINT8, total);
        if (!o) return jv_undef();
        d = js_buffer_bytes(vm, jv_obj(o), &cap);
        for (i = 0; i < n; i += (uint32_t)sl) {
            w = enc_seq((const uint8_t *)JSTR(vm, s)->s, n, i, out, &sl, &un);
            for (k = 0; k < w; k++) d[written++] = out[k];
        }
        return jv_obj(o);
    }
    if (JARG(1).t != JT_OBJ || JOBJ(vm, argv[1].a)->cls != JS_CLASS_TYPED || !js_is_buffer_source(vm, argv[1]))
        return js_throw_err(vm, JE_TYPE, "The \"dest\" argument must be an instance of Uint8Array");
    d = js_buffer_bytes(vm, argv[1], &cap);
    for (i = 0; i < n; i += (uint32_t)sl) {
        w = enc_seq((const uint8_t *)JSTR(vm, s)->s, n, i, out, &sl, &un);
        if (written + (uint32_t)w > cap) break;
        for (k = 0; k < w; k++) d[written++] = out[k];
        read += (uint32_t)un;
    }
    o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    if (!o) return jv_undef();
    js_define(vm, o, KEY(vm, "read"), jv_num(jf_from_u32(read)), P_DEFAULT);
    js_define(vm, o, KEY(vm, "written"), jv_num(jf_from_u32(written)), P_DEFAULT);
    return jv_obj(o);
}

/* ---- realm setup ---- */

static uint32_t text_class(js_vm_t *vm, const char *name, js_native_fn ctor, int nargs) {
    uint32_t proto = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object), c;
    if (!proto) return 0;
    c = js_native_new(vm, name, ctor, nargs, 0);
    if (!c) return 0;
    js_define(vm, c, vm->s_prototype, jv_obj(proto), 0);
    js_define(vm, proto, vm->s_constructor, jv_obj(c), P_HIDDEN);
    js_define(vm, vm->global, KEY(vm, name), jv_obj(c), P_HIDDEN);
    js_define(vm, proto, vm->sym_to_string_tag, jv_str(KEY(vm, name)), P_CONF);
    return proto;
}

static void getter(js_vm_t *vm, uint32_t proto, const char *name, js_native_fn fn, uint32_t magic) {
    uint32_t g = js_native_new(vm, name, fn, 0, magic);
    if (g) js_define_accessor(vm, proto, KEY(vm, name), g, 0, P_CONF);
}

/* ---- Lot 150: for Blob, File and FileReader (wf_jsblob.c) ---- */

/* the UTF-8 bytes of string s as a USVString (a lone surrogate becomes
 * U+FFFD): writes at most cap bytes to out (out may be 0) and returns
 * the full length */
uint32_t js_text_utf8(js_vm_t *vm, uint32_t s, uint8_t *out, uint32_t cap) {
    const uint8_t *p = (const uint8_t *)JSTR(vm, s)->s;
    uint32_t n = JSTR(vm, s)->len, i, total = 0;
    uint8_t q[4];
    int sl, un, w, k;
    for (i = 0; i < n; i += (uint32_t)sl) {
        w = enc_seq(p, n, i, q, &sl, &un);
        for (k = 0; k < w; k++, total++) if (out && total < cap) out[total] = q[k];
    }
    return total;
}

/* the WHATWG "decode" of FileReader.readAsText: a BOM picks the
 * encoding (and is dropped), else the label when it names one the guest
 * has, else UTF-8; never fatal. 0 when out of memory. */
uint32_t js_text_decode(js_vm_t *vm, const uint8_t *in, uint32_t n, const char *label, int ll) {
    js_sb_t b;
    uint8_t tail[4];
    int nt, enc = ENC_UTF8;
    if (label && ll > 0) {
        int e = enc_of_label(label, ll);
        if (e >= 0) enc = e;
    }
    if (n >= 3 && in[0] == 0xEF && in[1] == 0xBB && in[2] == 0xBF) { enc = ENC_UTF8; in += 3; n -= 3; }
    else if (n >= 2 && in[0] == 0xFF && in[1] == 0xFE) { enc = ENC_UTF16LE; in += 2; n -= 2; }
    else if (n >= 2 && in[0] == 0xFE && in[1] == 0xFF) { enc = ENC_UTF16BE; in += 2; n -= 2; }
    js_sb_init(vm, &b);
    if (enc == ENC_UTF8) dec_utf8(vm, &b, in, n, 0, 0, tail, &nt);
    else if (enc == ENC_W1252) dec_w1252(vm, &b, in, n);
    else dec_utf16(vm, &b, in, n, enc == ENC_UTF16BE, 0, 0, tail, &nt);
    return js_sb_finish(vm, &b);
}

int js_text_init(js_vm_t *vm) {
    vm->p_textenc = text_class(vm, "TextEncoder", textenc_ctor, 0);
    vm->p_textdec = text_class(vm, "TextDecoder", textdec_ctor, 0);
    if (!vm->p_textenc || !vm->p_textdec) return -1;
    js_def_native(vm, vm->p_textenc, "encode", textenc_method, 0, 0);
    js_def_native(vm, vm->p_textenc, "encodeInto", textenc_method, 2, 1);
    getter(vm, vm->p_textenc, "encoding", textenc_method, 2);
    js_def_native(vm, vm->p_textdec, "decode", textdec_method, 0, 0);
    getter(vm, vm->p_textdec, "encoding", textdec_method, 1);
    getter(vm, vm->p_textdec, "fatal", textdec_method, 2);
    getter(vm, vm->p_textdec, "ignoreBOM", textdec_method, 3);
    return vm->ctl == CTL_ABORT ? -1 : 0;
}
