/* shell_split.c - Lot 155: split and tsort (see shell_split.h). */
#include "shell_split.h"
#include <stddef.h>

static int sp_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static int sp_strlen(const char *s) { int n = 0; while (s[n]) n++; return n; }

int shsp_lookup(const char *name) {
    if (!name) return -1;
    if (!sp_strcmp(name, "split")) return SHSP_SPLIT;
    if (!sp_strcmp(name, "tsort")) return SHSP_TSORT;
    return -1;
}

static void msg3(shsp_out_fn err, const char *cmd, const char *a, const char *m) {
    char t[224];
    int k = 0, j = 0;
    while (cmd[j] && k < 20) t[k++] = cmd[j++];
    t[k++] = ':'; t[k++] = ' ';
    j = 0;
    while (a[j] && k < 150) t[k++] = a[j++];
    if (m) { t[k++] = ':'; t[k++] = ' '; j = 0; while (m[j] && k < 222) t[k++] = m[j++]; }
    t[k] = 0;
    err(t);
}

static int parse_count(const char *s, long *v) {
    long r = 0;
    int any = 0;
    while (*s >= '0' && *s <= '9') { r = r * 10 + (*s++ - '0'); any = 1; if (r > 1048576L) return -1; }
    if (*s == 'k' || *s == 'K') { r *= 1024; s++; }
    if (!any || *s || r < 1) return -1;
    *v = r;
    return 0;
}

/* ---- tsort: Kahn's algorithm, ties broken by first appearance ---- */
static char g_name[SHSP_NODES_MAX][64];
static int g_nnodes;
static int g_from[SHSP_EDGES_MAX], g_to[SHSP_EDGES_MAX];
static int g_nedges;
static int g_indeg[SHSP_NODES_MAX];
static unsigned char g_done[SHSP_NODES_MAX];

static int node_of(const char *s, int len) {
    int i, k;
    for (i = 0; i < g_nnodes; i++) {
        for (k = 0; k < len && g_name[i][k] == s[k]; k++) {}
        if (k == len && !g_name[i][len]) return i;
    }
    if (g_nnodes >= SHSP_NODES_MAX || len > 63) return -1;
    for (k = 0; k < len; k++) g_name[g_nnodes][k] = s[k];
    g_name[g_nnodes][len] = 0;
    return g_nnodes++;
}

typedef struct { char *p; int cap, len, over; } sb_t;
static void sput(sb_t *b, const char *s) {
    while (*s) {
        if (b->len >= b->cap - 1) { b->over = 1; return; }
        b->p[b->len++] = *s++;
    }
    b->p[b->len] = 0;
}

int shsp_tsort(const char *text, int n, char *out, int cap, const char **msg) {
    int i = 0, pending = -1, emitted = 0, cycle = 0;
    sb_t b;
    b.p = out; b.cap = cap; b.len = 0; b.over = 0;
    if (cap > 0) out[0] = 0;
    *msg = 0;
    g_nnodes = 0;
    g_nedges = 0;
    while (i < n) {
        int st, id;
        while (i < n && (text[i] == ' ' || text[i] == '\t' || text[i] == '\n' || text[i] == '\r')) i++;
        if (i >= n) break;
        st = i;
        while (i < n && text[i] != ' ' && text[i] != '\t' && text[i] != '\n' && text[i] != '\r') i++;
        id = node_of(text + st, i - st);
        if (id < 0) { *msg = "trop de noms (256) ou nom trop long (63)"; return -1; }
        if (pending < 0) pending = id;
        else {
            if (pending != id) {
                if (g_nedges >= SHSP_EDGES_MAX) { *msg = "trop de paires (1024)"; return -1; }
                g_from[g_nedges] = pending;
                g_to[g_nedges] = id;
                g_nedges++;
            }
            pending = -1;
        }
    }
    if (pending >= 0) { *msg = "nombre impair de noms"; return -1; }
    for (i = 0; i < g_nnodes; i++) { g_indeg[i] = 0; g_done[i] = 0; }
    for (i = 0; i < g_nedges; i++) g_indeg[g_to[i]]++;
    while (emitted < g_nnodes) {
        int pick = -1, e;
        for (i = 0; i < g_nnodes; i++) if (!g_done[i] && g_indeg[i] == 0) { pick = i; break; }
        if (pick < 0) {
            /* cycle: break it at the first remaining name, as tsort reports
             * the loop and still prints every name once */
            cycle = 1;
            for (i = 0; i < g_nnodes; i++) if (!g_done[i]) { pick = i; break; }
        }
        g_done[pick] = 1;
        emitted++;
        sput(&b, g_name[pick]);
        sput(&b, "\n");
        for (e = 0; e < g_nedges; e++) if (g_from[e] == pick && !g_done[g_to[e]] && g_indeg[g_to[e]] > 0) g_indeg[g_to[e]]--;
    }
    if (b.over) { *msg = "sortie trop longue"; return -1; }
    return cycle;
}

static char g_in[FSOPS_FILE_MAX + 1];
static char g_tout[16384];

static int run_split(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shsp_out_fn out, shsp_out_fn err) {
    long lines = 1000, bytes = 0;
    int i, file = -1, prefix = -1, n, pos = 0, piece = 0;
    char path[FSOPS_PATH_MAX], base[FSOPS_PATH_MAX];
    for (i = 0; i < argc; i++) {
        if (!sp_strcmp(args[i], "-l") || !sp_strcmp(args[i], "-b")) {
            long v;
            if (i + 1 >= argc || parse_count(args[i + 1], &v) < 0) { msg3(err, "split", args[i], "nombre positif attendu"); return 1; }
            if (args[i][1] == 'l') { lines = v; bytes = 0; } else bytes = v;
            i++;
        } else if (args[i][0] == '-' && args[i][1]) { msg3(err, "split", args[i], "option inconnue"); return 1; }
        else if (file < 0) file = i;
        else if (prefix < 0) prefix = i;
        else { msg3(err, "split", args[i], "argument en trop"); return 1; }
    }
    if (file < 0) { msg3(err, "split", "fichier manquant", 0); return 1; }
    fsops_resolve(cwd, args[file], path, FSOPS_PATH_MAX);
    n = fsops_read(io, path, g_in, FSOPS_FILE_MAX);
    if (n < 0) { msg3(err, "split", args[file], "introuvable"); return 1; }
    if (prefix >= 0 && (!args[prefix][0] || sp_strlen(args[prefix]) > 100)) { msg3(err, "split", "prefixe invalide", 0); return 1; }
    fsops_resolve(cwd, prefix >= 0 ? args[prefix] : "x", base, FSOPS_PATH_MAX);
    {
        /* count the pieces first: nothing is written when they exceed zz */
        int p = 0, cnt = 0;
        while (p < n) {
            if (bytes) p += (int)bytes;
            else { long l = 0; while (p < n && l < lines) { if (g_in[p] == '\n') l++; p++; } }
            cnt++;
        }
        if (cnt > SHSP_PIECES_MAX) { msg3(err, "split", args[file], "plus de 676 morceaux (aa..zz)"); return 1; }
    }
    while (pos < n) {
        int end = pos, L = sp_strlen(base);
        char name[FSOPS_PATH_MAX];
        if (bytes) { end = pos + (int)bytes; if (end > n) end = n; }
        else { long l = 0; while (end < n && l < lines) { if (g_in[end] == '\n') l++; end++; } }
        for (i = 0; i < L && i < FSOPS_PATH_MAX - 3; i++) name[i] = base[i];
        name[i++] = (char)('a' + piece / 26);
        name[i++] = (char)('a' + piece % 26);
        name[i] = 0;
        if (fsops_write(io, name, g_in + pos, end - pos) < 0) { msg3(err, "split", name, "ecriture impossible"); return 1; }
        piece++;
        pos = end;
    }
    {
        char t[64];
        int k = 0, v = piece, d[8], nd = 0;
        const char *pre = "split: ";
        while (pre[k]) { t[k] = pre[k]; k++; }
        do { d[nd++] = v % 10; v /= 10; } while (v);
        while (nd) t[k++] = (char)('0' + d[--nd]);
        pre = " morceau(x)\n";
        for (i = 0; pre[i]; i++) t[k++] = pre[i];
        t[k] = 0;
        out(t);
    }
    return 0;
}

int shsp_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             shsp_out_fn out, shsp_out_fn err) {
    if (prog == SHSP_SPLIT) return run_split(io, cwd, args, argc, out, err);
    if (prog == SHSP_TSORT) {
        char path[FSOPS_PATH_MAX];
        const char *msg;
        int n, rc;
        if (argc != 1) { msg3(err, "tsort", "un fichier attendu", 0); return 1; }
        fsops_resolve(cwd, args[0], path, FSOPS_PATH_MAX);
        n = fsops_read(io, path, g_in, FSOPS_FILE_MAX);
        if (n < 0) { msg3(err, "tsort", args[0], "introuvable"); return 1; }
        rc = shsp_tsort(g_in, n, g_tout, sizeof(g_tout), &msg);
        if (rc < 0) { msg3(err, "tsort", args[0], msg); return 1; }
        out(g_tout);
        if (rc) { msg3(err, "tsort", args[0], "cycle detecte"); return 1; }
        return 0;
    }
    return 1;
}
