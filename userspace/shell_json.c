/* userspace/shell_json.c - Lot 158: freestanding RFC 8259 JSON parser,
 * serializer, and jq-style query/filter engine. Zero heap, no libc. */
#include "shell_json.h"

/* ---- freestanding string & number helpers ---- */
static int sj_len(const char *s) {
    int n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static void sj_copy(char *dst, int cap, const char *src) {
    int i = 0;
    if (!dst || cap <= 0) return;
    if (!src) { dst[0] = 0; return; }
    while (src[i] && i + 1 < cap) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void sj_cat(char *dst, int cap, const char *src) {
    int d = sj_len(dst), i = 0;
    if (!dst || cap <= 0 || !src) return;
    while (src[i] && d + 1 < cap) dst[d++] = src[i++];
    dst[d] = 0;
}

static int sj_eq(const char *a, const char *b) {
    if (!a || !b) return a == b;
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static int sj_eq_n(const char *a, int alen, const char *b, int blen) {
    int i;
    if (alen != blen) return 0;
    for (i = 0; i < alen; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

static int sj_cmp_n(const char *a, int alen, const char *b, int blen) {
    int i, m = alen < blen ? alen : blen;
    for (i = 0; i < m; i++) {
        unsigned char ca = (unsigned char)a[i];
        unsigned char cb = (unsigned char)b[i];
        if (ca != cb) return (int)ca - (int)cb;
    }
    return alen - blen;
}

static int sj_is_ws(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static int sj_is_digit(char c) {
    return c >= '0' && c <= '9';
}

static int sj_is_ident_start(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int sj_is_ident(char c) {
    return sj_is_ident_start(c) || sj_is_digit(c);
}

static int sj_hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static void sj_fmt_int(int32_t v, char *out, int cap) {
    char tmp[16];
    int k = 0, p = 0;
    uint32_t u;
    if (cap <= 0) return;
    if (v == 0) { out[0] = '0'; out[1] = 0; return; }
    if (v < 0) {
        if (p + 1 < cap) out[p++] = '-';
        u = (uint32_t)(-(v + 1)) + 1U;
    } else {
        u = (uint32_t)v;
    }
    while (u > 0U && k < 15) {
        tmp[k++] = (char)('0' + (u % 10U));
        u /= 10U;
    }
    while (k > 0 && p + 1 < cap) out[p++] = tmp[--k];
    out[p] = 0;
}

static void sj_fmt_dbl(double d, char *out, int cap) {
    int p = 0;
    int32_t iv;
    double frac;
    int digits = 0;
    char ibuf[20];
    if (cap <= 0) return;
    if (d < 0.0) {
        if (p + 1 < cap) out[p++] = '-';
        d = -d;
    }
    if (d > 2000000000.0) {
        sj_copy(out + p, cap - p, "0");
        return;
    }
    iv = (int32_t)d;
    frac = d - (double)iv;
    sj_fmt_int(iv, ibuf, (int)sizeof(ibuf));
    {
        int i = 0;
        while (ibuf[i] && p + 1 < cap) out[p++] = ibuf[i++];
    }
    if (frac > 0.0000005 && p + 2 < cap) {
        int last_nz = p;
        out[p++] = '.';
        while (digits < 6 && p + 1 < cap) {
            int dig;
            frac *= 10.0;
            dig = (int)frac;
            if (dig < 0) dig = 0;
            if (dig > 9) dig = 9;
            frac -= (double)dig;
            out[p] = (char)('0' + dig);
            if (dig != 0) last_nz = p + 1;
            p++;
            digits++;
        }
        p = last_nz;
    }
    out[p] = 0;
}

static int sj_parse_num_val(const char *s, int len, int *is_int, int32_t *iv_out, double *dv_out) {
    int i = 0, neg = 0, has_frac = 0;
    int32_t iv = 0;
    double dv = 0.0;
    int ovf = 0;
    if (len <= 0) return -1;
    if (s[i] == '-') { neg = 1; i++; }
    while (i < len && sj_is_digit(s[i])) {
        int d = s[i] - '0';
        if (iv > 214748364 || (iv == 214748364 && d > 7)) ovf = 1;
        else iv = iv * 10 + d;
        dv = dv * 10.0 + (double)d;
        i++;
    }
    if (i < len && s[i] == '.') {
        double scale = 0.1;
        has_frac = 1;
        i++;
        while (i < len && sj_is_digit(s[i])) {
            dv += (double)(s[i] - '0') * scale;
            scale *= 0.1;
            i++;
        }
    }
    if (i < len && (s[i] == 'e' || s[i] == 'E')) {
        int eneg = 0, exp = 0;
        has_frac = 1;
        i++;
        if (i < len && (s[i] == '+' || s[i] == '-')) { eneg = (s[i] == '-'); i++; }
        while (i < len && sj_is_digit(s[i])) {
            if (exp < 300) exp = exp * 10 + (s[i] - '0');
            i++;
        }
        while (exp > 0) {
            if (eneg) dv *= 0.1;
            else dv *= 10.0;
            exp--;
        }
    }
    if (neg) { iv = -iv; dv = -dv; }
    *is_int = (!has_frac && !ovf) ? 1 : 0;
    *iv_out = iv;
    *dv_out = dv;
    return 0;
}

/* ---- DOM allocation helpers ---- */
static void doc_init(shjson_doc_t *doc) {
    doc->nnodes = 0;
    doc->pool_used = 0;
    doc->root = -1;
    doc->err_pos = 0;
    doc->err_msg[0] = 0;
}

static int doc_set_err(shjson_doc_t *doc, int pos, const char *msg) {
    doc->err_pos = pos;
    sj_copy(doc->err_msg, (int)sizeof(doc->err_msg), msg);
    return -1;
}

static int doc_alloc_node(shjson_doc_t *doc, shjson_type_t type) {
    shjson_node_t *nd;
    if (doc->nnodes >= SHJSON_MAX_NODES) return -1;
    nd = &doc->nodes[doc->nnodes];
    nd->type = type;
    nd->bool_val = 0;
    nd->str_off = 0;
    nd->str_len = 0;
    nd->key_off = -1;
    nd->key_len = 0;
    nd->first_child = -1;
    nd->last_child = -1;
    nd->next_sibling = -1;
    nd->count = 0;
    nd->int_val = 0;
    nd->is_int = 0;
    nd->dbl_val = 0.0;
    return doc->nnodes++;
}

static int doc_pool_add(shjson_doc_t *doc, const char *s, int len) {
    int off, i;
    if (len < 0 || doc->pool_used + len + 1 > SHJSON_STR_POOL) return -1;
    off = doc->pool_used;
    for (i = 0; i < len; i++) doc->pool[off + i] = s[i];
    doc->pool[off + len] = 0;
    doc->pool_used += len + 1;
    return off;
}

static int doc_make_null(shjson_doc_t *doc) {
    return doc_alloc_node(doc, SHJSON_NULL);
}

static int doc_make_bool(shjson_doc_t *doc, int v) {
    int id = doc_alloc_node(doc, SHJSON_BOOL);
    if (id >= 0) doc->nodes[id].bool_val = v ? 1 : 0;
    return id;
}

static int doc_make_int(shjson_doc_t *doc, int32_t v) {
    char buf[20];
    int id = doc_alloc_node(doc, SHJSON_NUM);
    int off;
    if (id < 0) return -1;
    sj_fmt_int(v, buf, (int)sizeof(buf));
    off = doc_pool_add(doc, buf, sj_len(buf));
    if (off < 0) return -1;
    doc->nodes[id].str_off = off;
    doc->nodes[id].str_len = sj_len(buf);
    doc->nodes[id].int_val = (int64_t)v;
    doc->nodes[id].is_int = 1;
    doc->nodes[id].dbl_val = (double)v;
    return id;
}

static int doc_make_dbl(shjson_doc_t *doc, double d) {
    char buf[32];
    int id = doc_alloc_node(doc, SHJSON_NUM);
    int off, is_i = 0;
    int32_t iv = 0;
    double dv = d;
    if (id < 0) return -1;
    sj_fmt_dbl(d, buf, (int)sizeof(buf));
    off = doc_pool_add(doc, buf, sj_len(buf));
    if (off < 0) return -1;
    (void)sj_parse_num_val(buf, sj_len(buf), &is_i, &iv, &dv);
    doc->nodes[id].str_off = off;
    doc->nodes[id].str_len = sj_len(buf);
    doc->nodes[id].int_val = (int64_t)iv;
    doc->nodes[id].is_int = is_i;
    doc->nodes[id].dbl_val = d;
    return id;
}

static int doc_make_str(shjson_doc_t *doc, const char *s, int len) {
    int id = doc_alloc_node(doc, SHJSON_STR);
    int off;
    if (id < 0) return -1;
    off = doc_pool_add(doc, s, len);
    if (off < 0) return -1;
    doc->nodes[id].str_off = off;
    doc->nodes[id].str_len = len;
    return id;
}

static void doc_append_child(shjson_doc_t *doc, int parent, int child) {
    shjson_node_t *p = &doc->nodes[parent];
    doc->nodes[child].next_sibling = -1;
    if (p->first_child < 0) {
        p->first_child = child;
        p->last_child = child;
    } else {
        doc->nodes[p->last_child].next_sibling = child;
        p->last_child = child;
    }
    p->count++;
}

static int doc_clone_node(shjson_doc_t *doc, int src_id) {
    int dst_id;
    shjson_node_t src;
    if (src_id < 0 || src_id >= doc->nnodes) return -1;
    src = doc->nodes[src_id];
    dst_id = doc_alloc_node(doc, src.type);
    if (dst_id < 0) return -1;
    doc->nodes[dst_id].bool_val = src.bool_val;
    doc->nodes[dst_id].str_off = src.str_off;
    doc->nodes[dst_id].str_len = src.str_len;
    doc->nodes[dst_id].int_val = src.int_val;
    doc->nodes[dst_id].is_int = src.is_int;
    doc->nodes[dst_id].dbl_val = src.dbl_val;
    if (src.type == SHJSON_ARRAY || src.type == SHJSON_OBJECT) {
        int ch = src.first_child;
        while (ch >= 0) {
            int c2 = doc_clone_node(doc, ch);
            if (c2 < 0) return -1;
            doc->nodes[c2].key_off = doc->nodes[ch].key_off;
            doc->nodes[c2].key_len = doc->nodes[ch].key_len;
            doc_append_child(doc, dst_id, c2);
            ch = doc->nodes[ch].next_sibling;
        }
    }
    return dst_id;
}

/* ---- RFC 8259 recursive-descent parser ---- */
typedef struct {
    shjson_doc_t *doc;
    const char   *src;
    int           len;
    int           pos;
    int           depth;
} sj_parser_t;

static void p_skip_ws(sj_parser_t *p) {
    while (p->pos < p->len && sj_is_ws(p->src[p->pos])) p->pos++;
}

static int p_parse_string_raw(sj_parser_t *p, int *off_out, int *len_out) {
    int start_off = p->doc->pool_used;
    if (p->pos >= p->len || p->src[p->pos] != '"')
        return doc_set_err(p->doc, p->pos, "expected quote");
    p->pos++;
    while (p->pos < p->len) {
        unsigned char c = (unsigned char)p->src[p->pos++];
        if (c == '"') {
            if (p->doc->pool_used >= SHJSON_STR_POOL)
                return doc_set_err(p->doc, p->pos, "string pool full");
            p->doc->pool[p->doc->pool_used] = 0;
            *off_out = start_off;
            *len_out = p->doc->pool_used - start_off;
            p->doc->pool_used++;
            return 0;
        }
        if (c < 0x20U) return doc_set_err(p->doc, p->pos - 1, "unescaped control char");
        if (c == '\\') {
            char e;
            if (p->pos >= p->len) return doc_set_err(p->doc, p->pos, "unterminated escape");
            e = p->src[p->pos++];
            if (e == '"' || e == '\\' || e == '/') {
                if (p->doc->pool_used + 1 >= SHJSON_STR_POOL) return doc_set_err(p->doc, p->pos, "string pool full");
                p->doc->pool[p->doc->pool_used++] = e;
            } else if (e == 'b') {
                if (p->doc->pool_used + 1 >= SHJSON_STR_POOL) return doc_set_err(p->doc, p->pos, "string pool full");
                p->doc->pool[p->doc->pool_used++] = '\b';
            } else if (e == 'f') {
                if (p->doc->pool_used + 1 >= SHJSON_STR_POOL) return doc_set_err(p->doc, p->pos, "string pool full");
                p->doc->pool[p->doc->pool_used++] = '\f';
            } else if (e == 'n') {
                if (p->doc->pool_used + 1 >= SHJSON_STR_POOL) return doc_set_err(p->doc, p->pos, "string pool full");
                p->doc->pool[p->doc->pool_used++] = '\n';
            } else if (e == 'r') {
                if (p->doc->pool_used + 1 >= SHJSON_STR_POOL) return doc_set_err(p->doc, p->pos, "string pool full");
                p->doc->pool[p->doc->pool_used++] = '\r';
            } else if (e == 't') {
                if (p->doc->pool_used + 1 >= SHJSON_STR_POOL) return doc_set_err(p->doc, p->pos, "string pool full");
                p->doc->pool[p->doc->pool_used++] = '\t';
            } else if (e == 'u') {
                int h0, h1, h2, h3;
                uint32_t cp;
                if (p->pos + 4 > p->len) return doc_set_err(p->doc, p->pos, "short \\u escape");
                h0 = sj_hex_val(p->src[p->pos]);
                h1 = sj_hex_val(p->src[p->pos + 1]);
                h2 = sj_hex_val(p->src[p->pos + 2]);
                h3 = sj_hex_val(p->src[p->pos + 3]);
                if (h0 < 0 || h1 < 0 || h2 < 0 || h3 < 0)
                    return doc_set_err(p->doc, p->pos, "invalid hex in \\u");
                p->pos += 4;
                cp = ((uint32_t)h0 << 12) | ((uint32_t)h1 << 8) | ((uint32_t)h2 << 4) | (uint32_t)h3;
                if (cp < 0x80U) {
                    if (p->doc->pool_used + 1 >= SHJSON_STR_POOL) return doc_set_err(p->doc, p->pos, "string pool full");
                    p->doc->pool[p->doc->pool_used++] = (char)cp;
                } else if (cp < 0x800U) {
                    if (p->doc->pool_used + 2 >= SHJSON_STR_POOL) return doc_set_err(p->doc, p->pos, "string pool full");
                    p->doc->pool[p->doc->pool_used++] = (char)(0xC0U | (cp >> 6));
                    p->doc->pool[p->doc->pool_used++] = (char)(0x80U | (cp & 0x3FU));
                } else {
                    if (p->doc->pool_used + 3 >= SHJSON_STR_POOL) return doc_set_err(p->doc, p->pos, "string pool full");
                    p->doc->pool[p->doc->pool_used++] = (char)(0xE0U | (cp >> 12));
                    p->doc->pool[p->doc->pool_used++] = (char)(0x80U | ((cp >> 6) & 0x3FU));
                    p->doc->pool[p->doc->pool_used++] = (char)(0x80U | (cp & 0x3FU));
                }
            } else {
                return doc_set_err(p->doc, p->pos - 1, "invalid escape");
            }
        } else {
            if (p->doc->pool_used + 1 >= SHJSON_STR_POOL)
                return doc_set_err(p->doc, p->pos, "string pool full");
            p->doc->pool[p->doc->pool_used++] = (char)c;
        }
    }
    return doc_set_err(p->doc, p->pos, "unterminated string");
}

static int p_parse_value(sj_parser_t *p);

static int p_parse_array(sj_parser_t *p) {
    int arr;
    if (++p->depth > SHJSON_MAX_DEPTH) return doc_set_err(p->doc, p->pos, "max depth exceeded");
    arr = doc_alloc_node(p->doc, SHJSON_ARRAY);
    if (arr < 0) return doc_set_err(p->doc, p->pos, "node limit exceeded");
    p->pos++; /* '[' */
    p_skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == ']') {
        p->pos++;
        p->depth--;
        return arr;
    }
    for (;;) {
        int elem;
        p_skip_ws(p);
        elem = p_parse_value(p);
        if (elem < 0) return -1;
        doc_append_child(p->doc, arr, elem);
        p_skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ',') {
            p->pos++;
            continue;
        }
        if (p->pos < p->len && p->src[p->pos] == ']') {
            p->pos++;
            p->depth--;
            return arr;
        }
        return doc_set_err(p->doc, p->pos, "expected ',' or ']'");
    }
}

static int p_parse_object(sj_parser_t *p) {
    int obj;
    if (++p->depth > SHJSON_MAX_DEPTH) return doc_set_err(p->doc, p->pos, "max depth exceeded");
    obj = doc_alloc_node(p->doc, SHJSON_OBJECT);
    if (obj < 0) return doc_set_err(p->doc, p->pos, "node limit exceeded");
    p->pos++; /* '{' */
    p_skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == '}') {
        p->pos++;
        p->depth--;
        return obj;
    }
    for (;;) {
        int koff = 0, klen = 0, val;
        p_skip_ws(p);
        if (p_parse_string_raw(p, &koff, &klen) != 0) return -1;
        p_skip_ws(p);
        if (p->pos >= p->len || p->src[p->pos] != ':')
            return doc_set_err(p->doc, p->pos, "expected ':'");
        p->pos++;
        p_skip_ws(p);
        val = p_parse_value(p);
        if (val < 0) return -1;
        p->doc->nodes[val].key_off = koff;
        p->doc->nodes[val].key_len = klen;
        doc_append_child(p->doc, obj, val);
        p_skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ',') {
            p->pos++;
            continue;
        }
        if (p->pos < p->len && p->src[p->pos] == '}') {
            p->pos++;
            p->depth--;
            return obj;
        }
        return doc_set_err(p->doc, p->pos, "expected ',' or '}'");
    }
}

static int p_parse_number(sj_parser_t *p) {
    int start = p->pos, id, off, is_i = 0;
    int32_t iv = 0;
    double dv = 0.0;
    if (p->src[p->pos] == '-') p->pos++;
    if (p->pos >= p->len) return doc_set_err(p->doc, p->pos, "invalid number");
    if (p->src[p->pos] == '0') {
        p->pos++;
        if (p->pos < p->len && sj_is_digit(p->src[p->pos]))
            return doc_set_err(p->doc, p->pos, "leading zero in number");
    } else if (p->src[p->pos] >= '1' && p->src[p->pos] <= '9') {
        while (p->pos < p->len && sj_is_digit(p->src[p->pos])) p->pos++;
    } else {
        return doc_set_err(p->doc, p->pos, "invalid number");
    }
    if (p->pos < p->len && p->src[p->pos] == '.') {
        p->pos++;
        if (p->pos >= p->len || !sj_is_digit(p->src[p->pos]))
            return doc_set_err(p->doc, p->pos, "expected digit after '.'");
        while (p->pos < p->len && sj_is_digit(p->src[p->pos])) p->pos++;
    }
    if (p->pos < p->len && (p->src[p->pos] == 'e' || p->src[p->pos] == 'E')) {
        p->pos++;
        if (p->pos < p->len && (p->src[p->pos] == '+' || p->src[p->pos] == '-')) p->pos++;
        if (p->pos >= p->len || !sj_is_digit(p->src[p->pos]))
            return doc_set_err(p->doc, p->pos, "expected exponent digit");
        while (p->pos < p->len && sj_is_digit(p->src[p->pos])) p->pos++;
    }
    id = doc_alloc_node(p->doc, SHJSON_NUM);
    if (id < 0) return doc_set_err(p->doc, start, "node limit exceeded");
    off = doc_pool_add(p->doc, p->src + start, p->pos - start);
    if (off < 0) return doc_set_err(p->doc, start, "string pool full");
    (void)sj_parse_num_val(p->src + start, p->pos - start, &is_i, &iv, &dv);
    p->doc->nodes[id].str_off = off;
    p->doc->nodes[id].str_len = p->pos - start;
    p->doc->nodes[id].int_val = (int64_t)iv;
    p->doc->nodes[id].is_int = is_i;
    p->doc->nodes[id].dbl_val = dv;
    return id;
}

static int p_match_kw(sj_parser_t *p, const char *kw) {
    int k = 0;
    while (kw[k]) {
        if (p->pos + k >= p->len || p->src[p->pos + k] != kw[k]) return 0;
        k++;
    }
    p->pos += k;
    return 1;
}

static int p_parse_value(sj_parser_t *p) {
    char c;
    p_skip_ws(p);
    if (p->pos >= p->len) return doc_set_err(p->doc, p->pos, "unexpected end of input");
    c = p->src[p->pos];
    if (c == '{') return p_parse_object(p);
    if (c == '[') return p_parse_array(p);
    if (c == '"') {
        int off = 0, len = 0, id;
        if (p_parse_string_raw(p, &off, &len) != 0) return -1;
        id = doc_alloc_node(p->doc, SHJSON_STR);
        if (id < 0) return doc_set_err(p->doc, p->pos, "node limit exceeded");
        p->doc->nodes[id].str_off = off;
        p->doc->nodes[id].str_len = len;
        return id;
    }
    if (c == 't' && p_match_kw(p, "true")) return doc_make_bool(p->doc, 1);
    if (c == 'f' && p_match_kw(p, "false")) return doc_make_bool(p->doc, 0);
    if (c == 'n' && p_match_kw(p, "null")) return doc_make_null(p->doc);
    if (c == '-' || sj_is_digit(c)) return p_parse_number(p);
    return doc_set_err(p->doc, p->pos, "unexpected token");
}

int shjson_parse(shjson_doc_t *doc, const char *src, int len) {
    sj_parser_t p;
    int root;
    if (!doc || !src || len < 0) return -1;
    doc_init(doc);
    p.doc = doc;
    p.src = src;
    p.len = len;
    p.pos = 0;
    p.depth = 0;
    root = p_parse_value(&p);
    if (root < 0) return -1;
    p_skip_ws(&p);
    if (p.pos < p.len) return doc_set_err(doc, p.pos, "trailing characters");
    doc->root = root;
    return root;
}

/* ---- Formatter ---- */
typedef struct {
    char *out;
    int   cap;
    int   pos;
    int   ovf;
    const shjson_opts_t *opts;
} sj_fmt_t;

static void f_putc(sj_fmt_t *f, char c) {
    if (f->pos + 1 < f->cap) f->out[f->pos++] = c;
    else f->ovf = 1;
}

static void f_puts(sj_fmt_t *f, const char *s) {
    while (*s) f_putc(f, *s++);
}

static void f_indent(sj_fmt_t *f, int depth) {
    int i;
    if (f->opts && f->opts->compact) return;
    for (i = 0; i < depth; i++) {
        if (f->opts && f->opts->use_tab) f_putc(f, '\t');
        else { f_putc(f, ' '); f_putc(f, ' '); }
    }
}

static void f_str_escaped(sj_fmt_t *f, const char *s, int len) {
    int i;
    f_putc(f, '"');
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"') f_puts(f, "\\\"");
        else if (c == '\\') f_puts(f, "\\\\");
        else if (c == '\b') f_puts(f, "\\b");
        else if (c == '\f') f_puts(f, "\\f");
        else if (c == '\n') f_puts(f, "\\n");
        else if (c == '\r') f_puts(f, "\\r");
        else if (c == '\t') f_puts(f, "\\t");
        else if (c < 0x20U) {
            static const char hex[] = "0123456789abcdef";
            f_puts(f, "\\u00");
            f_putc(f, hex[(c >> 4) & 0xFU]);
            f_putc(f, hex[c & 0xFU]);
        } else {
            f_putc(f, (char)c);
        }
    }
    f_putc(f, '"');
}

static void f_node(const shjson_doc_t *doc, int idx, int depth, sj_fmt_t *f) {
    const shjson_node_t *nd;
    int compact = (f->opts && f->opts->compact);
    if (idx < 0 || idx >= doc->nnodes) { f_puts(f, "null"); return; }
    nd = &doc->nodes[idx];
    switch (nd->type) {
    case SHJSON_NULL:
        f_puts(f, "null");
        break;
    case SHJSON_BOOL:
        f_puts(f, nd->bool_val ? "true" : "false");
        break;
    case SHJSON_NUM:
        f_puts(f, doc->pool + nd->str_off);
        break;
    case SHJSON_STR:
        if (depth == 0 && f->opts && f->opts->raw) {
            int i;
            for (i = 0; i < nd->str_len; i++) f_putc(f, doc->pool[nd->str_off + i]);
        } else {
            f_str_escaped(f, doc->pool + nd->str_off, nd->str_len);
        }
        break;
    case SHJSON_ARRAY:
        if (nd->count == 0) { f_puts(f, "[]"); break; }
        f_putc(f, '[');
        if (!compact) f_putc(f, '\n');
        {
            int ch = nd->first_child;
            while (ch >= 0) {
                f_indent(f, depth + 1);
                f_node(doc, ch, depth + 1, f);
                ch = doc->nodes[ch].next_sibling;
                if (ch >= 0) f_putc(f, ',');
                if (!compact) f_putc(f, '\n');
            }
        }
        f_indent(f, depth);
        f_putc(f, ']');
        break;
    case SHJSON_OBJECT:
        if (nd->count == 0) { f_puts(f, "{}"); break; }
        f_putc(f, '{');
        if (!compact) f_putc(f, '\n');
        {
            int order[256];
            int n = 0, ch = nd->first_child, i;
            while (ch >= 0 && n < 256) {
                order[n++] = ch;
                ch = doc->nodes[ch].next_sibling;
            }
            if (f->opts && f->opts->sort_keys && n > 1) {
                int a, b;
                for (a = 0; a < n - 1; a++) {
                    for (b = a + 1; b < n; b++) {
                        const shjson_node_t *na = &doc->nodes[order[a]];
                        const shjson_node_t *nb = &doc->nodes[order[b]];
                        if (sj_cmp_n(doc->pool + na->key_off, na->key_len,
                                     doc->pool + nb->key_off, nb->key_len) > 0) {
                            int t = order[a]; order[a] = order[b]; order[b] = t;
                        }
                    }
                }
            }
            for (i = 0; i < n; i++) {
                const shjson_node_t *m = &doc->nodes[order[i]];
                f_indent(f, depth + 1);
                f_str_escaped(f, doc->pool + m->key_off, m->key_len);
                f_puts(f, compact ? ":" : ": ");
                f_node(doc, order[i], depth + 1, f);
                if (i + 1 < n) f_putc(f, ',');
                if (!compact) f_putc(f, '\n');
            }
        }
        f_indent(f, depth);
        f_putc(f, '}');
        break;
    }
}

int shjson_format(const shjson_doc_t *doc, int idx, const shjson_opts_t *opts,
                  char *out, int cap) {
    sj_fmt_t f;
    if (!doc || !out || cap <= 1) return -1;
    f.out = out;
    f.cap = cap;
    f.pos = 0;
    f.ovf = 0;
    f.opts = opts;
    f_node(doc, idx, 0, &f);
    f.out[f.pos] = 0;
    return f.ovf ? -1 : f.pos;
}

/* ---- Node comparison & truthiness ---- */
static int node_truthy(const shjson_doc_t *doc, int id) {
    const shjson_node_t *nd;
    if (id < 0 || id >= doc->nnodes) return 0;
    nd = &doc->nodes[id];
    if (nd->type == SHJSON_NULL) return 0;
    if (nd->type == SHJSON_BOOL) return nd->bool_val != 0;
    return 1;
}

static int node_compare(const shjson_doc_t *doc, int a_id, int b_id) {
    const shjson_node_t *a = &doc->nodes[a_id];
    const shjson_node_t *b = &doc->nodes[b_id];
    if (a->type != b->type) return (int)a->type - (int)b->type;
    switch (a->type) {
    case SHJSON_NULL: return 0;
    case SHJSON_BOOL: return a->bool_val - b->bool_val;
    case SHJSON_NUM:
        if (a->dbl_val < b->dbl_val) return -1;
        if (a->dbl_val > b->dbl_val) return 1;
        return 0;
    case SHJSON_STR:
        return sj_cmp_n(doc->pool + a->str_off, a->str_len, doc->pool + b->str_off, b->str_len);
    case SHJSON_ARRAY: {
        int ca = a->first_child, cb = b->first_child;
        while (ca >= 0 && cb >= 0) {
            int c = node_compare(doc, ca, cb);
            if (c != 0) return c;
            ca = doc->nodes[ca].next_sibling;
            cb = doc->nodes[cb].next_sibling;
        }
        if (ca >= 0) return 1;
        if (cb >= 0) return -1;
        return 0;
    }
    case SHJSON_OBJECT:
        return a->count - b->count;
    }
    return 0;
}

static int obj_find_key(const shjson_doc_t *doc, int obj_id, const char *key, int klen) {
    int ch;
    if (obj_id < 0 || doc->nodes[obj_id].type != SHJSON_OBJECT) return -1;
    ch = doc->nodes[obj_id].first_child;
    while (ch >= 0) {
        if (sj_eq_n(doc->pool + doc->nodes[ch].key_off, doc->nodes[ch].key_len, key, klen))
            return ch;
        ch = doc->nodes[ch].next_sibling;
    }
    return -1;
}

static int arr_nth(const shjson_doc_t *doc, int arr_id, int idx) {
    int ch, i = 0;
    if (arr_id < 0 || doc->nodes[arr_id].type != SHJSON_ARRAY) return -1;
    if (idx < 0) idx = doc->nodes[arr_id].count + idx;
    if (idx < 0 || idx >= doc->nodes[arr_id].count) return -1;
    ch = doc->nodes[arr_id].first_child;
    while (ch >= 0 && i < idx) { ch = doc->nodes[ch].next_sibling; i++; }
    return ch;
}

/* ---- jq filter evaluator ---- */
static void trim_span(const char *s, int *lo, int *hi) {
    while (*lo < *hi && sj_is_ws(s[*lo])) (*lo)++;
    while (*hi > *lo && sj_is_ws(s[*hi - 1])) (*hi)--;
}

/* Find top-level operator (not inside quotes, (), [], {}) */
static int find_top_op(const char *s, int lo, int hi, const char *op, int right_to_left) {
    int oplen = sj_len(op);
    int depth_p = 0, depth_b = 0, depth_c = 0, in_str = 0;
    int i, found = -1;
    for (i = lo; i + oplen <= hi; i++) {
        char c = s[i];
        if (in_str) {
            if (c == '\\' && i + 1 < hi) { i++; continue; }
            if (c == '"') in_str = 0;
            continue;
        }
        if (c == '"') { in_str = 1; continue; }
        if (c == '(') depth_p++;
        else if (c == ')') depth_p--;
        else if (c == '[') depth_b++;
        else if (c == ']') depth_b--;
        else if (c == '{') depth_c++;
        else if (c == '}') depth_c--;
        else if (depth_p == 0 && depth_b == 0 && depth_c == 0) {
            if (sj_eq_n(s + i, oplen, op, oplen)) {
                /* Avoid matching '|' inside '||' or '=' inside '=='/'!='/'<=' /'>=' */
                if (oplen == 1 && op[0] == '|') {
                    if ((i > lo && s[i - 1] == '|') || (i + 1 < hi && s[i + 1] == '|')) continue;
                }
                if (oplen == 1 && (op[0] == '<' || op[0] == '>')) {
                    if (i + 1 < hi && s[i + 1] == '=') continue;
                }
                if (sj_is_ident_start(op[0])) {
                    if (i > lo && sj_is_ident(s[i - 1])) continue;
                    if (i + oplen < hi && sj_is_ident(s[i + oplen])) continue;
                }
                found = i;
                if (!right_to_left) return found;
            }
        }
    }
    return found;
}

static int eval_expr(shjson_doc_t *doc, int cur, const char *s, int lo, int hi,
                     int *out, int max_out);

static int eval_single_or_null(shjson_doc_t *doc, int cur, const char *s, int lo, int hi) {
    int tmp[4];
    int n = eval_expr(doc, cur, s, lo, hi, tmp, 4);
    if (n <= 0) return doc_make_null(doc);
    return tmp[0];
}

static int eval_builtin(shjson_doc_t *doc, int cur, const char *name, int nlen,
                        int has_arg, const char *s, int alo, int ahi,
                        int *out, int max_out) {
    shjson_node_t *nd = &doc->nodes[cur];
    if (max_out <= 0) return 0;

    if (sj_eq_n(name, nlen, "empty", 5)) return 0;
    if (sj_eq_n(name, nlen, "not", 3)) {
        out[0] = doc_make_bool(doc, !node_truthy(doc, cur));
        return out[0] >= 0 ? 1 : -1;
    }
    if (sj_eq_n(name, nlen, "type", 4)) {
        const char *tn = "null";
        if (nd->type == SHJSON_BOOL) tn = "boolean";
        else if (nd->type == SHJSON_NUM) tn = "number";
        else if (nd->type == SHJSON_STR) tn = "string";
        else if (nd->type == SHJSON_ARRAY) tn = "array";
        else if (nd->type == SHJSON_OBJECT) tn = "object";
        out[0] = doc_make_str(doc, tn, sj_len(tn));
        return out[0] >= 0 ? 1 : -1;
    }
    if (sj_eq_n(name, nlen, "length", 6)) {
        int32_t v = 0;
        if (nd->type == SHJSON_NULL) v = 0;
        else if (nd->type == SHJSON_STR) v = nd->str_len;
        else if (nd->type == SHJSON_ARRAY || nd->type == SHJSON_OBJECT) v = nd->count;
        else if (nd->type == SHJSON_NUM) v = nd->int_val < 0 ? (int32_t)(-nd->int_val) : (int32_t)nd->int_val;
        else return -1;
        out[0] = doc_make_int(doc, v);
        return out[0] >= 0 ? 1 : -1;
    }
    if (sj_eq_n(name, nlen, "keys", 4) || sj_eq_n(name, nlen, "keys_unsorted", 13)) {
        int sorted = sj_eq_n(name, nlen, "keys", 4);
        int arr = doc_alloc_node(doc, SHJSON_ARRAY);
        if (arr < 0) return -1;
        if (nd->type == SHJSON_OBJECT) {
            int kids[256], n = 0, ch = nd->first_child, i;
            while (ch >= 0 && n < 256) { kids[n++] = ch; ch = doc->nodes[ch].next_sibling; }
            if (sorted && n > 1) {
                int a, b;
                for (a = 0; a < n - 1; a++) {
                    for (b = a + 1; b < n; b++) {
                        if (sj_cmp_n(doc->pool + doc->nodes[kids[a]].key_off, doc->nodes[kids[a]].key_len,
                                     doc->pool + doc->nodes[kids[b]].key_off, doc->nodes[kids[b]].key_len) > 0) {
                            int t = kids[a]; kids[a] = kids[b]; kids[b] = t;
                        }
                    }
                }
            }
            for (i = 0; i < n; i++) {
                int k = doc_make_str(doc, doc->pool + doc->nodes[kids[i]].key_off, doc->nodes[kids[i]].key_len);
                if (k < 0) return -1;
                doc_append_child(doc, arr, k);
            }
        } else if (nd->type == SHJSON_ARRAY) {
            int i;
            for (i = 0; i < nd->count; i++) {
                int k = doc_make_int(doc, i);
                if (k < 0) return -1;
                doc_append_child(doc, arr, k);
            }
        } else return -1;
        out[0] = arr;
        return 1;
    }
    if (sj_eq_n(name, nlen, "values", 6)) {
        if (nd->type == SHJSON_NULL) return 0;
        out[0] = cur;
        return 1;
    }
    if (sj_eq_n(name, nlen, "reverse", 7)) {
        int arr, kids[256], n = 0, ch, i;
        if (nd->type != SHJSON_ARRAY) return -1;
        arr = doc_alloc_node(doc, SHJSON_ARRAY);
        if (arr < 0) return -1;
        ch = nd->first_child;
        while (ch >= 0 && n < 256) { kids[n++] = ch; ch = doc->nodes[ch].next_sibling; }
        for (i = n - 1; i >= 0; i--) {
            int cl = doc_clone_node(doc, kids[i]);
            if (cl < 0) return -1;
            doc_append_child(doc, arr, cl);
        }
        out[0] = arr;
        return 1;
    }
    if (sj_eq_n(name, nlen, "sort", 4) || sj_eq_n(name, nlen, "unique", 6)) {
        int uniq = sj_eq_n(name, nlen, "unique", 6);
        int arr, kids[256], n = 0, ch, a, b, i;
        if (nd->type != SHJSON_ARRAY) return -1;
        arr = doc_alloc_node(doc, SHJSON_ARRAY);
        if (arr < 0) return -1;
        ch = nd->first_child;
        while (ch >= 0 && n < 256) { kids[n++] = ch; ch = doc->nodes[ch].next_sibling; }
        for (a = 0; a < n - 1; a++) {
            for (b = a + 1; b < n; b++) {
                if (node_compare(doc, kids[a], kids[b]) > 0) {
                    int t = kids[a]; kids[a] = kids[b]; kids[b] = t;
                }
            }
        }
        for (i = 0; i < n; i++) {
            int cl;
            if (uniq && i > 0 && node_compare(doc, kids[i - 1], kids[i]) == 0) continue;
            cl = doc_clone_node(doc, kids[i]);
            if (cl < 0) return -1;
            doc_append_child(doc, arr, cl);
        }
        out[0] = arr;
        return 1;
    }
    if (sj_eq_n(name, nlen, "min", 3) || sj_eq_n(name, nlen, "max", 3)) {
        int want_max = sj_eq_n(name, nlen, "max", 3);
        int best, ch;
        if (nd->type != SHJSON_ARRAY) return -1;
        if (nd->count == 0) { out[0] = doc_make_null(doc); return 1; }
        best = nd->first_child;
        ch = doc->nodes[best].next_sibling;
        while (ch >= 0) {
            int cmp = node_compare(doc, ch, best);
            if ((want_max && cmp > 0) || (!want_max && cmp < 0)) best = ch;
            ch = doc->nodes[ch].next_sibling;
        }
        out[0] = best;
        return 1;
    }
    if (sj_eq_n(name, nlen, "add", 3)) {
        int ch;
        if (nd->type != SHJSON_ARRAY) return -1;
        if (nd->count == 0) { out[0] = doc_make_null(doc); return 1; }
        ch = nd->first_child;
        if (doc->nodes[ch].type == SHJSON_NUM) {
            double sum = 0.0;
            int all_int = 1;
            int32_t isum = 0;
            while (ch >= 0) {
                if (doc->nodes[ch].type == SHJSON_NUM) {
                    sum += doc->nodes[ch].dbl_val;
                    if (!doc->nodes[ch].is_int) all_int = 0;
                    else isum += (int32_t)doc->nodes[ch].int_val;
                }
                ch = doc->nodes[ch].next_sibling;
            }
            out[0] = all_int ? doc_make_int(doc, isum) : doc_make_dbl(doc, sum);
            return out[0] >= 0 ? 1 : -1;
        }
        if (doc->nodes[ch].type == SHJSON_STR) {
            static char catbuf[4096];
            int p = 0;
            while (ch >= 0) {
                if (doc->nodes[ch].type == SHJSON_STR) {
                    int k;
                    for (k = 0; k < doc->nodes[ch].str_len && p + 1 < (int)sizeof(catbuf); k++)
                        catbuf[p++] = doc->pool[doc->nodes[ch].str_off + k];
                }
                ch = doc->nodes[ch].next_sibling;
            }
            catbuf[p] = 0;
            out[0] = doc_make_str(doc, catbuf, p);
            return out[0] >= 0 ? 1 : -1;
        }
        out[0] = doc_make_null(doc);
        return 1;
    }
    if (sj_eq_n(name, nlen, "flatten", 7)) {
        int arr, ch;
        if (nd->type != SHJSON_ARRAY) return -1;
        arr = doc_alloc_node(doc, SHJSON_ARRAY);
        if (arr < 0) return -1;
        ch = nd->first_child;
        while (ch >= 0) {
            if (doc->nodes[ch].type == SHJSON_ARRAY) {
                int gc = doc->nodes[ch].first_child;
                while (gc >= 0) {
                    int cl = doc_clone_node(doc, gc);
                    if (cl < 0) return -1;
                    doc_append_child(doc, arr, cl);
                    gc = doc->nodes[gc].next_sibling;
                }
            } else {
                int cl = doc_clone_node(doc, ch);
                if (cl < 0) return -1;
                doc_append_child(doc, arr, cl);
            }
            ch = doc->nodes[ch].next_sibling;
        }
        out[0] = arr;
        return 1;
    }
    if (sj_eq_n(name, nlen, "tostring", 8)) {
        char buf[512];
        shjson_opts_t o;
        if (nd->type == SHJSON_STR) { out[0] = cur; return 1; }
        o.raw = 0; o.compact = 1; o.sort_keys = 0; o.exit_stat = 0; o.null_in = 0; o.slurp = 0; o.use_tab = 0;
        if (shjson_format(doc, cur, &o, buf, (int)sizeof(buf)) < 0) return -1;
        out[0] = doc_make_str(doc, buf, sj_len(buf));
        return out[0] >= 0 ? 1 : -1;
    }
    if (sj_eq_n(name, nlen, "tonumber", 8)) {
        if (nd->type == SHJSON_NUM) { out[0] = cur; return 1; }
        if (nd->type == SHJSON_STR) {
            int is_i = 0;
            int32_t iv = 0;
            double dv = 0.0;
            if (sj_parse_num_val(doc->pool + nd->str_off, nd->str_len, &is_i, &iv, &dv) != 0) return -1;
            out[0] = is_i ? doc_make_int(doc, iv) : doc_make_dbl(doc, dv);
            return out[0] >= 0 ? 1 : -1;
        }
        return -1;
    }
    if (sj_eq_n(name, nlen, "ascii_downcase", 14) || sj_eq_n(name, nlen, "ascii_upcase", 12)) {
        int up = sj_eq_n(name, nlen, "ascii_upcase", 12);
        char buf[1024];
        int i, n;
        if (nd->type != SHJSON_STR) return -1;
        n = nd->str_len < (int)sizeof(buf) - 1 ? nd->str_len : (int)sizeof(buf) - 1;
        for (i = 0; i < n; i++) {
            char c = doc->pool[nd->str_off + i];
            if (up && c >= 'a' && c <= 'z') c = (char)(c - 32);
            else if (!up && c >= 'A' && c <= 'Z') c = (char)(c + 32);
            buf[i] = c;
        }
        buf[n] = 0;
        out[0] = doc_make_str(doc, buf, n);
        return out[0] >= 0 ? 1 : -1;
    }
    if (sj_eq_n(name, nlen, "to_entries", 10)) {
        int arr, ch;
        if (nd->type != SHJSON_OBJECT) return -1;
        arr = doc_alloc_node(doc, SHJSON_ARRAY);
        if (arr < 0) return -1;
        ch = nd->first_child;
        while (ch >= 0) {
            int entry = doc_alloc_node(doc, SHJSON_OBJECT);
            int kn, vn;
            if (entry < 0) return -1;
            kn = doc_make_str(doc, doc->pool + doc->nodes[ch].key_off, doc->nodes[ch].key_len);
            vn = doc_clone_node(doc, ch);
            if (kn < 0 || vn < 0) return -1;
            doc->nodes[kn].key_off = doc_pool_add(doc, "key", 3);
            doc->nodes[kn].key_len = 3;
            doc->nodes[vn].key_off = doc_pool_add(doc, "value", 5);
            doc->nodes[vn].key_len = 5;
            doc_append_child(doc, entry, kn);
            doc_append_child(doc, entry, vn);
            doc_append_child(doc, arr, entry);
            ch = doc->nodes[ch].next_sibling;
        }
        out[0] = arr;
        return 1;
    }
    if (sj_eq_n(name, nlen, "from_entries", 12)) {
        int obj, ch;
        if (nd->type != SHJSON_ARRAY) return -1;
        obj = doc_alloc_node(doc, SHJSON_OBJECT);
        if (obj < 0) return -1;
        ch = nd->first_child;
        while (ch >= 0) {
            int kn = obj_find_key(doc, ch, "key", 3);
            int vn = obj_find_key(doc, ch, "value", 5);
            if (kn < 0) kn = obj_find_key(doc, ch, "name", 4);
            if (kn >= 0 && doc->nodes[kn].type == SHJSON_STR) {
                int cl = vn >= 0 ? doc_clone_node(doc, vn) : doc_make_null(doc);
                if (cl < 0) return -1;
                doc->nodes[cl].key_off = doc->nodes[kn].str_off;
                doc->nodes[cl].key_len = doc->nodes[kn].str_len;
                doc_append_child(doc, obj, cl);
            }
            ch = doc->nodes[ch].next_sibling;
        }
        out[0] = obj;
        return 1;
    }
    if (has_arg && sj_eq_n(name, nlen, "select", 6)) {
        int pred = eval_single_or_null(doc, cur, s, alo, ahi);
        if (node_truthy(doc, pred)) { out[0] = cur; return 1; }
        return 0;
    }
    if (has_arg && sj_eq_n(name, nlen, "map", 3)) {
        int arr, ch;
        if (nd->type != SHJSON_ARRAY && nd->type != SHJSON_OBJECT) return -1;
        arr = doc_alloc_node(doc, SHJSON_ARRAY);
        if (arr < 0) return -1;
        ch = nd->first_child;
        while (ch >= 0) {
            int tmp[32];
            int r = eval_expr(doc, ch, s, alo, ahi, tmp, 32);
            int k;
            if (r < 0) return -1;
            for (k = 0; k < r; k++) {
                int cl = doc_clone_node(doc, tmp[k]);
                if (cl < 0) return -1;
                doc_append_child(doc, arr, cl);
            }
            ch = doc->nodes[ch].next_sibling;
        }
        out[0] = arr;
        return 1;
    }
    if (has_arg && sj_eq_n(name, nlen, "has", 3)) {
        int arg = eval_single_or_null(doc, cur, s, alo, ahi);
        int ok = 0;
        if (nd->type == SHJSON_OBJECT && doc->nodes[arg].type == SHJSON_STR) {
            ok = obj_find_key(doc, cur, doc->pool + doc->nodes[arg].str_off, doc->nodes[arg].str_len) >= 0;
        } else if (nd->type == SHJSON_ARRAY && doc->nodes[arg].type == SHJSON_NUM) {
            int idx = (int)doc->nodes[arg].int_val;
            ok = (idx >= 0 && idx < nd->count);
        }
        out[0] = doc_make_bool(doc, ok);
        return 1;
    }
    if (has_arg && (sj_eq_n(name, nlen, "startswith", 10) ||
                    sj_eq_n(name, nlen, "endswith", 8) ||
                    sj_eq_n(name, nlen, "contains", 8))) {
        int arg = eval_single_or_null(doc, cur, s, alo, ahi);
        int ok = 0;
        if (nd->type == SHJSON_STR && doc->nodes[arg].type == SHJSON_STR) {
            const char *hs = doc->pool + nd->str_off;
            int hl = nd->str_len;
            const char *ns = doc->pool + doc->nodes[arg].str_off;
            int nl = doc->nodes[arg].str_len;
            if (sj_eq_n(name, nlen, "startswith", 10)) {
                ok = (nl <= hl && sj_eq_n(hs, nl, ns, nl));
            } else if (sj_eq_n(name, nlen, "endswith", 8)) {
                ok = (nl <= hl && sj_eq_n(hs + hl - nl, nl, ns, nl));
            } else {
                int i;
                for (i = 0; i + nl <= hl; i++) {
                    if (sj_eq_n(hs + i, nl, ns, nl)) { ok = 1; break; }
                }
            }
        }
        out[0] = doc_make_bool(doc, ok);
        return 1;
    }
    if (has_arg && sj_eq_n(name, nlen, "split", 5)) {
        int arg = eval_single_or_null(doc, cur, s, alo, ahi);
        int arr;
        const char *str, *sep;
        int slen, seplen, i = 0, seg = 0;
        if (nd->type != SHJSON_STR || doc->nodes[arg].type != SHJSON_STR) return -1;
        arr = doc_alloc_node(doc, SHJSON_ARRAY);
        if (arr < 0) return -1;
        str = doc->pool + nd->str_off;
        slen = nd->str_len;
        sep = doc->pool + doc->nodes[arg].str_off;
        seplen = doc->nodes[arg].str_len;
        if (seplen == 0) {
            for (i = 0; i < slen; i++) {
                int cn = doc_make_str(doc, str + i, 1);
                if (cn < 0) return -1;
                doc_append_child(doc, arr, cn);
            }
        } else {
            while (i + seplen <= slen) {
                if (sj_eq_n(str + i, seplen, sep, seplen)) {
                    int cn = doc_make_str(doc, str + seg, i - seg);
                    if (cn < 0) return -1;
                    doc_append_child(doc, arr, cn);
                    i += seplen;
                    seg = i;
                } else {
                    i++;
                }
            }
            {
                int cn = doc_make_str(doc, str + seg, slen - seg);
                if (cn < 0) return -1;
                doc_append_child(doc, arr, cn);
            }
        }
        out[0] = arr;
        return 1;
    }
    if (has_arg && sj_eq_n(name, nlen, "join", 4)) {
        int arg = eval_single_or_null(doc, cur, s, alo, ahi);
        static char jbuf[4096];
        int p = 0, ch, first = 1;
        const char *sep;
        int seplen;
        if (nd->type != SHJSON_ARRAY || doc->nodes[arg].type != SHJSON_STR) return -1;
        sep = doc->pool + doc->nodes[arg].str_off;
        seplen = doc->nodes[arg].str_len;
        ch = nd->first_child;
        while (ch >= 0) {
            int k;
            if (!first) {
                for (k = 0; k < seplen && p + 1 < (int)sizeof(jbuf); k++) jbuf[p++] = sep[k];
            }
            first = 0;
            if (doc->nodes[ch].type == SHJSON_STR) {
                for (k = 0; k < doc->nodes[ch].str_len && p + 1 < (int)sizeof(jbuf); k++)
                    jbuf[p++] = doc->pool[doc->nodes[ch].str_off + k];
            } else if (doc->nodes[ch].type == SHJSON_NUM) {
                for (k = 0; k < doc->nodes[ch].str_len && p + 1 < (int)sizeof(jbuf); k++)
                    jbuf[p++] = doc->pool[doc->nodes[ch].str_off + k];
            } else if (doc->nodes[ch].type == SHJSON_BOOL) {
                const char *bs = doc->nodes[ch].bool_val ? "true" : "false";
                for (k = 0; bs[k] && p + 1 < (int)sizeof(jbuf); k++) jbuf[p++] = bs[k];
            }
            ch = doc->nodes[ch].next_sibling;
        }
        jbuf[p] = 0;
        out[0] = doc_make_str(doc, jbuf, p);
        return out[0] >= 0 ? 1 : -1;
    }
    return -1;
}

static int eval_path_chain(shjson_doc_t *doc, int cur, const char *s, int lo, int hi,
                           int *out, int max_out) {
    int cur_set[SHJSON_MAX_RESULTS];
    int next_set[SHJSON_MAX_RESULTS];
    int ncur = 1, p = lo;
    cur_set[0] = cur;
    if (p < hi && s[p] == '.') p++;
    if (p >= hi) {
        if (max_out > 0) { out[0] = cur; return 1; }
        return 0;
    }
    while (p < hi) {
        int nnext = 0, i;
        if (s[p] == '.') p++;
        if (p >= hi) break;
        if (s[p] == '[') {
            int close = p + 1;
            int opt = 0;
            while (close < hi && s[close] != ']') close++;
            if (close >= hi) return -1;
            if (close + 1 < hi && s[close + 1] == '?') opt = 1;
            if (close == p + 1) {
                /* .[] iterate array or object values */
                for (i = 0; i < ncur; i++) {
                    shjson_node_t *nd = &doc->nodes[cur_set[i]];
                    if (nd->type == SHJSON_ARRAY || nd->type == SHJSON_OBJECT) {
                        int ch = nd->first_child;
                        while (ch >= 0 && nnext < SHJSON_MAX_RESULTS) {
                            next_set[nnext++] = ch;
                            ch = doc->nodes[ch].next_sibling;
                        }
                    } else if (!opt) {
                        return -1;
                    }
                }
            } else if (s[p + 1] == '"') {
                /* .["key"] */
                int ks = p + 2, ke = close - 1;
                if (ke < ks || s[ke] != '"') return -1;
                for (i = 0; i < ncur && nnext < SHJSON_MAX_RESULTS; i++) {
                    int f = obj_find_key(doc, cur_set[i], s + ks, ke - ks);
                    next_set[nnext++] = (f >= 0) ? f : doc_make_null(doc);
                }
            } else {
                /* .[idx] or .[a:b] slice */
                int colon = -1, k;
                for (k = p + 1; k < close; k++) if (s[k] == ':') { colon = k; break; }
                if (colon >= 0) {
                    int a = 0, b = 999999, has_a = 0, has_b = 0;
                    int is_i = 0; int32_t iv = 0; double dv = 0.0;
                    if (colon > p + 1) {
                        has_a = 1;
                        (void)sj_parse_num_val(s + p + 1, colon - (p + 1), &is_i, &iv, &dv);
                        a = (int)iv;
                    }
                    if (close > colon + 1) {
                        has_b = 1;
                        (void)sj_parse_num_val(s + colon + 1, close - (colon + 1), &is_i, &iv, &dv);
                        b = (int)iv;
                    }
                    for (i = 0; i < ncur && nnext < SHJSON_MAX_RESULTS; i++) {
                        shjson_node_t *nd = &doc->nodes[cur_set[i]];
                        if (nd->type == SHJSON_ARRAY) {
                            int len = nd->count;
                            int sa = has_a ? (a < 0 ? len + a : a) : 0;
                            int sb = has_b ? (b < 0 ? len + b : b) : len;
                            int arr = doc_alloc_node(doc, SHJSON_ARRAY);
                            int ch = nd->first_child, idx = 0;
                            if (arr < 0) return -1;
                            if (sa < 0) sa = 0;
                            if (sb > len) sb = len;
                            while (ch >= 0) {
                                if (idx >= sa && idx < sb) {
                                    int cl = doc_clone_node(doc, ch);
                                    if (cl < 0) return -1;
                                    doc_append_child(doc, arr, cl);
                                }
                                ch = doc->nodes[ch].next_sibling;
                                idx++;
                            }
                            next_set[nnext++] = arr;
                        } else if (nd->type == SHJSON_STR) {
                            int len = nd->str_len;
                            int sa = has_a ? (a < 0 ? len + a : a) : 0;
                            int sb = has_b ? (b < 0 ? len + b : b) : len;
                            if (sa < 0) sa = 0;
                            if (sb > len) sb = len;
                            if (sb < sa) sb = sa;
                            next_set[nnext++] = doc_make_str(doc, doc->pool + nd->str_off + sa, sb - sa);
                        } else {
                            next_set[nnext++] = doc_make_null(doc);
                        }
                    }
                } else {
                    int is_i = 0; int32_t iv = 0; double dv = 0.0;
                    (void)sj_parse_num_val(s + p + 1, close - (p + 1), &is_i, &iv, &dv);
                    for (i = 0; i < ncur && nnext < SHJSON_MAX_RESULTS; i++) {
                        int elem = arr_nth(doc, cur_set[i], (int)iv);
                        next_set[nnext++] = (elem >= 0) ? elem : doc_make_null(doc);
                    }
                }
            }
            p = close + 1 + (opt ? 1 : 0);
        } else if (sj_is_ident_start(s[p])) {
            int ks = p;
            int opt = 0;
            while (p < hi && sj_is_ident(s[p])) p++;
            if (p < hi && s[p] == '?') { opt = 1; p++; }
            for (i = 0; i < ncur && nnext < SHJSON_MAX_RESULTS; i++) {
                if (doc->nodes[cur_set[i]].type == SHJSON_OBJECT) {
                    int f = obj_find_key(doc, cur_set[i], s + ks, p - ks - (opt ? 1 : 0));
                    next_set[nnext++] = (f >= 0) ? f : doc_make_null(doc);
                } else if (doc->nodes[cur_set[i]].type == SHJSON_NULL || opt) {
                    next_set[nnext++] = doc_make_null(doc);
                } else {
                    return -1;
                }
            }
        } else {
            return -1;
        }
        ncur = nnext;
        for (i = 0; i < ncur; i++) cur_set[i] = next_set[i];
    }
    {
        int n = ncur < max_out ? ncur : max_out, i;
        for (i = 0; i < n; i++) out[i] = cur_set[i];
        return n;
    }
}

static int eval_expr(shjson_doc_t *doc, int cur, const char *s, int lo, int hi,
                     int *out, int max_out) {
    int op;
    trim_span(s, &lo, &hi);
    if (lo >= hi || max_out <= 0) return -1;

    /* 1. Pipeline: lhs | rhs */
    op = find_top_op(s, lo, hi, "|", 0);
    if (op >= 0) {
        int mid[SHJSON_MAX_RESULTS];
        int nm = eval_expr(doc, cur, s, lo, op, mid, SHJSON_MAX_RESULTS);
        int total = 0, i;
        if (nm < 0) return -1;
        for (i = 0; i < nm && total < max_out; i++) {
            int r = eval_expr(doc, mid[i], s, op + 1, hi, out + total, max_out - total);
            if (r < 0) return -1;
            total += r;
        }
        return total;
    }

    /* 2. Comma: lhs , rhs */
    op = find_top_op(s, lo, hi, ",", 0);
    if (op >= 0) {
        int n1 = eval_expr(doc, cur, s, lo, op, out, max_out);
        int n2;
        if (n1 < 0) return -1;
        n2 = eval_expr(doc, cur, s, op + 1, hi, out + n1, max_out - n1);
        if (n2 < 0) return -1;
        return n1 + n2;
    }

    /* 3. Boolean or / and */
    op = find_top_op(s, lo, hi, "or", 1);
    if (op >= 0) {
        int l = eval_single_or_null(doc, cur, s, lo, op);
        int r = eval_single_or_null(doc, cur, s, op + 2, hi);
        out[0] = doc_make_bool(doc, node_truthy(doc, l) || node_truthy(doc, r));
        return 1;
    }
    op = find_top_op(s, lo, hi, "and", 1);
    if (op >= 0) {
        int l = eval_single_or_null(doc, cur, s, lo, op);
        int r = eval_single_or_null(doc, cur, s, op + 3, hi);
        out[0] = doc_make_bool(doc, node_truthy(doc, l) && node_truthy(doc, r));
        return 1;
    }

    /* 4. Comparisons: ==, !=, <=, >=, <, > */
    {
        static const char *const cmps[] = { "==", "!=", "<=", ">=", "<", ">", 0 };
        int ci;
        for (ci = 0; cmps[ci]; ci++) {
            op = find_top_op(s, lo, hi, cmps[ci], 0);
            if (op >= 0) {
                int cl = sj_len(cmps[ci]);
                int l = eval_single_or_null(doc, cur, s, lo, op);
                int r = eval_single_or_null(doc, cur, s, op + cl, hi);
                int cmp = node_compare(doc, l, r);
                int res = 0;
                if (ci == 0) res = (cmp == 0);
                else if (ci == 1) res = (cmp != 0);
                else if (ci == 2) res = (cmp <= 0);
                else if (ci == 3) res = (cmp >= 0);
                else if (ci == 4) res = (cmp < 0);
                else if (ci == 5) res = (cmp > 0);
                out[0] = doc_make_bool(doc, res);
                return 1;
            }
        }
    }

    /* 5. Arithmetic: +, -, *, / */
    {
        int pplus = find_top_op(s, lo, hi, "+", 1);
        int pminus = find_top_op(s, lo, hi, "-", 1);
        if (pminus == lo) pminus = -1; /* unary minus */
        op = pplus > pminus ? pplus : pminus;
        if (op > lo) {
            int l = eval_single_or_null(doc, cur, s, lo, op);
            int r = eval_single_or_null(doc, cur, s, op + 1, hi);
            shjson_node_t *ln = &doc->nodes[l], *rn = &doc->nodes[r];
            if (s[op] == '+' && ln->type == SHJSON_STR && rn->type == SHJSON_STR) {
                char buf[1024];
                int k = 0, i;
                for (i = 0; i < ln->str_len && k + 1 < (int)sizeof(buf); i++) buf[k++] = doc->pool[ln->str_off + i];
                for (i = 0; i < rn->str_len && k + 1 < (int)sizeof(buf); i++) buf[k++] = doc->pool[rn->str_off + i];
                buf[k] = 0;
                out[0] = doc_make_str(doc, buf, k);
                return 1;
            }
            if (ln->type == SHJSON_NUM && rn->type == SHJSON_NUM) {
                if (ln->is_int && rn->is_int) {
                    int32_t v = (s[op] == '+') ? ((int32_t)ln->int_val + (int32_t)rn->int_val)
                                               : ((int32_t)ln->int_val - (int32_t)rn->int_val);
                    out[0] = doc_make_int(doc, v);
                } else {
                    double v = (s[op] == '+') ? (ln->dbl_val + rn->dbl_val) : (ln->dbl_val - rn->dbl_val);
                    out[0] = doc_make_dbl(doc, v);
                }
                return 1;
            }
            return -1;
        }
    }
    {
        int pmul = find_top_op(s, lo, hi, "*", 1);
        int pdiv = find_top_op(s, lo, hi, "/", 1);
        op = pmul > pdiv ? pmul : pdiv;
        if (op > lo) {
            int l = eval_single_or_null(doc, cur, s, lo, op);
            int r = eval_single_or_null(doc, cur, s, op + 1, hi);
            shjson_node_t *ln = &doc->nodes[l], *rn = &doc->nodes[r];
            if (ln->type == SHJSON_NUM && rn->type == SHJSON_NUM) {
                if (s[op] == '*') {
                    if (ln->is_int && rn->is_int) out[0] = doc_make_int(doc, (int32_t)ln->int_val * (int32_t)rn->int_val);
                    else out[0] = doc_make_dbl(doc, ln->dbl_val * rn->dbl_val);
                    return 1;
                } else {
                    if (rn->dbl_val == 0.0) return -1;
                    out[0] = doc_make_dbl(doc, ln->dbl_val / rn->dbl_val);
                    return 1;
                }
            }
            return -1;
        }
    }

    /* 6. Parenthesized expression */
    if (s[lo] == '(' && s[hi - 1] == ')') {
        int depth = 0, i, wraps = 1;
        for (i = lo; i < hi - 1; i++) {
            if (s[i] == '(') depth++;
            else if (s[i] == ')') { depth--; if (depth == 0) { wraps = 0; break; } }
        }
        if (wraps) return eval_expr(doc, cur, s, lo + 1, hi - 1, out, max_out);
    }

    /* 7. Array constructor: [expr] */
    if (s[lo] == '[' && s[hi - 1] == ']') {
        int arr = doc_alloc_node(doc, SHJSON_ARRAY);
        int ilo = lo + 1, ihi = hi - 1;
        if (arr < 0) return -1;
        trim_span(s, &ilo, &ihi);
        if (ilo < ihi) {
            int tmp[SHJSON_MAX_RESULTS];
            int n = eval_expr(doc, cur, s, ilo, ihi, tmp, SHJSON_MAX_RESULTS);
            int i;
            if (n < 0) return -1;
            for (i = 0; i < n; i++) {
                int cl = doc_clone_node(doc, tmp[i]);
                if (cl < 0) return -1;
                doc_append_child(doc, arr, cl);
            }
        }
        out[0] = arr;
        return 1;
    }

    /* 8. Object constructor: {k: expr, ...} */
    if (s[lo] == '{' && s[hi - 1] == '}') {
        int obj = doc_alloc_node(doc, SHJSON_OBJECT);
        int pos = lo + 1, lim = hi - 1;
        if (obj < 0) return -1;
        trim_span(s, &pos, &lim);
        while (pos < lim) {
            int comma = find_top_op(s, pos, lim, ",", 0);
            int end = (comma >= 0) ? comma : lim;
            int colon = find_top_op(s, pos, end, ":", 0);
            int klo = pos, khi = (colon >= 0) ? colon : end;
            char kbuf[128];
            int klen = 0, val_node;
            trim_span(s, &klo, &khi);
            if (klo < khi && s[klo] == '"' && s[khi - 1] == '"') {
                klo++; khi--;
            }
            while (klo + klen < khi && klen + 1 < (int)sizeof(kbuf)) {
                kbuf[klen] = s[klo + klen];
                klen++;
            }
            kbuf[klen] = 0;
            if (colon >= 0) {
                val_node = eval_single_or_null(doc, cur, s, colon + 1, end);
            } else {
                /* Shorthand {a} means {a: .a} */
                int f = obj_find_key(doc, cur, kbuf, klen);
                val_node = (f >= 0) ? f : doc_make_null(doc);
            }
            {
                int cl = doc_clone_node(doc, val_node);
                if (cl < 0) return -1;
                doc->nodes[cl].key_off = doc_pool_add(doc, kbuf, klen);
                doc->nodes[cl].key_len = klen;
                doc_append_child(doc, obj, cl);
            }
            if (comma < 0) break;
            pos = comma + 1;
        }
        out[0] = obj;
        return 1;
    }

    /* 9. Literals */
    if (sj_eq_n(s + lo, hi - lo, "null", 4)) { out[0] = doc_make_null(doc); return 1; }
    if (sj_eq_n(s + lo, hi - lo, "true", 4)) { out[0] = doc_make_bool(doc, 1); return 1; }
    if (sj_eq_n(s + lo, hi - lo, "false", 5)) { out[0] = doc_make_bool(doc, 0); return 1; }
    if (s[lo] == '"' && s[hi - 1] == '"' && hi - lo >= 2) {
        out[0] = doc_make_str(doc, s + lo + 1, hi - lo - 2);
        return out[0] >= 0 ? 1 : -1;
    }
    if (s[lo] == '-' || sj_is_digit(s[lo])) {
        int is_i = 0; int32_t iv = 0; double dv = 0.0;
        if (sj_parse_num_val(s + lo, hi - lo, &is_i, &iv, &dv) == 0) {
            out[0] = is_i ? doc_make_int(doc, iv) : doc_make_dbl(doc, dv);
            return out[0] >= 0 ? 1 : -1;
        }
    }

    /* 10. Path chain starting with '.' */
    if (s[lo] == '.') {
        return eval_path_chain(doc, cur, s, lo, hi, out, max_out);
    }

    /* 11. Builtin function: name or name(arg) */
    if (sj_is_ident_start(s[lo])) {
        int p = lo;
        while (p < hi && sj_is_ident(s[p])) p++;
        if (p == hi) {
            return eval_builtin(doc, cur, s + lo, p - lo, 0, s, 0, 0, out, max_out);
        }
        if (s[p] == '(' && s[hi - 1] == ')') {
            return eval_builtin(doc, cur, s + lo, p - lo, 1, s, p + 1, hi - 1, out, max_out);
        }
    }

    return -1;
}

int shjson_eval(shjson_doc_t *doc, int root_idx, const char *expr,
                int *results, int max_results) {
    if (!doc || root_idx < 0 || root_idx >= doc->nnodes || !expr || !results || max_results <= 0)
        return -1;
    return eval_expr(doc, root_idx, expr, 0, sj_len(expr), results, max_results);
}

/* ---- CLI entry point ---- */
static void resolve_path(const char *cwd, const char *arg, char *out, int cap) {
    if (arg[0] == '/') { sj_copy(out, cap, arg); return; }
    sj_copy(out, cap, (cwd && cwd[0]) ? cwd : "/");
    if (out[sj_len(out) - 1] != '/') sj_cat(out, cap, "/");
    sj_cat(out, cap, arg);
}

int shjson_cli(const fsops_io_t *io, const char *cwd,
               char args[][128], int argc,
               const char *stdin_buf, int stdin_len,
               shjson_out_fn out, shjson_out_fn err) {
    static shjson_doc_t doc;
    static char file_buf[16384];
    static char fmt_buf[SHJSON_OUT_MAX];
    shjson_opts_t opts;
    const char *filter = 0;
    const char *files[8];
    int nfiles = 0, i, exit_rc = 0;

    opts.raw = 0; opts.compact = 0; opts.sort_keys = 0;
    opts.exit_stat = 0; opts.null_in = 0; opts.slurp = 0; opts.use_tab = 0;

    for (i = 0; i < argc; i++) {
        if (!filter && args[i][0] == '-' && args[i][1] != 0) {
            if (sj_eq(args[i], "--tab")) { opts.use_tab = 1; continue; }
            if (sj_eq(args[i], "--")) { continue; }
            {
                int k = 1;
                while (args[i][k]) {
                    char f = args[i][k++];
                    if (f == 'r') opts.raw = 1;
                    else if (f == 'c') opts.compact = 1;
                    else if (f == 'S') opts.sort_keys = 1;
                    else if (f == 'e') opts.exit_stat = 1;
                    else if (f == 'n') opts.null_in = 1;
                    else if (f == 's') opts.slurp = 1;
                    else {
                        if (err) err("jq: option inconnue\n");
                        return 2;
                    }
                }
            }
        } else if (!filter) {
            filter = args[i];
        } else if (nfiles < 8) {
            files[nfiles++] = args[i];
        }
    }

    if (!filter) {
        if (err) err("Usage: jq [-r|-c|-S|-e|-n|-s] FILTER [FILE...]\n");
        return 2;
    }

    {
        int ninputs = opts.null_in ? 1 : (nfiles > 0 ? nfiles : 1);
        int fi;
        for (fi = 0; fi < ninputs; fi++) {
            const char *src = "";
            int slen = 0;
            int root;
            int res[SHJSON_MAX_RESULTS];
            int nres, ri;

            if (opts.null_in) {
                src = "null";
                slen = 4;
            } else if (nfiles == 0 || sj_eq(files[fi], "/dev/stdin") || sj_eq(files[fi], "-")) {
                src = stdin_buf ? stdin_buf : "";
                slen = stdin_len > 0 ? stdin_len : 0;
            } else {
                char full[192];
                if (!io || !io->readfile) {
                    if (err) err("jq: lecteur indisponible\n");
                    return 3;
                }
                resolve_path(cwd, files[fi], full, (int)sizeof(full));
                slen = io->readfile(full, file_buf, (int)sizeof(file_buf) - 1);
                if (slen < 0) {
                    if (err) err("jq: fichier introuvable\n");
                    return 3;
                }
                file_buf[slen] = 0;
                src = file_buf;
            }

            if (opts.slurp && !opts.null_in) {
                /* Parse multiple whitespace-separated JSON values into one array */
                sj_parser_t sp;
                int arr;
                doc_init(&doc);
                arr = doc_alloc_node(&doc, SHJSON_ARRAY);
                sp.doc = &doc; sp.src = src; sp.len = slen; sp.pos = 0; sp.depth = 0;
                for (;;) {
                    int v;
                    p_skip_ws(&sp);
                    if (sp.pos >= sp.len) break;
                    v = p_parse_value(&sp);
                    if (v < 0) {
                        if (err) err("jq: erreur de parsing JSON\n");
                        return 3;
                    }
                    doc_append_child(&doc, arr, v);
                }
                doc.root = arr;
                root = arr;
            } else {
                root = shjson_parse(&doc, src, slen);
                if (root < 0) {
                    if (err) {
                        err("jq: parse error: ");
                        err(doc.err_msg);
                        err("\n");
                    }
                    return 3;
                }
            }

            nres = shjson_eval(&doc, root, filter, res, SHJSON_MAX_RESULTS);
            if (nres < 0) {
                if (err) err("jq: erreur de filtre\n");
                return 3;
            }
            for (ri = 0; ri < nres; ri++) {
                if (shjson_format(&doc, res[ri], &opts, fmt_buf, (int)sizeof(fmt_buf)) < 0) {
                    if (err) err("jq: sortie tronquee\n");
                    return 3;
                }
                if (out) { out(fmt_buf); out("\n"); }
                if (opts.exit_stat) exit_rc = node_truthy(&doc, res[ri]) ? 0 : 1;
            }
            if (opts.exit_stat && nres == 0) exit_rc = 1;
        }
    }

    return exit_rc;
}
