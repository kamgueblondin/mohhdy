/* userspace/shell_pipeutil.c - Lot 158: envsubst, colrm, sponge, semver, ini.
 * Freestanding C, zero heap, no libc, no 64-bit division. */
#include "shell_pipeutil.h"

static int pu_len(const char *s) {
    int n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static void pu_copy(char *dst, int cap, const char *src) {
    int i = 0;
    if (!dst || cap <= 0) return;
    if (!src) { dst[0] = 0; return; }
    while (src[i] && i + 1 < cap) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void pu_cat(char *dst, int cap, const char *src) {
    int d = pu_len(dst), i = 0;
    if (!dst || cap <= 0 || !src) return;
    while (src[i] && d + 1 < cap) dst[d++] = src[i++];
    dst[d] = 0;
}

static int pu_eq(const char *a, const char *b) {
    if (!a || !b) return a == b;
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static int pu_cmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static int pu_is_ident_start(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int pu_is_ident(char c) {
    return pu_is_ident_start(c) || (c >= '0' && c <= '9');
}

static int pu_parse_u32(const char *s, uint32_t *out) {
    uint32_t v = 0U;
    int i = 0;
    if (!s || !s[0]) return 0;
    while (s[i] >= '0' && s[i] <= '9') {
        v = v * 10U + (uint32_t)(s[i] - '0');
        i++;
    }
    if (i == 0 || s[i] != 0) return 0;
    *out = v;
    return 1;
}

static void pu_fmt_u32(uint32_t v, char *out, int cap) {
    char tmp[16];
    int k = 0, p = 0;
    if (cap <= 0) return;
    if (v == 0U) { out[0] = '0'; out[1] = 0; return; }
    while (v > 0U && k < 15) { tmp[k++] = (char)('0' + (v % 10U)); v /= 10U; }
    while (k > 0 && p + 1 < cap) out[p++] = tmp[--k];
    out[p] = 0;
}

static void resolve_path(const char *cwd, const char *arg, char *out, int cap) {
    if (arg[0] == '/') { pu_copy(out, cap, arg); return; }
    pu_copy(out, cap, (cwd && cwd[0]) ? cwd : "/");
    if (out[pu_len(out) - 1] != '/') pu_cat(out, cap, "/");
    pu_cat(out, cap, arg);
}

/* ==== 1. envsubst ==== */
static int allowlist_has(const char *fmt, const char *name) {
    int i = 0, nlen = pu_len(name);
    if (!fmt) return 1;
    while (fmt[i]) {
        if (fmt[i] == '$') {
            int k = 0;
            i++;
            if (fmt[i] == '{') i++;
            while (fmt[i + k] && pu_is_ident(fmt[i + k])) k++;
            if (k == nlen) {
                int j;
                for (j = 0; j < nlen && fmt[i + j] == name[j]; j++) {}
                if (j == nlen) return 1;
            }
            i += k;
        } else {
            i++;
        }
    }
    return 0;
}

int shpu_envsubst(shpu_env_fn env_get, void *env_ctx,
                  char args[][128], int argc,
                  const char *in, int in_len,
                  shpu_out_fn out, shpu_out_fn err) {
    static char obuf[16384];
    const char *allow = 0;
    int i = 0, p = 0;
    (void)err;
    if (argc >= 1 && !pu_eq(args[0], "/dev/stdin") && !pu_eq(args[0], "-")) allow = args[0];
    if (!in || in_len <= 0) return 0;

    while (i < in_len && p + 1 < (int)sizeof(obuf)) {
        if (in[i] == '$') {
            int start = i;
            int braced = 0;
            char name[64];
            int nl = 0;
            i++;
            if (i < in_len && in[i] == '{') { braced = 1; i++; }
            if (i < in_len && pu_is_ident_start(in[i])) {
                while (i < in_len && pu_is_ident(in[i]) && nl + 1 < (int)sizeof(name))
                    name[nl++] = in[i++];
                name[nl] = 0;
                if (!braced || (i < in_len && in[i] == '}')) {
                    if (braced) i++;
                    if (allowlist_has(allow, name)) {
                        const char *val = env_get ? env_get(env_ctx, name) : 0;
                        if (val) {
                            int k = 0;
                            while (val[k] && p + 1 < (int)sizeof(obuf)) obuf[p++] = val[k++];
                        }
                        continue;
                    }
                }
            }
            while (start < i && p + 1 < (int)sizeof(obuf)) obuf[p++] = in[start++];
            continue;
        }
        obuf[p++] = in[i++];
    }
    obuf[p] = 0;
    if (out && p > 0) out(obuf);
    return 0;
}

/* ==== 2. colrm ==== */
int shpu_colrm(char args[][128], int argc,
               const char *in, int in_len,
               shpu_out_fn out, shpu_out_fn err) {
    static char obuf[16384];
    uint32_t start_col = 0U, stop_col = 0U;
    int has_start = 0, has_stop = 0;
    int i = 0, p = 0;
    uint32_t col = 1U;

    if (argc >= 1 && !pu_eq(args[0], "/dev/stdin") && !pu_eq(args[0], "-")) {
        if (!pu_parse_u32(args[0], &start_col) || start_col == 0U) {
            if (err) err("colrm: colonne de debut invalide\n");
            return 2;
        }
        has_start = 1;
    }
    if (argc >= 2 && !pu_eq(args[1], "/dev/stdin") && !pu_eq(args[1], "-")) {
        if (!pu_parse_u32(args[1], &stop_col) || stop_col < start_col) {
            if (err) err("colrm: colonne de fin invalide\n");
            return 2;
        }
        has_stop = 1;
    }
    if (!in || in_len <= 0) return 0;

    while (i < in_len && p + 1 < (int)sizeof(obuf)) {
        char c = in[i++];
        if (c == '\n') {
            obuf[p++] = c;
            col = 1U;
            continue;
        }
        if (has_start) {
            if (has_stop) {
                if (col >= start_col && col <= stop_col) { col++; continue; }
            } else {
                if (col >= start_col) { col++; continue; }
            }
        }
        obuf[p++] = c;
        col++;
    }
    obuf[p] = 0;
    if (out && p > 0) out(obuf);
    return 0;
}

/* ==== 3. sponge ==== */
int shpu_sponge(const fsops_io_t *io, const char *cwd,
                char args[][128], int argc,
                const char *in, int in_len,
                shpu_out_fn out, shpu_out_fn err) {
    static char buf[16384];
    int append = 0, ai = 0;
    const char *target = 0;
    char full[192];

    if (ai < argc && pu_eq(args[ai], "-a")) { append = 1; ai++; }
    if (ai < argc && !pu_eq(args[ai], "/dev/stdin") && !pu_eq(args[ai], "-")) target = args[ai++];

    if (!target) {
        int n = in_len < (int)sizeof(buf) - 1 ? in_len : (int)sizeof(buf) - 1;
        int k;
        if (n < 0) n = 0;
        for (k = 0; k < n; k++) buf[k] = in[k];
        buf[n] = 0;
        if (out && n > 0) out(buf);
        return 0;
    }

    if (!io || !io->writefile) {
        if (err) err("sponge: ecriture indisponible\n");
        return 1;
    }
    resolve_path(cwd, target, full, (int)sizeof(full));
    if (append && io->readfile) {
        int cur = io->readfile(full, buf, (int)sizeof(buf) - 1);
        int k;
        if (cur < 0) cur = 0;
        for (k = 0; k < in_len && cur + 1 < (int)sizeof(buf); k++) buf[cur++] = in[k];
        buf[cur] = 0;
        if (io->writefile(full, buf, cur) < 0) {
            if (err) err("sponge: erreur ecriture\n");
            return 1;
        }
    } else {
        if (io->writefile(full, in ? in : "", in_len > 0 ? in_len : 0) < 0) {
            if (err) err("sponge: erreur ecriture\n");
            return 1;
        }
    }
    return 0;
}

/* ==== 4. semver 2.0.0 ==== */
typedef struct {
    uint32_t major;
    uint32_t minor;
    uint32_t patch;
    char     pre[48];
    char     build[48];
    char     raw[96];
} semver_t;

static int sv_parse(const char *s, semver_t *sv) {
    int i = 0, part = 0;
    uint32_t nums[3] = { 0U, 0U, 0U };
    if (!s || !sv) return 0;
    sv->pre[0] = 0;
    sv->build[0] = 0;
    pu_copy(sv->raw, (int)sizeof(sv->raw), s);
    if (s[i] == 'v' || s[i] == 'V') i++;

    for (part = 0; part < 3; part++) {
        int start = i;
        uint32_t val = 0U;
        if (s[i] == '0' && s[i + 1] >= '0' && s[i + 1] <= '9') return 0;
        while (s[i] >= '0' && s[i] <= '9') {
            val = val * 10U + (uint32_t)(s[i] - '0');
            i++;
        }
        if (i == start) return 0;
        nums[part] = val;
        if (part < 2) {
            if (s[i] != '.') return 0;
            i++;
        }
    }
    sv->major = nums[0];
    sv->minor = nums[1];
    sv->patch = nums[2];

    if (s[i] == '-') {
        int k = 0;
        i++;
        if (!s[i] || s[i] == '+') return 0;
        while (s[i] && s[i] != '+' && k + 1 < (int)sizeof(sv->pre)) {
            char c = s[i++];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '.'))
                return 0;
            sv->pre[k++] = c;
        }
        sv->pre[k] = 0;
    }
    if (s[i] == '+') {
        int k = 0;
        i++;
        if (!s[i]) return 0;
        while (s[i] && k + 1 < (int)sizeof(sv->build)) {
            char c = s[i++];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '.'))
                return 0;
            sv->build[k++] = c;
        }
        sv->build[k] = 0;
    }
    return s[i] == 0;
}

static int sv_cmp_pre(const char *a, const char *b) {
    int ia = 0, ib = 0;
    if (!a[0] && !b[0]) return 0;
    if (!a[0]) return 1;
    if (!b[0]) return -1;
    for (;;) {
        char ta[32], tb[32];
        int ka = 0, kb = 0;
        uint32_t na = 0U, nb = 0U;
        int isa, isb;
        while (a[ia] && a[ia] != '.' && ka + 1 < 32) ta[ka++] = a[ia++];
        ta[ka] = 0;
        while (b[ib] && b[ib] != '.' && kb + 1 < 32) tb[kb++] = b[ib++];
        tb[kb] = 0;
        isa = pu_parse_u32(ta, &na);
        isb = pu_parse_u32(tb, &nb);
        if (isa && isb) {
            if (na != nb) return na < nb ? -1 : 1;
        } else if (isa != isb) {
            return isa ? -1 : 1;
        } else {
            int c = pu_cmp(ta, tb);
            if (c != 0) return c < 0 ? -1 : 1;
        }
        if (!a[ia] && !b[ib]) return 0;
        if (!a[ia]) return -1;
        if (!b[ib]) return 1;
        ia++; ib++;
    }
}

static int sv_cmp(const semver_t *a, const semver_t *b) {
    if (a->major != b->major) return a->major < b->major ? -1 : 1;
    if (a->minor != b->minor) return a->minor < b->minor ? -1 : 1;
    if (a->patch != b->patch) return a->patch < b->patch ? -1 : 1;
    return sv_cmp_pre(a->pre, b->pre);
}

int shpu_semver(char args[][128], int argc,
                const char *in, int in_len,
                shpu_out_fn out, shpu_out_fn err) {
    if (argc < 1) {
        if (err) err("Usage: semver <valid|parse|cmp|bump|sort> ...\n");
        return 2;
    }
    if (pu_eq(args[0], "valid")) {
        semver_t sv;
        if (argc < 2) { if (err) err("semver valid: version requise\n"); return 2; }
        if (sv_parse(args[1], &sv)) { if (out) out("valid\n"); return 0; }
        if (out) out("invalid\n");
        return 1;
    }
    if (pu_eq(args[0], "parse")) {
        semver_t sv;
        char b[20];
        if (argc < 2 || !sv_parse(args[1], &sv)) { if (err) err("semver: version invalide\n"); return 1; }
        if (out) {
            out("major="); pu_fmt_u32(sv.major, b, (int)sizeof(b)); out(b);
            out(" minor="); pu_fmt_u32(sv.minor, b, (int)sizeof(b)); out(b);
            out(" patch="); pu_fmt_u32(sv.patch, b, (int)sizeof(b)); out(b);
            if (sv.pre[0]) { out(" pre="); out(sv.pre); }
            if (sv.build[0]) { out(" build="); out(sv.build); }
            out("\n");
        }
        return 0;
    }
    if (pu_eq(args[0], "cmp")) {
        semver_t a, b;
        int c;
        if (argc < 3 || !sv_parse(args[1], &a) || !sv_parse(args[2], &b)) {
            if (err) err("semver cmp: deux versions valides requises\n");
            return 2;
        }
        c = sv_cmp(&a, &b);
        if (out) out(c < 0 ? "-1\n" : (c > 0 ? "1\n" : "0\n"));
        return 0;
    }
    if (pu_eq(args[0], "bump")) {
        semver_t sv;
        char b[20];
        if (argc < 3 || !sv_parse(args[2], &sv)) {
            if (err) err("Usage: semver bump <major|minor|patch> VERSION\n");
            return 2;
        }
        if (pu_eq(args[1], "major")) { sv.major++; sv.minor = 0U; sv.patch = 0U; }
        else if (pu_eq(args[1], "minor")) { sv.minor++; sv.patch = 0U; }
        else if (pu_eq(args[1], "patch")) { sv.patch++; }
        else { if (err) err("semver bump: major|minor|patch\n"); return 2; }
        if (out) {
            pu_fmt_u32(sv.major, b, (int)sizeof(b)); out(b); out(".");
            pu_fmt_u32(sv.minor, b, (int)sizeof(b)); out(b); out(".");
            pu_fmt_u32(sv.patch, b, (int)sizeof(b)); out(b); out("\n");
        }
        return 0;
    }
    if (pu_eq(args[0], "sort")) {
        static semver_t list[128];
        int n = 0, rev = 0, i = 0, a, b;
        if (argc >= 2 && pu_eq(args[1], "-r")) rev = 1;
        while (in && i < in_len && n < 128) {
            char line[96];
            int k = 0;
            while (i < in_len && (in[i] == ' ' || in[i] == '\t' || in[i] == '\r' || in[i] == '\n')) i++;
            while (i < in_len && in[i] != '\r' && in[i] != '\n' && k + 1 < 96) line[k++] = in[i++];
            while (k > 0 && (line[k - 1] == ' ' || line[k - 1] == '\t')) k--;
            line[k] = 0;
            if (k > 0 && sv_parse(line, &list[n])) n++;
        }
        for (a = 0; a < n - 1; a++) {
            for (b = a + 1; b < n; b++) {
                int c = sv_cmp(&list[a], &list[b]);
                if (rev) c = -c;
                if (c > 0) {
                    semver_t tmp;
                    tmp.major = list[a].major; tmp.minor = list[a].minor; tmp.patch = list[a].patch;
                    pu_copy(tmp.pre, 48, list[a].pre); pu_copy(tmp.build, 48, list[a].build); pu_copy(tmp.raw, 96, list[a].raw);
                    list[a].major = list[b].major; list[a].minor = list[b].minor; list[a].patch = list[b].patch;
                    pu_copy(list[a].pre, 48, list[b].pre); pu_copy(list[a].build, 48, list[b].build); pu_copy(list[a].raw, 96, list[b].raw);
                    list[b].major = tmp.major; list[b].minor = tmp.minor; list[b].patch = tmp.patch;
                    pu_copy(list[b].pre, 48, tmp.pre); pu_copy(list[b].build, 48, tmp.build); pu_copy(list[b].raw, 96, tmp.raw);
                }
            }
        }
        for (a = 0; a < n; a++) {
            if (out) { out(list[a].raw); out("\n"); }
        }
        return 0;
    }
    if (err) err("semver: sous-commande inconnue\n");
    return 2;
}

/* ==== 5. ini config tool ==== */
#define SHINI_MAX_ENTRIES 128

typedef struct {
    char sec[48];
    char key[48];
    char val[128];
} ini_entry_t;

static int ini_parse(const char *src, int len, ini_entry_t *entries, int max_e) {
    int i = 0, n = 0;
    char cur_sec[48];
    cur_sec[0] = 0;
    while (i < len) {
        char line[256];
        int k = 0, s = 0, e = 0;
        while (i < len && src[i] != '\n' && k + 1 < (int)sizeof(line)) {
            if (src[i] != '\r') line[k++] = src[i];
            i++;
        }
        if (i < len && src[i] == '\n') i++;
        line[k] = 0;
        while (s < k && (line[s] == ' ' || line[s] == '\t')) s++;
        e = k;
        while (e > s && (line[e - 1] == ' ' || line[e - 1] == '\t')) e--;
        if (s >= e || line[s] == '#' || line[s] == ';') continue;
        if (line[s] == '[' && line[e - 1] == ']') {
            int sl = e - s - 2;
            if (sl > 47) sl = 47;
            for (k = 0; k < sl; k++) cur_sec[k] = line[s + 1 + k];
            cur_sec[sl] = 0;
            continue;
        }
        {
            int eq = -1;
            for (k = s; k < e; k++) if (line[k] == '=') { eq = k; break; }
            if (eq > s && n < max_e) {
                int ke = eq, vs = eq + 1, j;
                while (ke > s && (line[ke - 1] == ' ' || line[ke - 1] == '\t')) ke--;
                while (vs < e && (line[vs] == ' ' || line[vs] == '\t')) vs++;
                pu_copy(entries[n].sec, 48, cur_sec);
                for (j = 0; j < ke - s && j < 47; j++) entries[n].key[j] = line[s + j];
                entries[n].key[j] = 0;
                for (j = 0; j < e - vs && j < 127; j++) entries[n].val[j] = line[vs + j];
                entries[n].val[j] = 0;
                n++;
            }
        }
    }
    return n;
}

static void ini_serialize(const ini_entry_t *entries, int n, char *out, int cap) {
    char seen_sec[32][48];
    int nsec = 0, i, s;
    out[0] = 0;
    for (i = 0; i < n; i++) {
        int found = 0;
        for (s = 0; s < nsec; s++) if (pu_eq(seen_sec[s], entries[i].sec)) { found = 1; break; }
        if (!found && nsec < 32) pu_copy(seen_sec[nsec++], 48, entries[i].sec);
    }
    for (s = 0; s < nsec; s++) {
        if (seen_sec[s][0]) {
            pu_cat(out, cap, "["); pu_cat(out, cap, seen_sec[s]); pu_cat(out, cap, "]\n");
        }
        for (i = 0; i < n; i++) {
            if (pu_eq(entries[i].sec, seen_sec[s])) {
                pu_cat(out, cap, entries[i].key);
                pu_cat(out, cap, " = ");
                pu_cat(out, cap, entries[i].val);
                pu_cat(out, cap, "\n");
            }
        }
    }
}

static void emit_json_q(shpu_out_fn out, const char *s) {
    char buf[256];
    int i, p = 0;
    buf[p++] = '"';
    for (i = 0; s[i] && p + 3 < (int)sizeof(buf); i++) {
        if (s[i] == '"' || s[i] == '\\') { buf[p++] = '\\'; buf[p++] = s[i]; }
        else buf[p++] = s[i];
    }
    buf[p++] = '"';
    buf[p] = 0;
    out(buf);
}

int shpu_ini(const fsops_io_t *io, const char *cwd,
             char args[][128], int argc,
             const char *in, int in_len,
             shpu_out_fn out, shpu_out_fn err) {
    static ini_entry_t entries[SHINI_MAX_ENTRIES];
    static char fbuf[8192];
    const char *sub;
    const char *src = in ? in : "";
    int slen = in_len > 0 ? in_len : 0;
    int n;

    if (argc < 1) {
        if (err) err("Usage: ini <sections|keys|get|set|del|to-json> ...\n");
        return 2;
    }
    sub = args[0];

    if (pu_eq(sub, "sections") || pu_eq(sub, "to-json")) {
        if (argc >= 2 && !pu_eq(args[1], "/dev/stdin") && !pu_eq(args[1], "-")) {
            char full[192];
            if (!io || !io->readfile) { if (err) err("ini: lecteur indisponible\n"); return 1; }
            resolve_path(cwd, args[1], full, (int)sizeof(full));
            slen = io->readfile(full, fbuf, (int)sizeof(fbuf) - 1);
            if (slen < 0) { if (err) err("ini: fichier introuvable\n"); return 1; }
            fbuf[slen] = 0;
            src = fbuf;
        }
        n = ini_parse(src, slen, entries, SHINI_MAX_ENTRIES);
        if (pu_eq(sub, "sections")) {
            char seen[32][48];
            int ns = 0, i, s;
            for (i = 0; i < n; i++) {
                int dup = 0;
                if (!entries[i].sec[0]) continue;
                for (s = 0; s < ns; s++) if (pu_eq(seen[s], entries[i].sec)) { dup = 1; break; }
                if (!dup && ns < 32) {
                    pu_copy(seen[ns++], 48, entries[i].sec);
                    if (out) { out(entries[i].sec); out("\n"); }
                }
            }
            return 0;
        }
        {
            char secs[32][48];
            int ns = 0, i, s;
            for (i = 0; i < n; i++) {
                int dup = 0;
                for (s = 0; s < ns; s++) if (pu_eq(secs[s], entries[i].sec)) { dup = 1; break; }
                if (!dup && ns < 32) pu_copy(secs[ns++], 48, entries[i].sec);
            }
            if (out) out("{");
            for (s = 0; s < ns; s++) {
                int first_k = 1;
                if (s > 0 && out) out(",");
                if (out) { emit_json_q(out, secs[s][0] ? secs[s] : "default"); out(":{"); }
                for (i = 0; i < n; i++) {
                    if (!pu_eq(entries[i].sec, secs[s])) continue;
                    if (!first_k && out) out(",");
                    first_k = 0;
                    if (out) { emit_json_q(out, entries[i].key); out(":"); emit_json_q(out, entries[i].val); }
                }
                if (out) out("}");
            }
            if (out) out("}\n");
            return 0;
        }
    }

    if (pu_eq(sub, "keys")) {
        const char *sec = argc >= 2 ? args[1] : "";
        int i;
        if (argc >= 3 && !pu_eq(args[2], "/dev/stdin") && !pu_eq(args[2], "-")) {
            char full[192];
            if (!io || !io->readfile) return 1;
            resolve_path(cwd, args[2], full, (int)sizeof(full));
            slen = io->readfile(full, fbuf, (int)sizeof(fbuf) - 1);
            if (slen < 0) return 1;
            fbuf[slen] = 0;
            src = fbuf;
        }
        n = ini_parse(src, slen, entries, SHINI_MAX_ENTRIES);
        for (i = 0; i < n; i++) {
            if (pu_eq(entries[i].sec, sec)) {
                if (out) { out(entries[i].key); out("\n"); }
            }
        }
        return 0;
    }

    if (pu_eq(sub, "get")) {
        int i;
        if (argc < 3) { if (err) err("Usage: ini get SECTION KEY [FILE]\n"); return 2; }
        if (argc >= 4 && !pu_eq(args[3], "/dev/stdin") && !pu_eq(args[3], "-")) {
            char full[192];
            if (!io || !io->readfile) return 1;
            resolve_path(cwd, args[3], full, (int)sizeof(full));
            slen = io->readfile(full, fbuf, (int)sizeof(fbuf) - 1);
            if (slen < 0) return 1;
            fbuf[slen] = 0;
            src = fbuf;
        }
        n = ini_parse(src, slen, entries, SHINI_MAX_ENTRIES);
        for (i = 0; i < n; i++) {
            if (pu_eq(entries[i].sec, args[1]) && pu_eq(entries[i].key, args[2])) {
                if (out) { out(entries[i].val); out("\n"); }
                return 0;
            }
        }
        return 1;
    }

    if (pu_eq(sub, "set")) {
        char full[192];
        int i, updated = 0;
        if (argc < 5) { if (err) err("Usage: ini set FILE SECTION KEY VALUE\n"); return 2; }
        if (!io || !io->readfile || !io->writefile) return 1;
        resolve_path(cwd, args[1], full, (int)sizeof(full));
        slen = io->readfile(full, fbuf, (int)sizeof(fbuf) - 1);
        if (slen < 0) slen = 0;
        fbuf[slen] = 0;
        n = ini_parse(fbuf, slen, entries, SHINI_MAX_ENTRIES);
        for (i = 0; i < n; i++) {
            if (pu_eq(entries[i].sec, args[2]) && pu_eq(entries[i].key, args[3])) {
                pu_copy(entries[i].val, 128, args[4]);
                updated = 1;
                break;
            }
        }
        if (!updated && n < SHINI_MAX_ENTRIES) {
            pu_copy(entries[n].sec, 48, args[2]);
            pu_copy(entries[n].key, 48, args[3]);
            pu_copy(entries[n].val, 128, args[4]);
            n++;
        }
        ini_serialize(entries, n, fbuf, (int)sizeof(fbuf));
        return io->writefile(full, fbuf, pu_len(fbuf)) < 0 ? 1 : 0;
    }

    if (pu_eq(sub, "del")) {
        char full[192];
        int i, out_n = 0;
        if (argc < 4) { if (err) err("Usage: ini del FILE SECTION KEY\n"); return 2; }
        if (!io || !io->readfile || !io->writefile) return 1;
        resolve_path(cwd, args[1], full, (int)sizeof(full));
        slen = io->readfile(full, fbuf, (int)sizeof(fbuf) - 1);
        if (slen < 0) return 1;
        fbuf[slen] = 0;
        n = ini_parse(fbuf, slen, entries, SHINI_MAX_ENTRIES);
        for (i = 0; i < n; i++) {
            if (pu_eq(entries[i].sec, args[2]) && pu_eq(entries[i].key, args[3])) continue;
            if (out_n != i) {
                pu_copy(entries[out_n].sec, 48, entries[i].sec);
                pu_copy(entries[out_n].key, 48, entries[i].key);
                pu_copy(entries[out_n].val, 128, entries[i].val);
            }
            out_n++;
        }
        ini_serialize(entries, out_n, fbuf, (int)sizeof(fbuf));
        return io->writefile(full, fbuf, pu_len(fbuf)) < 0 ? 1 : 0;
    }

    if (err) err("ini: sous-commande inconnue\n");
    return 2;
}
