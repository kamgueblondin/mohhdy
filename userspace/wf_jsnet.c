/* wf_jsnet.c - Lot 114: fetch(), Headers, Response and XMLHttpRequest
 * of the page realm over the network hook of the page pass (see
 * wf_jsnet.h for the bounds and what is not there). */
#include "wf_jsnet.h"
#include "wf_jsapi.h"
#include "wf_jssri.h"

static uint32_t g_p_headers, g_p_response, g_p_xhr, g_settle, g_p_request, g_fetch_sent, g_fetch_fail, g_up_done, g_up_fail;

static int nlen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void nlog(js_vm_t *vm, const char *s) { js_log_put(vm, s, nlen(s)); }
static uint32_t key(js_vm_t *vm, const char *s) { return js_intern(vm, s, nlen(s)); }

static jv hidden_get(js_vm_t *vm, jv o, const char *name) {
    if (!jv_is_obj(o)) return jv_undef();
    return js_get(vm, o, key(vm, name));
}
static void hidden_set(js_vm_t *vm, uint32_t o, const char *name, jv v) {
    js_define(vm, o, key(vm, name), v, P_HIDDEN);
}

static jv type_error(js_vm_t *vm, const char *msg) {
    uint32_t e = js_error_new(vm, JE_TYPE, js_str_c(vm, msg));
    return e ? jv_obj(e) : jv_undef();
}

/* ---- Headers: names lowercased, values joined with ", " ---- */

static uint32_t lower_key(js_vm_t *vm, jv name) {
    uint32_t s = js_to_string(vm, name);
    char b[128];
    int i, n;
    if (vm->ctl) return 0;
    n = (int)JSTR(vm, s)->len;
    if (n > (int)sizeof(b)) n = (int)sizeof(b);
    for (i = 0; i < n; i++) {
        char c = JSTR(vm, s)->s[i];
        b[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
    }
    return js_intern(vm, b, n);
}

static uint32_t headers_new(js_vm_t *vm) {
    uint32_t h = js_obj_new(vm, JS_CLASS_OBJECT, g_p_headers), m = js_obj_new(vm, JS_CLASS_OBJECT, 0);
    if (!h || !m) return 0;
    hidden_set(vm, h, "__h", jv_obj(m));
    return h;
}

static uint32_t headers_map(js_vm_t *vm, jv thisv) {
    jv m = hidden_get(vm, thisv, "__h");
    if (vm->ctl) return 0;
    if (!jv_is_obj(m)) { js_throw_err(vm, JE_TYPE, "Illegal invocation: not a Headers object"); return 0; }
    return m.a;
}

static void headers_put(js_vm_t *vm, uint32_t h, const char *name, const char *val, int vl) {
    jv m = hidden_get(vm, jv_obj(h), "__h");
    if (!jv_is_obj(m)) return;
    js_put(vm, m, key(vm, name), jv_str(js_str_new(vm, val, vl)));
}

/* magic: 0 get, 1 has, 2 set, 3 append, 4 delete, 5 forEach */
static jv headers_fn(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    uint32_t m = headers_map(vm, thisv), k;
    jv cur;
    if (!m) return jv_undef();
    if (magic == 5) {
        uint32_t keys = js_own_keys(vm, m, 1), i, n;
        jv fn = JARG(0);
        if (!js_is_callable(vm, fn)) return js_throw_err(vm, JE_TYPE, "Headers.forEach: callback is not a function");
        n = keys ? JOBJ(vm, keys)->alen : 0;
        for (i = 0; i < n && !vm->ctl; i++) {
            jv a[3];
            a[1] = js_array_get(vm, keys, i);
            a[0] = js_get(vm, jv_obj(m), a[1].a);
            a[2] = thisv;
            js_call(vm, fn, JARG(1), a, 3);
        }
        return jv_undef();
    }
    k = lower_key(vm, JARG(0));
    JCK(vm);
    cur = js_get(vm, jv_obj(m), k);
    switch (magic) {
    case 0: return cur.t == JT_UNDEF ? jv_null() : cur;
    case 1: return jv_bool(cur.t != JT_UNDEF);
    case 2: case 3: {
        uint32_t v = js_to_string(vm, JARG(1));
        JCK(vm);
        if (magic == 3 && cur.t == JT_STR) {
            js_sb_t b;
            js_sb_init(vm, &b);
            js_sb_str(vm, &b, cur.a);
            js_sb_put(vm, &b, ", ", 2);
            js_sb_str(vm, &b, v);
            v = js_sb_finish(vm, &b);
        }
        js_put(vm, jv_obj(m), k, jv_str(v));
        return jv_undef();
    }
    case 4: (void)js_delete_own(vm, m, k); return jv_undef();
    default: return jv_undef();
    }
}

static void headers_fill(js_vm_t *vm, uint32_t h, jv init) {
    uint32_t keys, i, n;
    jv m = hidden_get(vm, jv_obj(h), "__h");
    if (!jv_is_obj(init) || !jv_is_obj(m)) return;
    if (JOBJ(vm, init.a)->cls == JS_CLASS_OBJECT && JOBJ(vm, init.a)->proto == g_p_headers) {
        init = hidden_get(vm, init, "__h");
        if (!jv_is_obj(init)) return;
    }
    keys = js_own_keys(vm, init.a, 1);
    n = keys ? JOBJ(vm, keys)->alen : 0;
    for (i = 0; i < n && !vm->ctl; i++) {
        jv kv = js_array_get(vm, keys, i), v = js_get(vm, init, kv.a);
        uint32_t lk = lower_key(vm, kv), s;
        if (vm->ctl) return;
        if (js_is_array(vm, init) && jv_is_obj(v)) {      /* [[name, value], ...] */
            lk = lower_key(vm, js_array_get(vm, v.a, 0));
            v = js_array_get(vm, v.a, 1);
        }
        s = js_to_string(vm, v);
        if (vm->ctl) return;
        js_put(vm, m, lk, jv_str(s));
    }
}

static jv headers_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    uint32_t h;
    (void)thisv; (void)magic;
    if (!vm->in_new) return js_throw_err(vm, JE_TYPE, "Failed to construct 'Headers': Please use the 'new' operator");
    h = headers_new(vm);
    if (!h) return jv_undef();
    headers_fill(vm, h, JARG(0));
    return jv_obj(h);
}

/* ---- Response ---- */

static const char *status_text(int s) {
    switch (s) {
    case 200: return "OK";
    case 201: return "Created";
    case 204: return "No Content";
    case 301: return "Moved Permanently";
    case 302: return "Found";
    case 304: return "Not Modified";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 500: return "Internal Server Error";
    case 502: return "Bad Gateway";
    case 503: return "Service Unavailable";
    default: return "";
    }
}

static uint32_t response_new(js_vm_t *vm, int status, uint32_t body, const char *url, const char *ctype, uint32_t headers) {
    uint32_t r = js_obj_new(vm, JS_CLASS_OBJECT, g_p_response);
    if (!r) return 0;
    if (!headers) {
        headers = headers_new(vm);
        if (!headers) return 0;
        if (ctype && ctype[0]) headers_put(vm, headers, "content-type", ctype, nlen(ctype));
    }
    js_define_c(vm, r, "status", jv_int(status), P_DEFAULT);
    js_define_c(vm, r, "ok", jv_bool(status >= 200 && status <= 299), P_DEFAULT);
    js_define_c(vm, r, "statusText", jv_str(js_str_c(vm, status_text(status))), P_DEFAULT);
    js_define_c(vm, r, "url", jv_str(js_str_c(vm, url ? url : "")), P_DEFAULT);
    js_define_c(vm, r, "redirected", jv_bool(0), P_DEFAULT);
    js_define_c(vm, r, "type", jv_str(js_str_c(vm, url && url[0] ? "basic" : "default")), P_DEFAULT);
    js_define_c(vm, r, "headers", jv_obj(headers), P_DEFAULT);
    hidden_set(vm, r, "__u", jv_bool(0));          /* Lot 151: bodyUsed is a getter (the stream counts) */
    hidden_set(vm, r, "__b", jv_str(body ? body : vm->s_empty));
    if (status == 204 || status == 205 || status == 304) hidden_set(vm, r, "__nb", jv_bool(1));   /* a null body status */
    return r;
}

/* Lot 153: the body methods are shared by Response and Request; the
 * messages name the owner */
static int is_request(js_vm_t *vm, jv v) {
    return jv_is_obj(v) && g_p_request && JOBJ(vm, v.a)->proto == g_p_request && hidden_get(vm, v, "__rq").t == JT_OBJ;
}
static const char *owner_name(js_vm_t *vm, jv v) { return is_request(vm, v) ? "Request" : "Response"; }

/* ---- Lot 151: the body as a ReadableStream ----
 * "__s" holds the body stream once script asked for it (Response.body)
 * or gave one (new Response(stream)); from then on the body is read
 * through it. "__nb": the response has a null body (body is null). */

static jv body_stream(js_vm_t *vm, jv r) {
    jv s = hidden_get(vm, r, "__s"), b;
    uint32_t ab, len, i, st;
    uint8_t *d;
    if (vm->ctl) return jv_undef();
    if (js_is_rstream(vm, s)) return s;
    if (js_truthy(vm, hidden_get(vm, r, "__nb"))) return jv_null();
    b = hidden_get(vm, r, "__b");
    if (b.t != JT_STR) return jv_null();
    {
        /* Lot 153: a Blob body streams the blob's own buffer (one chunk
         * per blob part, as node does; the byte source copies, so the
         * blob keeps its bytes) */
        jv bp = hidden_get(vm, r, "__bp");
        if (bp.t == JT_OBJ && JOBJ(vm, bp.a)->cls == JS_CLASS_ABUF) ab = bp.a;
        else {
            ab = js_abuf_new(vm, JSTR(vm, b.a)->len);
            if (!ab) return jv_undef();
            d = js_buffer_bytes(vm, jv_obj(ab), &len);
            for (i = 0; d && i < len; i++) d[i] = (uint8_t)JSTR(vm, b.a)->s[i];
        }
    }
    st = js_rstream_of_bytes(vm, jv_obj(ab));
    if (!st) return jv_undef();
    if (js_truthy(vm, hidden_get(vm, r, "__u"))) {      /* read already: locked (by the read) and disturbed */
        jv g = js_get_c(vm, jv_obj(st), "getReader"), rd;
        if (vm->ctl) return jv_undef();
        rd = js_call(vm, g, jv_obj(st), 0, 0);
        if (vm->ctl) return jv_undef();
        g = js_get_c(vm, rd, "cancel");
        if (!vm->ctl) js_call(vm, g, rd, 0, 0);
        if (vm->ctl) return jv_undef();
    }
    hidden_set(vm, r.a, "__s", jv_obj(st));
    return jv_obj(st);
}

static int body_used(js_vm_t *vm, jv r) {
    jv s = hidden_get(vm, r, "__s");
    if (js_truthy(vm, hidden_get(vm, r, "__u"))) return 1;
    return js_is_rstream(vm, s) && js_rstream_disturbed(vm, s);
}

/* body 0, bodyUsed 1 */
static jv response_get(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    (void)argv; (void)argc;
    if (!jv_is_obj(thisv) || hidden_get(vm, thisv, "__b").t != JT_STR)
        return js_throw_err(vm, JE_TYPE, JOBJ(vm, jv_is_obj(thisv) ? thisv.a : vm->global)->proto == g_p_request && g_p_request
                                         ? "Illegal invocation" : "Illegal invocation: not a Response");
    if (magic == 1) return jv_bool(body_used(vm, thisv));
    return body_stream(vm, thisv);
}

static jv response_fn(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic);
static jv request_clone(js_vm_t *vm, jv req);

/* the end of a read through the stream: thisv the response, argv[0] the
 * result promise, argv[1] the ArrayBuffer of the body */
static jv response_finish(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    uint32_t len, s;
    uint8_t *d;
    jv p = JARG(0), res;
    d = js_buffer_bytes(vm, JARG(1), &len);
    s = js_str_new(vm, d ? (const char *)d : "", d ? (int)len : 0);
    if (!s) return jv_undef();
    hidden_set(vm, thisv.a, "__b", jv_str(s));
    hidden_set(vm, thisv.a, "__s", jv_undef());
    hidden_set(vm, thisv.a, "__u", jv_bool(0));
    res = response_fn(vm, thisv, 0, 0, magic);         /* the same conversion as a string body */
    hidden_set(vm, thisv.a, "__u", jv_bool(1));
    if (vm->ctl) return jv_undef();
    js_promise_resolve(vm, p.a, res);
    return jv_undef();
}

static jv response_fail(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    (void)magic;
    js_promise_reject(vm, thisv.a, JARG(0));
    return jv_undef();
}

static jv bind2(js_vm_t *vm, jv fn, jv thisv, jv a0) {
    jv bind = js_get_c(vm, fn, "bind"), args[2];
    if (vm->ctl) return jv_undef();
    args[0] = thisv;
    args[1] = a0;
    return js_call(vm, bind, fn, args, a0.t == JT_UNDEF ? 1 : 2);
}

static jv json_parse(js_vm_t *vm, jv text) {
    jv json = js_get_c(vm, jv_obj(vm->global), "JSON"), parse;
    if (vm->ctl) return jv_undef();
    parse = js_get_c(vm, json, "parse");
    if (vm->ctl) return jv_undef();
    return js_call(vm, parse, json, &text, 1);
}

static uint32_t g_finish[7], g_fail;

static int content_type_c(js_vm_t *vm, jv r, char *ct, int cap) {
    jv h = js_get_c(vm, r, "headers"), t = jv_undef();
    int k = 0;
    if (jv_is_obj(h) && JOBJ(vm, h.a)->proto == g_p_headers) t = js_get(vm, hidden_get(vm, h, "__h"), key(vm, "content-type"));
    if (t.t == JT_STR)
        for (; k < (int)JSTR(vm, t.a)->len && k < cap - 1; k++) ct[k] = JSTR(vm, t.a)->s[k];
    ct[k] = 0;
    return k;
}

/* magic: 0 text, 1 json, 2 clone, 3 formData, 4 arrayBuffer, 5 blob, 6 bytes */
static jv response_fn(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    jv body = hidden_get(vm, thisv, "__b"), stream;
    uint32_t p;
    (void)argv; (void)argc;
    JCK(vm);
    if (body.t != JT_STR) return js_throw_err(vm, JE_TYPE, "Illegal invocation: not a Response");
    stream = hidden_get(vm, thisv, "__s");
    if (magic == 2 && is_request(vm, thisv)) return request_clone(vm, thisv);
    if (magic == 2) {
        uint32_t r;
        if (body_used(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Failed to execute 'clone' on 'Response': Response body is already used");
        if (js_is_rstream(vm, stream) && js_rstream_locked(vm, stream))
            return js_throw_err(vm, JE_TYPE, "Failed to execute 'clone' on 'Response': Response body is locked");
        r = js_obj_new(vm, JS_CLASS_OBJECT, g_p_response);
        if (!r) return jv_undef();
        {
            static const char *const f[] = { "status", "ok", "statusText", "url", "redirected", "type", "headers", 0 };
            int i;
            for (i = 0; f[i]; i++) js_define_c(vm, r, f[i], js_get_c(vm, thisv, f[i]), P_DEFAULT);
        }
        hidden_set(vm, r, "__u", jv_bool(0));
        hidden_set(vm, r, "__b", body);
        hidden_set(vm, r, "__bp", hidden_get(vm, thisv, "__bp"));
        if (js_truthy(vm, hidden_get(vm, thisv, "__nb"))) hidden_set(vm, r, "__nb", jv_bool(1));
        if (js_is_rstream(vm, stream)) {        /* Lot 151: the two bodies are the branches of a tee */
            jv tee = js_get_c(vm, stream, "tee"), br;
            JCK(vm);
            br = js_call(vm, tee, stream, 0, 0);
            JCK(vm);
            hidden_set(vm, thisv.a, "__s", js_array_get(vm, br.a, 0));
            hidden_set(vm, r, "__s", js_array_get(vm, br.a, 1));
        }
        return jv_obj(r);
    }
    p = js_promise_new(vm);
    if (!p) return jv_undef();
    if (body_used(vm, thisv)) {
        static const char *const nm[] = { "text", "json", "", "formData", "arrayBuffer", "blob", "bytes" };
        char m[96];
        int k = 0, j;
        const char *a = "Failed to execute '", *z = "': body stream already read", *on = "' on '", *ow = owner_name(vm, thisv);
        for (j = 0; a[j]; j++) m[k++] = a[j];
        for (j = 0; nm[magic][j]; j++) m[k++] = nm[magic][j];
        for (j = 0; on[j]; j++) m[k++] = on[j];
        for (j = 0; ow[j]; j++) m[k++] = ow[j];
        for (j = 0; z[j]; j++) m[k++] = z[j];
        m[k] = 0;
        js_promise_reject(vm, p, type_error(vm, m));
        return jv_obj(p);
    }
    if (js_is_rstream(vm, stream)) {
        /* Lot 151: read the stream to its end, then convert */
        uint32_t all;
        jv onf, onr;
        if (js_rstream_locked(vm, stream)) {
            static const char *const nm[] = { "text", "json", "", "formData", "arrayBuffer", "blob", "bytes" };
            js_sb_t m;
            js_sb_init(vm, &m);
            js_sb_put(vm, &m, "Failed to execute '", 19);
            js_sb_put(vm, &m, nm[magic], nlen(nm[magic]));
            js_sb_put(vm, &m, "' on '", 6);
            js_sb_put(vm, &m, owner_name(vm, thisv), nlen(owner_name(vm, thisv)));
            js_sb_put(vm, &m, "': body stream is locked", 24);
            js_promise_reject(vm, p, jv_obj(js_error_new(vm, JE_TYPE, js_sb_finish(vm, &m))));
            return jv_obj(p);
        }
        all = js_rstream_collect(vm, stream);
        if (!all) return jv_undef();
        onf = bind2(vm, jv_obj(g_finish[magic]), thisv, jv_obj(p));
        JCK(vm);
        onr = bind2(vm, jv_obj(g_fail), jv_obj(p), jv_undef());
        JCK(vm);
        js_promise_react(vm, all, onf, onr);
        return jv_obj(p);
    }
    hidden_set(vm, thisv.a, "__u", jv_bool(1));
    if (magic == 0) { js_promise_resolve(vm, p, body); return jv_obj(p); }
    if (magic == 3) {
        /* Lot 151: multipart/form-data or urlencoded, by the content type */
        static char ct[160];
        int cl = content_type_c(vm, thisv, ct, (int)sizeof(ct));
        jv fd = js_api_formdata(vm, JSTR(vm, body.a)->s, (int)JSTR(vm, body.a)->len, ct, cl);
        if (vm->ctl == CTL_THROW) {
            jv e = vm->exc;
            vm->ctl = CTL_NONE;
            vm->exc = jv_undef();
            js_promise_reject(vm, p, e);
        } else if (!vm->ctl) js_promise_resolve(vm, p, fd);
        return jv_obj(p);
    }
    if (magic >= 4) {
        /* Lot 150: the body bytes as an ArrayBuffer (4), a Blob with the
         * content-type (5) or a Uint8Array (6) */
        uint32_t n = JSTR(vm, body.a)->len, o = 0;
        if (magic == 5) {
            static char ct[96];
            int k = content_type_c(vm, thisv, ct, (int)sizeof(ct));
            o = js_blob_new(vm, (const uint8_t *)JSTR(vm, body.a)->s, n, ct, k);
        } else {
            uint32_t len, i;
            uint8_t *d;
            o = magic == 4 ? js_abuf_new(vm, n) : js_typed_new(vm, JS_TA_UINT8, n);
            d = o ? js_buffer_bytes(vm, jv_obj(o), &len) : 0;
            for (i = 0; d && i < n && i < len; i++) d[i] = (uint8_t)JSTR(vm, body.a)->s[i];
        }
        if (!o) {
            jv e = vm->exc;
            vm->ctl = CTL_NONE;
            vm->exc = jv_undef();
            js_promise_reject(vm, p, e);
        } else js_promise_resolve(vm, p, jv_obj(o));
        return jv_obj(p);
    }
    {
        jv v = json_parse(vm, body);
        if (vm->ctl == CTL_THROW) {
            jv e = vm->exc;
            vm->ctl = CTL_NONE;
            vm->exc = jv_undef();
            js_promise_reject(vm, p, e);
        } else if (!vm->ctl) js_promise_resolve(vm, p, v);
    }
    return jv_obj(p);
}

static jv response_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    uint32_t body = vm->s_empty, h;
    int status = 200;
    (void)thisv; (void)magic;
    if (!vm->in_new) return js_throw_err(vm, JE_TYPE, "Failed to construct 'Response': Please use the 'new' operator");
    const char *bct = 0;
    int raw = 0, nullbody = 1;
    jv stream = jv_undef();
    uint32_t blobbuf = 0;
    if (argc > 0 && argv[0].t != JT_UNDEF && argv[0].t != JT_NULL) {
        nullbody = 0;
        if (js_is_rstream(vm, argv[0])) {           /* Lot 151: a stream body, read when asked */
            if (js_rstream_locked(vm, argv[0]) || js_rstream_disturbed(vm, argv[0]))
                return js_throw_err(vm, JE_TYPE, "Failed to construct 'Response': Response body object should not be disturbed or locked");
            stream = argv[0];
            raw = 1;
        } else {
            raw = js_is_blob(vm, argv[0]) || js_is_buffer_source(vm, argv[0]);     /* Lot 150 */
            if (js_is_blob(vm, argv[0])) blobbuf = JOBJ(vm, argv[0].a)->x0;            /* Lot 153: chunks per part */
            if (!js_api_body(vm, argv[0], &body, &bct)) body = js_to_string(vm, argv[0]);
            JCK(vm);
        }
    }
    h = headers_new(vm);
    if (!h) return jv_undef();
    if (jv_is_obj(JARG(1))) {
        jv s = js_get_c(vm, argv[1], "status");
        JCK(vm);
        if (s.t != JT_UNDEF) status = js_to_int32(vm, s);
        if (status < 200 || status > 599) return js_throw_err(vm, JE_RANGE, "Failed to construct 'Response': The status provided is outside the range [200, 599].");
        headers_fill(vm, h, js_get_c(vm, argv[1], "headers"));
        JCK(vm);
    }
    if (body != vm->s_empty || bct) {
        jv ct = js_get(vm, hidden_get(vm, jv_obj(h), "__h"), key(vm, "content-type"));
        if (ct.t == JT_UNDEF && bct) headers_put(vm, h, "content-type", bct, nlen(bct));
        else if (ct.t == JT_UNDEF && !raw) headers_put(vm, h, "content-type", "text/plain;charset=UTF-8", 24);
    }
    {
        uint32_t r = response_new(vm, status, body, "", 0, h);
        if (!r) return jv_undef();
        if (nullbody) hidden_set(vm, r, "__nb", jv_bool(1));
        else hidden_set(vm, r, "__nb", jv_bool(0));
        if (js_is_rstream(vm, stream)) hidden_set(vm, r, "__s", stream);
        if (blobbuf) hidden_set(vm, r, "__bp", jv_obj(blobbuf));
        return jv_obj(r);
    }
}

/* ---- Lot 153: Request ----
 * new Request(input, init) with node's (undici's) checks and messages:
 * the method token (CONNECT, TRACE, TRACK refused, the six standard
 * names uppercased), the URL resolved against the page (credentials
 * refused), the enumerations of RequestInit, a body only with a method
 * other than GET or HEAD, a ReadableStream body only with duplex 'half'.
 * The fields live in a hidden array "__rq"; the getters are on the
 * prototype as in node. The body is kept as a Response body is ("__b",
 * "__s", "__u", "__nb", "__bp"), so the body methods are shared.
 * Lot 156: integrity is enforced (Subresource Integrity on the body,
 * wf_jssri.c) and so is redirect ('error' fails, 'manual' gives an
 * opaque-redirect response, 'follow' sets Response.redirected); the check
 * runs on the answer, after the guest's hook followed the redirect.
 * Simulated: mode, credentials, cache, referrer and keepalive are kept and
 * shown, the guest's network hook ignores them (fetch is same-origin only
 * and sends no cookie). */

enum { RQ_METHOD, RQ_URL, RQ_HEADERS, RQ_SIGNAL, RQ_MODE, RQ_CRED, RQ_CACHE, RQ_REDIRECT, RQ_REFERRER, RQ_RPOLICY,
       RQ_INTEGRITY, RQ_KEEPALIVE, RQ_NFIELDS };

static const char *const k_rq_getters[] = { "method", "url", "headers", "signal", "mode", "credentials", "cache",
                                            "redirect", "referrer", "referrerPolicy", "integrity", "keepalive",
                                            "destination", "duplex", "isReloadNavigation", "isHistoryNavigation", 0 };

static const char *const k_mode[] = { "navigate", "same-origin", "no-cors", "cors", 0 };
static const char *const k_cred[] = { "omit", "same-origin", "include", 0 };
static const char *const k_cache[] = { "default", "no-store", "reload", "no-cache", "force-cache", "only-if-cached", 0 };
static const char *const k_redirect[] = { "follow", "manual", "error", 0 };
static const char *const k_rpolicy[] = { "", "no-referrer", "no-referrer-when-downgrade", "same-origin", "origin",
                                         "strict-origin", "origin-when-cross-origin", "strict-origin-when-cross-origin",
                                         "unsafe-url", 0 };
static const char *const k_priority[] = { "high", "low", "auto", 0 };
static const char *const k_duplex[] = { "half", 0 };

static int str_is(js_vm_t *vm, uint32_t s, const char *c) {
    uint32_t i, n = JSTR(vm, s)->len;
    for (i = 0; i < n; i++) if (!c[i] || JSTR(vm, s)->s[i] != c[i]) return 0;
    return c[n] == 0;
}

static int str_is_ci(js_vm_t *vm, uint32_t s, const char *c) {
    uint32_t i, n = JSTR(vm, s)->len;
    for (i = 0; i < n; i++) {
        char a = JSTR(vm, s)->s[i];
        if (a >= 'a' && a <= 'z') a = (char)(a - 32);
        if (!c[i] || a != c[i]) return 0;
    }
    return c[n] == 0;
}

/* "undefined: x is not an accepted type. Expected one of a, b." (the
 * webidl enumeration message of undici, its "undefined" prefix kept) */
static void throw_enum(js_vm_t *vm, uint32_t got, const char *const *list) {
    js_sb_t b;
    int i;
    js_sb_init(vm, &b);
    js_sb_put(vm, &b, "undefined: ", 11);
    js_sb_str(vm, &b, got);
    js_sb_put(vm, &b, " is not an accepted type. Expected one of ", 42);
    for (i = 0; list[i]; i++) {
        if (i) js_sb_put(vm, &b, ", ", 2);
        js_sb_put(vm, &b, list[i], nlen(list[i]));
    }
    js_sb_put(vm, &b, ".", 1);
    js_throw(vm, jv_obj(js_error_new(vm, JE_TYPE, js_sb_finish(vm, &b))));
}

/* an enumeration member of init: the string, or 0 (absent, or a throw) */
static uint32_t init_enum(js_vm_t *vm, jv init, const char *name, const char *const *list) {
    jv v = js_get_c(vm, init, name);
    uint32_t s;
    int i;
    if (vm->ctl || v.t == JT_UNDEF) return 0;
    s = js_to_string(vm, v);
    if (vm->ctl) return 0;
    for (i = 0; list[i]; i++) if (str_is(vm, s, list[i])) return s;
    throw_enum(vm, s, list);
    return 0;
}

static void throw_msg3(js_vm_t *vm, const char *a, uint32_t s, const char *z) {
    js_sb_t b;
    js_sb_init(vm, &b);
    js_sb_put(vm, &b, a, nlen(a));
    if (s) js_sb_str(vm, &b, s);
    js_sb_put(vm, &b, z, nlen(z));
    js_throw(vm, jv_obj(js_error_new(vm, JE_TYPE, js_sb_finish(vm, &b))));
}

/* the method: a token; CONNECT, TRACE and TRACK refused; DELETE, GET,
 * HEAD, OPTIONS, POST and PUT uppercased (others kept as given) */
static uint32_t method_norm(js_vm_t *vm, jv m) {
    static const char *const std[] = { "DELETE", "GET", "HEAD", "OPTIONS", "POST", "PUT", 0 };
    static const char *const bad[] = { "CONNECT", "TRACE", "TRACK", 0 };
    uint32_t s = js_to_string(vm, m), i, n;
    int j;
    if (vm->ctl) return 0;
    n = JSTR(vm, s)->len;
    for (i = 0; i < n; i++) {
        char c = JSTR(vm, s)->s[i];
        int ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        const char *t = "!#$%&'*+-.^_`|~";
        while (!ok && *t) ok = c == *t++;
        if (!ok) break;
    }
    if (n == 0 || i < n) { throw_msg3(vm, "'", s, "' is not a valid HTTP method."); return 0; }
    for (j = 0; bad[j]; j++) if (str_is_ci(vm, s, bad[j])) { throw_msg3(vm, "'", s, "' HTTP method is unsupported."); return 0; }
    for (j = 0; std[j]; j++) if (str_is_ci(vm, s, std[j])) return key(vm, std[j]);
    return s;
}

/* the URL of a request: an http(s) URL resolved against the page; a URL
 * of another scheme (blob:, data:) is kept as given */
static uint32_t request_url(js_vm_t *vm, jv input) {
    static char href[1024], abs[1100];
    uint32_t s = js_to_string(vm, input);
    int i, n, scheme = 0, a0 = -1;
    if (vm->ctl) return 0;
    n = (int)JSTR(vm, s)->len;
    if (n >= (int)sizeof(href)) { throw_msg3(vm, "Failed to parse URL from ", s, ""); return 0; }
    for (i = 0; i < n; i++) href[i] = JSTR(vm, s)->s[i];
    href[n] = 0;
    for (i = 0; i < n; i++) {
        char c = href[i];
        if (c == ':') { scheme = i; break; }
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (i > 0 && ((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.')))) break;
    }
    if (scheme > 0 && !((scheme == 4 && (href[0] | 32) == 'h' && (href[1] | 32) == 't' && (href[2] | 32) == 't' && (href[3] | 32) == 'p') ||
                        (scheme == 5 && (href[0] | 32) == 'h' && (href[4] | 32) == 's'))) {
        if (scheme + 1 >= n) { throw_msg3(vm, "Failed to parse URL from ", s, ""); return 0; }
        return s;
    }
    /* credentials: an '@' in the authority of an absolute URL */
    if (scheme > 0 && href[scheme + 1] == '/' && href[scheme + 2] == '/') {
        for (i = scheme + 3; href[i] && href[i] != '/' && href[i] != '?' && href[i] != '#'; i++) if (href[i] == '@') a0 = i;
    }
    if (a0 >= 0) {
        throw_msg3(vm, "Request cannot be constructed from a URL that includes credentials: ", s, "");
        return 0;
    }
    if (wf_jsdom_resolve(href, abs, (int)sizeof(abs)) != 0) { throw_msg3(vm, "Failed to parse URL from ", s, ""); return 0; }
    {
        /* the page resolver drops the fragment; a request URL keeps it */
        int k = 0, h = -1;
        for (i = 0; href[i]; i++) if (href[i] == '#') { h = i; break; }
        while (abs[k] && abs[k] != '#') k++;
        abs[k] = 0;
        if (h >= 0) {
            for (i = h; href[i] && k < (int)sizeof(abs) - 1; i++) abs[k++] = href[i];
            abs[k] = 0;
        }
    }
    return js_str_c(vm, abs);
}

static jv rq_get(js_vm_t *vm, jv req, int f) {
    jv a = hidden_get(vm, req, "__rq");
    return jv_is_obj(a) ? js_array_get(vm, a.a, (uint32_t)f) : jv_undef();
}

/* the getters of Request.prototype (magic: the index in k_rq_getters) */
static jv request_get(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    (void)argv; (void)argc;
    if (!is_request(vm, thisv)) return js_throw_err(vm, JE_TYPE, "Illegal invocation");
    if (magic < RQ_NFIELDS) return rq_get(vm, thisv, (int)magic);
    if (magic == 12) return jv_str(vm->s_empty);                     /* destination */
    if (magic == 13) return jv_str(key(vm, "half"));                  /* duplex */
    return jv_bool(0);                                                /* isReloadNavigation, isHistoryNavigation */
}

/* a signal that follows sig (AbortSignal.any([sig])), or a new one */
static jv follow_signal(js_vm_t *vm, jv sig) {
    jv as, any, arr;
    uint32_t a;
    if (!js_signal_is(vm, sig)) {
        uint32_t s = js_signal_new(vm);
        return s ? jv_obj(s) : jv_undef();
    }
    as = js_get_c(vm, jv_obj(vm->global), "AbortSignal");
    if (vm->ctl) return jv_undef();
    any = js_get_c(vm, as, "any");
    if (vm->ctl) return jv_undef();
    a = js_array_new(vm, 1);
    if (!a) return jv_undef();
    js_array_push(vm, a, sig);
    arr = jv_obj(a);
    return js_call(vm, any, as, &arr, 1);
}

static uint32_t request_alloc(js_vm_t *vm, uint32_t *fields) {
    uint32_t r = js_obj_new(vm, JS_CLASS_OBJECT, g_p_request), a = js_array_new(vm, RQ_NFIELDS), i;
    if (!r || !a) return 0;
    for (i = 0; i < RQ_NFIELDS; i++) js_array_push(vm, a, jv_undef());
    hidden_set(vm, r, "__rq", jv_obj(a));
    hidden_set(vm, r, "__u", jv_bool(0));
    hidden_set(vm, r, "__b", jv_str(vm->s_empty));
    hidden_set(vm, r, "__nb", jv_bool(1));
    *fields = a;
    return r;
}

/* the Request constructor steps; 0 after a throw */
static uint32_t request_construct(js_vm_t *vm, jv input, jv init, int argc) {
    uint32_t r, f, h, url = 0, method = key(vm, "GET"), sv;
    jv inreq = jv_undef(), v, signal = jv_undef(), body = jv_undef(), stream = jv_undef(), bp = jv_undef();
    int i, has_body = 0, from_input = 0;
    static const char *const fd[] = { "mode", "credentials", "cache", "redirect", 0 };
    static const char *const *const fl[] = { k_mode, k_cred, k_cache, k_redirect };
    static const char *const fdef[] = { "cors", "same-origin", "default", "follow" };
    if (argc < 1) { js_throw_err(vm, JE_TYPE, "Request constructor: 1 argument required, but 0 found."); return 0; }
    if (init.t != JT_UNDEF && init.t != JT_NULL && !jv_is_obj(init)) {
        throw_msg3(vm, "undefined: Expected ", js_to_string(vm, init), " to be one of: Null, Undefined, Object.");
        return 0;
    }
    r = request_alloc(vm, &f);
    h = headers_new(vm);
    if (!r || !h) return 0;
    if (is_request(vm, input)) {
        uint32_t k;
        inreq = input;
        for (k = 0; k < RQ_NFIELDS; k++) js_array_set(vm, f, k, rq_get(vm, input, (int)k));
        url = rq_get(vm, input, RQ_URL).a;
        method = rq_get(vm, input, RQ_METHOD).a;
        headers_fill(vm, h, rq_get(vm, input, RQ_HEADERS));
        signal = rq_get(vm, input, RQ_SIGNAL);
        if (!js_truthy(vm, hidden_get(vm, input, "__nb"))) from_input = 1;
    } else {
        url = request_url(vm, input);
        if (!url) return 0;
        js_array_set(vm, f, RQ_URL, jv_str(url));
        for (i = 0; fd[i]; i++) js_array_set(vm, f, RQ_MODE + (uint32_t)i, jv_str(key(vm, fdef[i])));
        js_array_set(vm, f, RQ_REFERRER, jv_str(key(vm, "about:client")));
        js_array_set(vm, f, RQ_RPOLICY, jv_str(vm->s_empty));
        js_array_set(vm, f, RQ_INTEGRITY, jv_str(vm->s_empty));
        js_array_set(vm, f, RQ_KEEPALIVE, jv_bool(0));
    }
    if (jv_is_obj(init)) {
        /* the members in undici's order */
        v = js_get_c(vm, init, "window");
        if (vm->ctl) return 0;
        if (v.t != JT_UNDEF && v.t != JT_NULL) { js_throw_err(vm, JE_TYPE, "'window' option 'client' must be null"); return 0; }
        v = js_get_c(vm, init, "referrer");
        if (vm->ctl) return 0;
        if (v.t != JT_UNDEF) {
            uint32_t rs = js_to_string(vm, v);
            static char rb[1024], ra[1100];
            if (vm->ctl) return 0;
            if (JSTR(vm, rs)->len == 0) js_array_set(vm, f, RQ_REFERRER, jv_str(vm->s_empty));
            else {
                uint32_t n = JSTR(vm, rs)->len, k;
                if (n >= sizeof(rb)) n = sizeof(rb) - 1;
                for (k = 0; k < n; k++) rb[k] = JSTR(vm, rs)->s[k];
                rb[n] = 0;
                if (str_is(vm, rs, "about:client")) js_array_set(vm, f, RQ_REFERRER, jv_str(rs));
                else if (wf_jsdom_resolve(rb, ra, (int)sizeof(ra)) != 0) {
                    throw_msg3(vm, "Referrer \"", rs, "\" is not a valid URL.");
                    return 0;
                } else js_array_set(vm, f, RQ_REFERRER, jv_str(js_str_c(vm, ra)));
            }
        }
        sv = init_enum(vm, init, "referrerPolicy", k_rpolicy);
        if (vm->ctl) return 0;
        if (sv) js_array_set(vm, f, RQ_RPOLICY, jv_str(sv));
        for (i = 0; fd[i]; i++) {
            sv = init_enum(vm, init, fd[i], fl[i]);
            if (vm->ctl) return 0;
            if (sv) {
                if (i == 0 && str_is(vm, sv, "navigate")) {
                    js_throw_err(vm, JE_TYPE, "Request constructor: invalid request mode navigate.");
                    return 0;
                }
                js_array_set(vm, f, RQ_MODE + (uint32_t)i, jv_str(sv));
            }
        }
        if (str_is(vm, js_array_get(vm, f, RQ_CACHE).a, "only-if-cached") &&
            !str_is(vm, js_array_get(vm, f, RQ_MODE).a, "same-origin")) {
            js_throw_err(vm, JE_TYPE, "'only-if-cached' can be set only with 'same-origin' mode");
            return 0;
        }
        v = js_get_c(vm, init, "integrity");
        if (vm->ctl) return 0;
        if (v.t != JT_UNDEF) {
            sv = js_to_string(vm, v);
            if (vm->ctl) return 0;
            js_array_set(vm, f, RQ_INTEGRITY, jv_str(sv));
        }
        v = js_get_c(vm, init, "keepalive");
        if (vm->ctl) return 0;
        if (v.t != JT_UNDEF) js_array_set(vm, f, RQ_KEEPALIVE, jv_bool(js_truthy(vm, v)));
        v = js_get_c(vm, init, "method");
        if (vm->ctl) return 0;
        if (v.t != JT_UNDEF) {
            method = method_norm(vm, v);
            if (!method) return 0;
        }
        v = js_get_c(vm, init, "signal");
        if (vm->ctl) return 0;
        if (v.t != JT_UNDEF) {
            if (v.t != JT_NULL && !js_signal_is(vm, v)) {
                throw_msg3(vm, "RequestInit: Expected signal (\"", js_to_string(vm, v), "\") to be an instance of AbortSignal.");
                return 0;
            }
            signal = v;
        }
        (void)init_enum(vm, init, "priority", k_priority);
        if (vm->ctl) return 0;
        v = js_get_c(vm, init, "headers");
        if (vm->ctl) return 0;
        if (v.t != JT_UNDEF) {
            if (v.t != JT_NULL && !jv_is_obj(v)) {
                js_throw_err(vm, JE_TYPE, "Headers constructor: Argument 1 could not be converted to one of: sequence<sequence<ByteString>>, record<ByteString, ByteString>.");
                return 0;
            }
            h = headers_new(vm);
            if (!h) return 0;
            headers_fill(vm, h, v);
            if (vm->ctl) return 0;
        }
        body = js_get_c(vm, init, "body");
        if (vm->ctl) return 0;
        has_body = body.t != JT_UNDEF && body.t != JT_NULL;
    }
    js_array_set(vm, f, RQ_METHOD, jv_str(method));
    js_array_set(vm, f, RQ_HEADERS, jv_obj(h));
    if ((has_body || from_input) && (str_is(vm, method, "GET") || str_is(vm, method, "HEAD"))) {
        js_throw_err(vm, JE_TYPE, "Request with GET/HEAD method cannot have body.");
        return 0;
    }
    if (has_body) {
        jv dup = js_get_c(vm, init, "duplex");
        if (vm->ctl) return 0;
        if (dup.t != JT_UNDEF) {
            uint32_t ds = js_to_string(vm, dup);
            if (vm->ctl) return 0;
            if (!str_is(vm, ds, "half")) { throw_enum(vm, ds, k_duplex); return 0; }
        }
        if (js_is_rstream(vm, body)) {
            if (dup.t == JT_UNDEF) { js_throw_err(vm, JE_TYPE, "RequestInit: duplex option is required when sending a body."); return 0; }
            if (js_rstream_locked(vm, body) || js_rstream_disturbed(vm, body)) {
                js_throw_err(vm, JE_TYPE, "Response body object should not be disturbed or locked");
                return 0;
            }
            stream = body;
            hidden_set(vm, r, "__nb", jv_bool(0));
        } else {
            uint32_t bs = 0;
            const char *bct = 0;
            int raw = js_is_blob(vm, body) || js_is_buffer_source(vm, body);
            if (js_is_blob(vm, body)) bp = jv_obj(JOBJ(vm, body.a)->x0);
            if (!js_api_body(vm, body, &bs, &bct)) bs = js_to_string(vm, body);
            if (vm->ctl) return 0;
            hidden_set(vm, r, "__b", jv_str(bs));
            hidden_set(vm, r, "__nb", jv_bool(0));
            {
                jv ct = js_get(vm, hidden_get(vm, jv_obj(h), "__h"), key(vm, "content-type"));
                if (ct.t == JT_UNDEF && bct) headers_put(vm, h, "content-type", bct, nlen(bct));
                else if (ct.t == JT_UNDEF && !raw) headers_put(vm, h, "content-type", "text/plain;charset=UTF-8", 24);
            }
        }
    } else if (from_input) {
        /* the input's body moves to the new request: the input is used */
        if (body_used(vm, inreq) || (js_is_rstream(vm, hidden_get(vm, inreq, "__s")) && js_rstream_locked(vm, hidden_get(vm, inreq, "__s")))) {
            js_throw_err(vm, JE_TYPE, "Cannot construct a Request with a Request object that has already been used.");
            return 0;
        }
        stream = hidden_get(vm, inreq, "__s");
        hidden_set(vm, r, "__b", hidden_get(vm, inreq, "__b"));
        hidden_set(vm, r, "__nb", jv_bool(0));
        bp = hidden_get(vm, inreq, "__bp");
        if (js_is_rstream(vm, stream)) {
            hidden_set(vm, inreq.a, "__s", jv_undef());
        }
        hidden_set(vm, inreq.a, "__u", jv_bool(1));
    }
    if (js_is_rstream(vm, stream)) hidden_set(vm, r, "__s", stream);
    if (bp.t == JT_OBJ) hidden_set(vm, r, "__bp", bp);
    v = follow_signal(vm, signal);
    if (vm->ctl) return 0;
    js_array_set(vm, f, RQ_SIGNAL, v);
    return r;
}

static jv request_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    uint32_t r;
    (void)thisv; (void)magic;
    if (!vm->in_new) return js_throw_err(vm, JE_TYPE, "Class constructor Request cannot be invoked without 'new'");
    r = request_construct(vm, JARG(0), JARG(1), argc);
    return r ? jv_obj(r) : jv_undef();
}

/* clone(): the same fields, a new signal following this one, the body
 * as the two branches of a tee */
static jv request_clone(js_vm_t *vm, jv req) {
    uint32_t r, f, h, k;
    jv stream = hidden_get(vm, req, "__s"), sig;
    if (body_used(vm, req) || (js_is_rstream(vm, stream) && js_rstream_locked(vm, stream)))
        return js_throw_err(vm, JE_TYPE, "unusable");
    r = request_alloc(vm, &f);
    h = headers_new(vm);
    if (!r || !h) return jv_undef();
    for (k = 0; k < RQ_NFIELDS; k++) js_array_set(vm, f, k, rq_get(vm, req, (int)k));
    headers_fill(vm, h, rq_get(vm, req, RQ_HEADERS));
    js_array_set(vm, f, RQ_HEADERS, jv_obj(h));
    sig = follow_signal(vm, rq_get(vm, req, RQ_SIGNAL));
    JCK(vm);
    js_array_set(vm, f, RQ_SIGNAL, sig);
    hidden_set(vm, r, "__b", hidden_get(vm, req, "__b"));
    hidden_set(vm, r, "__nb", hidden_get(vm, req, "__nb"));
    hidden_set(vm, r, "__bp", hidden_get(vm, req, "__bp"));
    if (js_is_rstream(vm, stream)) {
        jv tee = js_get_c(vm, stream, "tee"), br;
        JCK(vm);
        br = js_call(vm, tee, stream, 0, 0);
        JCK(vm);
        hidden_set(vm, req.a, "__s", js_array_get(vm, br.a, 0));
        hidden_set(vm, r, "__s", js_array_get(vm, br.a, 1));
    }
    return jv_obj(r);
}

/* ---- the request: checks, bounds, the hook ---- */

typedef struct {
    int ok;             /* 1 an answer, 0 a network error (msg says why) */
    int status;
    uint32_t body;
    char url[512];
    char ctype[96];
    const char *msg;
    int redirected;     /* Lot 156: the final URL is not the one asked for */
} net_ans_t;

/* Lot 156: the redirect mode of the fetch() being sent (WF_JSREQ_*); 0 for
 * every other caller of net_do (XMLHttpRequest, sendBeacon...) */
static int g_net_redirect = WF_JSREQ_FOLLOW;

static void net_do(js_vm_t *vm, const char *what, jv urlv, const char *method, jv bodyv, uint32_t ctype, net_ans_t *a) {
    static char href[1024], abs[1100], ct[96];
    static wf_jsreq_t r;
    wf_jspage_stats_t *st = wf_jsdom_stats();
    uint32_t us = js_to_string(vm, urlv), bs = 0;
    int i, n;
    a->ok = 0;
    a->status = 0;
    a->body = vm->s_empty;
    a->url[0] = 0;
    a->redirected = 0;
    a->ctype[0] = 0;
    a->msg = "network error";
    if (vm->ctl) return;
    if (st) st->net_requests++;
    n = (int)JSTR(vm, us)->len;
    if (n >= (int)sizeof(href)) n = (int)sizeof(href) - 1;
    for (i = 0; i < n; i++) href[i] = JSTR(vm, us)->s[i];
    href[n] = 0;
    if (n > 5 && href[0] == 'b' && href[1] == 'l' && href[2] == 'o' && href[3] == 'b' && href[4] == ':') {
        /* Lot 150: a blob: URL of this realm (URL.createObjectURL) answers
         * from memory, as a 200 with the blob's type; a revoked or unknown
         * one is a network error */
        jv blob;
        uint32_t len, t;
        uint8_t *d;
        if (!js_blob_url_lookup(vm, us, &blob)) { a->msg = "blob URL not found (revoked?)"; return; }
        if (method[0] != 'G' && method[0] != 'g') { a->msg = "blob URL: only GET"; return; }
        d = js_blob_bytes(vm, blob, &len, &t);
        a->ok = 1;
        a->status = 200;
        a->body = js_str_new(vm, d ? (const char *)d : "", d ? (int)len : 0);
        for (i = 0; i < n && i < (int)sizeof(a->url) - 1; i++) a->url[i] = href[i];
        a->url[i] = 0;
        for (i = 0; i < (int)JSTR(vm, t)->len && i < (int)sizeof(a->ctype) - 1; i++) a->ctype[i] = JSTR(vm, t)->s[i];
        a->ctype[i] = 0;
        return;
    }
    if (st && st->net_requests > WF_DOM_NET_REQS) {
        a->msg = "request bound reached";
        st->truncated = 1;
    } else if (wf_jsdom_resolve(href, abs, (int)sizeof(abs)) != 0) {
        a->msg = "URL refused (not http or https)";
    } else if (!wf_jsdom_same_origin(abs)) {
        a->msg = "cross-origin request refused (no CORS in the guest)";
    } else {
        for (i = 0; i < (int)sizeof(r); i++) ((char *)&r)[i] = 0;
        r.url = abs;
        r.method = method;
        if (bodyv.t != JT_UNDEF && bodyv.t != JT_NULL) {
            const char *api_ct = 0;
            int raw = js_is_blob(vm, bodyv) || js_is_buffer_source(vm, bodyv);     /* Lot 150: no default type */
            if (!js_api_body(vm, bodyv, &bs, &api_ct)) bs = js_to_string(vm, bodyv);      /* URLSearchParams, FormData */
            if (vm->ctl) return;
            r.body = JSTR(vm, bs)->s;
            r.body_len = (int)JSTR(vm, bs)->len;
            ct[0] = 0;
            if (ctype) {
                n = (int)JSTR(vm, ctype)->len;
                if (n >= (int)sizeof(ct)) n = (int)sizeof(ct) - 1;
                for (i = 0; i < n; i++) ct[i] = JSTR(vm, ctype)->s[i];
                ct[n] = 0;
            } else {
                const char *d = api_ct ? api_ct : raw ? "" : "text/plain;charset=UTF-8";
                for (i = 0; d[i] && i < (int)sizeof(ct) - 1; i++) ct[i] = d[i];
                ct[i] = 0;
            }
            r.ctype = ct[0] ? ct : 0;
        }
        r.out_max = WF_DOM_NET_BYTES;
        r.redirect = g_net_redirect;             /* Lot 156: fetch()'s redirect mode */
        if (wf_jsdom_request(&r) != 0) a->msg = "network error";
        else if (r.truncated) a->msg = "answer over the 256 KiB bound";
        else {
            a->ok = 1;
            a->status = r.status;
            a->body = js_str_new(vm, r.out, r.len);
            for (i = 0; r.final_url[i] && i < (int)sizeof(a->url) - 1; i++) a->url[i] = r.final_url[i];
            a->url[i] = 0;
            if (a->url[0]) {
                for (i = 0; a->url[i] && a->url[i] == abs[i]; i++) {}
                a->redirected = a->url[i] != abs[i];
            }
            /* Lot 156: a stopped hook answers the 3xx itself */
            if (r.redirect != WF_JSREQ_FOLLOW && WF_JSREQ_IS_REDIRECT(r.status)) a->redirected = 1;
            for (i = 0; r.ctype_out[i] && i < (int)sizeof(a->ctype) - 1; i++) a->ctype[i] = r.ctype_out[i];
            a->ctype[i] = 0;
            return;
        }
    }
    if (st) st->net_failed++;
    nlog(vm, "warn: ");
    nlog(vm, what);
    nlog(vm, ": ");
    nlog(vm, a->msg);
    nlog(vm, ": ");
    nlog(vm, href);
    nlog(vm, "\n");
}

/* the task that settles a fetch() promise: arg [promise, value, reject,
 * signal]; a signal aborted meanwhile rejects with its reason */
static jv settle_fn(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    jv a = JARG(0), reason;
    (void)thisv; (void)magic;
    if (!jv_is_obj(a)) return jv_undef();
    if (js_api_aborted(vm, js_array_get(vm, a.a, 3), &reason)) {
        js_promise_reject(vm, js_array_get(vm, a.a, 0).a, reason);
        return jv_undef();
    }
    if (js_truthy(vm, js_array_get(vm, a.a, 2))) js_promise_reject(vm, js_array_get(vm, a.a, 0).a, js_array_get(vm, a.a, 1));
    else js_promise_resolve(vm, js_array_get(vm, a.a, 0).a, js_array_get(vm, a.a, 1));
    return jv_undef();
}

static void settle_later(js_vm_t *vm, uint32_t p, jv v, int reject, jv signal) {
    uint32_t a = js_array_new(vm, 4);
    if (!a) return;
    js_array_push(vm, a, jv_obj(p));
    js_array_push(vm, a, v);
    js_array_push(vm, a, jv_bool(reject));
    js_array_push(vm, a, signal);
    if (wf_jsdom_task(vm, jv_obj(g_settle), jv_obj(a)) != 0) {
        nlog(vm, "warn: fetch: timer bound reached, the answer is dropped\n");
        js_promise_reject(vm, p, type_error(vm, "Failed to fetch"));
    }
}

static uint32_t method_of(js_vm_t *vm, jv m, const char **out) {
    uint32_t s;
    const js_str_t *t;
    *out = "GET";
    if (m.t == JT_UNDEF) return 1;
    s = js_to_string(vm, m);
    if (vm->ctl) return 0;
    t = JSTR(vm, s);
    if (t->len == 3 && (t->s[0] | 32) == 'g' && (t->s[1] | 32) == 'e' && (t->s[2] | 32) == 't') return 1;
    if (t->len == 4 && (t->s[0] | 32) == 'p' && (t->s[1] | 32) == 'o' && (t->s[2] | 32) == 's' && (t->s[3] | 32) == 't') {
        *out = "POST";
        return 1;
    }
    return 0;
}

/* Lot 153: the content type of a request's headers, or "" (none: no
 * default type is added by net_do then) */
static uint32_t request_ctype(js_vm_t *vm, jv req) {
    jv h = rq_get(vm, req, RQ_HEADERS), t;
    if (!jv_is_obj(h)) return vm->s_empty;
    t = js_get(vm, hidden_get(vm, h, "__h"), key(vm, "content-type"));
    return t.t == JT_STR ? t.a : vm->s_empty;
}

/* Lot 156: RequestInit.redirect: 0 follow, 1 manual, 2 error */
static int request_redirect_mode(js_vm_t *vm, jv req) {
    jv v = rq_get(vm, req, RQ_REDIRECT);
    if (v.t != JT_STR) return 0;
    if (str_is(vm, v.a, "manual")) return 1;
    if (str_is(vm, v.a, "error")) return 2;
    return 0;
}

/* Lot 156: RequestInit.integrity (Subresource Integrity, wf_jssri.c):
 * 0 when the body does not match (logged) */
static int request_integrity_ok(js_vm_t *vm, jv req, uint32_t body, const char *url) {
    jv v = rq_get(vm, req, RQ_INTEGRITY);
    js_str_t *m, *b;
    int alg = 0, rc;
    if (v.t != JT_STR || !JSTR(vm, v.a)->len) return 1;
    m = JSTR(vm, v.a);
    b = body ? JSTR(vm, body) : 0;
    rc = js_sri_check(m->s, (int)m->len, b ? (const uint8_t *)b->s : (const uint8_t *)"", b ? b->len : 0u, &alg);
    if (rc != JS_SRI_FAIL) return 1;
    nlog(vm, "warn: fetch: integrity mismatch (");
    nlog(vm, js_sri_alg_name(alg));
    nlog(vm, "): ");
    nlog(vm, url);
    nlog(vm, "\n");
    return 0;
}

/* the request goes out (a body read to its end, or none) and its answer
 * settles p in a task */
static void fetch_send(js_vm_t *vm, uint32_t p, jv req, jv body) {
    net_ans_t a;
    uint32_t m = rq_get(vm, req, RQ_METHOD).a;
    g_net_redirect = request_redirect_mode(vm, req);
    if (vm->ctl) g_net_redirect = WF_JSREQ_FOLLOW;
    net_do(vm, "fetch", rq_get(vm, req, RQ_URL), str_is(vm, m, "POST") ? "POST" : "GET", body, request_ctype(vm, req), &a);
    g_net_redirect = WF_JSREQ_FOLLOW;
    if (vm->ctl) {
        jv e = vm->exc;
        vm->ctl = CTL_NONE;
        vm->exc = jv_undef();
        js_promise_reject(vm, p, e);
        return;
    }
    if (!a.ok) settle_later(vm, p, type_error(vm, "Failed to fetch"), 1, rq_get(vm, req, RQ_SIGNAL));
    else {
        uint32_t r;
        int mode = request_redirect_mode(vm, req);
        if (a.redirected && mode == 2) {
            /* redirect: 'error': a redirect is a network error */
            nlog(vm, "warn: fetch: redirect refused (redirect: 'error'): ");
            nlog(vm, a.url);
            nlog(vm, "\n");
            settle_later(vm, p, type_error(vm, "Failed to fetch"), 1, rq_get(vm, req, RQ_SIGNAL));
            return;
        }
        if (a.redirected && mode == 1) {
            /* redirect: 'manual': an opaque-redirect filtered response
             * (status 0, no headers, null body, the request's URL) */
            r = response_new(vm, 0, 0, 0, 0, 0);
            if (!r) return;
            js_define_c(vm, r, "type", jv_str(js_str_c(vm, "opaqueredirect")), P_DEFAULT);
            js_define_c(vm, r, "url", rq_get(vm, req, RQ_URL), P_DEFAULT);
            js_define_c(vm, r, "statusText", jv_str(vm->s_empty), P_DEFAULT);
            hidden_set(vm, r, "__nb", jv_bool(1));
            settle_later(vm, p, jv_obj(r), 0, rq_get(vm, req, RQ_SIGNAL));
            return;
        }
        if (!request_integrity_ok(vm, req, a.body, a.url)) {
            settle_later(vm, p, type_error(vm, "Failed to fetch"), 1, rq_get(vm, req, RQ_SIGNAL));
            return;
        }
        r = response_new(vm, a.status, a.body, a.url, a.ctype, 0);
        if (!r) return;
        if (a.redirected) js_define_c(vm, r, "redirected", jv_bool(1), P_DEFAULT);
        settle_later(vm, p, jv_obj(r), 0, rq_get(vm, req, RQ_SIGNAL));
    }
}

/* the stream body was read: thisv [promise, request], argv[0] the
 * ArrayBuffer of every chunk */
static jv fetch_sent(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    jv reason;
    (void)magic;
    if (!jv_is_obj(thisv)) return jv_undef();
    if (js_api_aborted(vm, rq_get(vm, js_array_get(vm, thisv.a, 1), RQ_SIGNAL), &reason)) {
        js_promise_reject(vm, js_array_get(vm, thisv.a, 0).a, reason);
        return jv_undef();
    }
    fetch_send(vm, js_array_get(vm, thisv.a, 0).a, js_array_get(vm, thisv.a, 1), JARG(0));
    return jv_undef();
}

/* the stream body errored: the fetch fails with the error as its cause */
static jv fetch_fail(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    jv e = type_error(vm, "Failed to fetch");
    (void)magic;
    if (!jv_is_obj(thisv)) return jv_undef();
    if (jv_is_obj(e)) js_define_c(vm, e.a, "cause", JARG(0), P_HIDDEN);
    nlog(vm, "warn: fetch: the request body stream errored\n");
    js_promise_reject(vm, js_array_get(vm, thisv.a, 0).a, e);
    return jv_undef();
}

/* ---- Lot 154 (US-031): streamed request bodies ----
 *
 * With the page's upload hook (wf_jspage_set_upload) a ReadableStream
 * body is not read to its end first: the request head goes out with
 * Transfer-Encoding: chunked, each chunk is sent as the stream gives it
 * (js_rstream_each), the last chunk and the answer come when the stream
 * closes. Memory stays one chunk; the body bound is WF_DOM_UPLOAD_MAX.
 * The checks are those of net_do (request bound, http(s), same origin).
 * An aborted signal is seen at the next chunk or at the end (the guest
 * has no event that wakes a pending read); the connection is closed
 * without the last chunk, so the server never takes a cut body as whole. */
static wf_jsreq_t g_up;
static char g_up_abs[1100], g_up_ct[96];

static void up_log(js_vm_t *vm, const char *msg) {
    nlog(vm, "warn: fetch: ");
    nlog(vm, msg);
    nlog(vm, ": ");
    nlog(vm, g_up_abs[0] ? g_up_abs : "(no URL)");
    nlog(vm, "\n");
}

static int up_begin(js_vm_t *vm, jv req) {
    static char href[1024];
    wf_jspage_stats_t *st = wf_jsdom_stats();
    uint32_t us = js_to_string(vm, rq_get(vm, req, RQ_URL)), cts;
    const char *msg = 0;
    int i, n;
    if (vm->ctl) return -1;
    cts = request_ctype(vm, req);
    n = (int)JSTR(vm, us)->len;
    if (n >= (int)sizeof(href)) n = (int)sizeof(href) - 1;
    for (i = 0; i < n; i++) href[i] = JSTR(vm, us)->s[i];
    href[n] = 0;
    g_up_abs[0] = 0;
    if (st) st->net_requests++;
    if (st && st->net_requests > WF_DOM_NET_REQS) {
        msg = "request bound reached";
        st->truncated = 1;
    } else if (wf_jsdom_resolve(href, g_up_abs, (int)sizeof(g_up_abs)) != 0) {
        msg = "URL refused (not http or https)";
    } else if (!wf_jsdom_same_origin(g_up_abs)) {
        msg = "cross-origin request refused (no CORS in the guest)";
    } else {
        for (i = 0; i < (int)sizeof(g_up); i++) ((char *)&g_up)[i] = 0;
        n = (int)JSTR(vm, cts)->len;
        if (n >= (int)sizeof(g_up_ct)) n = (int)sizeof(g_up_ct) - 1;
        for (i = 0; i < n; i++) g_up_ct[i] = JSTR(vm, cts)->s[i];
        g_up_ct[n] = 0;
        g_up.url = g_up_abs;
        g_up.method = "POST";
        g_up.ctype = g_up_ct[0] ? g_up_ct : 0;
        g_up.out_max = WF_DOM_NET_BYTES;
        if (wf_jsdom_upload(WF_JSUP_BEGIN, &g_up, 0, 0) != 0) msg = "network error";
    }
    if (!msg) {
        if (st) st->net_uploads++;
        return 0;
    }
    if (st) st->net_failed++;
    if (!g_up_abs[0]) {
        for (i = 0; href[i] && i < (int)sizeof(g_up_abs) - 1; i++) g_up_abs[i] = href[i];
        g_up_abs[i] = 0;
    }
    up_log(vm, msg);
    return -1;
}

/* one chunk of the stream: ctx [promise, request] */
static int up_chunk(js_vm_t *vm, jv ctx, const uint8_t *d, uint32_t n, jv *err) {
    wf_jspage_stats_t *st = wf_jsdom_stats();
    jv reason;
    if (!jv_is_obj(ctx)) return -1;
    if (js_api_aborted(vm, rq_get(vm, js_array_get(vm, ctx.a, 1), RQ_SIGNAL), &reason)) {
        *err = reason;
        return -1;
    }
    if (wf_jsdom_upload(WF_JSUP_CHUNK, &g_up, d, (int)n) != 0) {
        *err = type_error(vm, "network error while sending the body");
        return -1;
    }
    if (st) st->net_up_chunks++;
    return 0;
}

/* the stream closed: the last chunk, then the answer settles the fetch */
static jv up_done(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    wf_jspage_stats_t *st = wf_jsdom_stats();
    jv reason, req;
    uint32_t p;
    (void)argv; (void)argc; (void)magic;
    if (!jv_is_obj(thisv)) return jv_undef();
    p = js_array_get(vm, thisv.a, 0).a;
    req = js_array_get(vm, thisv.a, 1);
    if (js_api_aborted(vm, rq_get(vm, req, RQ_SIGNAL), &reason)) {
        wf_jsdom_upload(WF_JSUP_ABORT, &g_up, 0, 0);
        js_promise_reject(vm, p, reason);
        return jv_undef();
    }
    g_up.out_max = WF_DOM_NET_BYTES;
    if (wf_jsdom_upload(WF_JSUP_END, &g_up, 0, 0) != 0 || g_up.truncated) {
        if (st) st->net_failed++;
        up_log(vm, g_up.truncated ? "answer over the 256 KiB bound" : "network error");
        settle_later(vm, p, type_error(vm, "Failed to fetch"), 1, rq_get(vm, req, RQ_SIGNAL));
        return jv_undef();
    }
    {
        uint32_t r = response_new(vm, g_up.status, js_str_new(vm, g_up.out, g_up.len), g_up.final_url, g_up.ctype_out, 0);
        if (r) settle_later(vm, p, jv_obj(r), 0, rq_get(vm, req, RQ_SIGNAL));
    }
    return jv_undef();
}

/* the stream errored, a chunk could not go out or the signal aborted:
 * the connection closes without the last chunk */
static jv up_fail(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    wf_jspage_stats_t *st = wf_jsdom_stats();
    jv reason, e;
    uint32_t p;
    (void)magic;
    if (!jv_is_obj(thisv)) return jv_undef();
    wf_jsdom_upload(WF_JSUP_ABORT, &g_up, 0, 0);
    p = js_array_get(vm, thisv.a, 0).a;
    if (js_api_aborted(vm, rq_get(vm, js_array_get(vm, thisv.a, 1), RQ_SIGNAL), &reason)) {
        up_log(vm, "the upload was aborted");
        js_promise_reject(vm, p, reason);
        return jv_undef();
    }
    if (st) st->net_failed++;
    up_log(vm, "the streamed request body failed");
    e = type_error(vm, "Failed to fetch");
    if (jv_is_obj(e)) js_define_c(vm, e.a, "cause", JARG(0), P_HIDDEN);
    js_promise_reject(vm, p, e);
    return jv_undef();
}

/* fetch(input, init): a Request is made from the arguments first (its
 * checks reject the promise); GET and POST go to the network hook; a
 * ReadableStream body (duplex 'half') is sent chunk by chunk when the
 * page has an upload hook (Lot 154), else read to its end before the
 * request goes out (the bound of js_rstream_collect applies) */
static jv fetch_fn(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    uint32_t p = js_promise_new(vm), r, m;
    jv req, reason, stream;
    (void)thisv; (void)magic;
    if (!p) return jv_undef();
    r = request_construct(vm, JARG(0), JARG(1), argc);
    if (!r) {
        jv e = vm->exc;
        if (vm->ctl != CTL_THROW) return jv_undef();
        vm->ctl = CTL_NONE;
        vm->exc = jv_undef();
        js_promise_reject(vm, p, e);
        return jv_obj(p);
    }
    req = jv_obj(r);
    m = rq_get(vm, req, RQ_METHOD).a;
    if (!str_is(vm, m, "GET") && !str_is(vm, m, "POST")) {
        nlog(vm, "warn: fetch: only GET and POST are supported\n");
        js_promise_reject(vm, p, type_error(vm, "Failed to fetch"));
        return jv_obj(p);
    }
    if (js_api_aborted(vm, rq_get(vm, req, RQ_SIGNAL), &reason)) {      /* aborted before: no request */
        js_promise_reject(vm, p, reason);
        return jv_obj(p);
    }
    stream = hidden_get(vm, req, "__s");
    if (js_is_rstream(vm, stream) && wf_jsdom_can_upload()) {
        uint32_t ctx = js_array_new(vm, 2), each;
        jv onf, onr;
        if (!ctx) return jv_undef();
        js_array_push(vm, ctx, jv_obj(p));
        js_array_push(vm, ctx, req);
        if (up_begin(vm, req) != 0) {
            if (vm->ctl) return jv_undef();
            settle_later(vm, p, type_error(vm, "Failed to fetch"), 1, rq_get(vm, req, RQ_SIGNAL));
            return jv_obj(p);
        }
        each = js_rstream_each(vm, stream, up_chunk, jv_obj(ctx), WF_DOM_UPLOAD_MAX);
        if (!each) { wf_jsdom_upload(WF_JSUP_ABORT, &g_up, 0, 0); return jv_undef(); }
        onf = bind2(vm, jv_obj(g_up_done), jv_obj(ctx), jv_undef());
        JCK(vm);
        onr = bind2(vm, jv_obj(g_up_fail), jv_obj(ctx), jv_undef());
        JCK(vm);
        js_promise_react(vm, each, onf, onr);
        return jv_obj(p);
    }
    if (js_is_rstream(vm, stream)) {
        uint32_t all = js_rstream_collect(vm, stream), ctx;
        jv onf, onr;
        if (!all) return jv_undef();
        ctx = js_array_new(vm, 2);
        if (!ctx) return jv_undef();
        js_array_push(vm, ctx, jv_obj(p));
        js_array_push(vm, ctx, req);
        onf = bind2(vm, jv_obj(g_fetch_sent), jv_obj(ctx), jv_undef());
        JCK(vm);
        onr = bind2(vm, jv_obj(g_fetch_fail), jv_obj(ctx), jv_undef());
        JCK(vm);
        js_promise_react(vm, all, onf, onr);
        return jv_obj(p);
    }
    fetch_send(vm, p, req, js_truthy(vm, hidden_get(vm, req, "__nb")) ? jv_undef() : hidden_get(vm, req, "__b"));
    hidden_set(vm, r, "__u", jv_bool(1));
    return jv_obj(p);
}

/* ---- XMLHttpRequest ---- */

static void xhr_fire(js_vm_t *vm, jv x, const char *type) {
    uint32_t ev = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object), lp;
    char on[32];
    int i, n = nlen(type);
    jv h, e;
    if (!ev || vm->ctl) return;
    js_define_c(vm, ev, "type", jv_str(key(vm, type)), P_DEFAULT);
    js_define_c(vm, ev, "target", x, P_DEFAULT);
    js_define_c(vm, ev, "currentTarget", x, P_DEFAULT);
    js_define_c(vm, ev, "lengthComputable", jv_bool(0), P_DEFAULT);
    e = jv_obj(ev);
    on[0] = 'o'; on[1] = 'n';
    for (i = 0; i < n && i < 28; i++) on[2 + i] = type[i];
    h = js_get(vm, x, js_intern(vm, on, 2 + i));
    if (vm->ctl) return;
    if (js_is_callable(vm, h)) { js_call(vm, h, x, &e, 1); if (vm->ctl) return; }
    {
        jv l = hidden_get(vm, x, "__l");
        uint32_t len, q, t = key(vm, type);
        if (!jv_is_obj(l)) return;
        lp = l.a;
        len = JOBJ(vm, lp)->alen;
        for (q = 0; q < len && !vm->ctl; q++) {
            jv it = js_array_get(vm, lp, q);
            if (it.t != JT_OBJ || js_array_get(vm, it.a, 0).a != t) continue;
            js_call(vm, js_array_get(vm, it.a, 1), x, &e, 1);
        }
    }
}

static void xhr_state(js_vm_t *vm, jv x, int s) {
    js_put(vm, x, key(vm, "readyState"), jv_int(s));
    xhr_fire(vm, x, "readystatechange");
}

/* the answer reaches the object (in send() when synchronous, else in a task) */
static void xhr_finish(js_vm_t *vm, jv x) {
    jv ok = hidden_get(vm, x, "__ok"), text = hidden_get(vm, x, "__rb");
    int status;
    if (vm->ctl || js_truthy(vm, hidden_get(vm, x, "__aborted"))) return;
    status = js_to_int32(vm, hidden_get(vm, x, "__rs"));
    if (js_truthy(vm, ok)) {
        uint32_t rt = js_to_string(vm, js_get_c(vm, x, "responseType"));
        jv resp = text;
        if (vm->ctl) return;
        js_put(vm, x, key(vm, "status"), jv_int(status));
        js_put(vm, x, key(vm, "statusText"), jv_str(js_str_c(vm, status_text(status))));
        js_put(vm, x, key(vm, "responseURL"), hidden_get(vm, x, "__ru"));
        js_put(vm, x, key(vm, "responseText"), text);
        if (JSTR(vm, rt)->len == 4 && JSTR(vm, rt)->s[0] == 'j') {
            resp = json_parse(vm, text);
            if (vm->ctl == CTL_THROW) { vm->ctl = CTL_NONE; vm->exc = jv_undef(); resp = jv_null(); }
        }
        js_put(vm, x, key(vm, "response"), resp);
        xhr_state(vm, x, 4);
        if (!vm->ctl) xhr_fire(vm, x, "load");
    } else {
        xhr_state(vm, x, 4);
        if (!vm->ctl) xhr_fire(vm, x, "error");
    }
    if (!vm->ctl) xhr_fire(vm, x, "loadend");
}

static jv xhr_task(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    (void)thisv; (void)magic;
    xhr_finish(vm, JARG(0));
    return jv_undef();
}

static uint32_t g_xhr_task;

/* magic: 0 open, 1 send, 2 setRequestHeader, 3 abort, 4 getResponseHeader,
 * 5 getAllResponseHeaders, 6 addEventListener, 7 removeEventListener,
 * 8 overrideMimeType */
static jv xhr_fn(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    if (!jv_is_obj(thisv) || JOBJ(vm, thisv.a)->proto != g_p_xhr)
        return js_throw_err(vm, JE_TYPE, "Illegal invocation: not an XMLHttpRequest");
    switch (magic) {
    case 0: {
        const char *m;
        if (!method_of(vm, JARG(0), &m)) {
            JCK(vm);
            return js_throw_err(vm, JE_ERROR, "SyntaxError: only GET and POST are supported in the guest");
        }
        hidden_set(vm, thisv.a, "__m", jv_str(js_str_c(vm, m)));
        hidden_set(vm, thisv.a, "__u", jv_str(js_to_string(vm, JARG(1))));
        JCK(vm);
        hidden_set(vm, thisv.a, "__sync", jv_bool(argc > 2 && !js_truthy(vm, argv[2])));
        hidden_set(vm, thisv.a, "__aborted", jv_bool(0));
        hidden_set(vm, thisv.a, "__sent", jv_bool(0));
        xhr_state(vm, thisv, 1);
        return jv_undef();
    }
    case 1: {
        jv m = hidden_get(vm, thisv, "__m"), ct = hidden_get(vm, thisv, "__ct");
        const char *method;
        net_ans_t a;
        JCK(vm);
        if (m.t != JT_STR || js_to_int32(vm, js_get_c(vm, thisv, "readyState")) != 1 ||
            js_truthy(vm, hidden_get(vm, thisv, "__sent")))
            return js_throw_err(vm, JE_ERROR, "InvalidStateError: The object's state must be OPENED.");
        hidden_set(vm, thisv.a, "__sent", jv_bool(1));
        method = JSTR(vm, m.a)->s[0] == 'P' ? "POST" : "GET";
        net_do(vm, "XMLHttpRequest", hidden_get(vm, thisv, "__u"), method, method[0] == 'P' ? JARG(0) : jv_undef(),
               ct.t == JT_STR ? ct.a : 0, &a);
        JCK(vm);
        hidden_set(vm, thisv.a, "__ok", jv_bool(a.ok));
        hidden_set(vm, thisv.a, "__rs", jv_int(a.status));
        hidden_set(vm, thisv.a, "__rb", jv_str(a.body));
        hidden_set(vm, thisv.a, "__ru", jv_str(js_str_c(vm, a.url)));
        hidden_set(vm, thisv.a, "__rct", jv_str(js_str_c(vm, a.ctype)));
        if (js_truthy(vm, hidden_get(vm, thisv, "__sync"))) { xhr_finish(vm, thisv); return jv_undef(); }
        if (wf_jsdom_task(vm, jv_obj(g_xhr_task), thisv) != 0) nlog(vm, "warn: XMLHttpRequest: timer bound reached, the answer is dropped\n");
        return jv_undef();
    }
    case 2: {
        uint32_t k = lower_key(vm, JARG(0));
        JCK(vm);
        if (k == key(vm, "content-type")) hidden_set(vm, thisv.a, "__ct", jv_str(js_to_string(vm, JARG(1))));
        return jv_undef();
    }
    case 3:
        hidden_set(vm, thisv.a, "__aborted", jv_bool(1));
        js_put(vm, thisv, key(vm, "readyState"), jv_int(0));
        xhr_fire(vm, thisv, "abort");
        return jv_undef();
    case 4: {
        uint32_t k = lower_key(vm, JARG(0));
        jv ct = hidden_get(vm, thisv, "__rct");
        JCK(vm);
        if (js_to_int32(vm, js_get_c(vm, thisv, "readyState")) < 2) return jv_null();
        return k == key(vm, "content-type") && ct.t == JT_STR && JSTR(vm, ct.a)->len ? ct : jv_null();
    }
    case 5: {
        jv ct = hidden_get(vm, thisv, "__rct");
        js_sb_t b;
        if (ct.t != JT_STR || !JSTR(vm, ct.a)->len || js_to_int32(vm, js_get_c(vm, thisv, "readyState")) < 2)
            return jv_str(vm->s_empty);
        js_sb_init(vm, &b);
        js_sb_put(vm, &b, "content-type: ", 14);
        js_sb_str(vm, &b, ct.a);
        js_sb_put(vm, &b, "\r\n", 2);
        return jv_str(js_sb_finish(vm, &b));
    }
    case 6: case 7: {
        jv l = hidden_get(vm, thisv, "__l"), fn = JARG(1);
        uint32_t t = js_to_key(vm, JARG(0)), len, q;
        JCK(vm);
        if (!js_is_callable(vm, fn)) return jv_undef();
        if (!jv_is_obj(l)) {
            uint32_t a = js_array_new(vm, 2);
            if (!a) return jv_undef();
            hidden_set(vm, thisv.a, "__l", jv_obj(a));
            l = jv_obj(a);
        }
        len = JOBJ(vm, l.a)->alen;
        for (q = 0; q < len; q++) {
            jv it = js_array_get(vm, l.a, q);
            if (it.t == JT_OBJ && js_array_get(vm, it.a, 0).a == t && js_strict_eq(vm, js_array_get(vm, it.a, 1), fn)) {
                if (magic == 7) js_array_set(vm, l.a, q, jv_null());
                return jv_undef();
            }
        }
        if (magic == 6) {
            uint32_t it = js_array_new(vm, 2);
            if (!it) return jv_undef();
            js_array_push(vm, it, jv_str(t));
            js_array_push(vm, it, fn);
            js_array_push(vm, l.a, jv_obj(it));
        }
        return jv_undef();
    }
    default: return jv_undef();
    }
}

static jv xhr_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t magic) {
    static const char *const nulls[] = { "onload", "onerror", "onreadystatechange", "onloadend", "onabort",
                                         "onprogress", "ontimeout", 0 };
    uint32_t x;
    int i;
    (void)thisv; (void)argv; (void)argc; (void)magic;
    if (!vm->in_new) return js_throw_err(vm, JE_TYPE, "Failed to construct 'XMLHttpRequest': Please use the 'new' operator");
    x = js_obj_new(vm, JS_CLASS_OBJECT, g_p_xhr);
    if (!x) return jv_undef();
    js_define_c(vm, x, "readyState", jv_int(0), P_DEFAULT);
    js_define_c(vm, x, "status", jv_int(0), P_DEFAULT);
    js_define_c(vm, x, "statusText", jv_str(vm->s_empty), P_DEFAULT);
    js_define_c(vm, x, "responseText", jv_str(vm->s_empty), P_DEFAULT);
    js_define_c(vm, x, "response", jv_str(vm->s_empty), P_DEFAULT);
    js_define_c(vm, x, "responseURL", jv_str(vm->s_empty), P_DEFAULT);
    js_define_c(vm, x, "responseType", jv_str(vm->s_empty), P_DEFAULT);
    js_define_c(vm, x, "timeout", jv_int(0), P_DEFAULT);
    js_define_c(vm, x, "withCredentials", jv_bool(0), P_DEFAULT);
    for (i = 0; nulls[i]; i++) js_define_c(vm, x, nulls[i], jv_null(), P_DEFAULT);
    return jv_obj(x);
}

int js_net_init(js_vm_t *vm) {
    static const char *const hn[] = { "get", "has", "set", "append", "delete", "forEach", 0 };
    static const char *const xn[] = { "open", "send", "setRequestHeader", "abort", "getResponseHeader",
                                      "getAllResponseHeaders", "addEventListener", "removeEventListener",
                                      "overrideMimeType", 0 };
    static const uint8_t xa[] = { 2, 0, 2, 0, 1, 0, 2, 2, 1 };
    uint32_t c;
    int i;
    g_p_headers = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    g_p_response = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    g_p_xhr = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    if (!g_p_headers || !g_p_response || !g_p_xhr) return -1;
    for (i = 0; hn[i]; i++) js_def_native(vm, g_p_headers, hn[i], headers_fn, i == 5 ? 1 : i >= 2 && i <= 3 ? 2 : 1, (uint32_t)i);
    js_def_native(vm, g_p_response, "text", response_fn, 0, 0);
    js_def_native(vm, g_p_response, "json", response_fn, 0, 1);
    js_def_native(vm, g_p_response, "clone", response_fn, 0, 2);
    js_def_native(vm, g_p_response, "arrayBuffer", response_fn, 0, 4);
    js_def_native(vm, g_p_response, "blob", response_fn, 0, 5);
    js_def_native(vm, g_p_response, "bytes", response_fn, 0, 6);
    js_def_native(vm, g_p_response, "formData", response_fn, 0, 3);
    {
        /* Lot 151: body and bodyUsed getters; the stream read ends */
        uint32_t g0 = js_native_new(vm, "body", response_get, 0, 0), g1 = js_native_new(vm, "bodyUsed", response_get, 0, 1);
        if (!g0 || !g1 || !js_define_accessor(vm, g_p_response, key(vm, "body"), g0, 0, P_CONF | P_ENUM) ||
            !js_define_accessor(vm, g_p_response, key(vm, "bodyUsed"), g1, 0, P_CONF | P_ENUM)) return -1;
        for (i = 0; i < 7; i++) {
            g_finish[i] = js_native_new(vm, "finish", response_finish, 2, (uint32_t)i);
            if (!g_finish[i]) return -1;
        }
        g_fail = js_native_new(vm, "fail", response_fail, 1, 0);
        if (!g_fail) return -1;
    }
    for (i = 0; xn[i]; i++) js_def_native(vm, g_p_xhr, xn[i], xhr_fn, xa[i], (uint32_t)i);
    if (!js_ctor_new(vm, "Headers", headers_ctor, 0, g_p_headers)) return -1;
    if (!js_ctor_new(vm, "Response", response_ctor, 0, g_p_response)) return -1;
    {
        /* Lot 153: Request (the body methods of Response, getters for the fields) */
        static const char *const bn[] = { "text", "json", "clone", "formData", "arrayBuffer", "blob", "bytes", 0 };
        uint32_t g0 = js_native_new(vm, "body", response_get, 0, 0), g1 = js_native_new(vm, "bodyUsed", response_get, 0, 1);
        g_p_request = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
        if (!g_p_request || !g0 || !g1) return -1;
        for (i = 0; k_rq_getters[i]; i++) {
            uint32_t g = js_native_new(vm, k_rq_getters[i], request_get, 0, (uint32_t)i);
            if (!g || !js_define_accessor(vm, g_p_request, key(vm, k_rq_getters[i]), g, 0, P_CONF | P_ENUM)) return -1;
        }
        if (!js_define_accessor(vm, g_p_request, key(vm, "body"), g0, 0, P_CONF | P_ENUM) ||
            !js_define_accessor(vm, g_p_request, key(vm, "bodyUsed"), g1, 0, P_CONF | P_ENUM)) return -1;
        for (i = 0; bn[i]; i++) js_def_native(vm, g_p_request, bn[i], response_fn, 0, (uint32_t)i);
        if (!js_ctor_new(vm, "Request", request_ctor, 1, g_p_request)) return -1;
        if (vm->sym_to_string_tag) js_define(vm, g_p_request, vm->sym_to_string_tag, jv_str(key(vm, "Request")), P_CONF);
        g_fetch_sent = js_native_new(vm, "sent", fetch_sent, 1, 0);
        g_fetch_fail = js_native_new(vm, "fail", fetch_fail, 1, 0);
        g_up_done = js_native_new(vm, "upDone", up_done, 1, 0);
        g_up_fail = js_native_new(vm, "upFail", up_fail, 1, 0);
        if (!g_fetch_sent || !g_fetch_fail || !g_up_done || !g_up_fail) return -1;
    }
    c = js_ctor_new(vm, "XMLHttpRequest", xhr_ctor, 0, g_p_xhr);
    if (!c) return -1;
    {
        static const char *const sn[] = { "UNSENT", "OPENED", "HEADERS_RECEIVED", "LOADING", "DONE", 0 };
        for (i = 0; sn[i]; i++) {
            js_define_c(vm, c, sn[i], jv_int(i), P_DEFAULT);
            js_define_c(vm, g_p_xhr, sn[i], jv_int(i), P_DEFAULT);
        }
    }
    js_def_native(vm, vm->global, "fetch", fetch_fn, 1, 0);
    g_settle = js_native_new(vm, "settle", settle_fn, 1, 0);
    g_xhr_task = js_native_new(vm, "xhrDone", xhr_task, 1, 0);
    return g_settle && g_xhr_task && !vm->ctl ? 0 : -1;
}

/* Lot 115: the prototypes and the pending XHR task kept here (wf_jsgc.c) */
void js_net_gc_roots(js_vm_t *vm) {
    const uint32_t r[] = { g_p_headers, g_p_response, g_p_xhr, g_settle, g_xhr_task, g_finish[0], g_finish[1], g_finish[2],
                           g_finish[3], g_finish[4], g_finish[5], g_finish[6], g_fail, g_p_request, g_fetch_sent, g_fetch_fail,
                           g_up_done, g_up_fail };
    js_gc_scan(vm, r, (uint32_t)sizeof(r));
}
