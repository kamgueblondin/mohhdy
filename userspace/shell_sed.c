/* shell_sed.c - Lot 155: sed for the shell (see shell_sed.h). */
#include "shell_sed.h"
#include <stddef.h>

static int sd_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static int sd_strlen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

int shsed_lookup(const char *name) { return name && !sd_strcmp(name, "sed") ? 0 : -1; }

/* ================= regex: compile to nodes, match by backtracking ===== */

#define RX_NODES 128
#define RX_CHAR 1
#define RX_ANY 2
#define RX_SET 3
#define RX_BOL 4
#define RX_EOL 5
#define RX_GROUP 6   /* sub-expression: alternatives in [first, last) */
#define RX_BACKREF 7

typedef struct {
    unsigned char type, ch, neg, grp;
    unsigned char set[32];
    int min, max;          /* repetition */
    int child;             /* RX_GROUP: index of first alternative list */
    int next;              /* next node in sequence, -1 at end */
    int alt;               /* RX_GROUP alt list: next alternative head */
} rx_node_t;

typedef struct {
    rx_node_t n[RX_NODES];
    int count;
    int ngroups;
    int ext, icase;
    const char *p;
    const char *err;
} rx_t;

static rx_t g_rx;

static int rx_new(rx_t *r, int type) {
    rx_node_t *x;
    int i;
    if (r->count >= RX_NODES) { r->err = "expression trop longue"; return -1; }
    x = &r->n[r->count];
    x->type = (unsigned char)type;
    x->ch = 0; x->neg = 0; x->grp = 0;
    for (i = 0; i < 32; i++) x->set[i] = 0;
    x->min = 1; x->max = 1;
    x->child = -1; x->next = -1; x->alt = -1;
    return r->count++;
}

static void set_bit(unsigned char *s, int c) { s[(c & 255) >> 3] |= (unsigned char)(1 << (c & 7)); }
static int has_bit(const unsigned char *s, int c) { return (s[(c & 255) >> 3] >> (c & 7)) & 1; }

static int parse_class(rx_t *r, rx_node_t *x) {
    const char *p = r->p; /* after '[' */
    int first = 1;
    if (*p == '^') { x->neg = 1; p++; }
    while (*p && (first || *p != ']')) {
        int lo = (unsigned char)*p, hi;
        first = 0;
        if (p[0] == '[' && p[1] == ':') {
            static const char *const names[6] = { "alpha:]", "digit:]", "alnum:]", "space:]", "upper:]", "lower:]" };
            int k, c, found = -1;
            for (k = 0; k < 6; k++) {
                int L = sd_strlen(names[k]), j;
                for (j = 0; j < L && p[2 + j] == names[k][j]; j++) {}
                if (j == L) { found = k; p += 2 + L; break; }
            }
            if (found < 0) { r->err = "classe inconnue"; return -1; }
            for (c = 0; c < 256; c++) {
                int a = (c >= 'a' && c <= 'z'), A = (c >= 'A' && c <= 'Z'), d = (c >= '0' && c <= '9');
                int sp = c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
                if ((found == 0 && (a || A)) || (found == 1 && d) || (found == 2 && (a || A || d)) ||
                    (found == 3 && sp) || (found == 4 && A) || (found == 5 && a))
                    set_bit(x->set, c);
            }
            continue;
        }
        p++;
        hi = lo;
        if (p[0] == '-' && p[1] && p[1] != ']') { hi = (unsigned char)p[1]; p += 2; }
        if (hi < lo) { r->err = "intervalle invalide"; return -1; }
        for (; lo <= hi; lo++) {
            set_bit(x->set, lo);
            if (r->icase) { set_bit(x->set, lower((char)lo)); if (lo >= 'a' && lo <= 'z') set_bit(x->set, lo - 32); }
        }
    }
    if (*p != ']') { r->err = "[ non ferme"; return -1; }
    r->p = p + 1;
    return 0;
}

static int rx_alt(rx_t *r, int depth);

static int is_open(rx_t *r) { return r->ext ? r->p[0] == '(' : (r->p[0] == '\\' && r->p[1] == '('); }
static int is_close(rx_t *r) { return r->ext ? r->p[0] == ')' : (r->p[0] == '\\' && r->p[1] == ')'); }
static int is_bar(rx_t *r) { return r->ext ? r->p[0] == '|' : (r->p[0] == '\\' && r->p[1] == '|'); }

static int parse_number(rx_t *r, int *v) {
    int n = 0, any = 0;
    while (*r->p >= '0' && *r->p <= '9') { n = n * 10 + (*r->p++ - '0'); any = 1; if (n > 255) return -1; }
    *v = n;
    return any ? 0 : -1;
}

/* sequence of atoms with repetition; returns head index (or -1 for empty
 * sequence: uses a zero-width group) */
static int rx_seq(rx_t *r, int depth, int at_start) {
    int head = -1, tail = -1;
    for (;;) {
        int idx, c = (unsigned char)*r->p;
        rx_node_t *x;
        if (!c || is_close(r) || is_bar(r)) break;
        if (c == '^' && (r->ext || (head < 0 && at_start))) {
            idx = rx_new(r, RX_BOL); if (idx < 0) return -2;
            r->p++;
        } else if (c == '$' && (r->ext || !r->p[1] || (r->p[1] == '\\' && (r->p[2] == ')' || r->p[2] == '|')))) {
            idx = rx_new(r, RX_EOL); if (idx < 0) return -2;
            r->p++;
        } else if (is_open(r)) {
            int g;
            if (depth > 8) { r->err = "groupes trop imbriques"; return -2; }
            r->p += r->ext ? 1 : 2;
            idx = rx_new(r, RX_GROUP); if (idx < 0) return -2;
            g = ++r->ngroups;
            if (g >= SHSED_GROUPS) { r->err = "plus de 9 groupes"; return -2; }
            r->n[idx].grp = (unsigned char)g;
            {
                int ch = rx_alt(r, depth + 1);
                if (ch == -2) return -2;
                r->n[idx].child = ch;
            }
            if (!is_close(r)) { r->err = "( non ferme"; return -2; }
            r->p += r->ext ? 1 : 2;
        } else if (c == '.') {
            idx = rx_new(r, RX_ANY); if (idx < 0) return -2;
            r->p++;
        } else if (c == '[') {
            idx = rx_new(r, RX_SET); if (idx < 0) return -2;
            r->p++;
            if (parse_class(r, &r->n[idx]) < 0) return -2;
        } else if (c == '\\' && r->p[1] >= '1' && r->p[1] <= '9') {
            idx = rx_new(r, RX_BACKREF); if (idx < 0) return -2;
            r->n[idx].grp = (unsigned char)(r->p[1] - '0');
            if (r->n[idx].grp > r->ngroups) { r->err = "reference arriere invalide"; return -2; }
            r->p += 2;
        } else if (c == '*' && head < 0) {
            /* a leading '*' is literal in BRE */
            idx = rx_new(r, RX_CHAR); if (idx < 0) return -2;
            r->n[idx].ch = '*';
            r->p++;
        } else {
            idx = rx_new(r, RX_CHAR); if (idx < 0) return -2;
            if (c == '\\') {
                char e = r->p[1];
                if (!e) { r->err = "\\ final"; return -2; }
                r->p += 2;
                r->n[idx].ch = (unsigned char)(e == 'n' ? '\n' : e == 't' ? '\t' : e);
            } else {
                r->n[idx].ch = (unsigned char)c;
                r->p++;
            }
        }
        x = &r->n[idx];
        /* repetition */
        for (;;) {
            int lo = -1, hi = -1;
            if (*r->p == '*') { lo = 0; hi = -1; r->p++; }
            else if (r->ext ? *r->p == '+' : (r->p[0] == '\\' && r->p[1] == '+')) { lo = 1; hi = -1; r->p += r->ext ? 1 : 2; }
            else if (r->ext ? *r->p == '?' : (r->p[0] == '\\' && r->p[1] == '?')) { lo = 0; hi = 1; r->p += r->ext ? 1 : 2; }
            else if (r->ext ? *r->p == '{' : (r->p[0] == '\\' && r->p[1] == '{')) {
                r->p += r->ext ? 1 : 2;
                if (parse_number(r, &lo) < 0) { r->err = "intervalle {} invalide"; return -2; }
                hi = lo;
                if (*r->p == ',') {
                    r->p++;
                    if (*r->p >= '0' && *r->p <= '9') { if (parse_number(r, &hi) < 0) { r->err = "intervalle {} invalide"; return -2; } }
                    else hi = -1;
                }
                if (r->ext ? *r->p != '}' : !(r->p[0] == '\\' && r->p[1] == '}')) { r->err = "intervalle {} invalide"; return -2; }
                r->p += r->ext ? 1 : 2;
                if (hi >= 0 && hi < lo) { r->err = "intervalle {} invalide"; return -2; }
            } else break;
            if (x->type == RX_BOL || x->type == RX_EOL) { r->err = "repetition d'ancre"; return -2; }
            if (x->min != 1 || x->max != 1) {
                /* x** or x\{2\}* : combine conservatively */
                if (lo == 0) x->min = 0;
                x->max = -1;
            } else { x->min = lo; x->max = hi; }
        }
        if (head < 0) head = idx; else r->n[tail].next = idx;
        tail = idx;
    }
    if (head < 0) {
        /* empty sequence: an empty group that matches nothing-length */
        head = rx_new(r, RX_GROUP);
        if (head < 0) return -2;
        r->n[head].child = -1;
    }
    return head;
}

/* alternatives: list of sequences linked by .alt; returns an index of a
 * holder node chain head (first sequence head has .alt set on the head) */
static int rx_alt(rx_t *r, int depth) {
    int first, cur;
    first = rx_seq(r, depth, 1);
    if (first == -2) return -2;
    cur = first;
    while (is_bar(r)) {
        int nx;
        r->p += r->ext ? 1 : 2;
        nx = rx_seq(r, depth, 1);
        if (nx == -2) return -2;
        r->n[cur].alt = nx;
        cur = nx;
    }
    return first;
}

static int rx_compile(rx_t *r, const char *re, int flags) {
    r->count = 0;
    r->ngroups = 0;
    r->ext = flags & 1;
    r->icase = (flags & 2) != 0;
    r->p = re;
    r->err = 0;
    {
        int h = rx_alt(r, 0);
        if (h == -2) return -1;
        if (*r->p) { r->err = r->ext ? ") sans (" : "\\) sans \\("; return -1; }
        return h;
    }
}

typedef struct {
    const rx_t *r;
    const char *s;
    int n;
    int bol;   /* position 0 is a line start */
    long steps;
    int so[SHSED_GROUPS], eo[SHSED_GROUPS];
    int over;
    int best;   /* POSIX leftmost-longest: longest end seen so far, -1 none */
    int bso[SHSED_GROUPS], beo[SHSED_GROUPS];
    int depth;  /* recursion depth, bounded by RX_DEPTH_MAX */
} rx_ctx_t;

/* The matcher recurses once per node and per group iteration; Ring 3
 * stacks are small, so deep recursion counts as the step bound. */
#define RX_DEPTH_MAX 1500

static int one(rx_ctx_t *c, const rx_node_t *x, int pos) {
    unsigned char ch;
    if (pos >= c->n) return 0;
    ch = (unsigned char)c->s[pos];
    switch (x->type) {
    case RX_CHAR: return c->r->icase ? lower((char)ch) == lower((char)x->ch) : ch == x->ch;
    case RX_ANY: return ch != '\n';
    case RX_SET: return has_bit(x->set, ch) ^ x->neg;
    default: return 0;
    }
}

/* continuation: match the sequence starting at node idx from pos, then
 * the continuation stack k */
typedef struct cont {
    int node;               /* next node to match, -1 = run parent */
    const struct cont *up;
    int grp;                /* group to close when this frame resumes */
    int grp_start;
} cont_t;

static int m_seq(rx_ctx_t *c, int idx, int pos, const cont_t *k, int *end);
static int m_resume_any(rx_ctx_t *c, const cont_t *k, int pos, int *end);

static int m_resume(rx_ctx_t *c, const cont_t *k, int pos, int *end) {
    if (!k) {
        /* POSIX: among the matches at this start, keep the longest; stop
         * searching once the match reaches the end of the text. */
        if (pos > c->best) {
            int i;
            c->best = pos;
            for (i = 0; i < SHSED_GROUPS; i++) { c->bso[i] = c->so[i]; c->beo[i] = c->eo[i]; }
        }
        *end = pos;
        return pos >= c->n;
    }
    {
        int g = k->grp, oso = 0, oeo = 0, rc;
        if (g) { oso = c->so[g]; oeo = c->eo[g]; c->so[g] = k->grp_start; c->eo[g] = pos; }
        rc = m_seq(c, k->node, pos, k->up, end);
        if (!rc && g) { c->so[g] = oso; c->eo[g] = oeo; }
        return rc;
    }
}

/* group repetition: try count-th iteration */
static int m_group_rep(rx_ctx_t *c, const rx_node_t *x, int idx, int pos, int count, const cont_t *k, int *end);

typedef struct {
    cont_t base;
    const rx_node_t *x;
    int idx, count, start;
} grp_frame_t;

static int m_seq_in(rx_ctx_t *c, int idx, int pos, const cont_t *k, int *end);

static int m_seq(rx_ctx_t *c, int idx, int pos, const cont_t *k, int *end) {
    int rc;
    if (++c->steps > SHSED_STEPS_MAX || c->depth >= RX_DEPTH_MAX) { c->over = 1; return 0; }
    c->depth++;
    rc = m_seq_in(c, idx, pos, k, end);
    c->depth--;
    return rc;
}

static int m_seq_in(rx_ctx_t *c, int idx, int pos, const cont_t *k, int *end) {
    const rx_node_t *x;
    if (idx < 0) return m_resume_any(c, k, pos, end);
    x = &c->r->n[idx];
    switch (x->type) {
    case RX_BOL:
        if (!(pos == 0 && c->bol) && !(pos > 0 && c->s[pos - 1] == '\n')) return 0;
        return m_seq(c, x->next, pos, k, end);
    case RX_EOL:
        if (pos != c->n && c->s[pos] != '\n') return 0;
        return m_seq(c, x->next, pos, k, end);
    case RX_GROUP:
        return m_group_rep(c, x, idx, pos, 0, k, end);
    case RX_BACKREF: {
        int g = x->grp, len, i, count = 0, p = pos;
        int positions[64];
        if (c->so[g] < 0 || c->eo[g] < 0) return 0;
        len = c->eo[g] - c->so[g];
        positions[0] = pos;
        while ((x->max < 0 || count < x->max) && count < 63) {
            for (i = 0; i < len; i++) {
                if (p + i >= c->n) break;
                if (c->r->icase ? lower(c->s[p + i]) != lower(c->s[c->so[g] + i]) : c->s[p + i] != c->s[c->so[g] + i]) break;
            }
            if (i < len) break;
            p += len;
            positions[++count] = p;
            if (len == 0) break;
        }
        for (; count >= x->min; count--) {
            if (m_seq(c, x->next, positions[count], k, end)) return 1;
            if (c->over) return 0;
        }
        return 0;
    }
    default: {
        /* simple atom: greedy then back off */
        int count = 0;
        while ((x->max < 0 || count < x->max) && one(c, x, pos + count)) count++;
        for (; count >= x->min; count--) {
            if (m_seq(c, x->next, pos + count, k, end)) return 1;
            if (c->over) return 0;
        }
        return 0;
    }
    }
}

/* after one iteration of group body ends at pos */
static int m_group_after(rx_ctx_t *c, const cont_t *self, int pos, int *end) {
    const grp_frame_t *f = (const grp_frame_t *)self;
    const rx_node_t *x = f->x;
    int g = x->grp, oso = 0, oeo = 0, rc;
    if (g) { oso = c->so[g]; oeo = c->eo[g]; c->so[g] = f->start; c->eo[g] = pos; }
    rc = 0;
    /* another iteration (only when progress was made) */
    if ((x->max < 0 || f->count + 1 < x->max) && pos > f->start)
        rc = m_group_rep(c, x, f->idx, pos, f->count + 1, f->base.up, end);
    if (!rc && !c->over && f->count + 1 >= x->min)
        rc = m_seq(c, x->next, pos, f->base.up, end);
    if (!rc && g) { c->so[g] = oso; c->eo[g] = oeo; }
    return rc;
}

/* frames are recognised by a sentinel node value */
#define FRAME_GROUP (-1000)

static int m_alt_list(rx_ctx_t *c, int head, int pos, const cont_t *k, int *end) {
    int a;
    for (a = head; a >= 0; a = c->r->n[a].alt) {
        if (m_seq(c, a, pos, k, end)) return 1;
        if (c->over) return 0;
    }
    return 0;
}

static int m_group_rep(rx_ctx_t *c, const rx_node_t *x, int idx, int pos, int count, const cont_t *k, int *end) {
    grp_frame_t f;
    if (x->child < 0) {
        /* empty group: zero width */
        int g = x->grp, oso = 0, oeo = 0, rc;
        if (count) return 0;
        if (g) { oso = c->so[g]; oeo = c->eo[g]; c->so[g] = pos; c->eo[g] = pos; }
        rc = m_seq(c, x->next, pos, k, end);
        if (!rc && g) { c->so[g] = oso; c->eo[g] = oeo; }
        return rc;
    }
    if (x->max == 0) return m_seq(c, x->next, pos, k, end);
    f.base.node = FRAME_GROUP;
    f.base.up = k;
    f.base.grp = 0;
    f.base.grp_start = 0;
    f.x = x;
    f.idx = idx;
    f.count = count;
    f.start = pos;
    if (m_alt_list(c, x->child, pos, &f.base, end)) return 1;
    if (c->over) return 0;
    /* zero iterations allowed */
    if (count == 0 && x->min == 0) return m_seq(c, x->next, pos, k, end);
    return 0;
}

static int m_resume_any(rx_ctx_t *c, const cont_t *k, int pos, int *end) {
    if (k && k->node == FRAME_GROUP) return m_group_after(c, k, pos, end);
    return m_resume(c, k, pos, end);
}

int shsed_regex(const char *re, const char *s, int n, int from, int bol, int flags, shsed_match_t *m) {
    int head, st, i;
    rx_ctx_t c;
    head = rx_compile(&g_rx, re, flags);
    if (head < 0) return -1;
    c.r = &g_rx;
    c.s = s;
    c.n = n;
    c.bol = bol;
    c.steps = 0;
    c.over = 0;
    c.depth = 0;
    for (st = from; st <= n; st++) {
        int end = -1;
        for (i = 0; i < SHSED_GROUPS; i++) { c.so[i] = -1; c.eo[i] = -1; }
        c.best = -1;
        m_alt_list(&c, head, st, 0, &end);
        if (c.over) return -2;
        if (c.best >= 0) {
            m->so[0] = st;
            m->eo[0] = c.best;
            for (i = 1; i < SHSED_GROUPS; i++) { m->so[i] = c.bso[i]; m->eo[i] = c.beo[i]; }
            return 1;
        }
        /* anchored pattern cannot match later unless after a newline */
    }
    return 0;
}

/* ================= script ================= */

typedef struct {
    int type;            /* 0 none, 1 line, 2 last, 3 regex */
    int line;
    char re[128];
} sd_addr_t;

typedef struct {
    sd_addr_t a1, a2;
    int has2, neg;
    char cmd;
    char re[128];
    char repl[128];
    char text[128];
    int global, print, nth, icase;
    int in_range;
} sd_cmd_t;

static sd_cmd_t g_cmds[SHSED_CMDS_MAX];
static int g_ncmd;

static const char *E_UNKNOWN = "commande inconnue";
static const char *E_UNTERM = "commande s ou y non terminee";
static const char *E_TOOMANY = "trop de commandes (32 au plus)";

static int read_delim(const char **pp, char d, char *out, int cap) {
    const char *p = *pp;
    int k = 0;
    while (*p && *p != d) {
        if (*p == '\\' && p[1] == d) { if (k < cap - 1) out[k++] = d; p += 2; continue; }
        if (*p == '\\' && p[1]) { if (k < cap - 2) { out[k++] = p[0]; out[k++] = p[1]; } p += 2; continue; }
        if (k < cap - 1) out[k++] = *p;
        p++;
    }
    out[k] = 0;
    if (*p != d) return -1;
    *pp = p + 1;
    return k;
}

static int parse_addr(const char **pp, sd_addr_t *a) {
    const char *p = *pp;
    a->type = 0;
    if (*p >= '0' && *p <= '9') {
        int n = 0;
        while (*p >= '0' && *p <= '9') { n = n * 10 + (*p++ - '0'); if (n > 1000000) return -1; }
        a->type = 1;
        a->line = n;
    } else if (*p == '$') {
        a->type = 2;
        p++;
    } else if (*p == '/') {
        p++;
        if (read_delim(&p, '/', a->re, sizeof(a->re)) < 0) return -1;
        a->type = 3;
    }
    *pp = p;
    return 0;
}

static int parse_script(const char *s, const char **msg) {
    const char *p = s;
    for (;;) {
        sd_cmd_t *c;
        while (*p == ' ' || *p == ';' || *p == '\n' || *p == '\t') p++;
        if (!*p) return 0;
        if (g_ncmd >= SHSED_CMDS_MAX) { *msg = E_TOOMANY; return -1; }
        c = &g_cmds[g_ncmd];
        c->has2 = 0; c->neg = 0; c->global = 0; c->print = 0; c->nth = 1; c->icase = 0; c->in_range = 0;
        c->re[0] = 0; c->repl[0] = 0; c->text[0] = 0;
        if (parse_addr(&p, &c->a1) < 0) { *msg = "adresse invalide"; return -1; }
        if (c->a1.type && *p == ',') {
            p++;
            if (parse_addr(&p, &c->a2) < 0 || !c->a2.type) { *msg = "adresse invalide"; return -1; }
            c->has2 = 1;
        }
        while (*p == ' ') p++;
        if (*p == '!') { c->neg = 1; p++; while (*p == ' ') p++; }
        c->cmd = *p;
        if (!*p) { *msg = "commande manquante"; return -1; }
        p++;
        switch (c->cmd) {
        case 'd': case 'p': case 'q': case '=':
            break;
        case 's': {
            char d = *p;
            if (!d || d == '\\' || d == '\n') { *msg = E_UNTERM; return -1; }
            p++;
            if (read_delim(&p, d, c->re, sizeof(c->re)) < 0 || read_delim(&p, d, c->repl, sizeof(c->repl)) < 0) {
                *msg = E_UNTERM; return -1;
            }
            while (*p && *p != ';' && *p != '\n' && *p != ' ') {
                if (*p == 'g') c->global = 1;
                else if (*p == 'p') c->print = 1;
                else if (*p == 'I' || *p == 'i') c->icase = 1;
                else if (*p >= '1' && *p <= '9') {
                    int n = 0;
                    while (*p >= '0' && *p <= '9') { n = n * 10 + (*p - '0'); p++; if (n > 4096) break; }
                    c->nth = n;
                    continue;
                } else { *msg = "option de s inconnue"; return -1; }
                p++;
            }
            break;
        }
        case 'y': {
            char d = *p;
            int la, lb;
            if (!d) { *msg = E_UNTERM; return -1; }
            p++;
            la = read_delim(&p, d, c->re, sizeof(c->re));
            lb = read_delim(&p, d, c->repl, sizeof(c->repl));
            if (la < 0 || lb < 0) { *msg = E_UNTERM; return -1; }
            if (la != lb) { *msg = "y: longueurs differentes"; return -1; }
            break;
        }
        case 'a': case 'i': case 'c': {
            int k = 0;
            /* as GNU sed: "a text" drops the blanks, "a\\ text" keeps them */
            if (*p == '\\') p++;
            else while (*p == ' ') p++;
            while (*p && *p != '\n' && *p != ';' && k < 127) c->text[k++] = *p++;
            c->text[k] = 0;
            break;
        }
        default:
            *msg = E_UNKNOWN;
            return -1;
        }
        g_ncmd++;
    }
}

typedef struct {
    char *out;
    int cap, len;
    int overflow;
} sd_buf_t;

static void put(sd_buf_t *b, const char *s, int n) {
    int i;
    for (i = 0; i < n; i++) {
        if (b->len >= b->cap - 1) { b->overflow = 1; break; }
        b->out[b->len++] = s[i];
    }
    b->out[b->len] = 0;
}
static void puts0(sd_buf_t *b, const char *s) { put(b, s, sd_strlen(s)); }
static void put_num(sd_buf_t *b, int v) {
    char t[12];
    int n = 0;
    char o[12];
    int k = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) o[k++] = t[--n];
    o[k] = 0;
    puts0(b, o);
}

static int addr_hit(const sd_addr_t *a, int lineno, int last, const char *line, int n, int flags, int *err) {
    shsed_match_t m;
    int rc;
    if (a->type == 1) return lineno == a->line;
    if (a->type == 2) return last;
    rc = shsed_regex(a->re, line, n, 0, 1, flags, &m);
    if (rc < 0) { *err = rc; return 0; }
    return rc;
}

static int selected(sd_cmd_t *c, int lineno, int last, const char *line, int n, int flags, int *err) {
    int hit;
    if (!c->a1.type) hit = 1;
    else if (!c->has2) hit = addr_hit(&c->a1, lineno, last, line, n, flags, err);
    else if (c->in_range) {
        hit = 1;
        if (c->a2.type == 1 ? lineno >= c->a2.line : addr_hit(&c->a2, lineno, last, line, n, flags, err))
            c->in_range = 0;
    } else if (addr_hit(&c->a1, lineno, last, line, n, flags, err)) {
        hit = 1;
        /* a line-number end at or before the start closes at once (POSIX) */
        if (!(c->a2.type == 1 && c->a2.line <= lineno) && !(c->a2.type == 2 && last)) c->in_range = 1;
    } else hit = 0;
    return c->neg ? !hit : hit;
}

static char g_line[8192];
static char g_tmp[8192];

static int do_subst(sd_cmd_t *c, int *len, int flags, const char **msg) {
    int from = 0, count = 0, out = 0, did = 0, n = *len;
    shsed_match_t m;
    int fl = flags | (c->icase ? 2 : 0);
    while (from <= n) {
        int rc = shsed_regex(c->re, g_line, n, from, from == 0, fl, &m), i;
        if (rc == -1) { *msg = g_rx.err ? g_rx.err : "expression invalide"; return -1; }
        if (rc == -2) { *msg = "expression trop couteuse (borne de pas)"; return -1; }
        if (!rc) break;
        count++;
        /* copy text before match */
        for (i = from; i < m.so[0] && out < (int)sizeof(g_tmp) - 1; i++) g_tmp[out++] = g_line[i];
        if (count >= c->nth && (c->global || count == c->nth)) {
            const char *r = c->repl;
            did = 1;
            while (*r) {
                if (*r == '&') {
                    for (i = m.so[0]; i < m.eo[0] && out < (int)sizeof(g_tmp) - 1; i++) g_tmp[out++] = g_line[i];
                    r++;
                } else if (*r == '\\' && r[1] >= '1' && r[1] <= '9') {
                    int g = r[1] - '0';
                    if (m.so[g] >= 0)
                        for (i = m.so[g]; i < m.eo[g] && out < (int)sizeof(g_tmp) - 1; i++) g_tmp[out++] = g_line[i];
                    r += 2;
                } else if (*r == '\\' && r[1]) {
                    char e = r[1];
                    if (out < (int)sizeof(g_tmp) - 1) g_tmp[out++] = e == 'n' ? '\n' : e == 't' ? '\t' : e;
                    r += 2;
                } else {
                    if (out < (int)sizeof(g_tmp) - 1) g_tmp[out++] = *r;
                    r++;
                }
            }
        } else {
            for (i = m.so[0]; i < m.eo[0] && out < (int)sizeof(g_tmp) - 1; i++) g_tmp[out++] = g_line[i];
        }
        if (m.eo[0] == m.so[0]) {
            /* empty match: copy one char and move on */
            if (m.eo[0] < n && out < (int)sizeof(g_tmp) - 1) g_tmp[out++] = g_line[m.eo[0]];
            from = m.eo[0] + 1;
        } else from = m.eo[0];
        if (did && !c->global) break;
    }
    if (!did) return 0;
    {
        int i;
        for (i = from; i < n && out < (int)sizeof(g_tmp) - 1; i++) g_tmp[out++] = g_line[i];
        if (out >= (int)sizeof(g_tmp) - 1) { *msg = "ligne trop longue (8191 octets)"; return -1; }
        for (i = 0; i < out; i++) g_line[i] = g_tmp[i];
        *len = out;
    }
    return 1;
}

int shsed_exec(const char *script, int quiet, int flags, const char *in, int n, char *out, int cap,
               const char **msg) {
    sd_buf_t b;
    int pos = 0, lineno = 0, quit = 0;
    g_ncmd = 0;
    *msg = 0;
    b.out = out; b.cap = cap; b.len = 0; b.overflow = 0;
    if (cap > 0) out[0] = 0;
    if (parse_script(script, msg) < 0) return -1;
    /* validate regexes once */
    {
        int i;
        shsed_match_t m;
        for (i = 0; i < g_ncmd; i++) {
            const char *res[3];
            int k;
            res[0] = g_cmds[i].a1.type == 3 ? g_cmds[i].a1.re : 0;
            res[1] = g_cmds[i].has2 && g_cmds[i].a2.type == 3 ? g_cmds[i].a2.re : 0;
            res[2] = g_cmds[i].cmd == 's' ? g_cmds[i].re : 0;
            for (k = 0; k < 3; k++)
                if (res[k] && shsed_regex(res[k], "", 0, 0, 1, flags, &m) == -1) {
                    *msg = g_rx.err ? g_rx.err : "expression invalide";
                    return -1;
                }
        }
    }
    while (pos < n && !quit) {
        int len = 0, last, deleted = 0, i, had_nl;
        static char appended[SHSED_CMDS_MAX][128];
        int napp = 0;
        while (pos < n && in[pos] != '\n') {
            if (len >= (int)sizeof(g_line) - 1) { *msg = "ligne trop longue (8191 octets)"; return -1; }
            g_line[len++] = in[pos++];
        }
        had_nl = pos < n;
        if (had_nl) pos++;
        lineno++;
        last = pos >= n;
        for (i = 0; i < g_ncmd && !deleted; i++) {
            sd_cmd_t *c = &g_cmds[i];
            int err = 0, hit = selected(c, lineno, last, g_line, len, flags, &err);
            if (err == -2) { *msg = "expression trop couteuse (borne de pas)"; return -1; }
            if (!hit) continue;
            switch (c->cmd) {
            case 'd': deleted = 1; break;
            case 'p': put(&b, g_line, len); puts0(&b, "\n"); break;
            case '=': put_num(&b, lineno); puts0(&b, "\n"); break;
            case 'q': quit = 1; i = g_ncmd; break;
            case 'i': puts0(&b, c->text); puts0(&b, "\n"); break;
            case 'a': {
                int k = 0;
                while (c->text[k] && k < 127) { appended[napp][k] = c->text[k]; k++; }
                appended[napp][k] = 0;
                napp++;
                break;
            }
            case 'c':
                /* in a range, print the text at the range end only */
                if (!c->has2 || !c->in_range) { puts0(&b, c->text); puts0(&b, "\n"); }
                deleted = 1;
                break;
            case 'y': {
                int k, j;
                for (k = 0; k < len; k++)
                    for (j = 0; c->re[j]; j++)
                        if (g_line[k] == c->re[j]) { g_line[k] = c->repl[j]; break; }
                break;
            }
            case 's': {
                int rc = do_subst(c, &len, flags, msg);
                if (rc < 0) return -1;
                if (rc && c->print) { put(&b, g_line, len); puts0(&b, "\n"); }
                break;
            }
            default: break;
            }
        }
        if (!deleted && !quiet) {
            put(&b, g_line, len);
            if (had_nl) puts0(&b, "\n"); /* as GNU sed: no newline added to a last line without one */
        }
        for (i = 0; i < napp; i++) { puts0(&b, appended[i]); puts0(&b, "\n"); }
        if (b.overflow) { *msg = "sortie trop longue"; return -1; }
    }
    return 0;
}

/* ================= command ================= */

static char g_in[FSOPS_FILE_MAX + 1];
static char g_out[SHSED_OUT_MAX];
static char g_script[1024];

static void err2(shsed_out_fn err, const char *a, const char *b) {
    char m[192];
    int k = 0, j = 0;
    const char *pre = "sed: ";
    while (pre[j]) m[k++] = pre[j++];
    j = 0;
    while (a[j] && k < 120) m[k++] = a[j++];
    if (b) {
        m[k++] = ':';
        m[k++] = ' ';
        j = 0;
        while (b[j] && k < 190) m[k++] = b[j++];
    }
    m[k] = 0;
    err(m);
}

int shsed_run(const fsops_io_t *io, const char *cwd, char args[][128], int argc,
              shsed_out_fn out, shsed_out_fn err) {
    int i, quiet = 0, inplace = 0, flags = 0, have_script = 0, sl = 0, file = -1, n;
    char path[FSOPS_PATH_MAX];
    const char *msg;
    g_script[0] = 0;
    for (i = 0; i < argc; i++) {
        const char *a = args[i];
        if (!sd_strcmp(a, "-n")) quiet = 1;
        else if (!sd_strcmp(a, "-i")) inplace = 1;
        else if (!sd_strcmp(a, "-E") || !sd_strcmp(a, "-r")) flags |= 1;
        else if (!sd_strcmp(a, "-e")) {
            int j = 0;
            if (i + 1 >= argc) { err2(err, "-e", "argument manquant"); return 1; }
            i++;
            if (sl && sl < (int)sizeof(g_script) - 1) g_script[sl++] = '\n';
            while (args[i][j] && sl < (int)sizeof(g_script) - 1) g_script[sl++] = args[i][j++];
            g_script[sl] = 0;
            have_script = 1;
        } else if (a[0] == '-' && a[1]) { err2(err, a, "option inconnue"); return 1; }
        else if (!have_script) {
            int j = 0;
            while (a[j] && sl < (int)sizeof(g_script) - 1) g_script[sl++] = a[j++];
            g_script[sl] = 0;
            have_script = 1;
        } else if (file < 0) file = i;
        else { err2(err, a, "un seul fichier"); return 1; }
    }
    if (!have_script) { err2(err, "script manquant", 0); return 1; }
    if (file < 0) { err2(err, "fichier manquant", 0); return 1; }
    fsops_resolve(cwd, args[file], path, FSOPS_PATH_MAX);
    n = fsops_read(io, path, g_in, FSOPS_FILE_MAX);
    if (n < 0) { err2(err, args[file], "introuvable"); return 1; }
    g_in[n] = 0;
    if (shsed_exec(g_script, quiet, flags, g_in, n, g_out, sizeof(g_out), &msg) < 0) {
        err2(err, msg, 0);
        return 1;
    }
    if (inplace) {
        if (fsops_write(io, path, g_out, sd_strlen(g_out)) < 0) { err2(err, args[file], "ecriture impossible"); return 1; }
        return 0;
    }
    out(g_out);
    return 0;
}
