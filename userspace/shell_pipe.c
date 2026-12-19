/* Lot 156: shell pipelines and tee (see shell_pipe.h). */
#include "shell_pipe.h"
#include "shell_util.h"

#define BQ 96   /* the backquote character */

static int pp_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static int pp_strlen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int is_blank(char c) { return c == ' ' || c == '\t'; }

/* walks the line with the quoting rules of shell_parse_line_posix: single
 * quotes take everything, double quotes take the escapes of a double
 * quote, a dollar, a backslash and a backquote, a backslash outside
 * quotes makes the next character literal. Records the offsets of the
 * unquoted | signs; returns 1 when a quote stays open, 2 on an unquoted
 * ||, else 0. */
typedef struct { int at[SHPIPE_STAGES_MAX + 1]; int n; int over; } cuts_t;
static int scan(const char *s, cuts_t *c) {
    int i = 0, q = 0;
    c->n = 0; c->over = 0;
    while (s[i]) {
        char ch = s[i];
        if (q == '\'') { if (ch == '\'') q = 0; i++; continue; }
        if (q == '"') {
            char nx = s[i + 1];
            if (ch == '\\' && nx && (nx == '"' || nx == '\\' || nx == '$' || nx == BQ)) { i += 2; continue; }
            if (ch == '"') q = 0;
            i++;
            continue;
        }
        if (ch == '\\') { i += s[i + 1] ? 2 : 1; continue; }
        if (ch == '\'' || ch == '"') { q = ch; i++; continue; }
        if (ch == '|') {
            if (s[i + 1] == '|') return 2;
            if (c->n < SHPIPE_STAGES_MAX) c->at[c->n++] = i;
            else c->over = 1;
        }
        i++;
    }
    return q ? 1 : 0;
}

int shpipe_has_pipe(const char *line) {
    cuts_t c;
    if (!line) return 0;
    if (scan(line, &c) == 2) return 0;
    return c.n > 0 || c.over;
}

int shpipe_split(const char *line, char stages[][SHPIPE_LINE_MAX], int max, int *n) {
    cuts_t c;
    int r, k, from = 0;
    *n = 0;
    r = scan(line, &c);
    if (r == 1) return SHPIPE_E_QUOTE;
    if (r == 2) return SHPIPE_E_OR;
    if (c.over || c.n + 1 > max) return SHPIPE_E_MANY;
    c.at[c.n] = pp_strlen(line);
    for (k = 0; k <= c.n; k++) {
        int a = from, b = c.at[k], j = 0;
        while (a < b && is_blank(line[a])) a++;
        while (b > a && is_blank(line[b - 1])) b--;
        if (a == b) return SHPIPE_E_EMPTY;
        if (b - a >= SHPIPE_LINE_MAX) return SHPIPE_E_LONG;
        for (; a < b; a++) stages[k][j++] = line[a];
        stages[k][j] = 0;
        from = c.at[k] + 1;
    }
    *n = c.n + 1;
    return 0;
}

const char *shpipe_strerror(int e) {
    switch (e) {
    case SHPIPE_E_EMPTY: return "commande vide dans le pipeline";
    case SHPIPE_E_MANY: return "pipeline trop long (8 commandes au plus)";
    case SHPIPE_E_LONG: return "commande trop longue dans le pipeline";
    case SHPIPE_E_QUOTE: return "guillemet non ferme";
    case SHPIPE_E_OR: return "|| non disponible";
    default: return "erreur de pipeline";
    }
}

static char g_pw_args[16][128];

void shpipe_first_word(const char *stage, char *out, int max) {
    int argc = 0, cut = 0;
    (void)shell_parse_line_posix(stage, out, max, g_pw_args, 16, &argc, &cut);
}

/* filters and their input file: need = positional words before the file,
 * vals = the options that take the next word as their value */
typedef struct { const char *name; int need; const char *vals; } filt_t;
static const filt_t k_filters[] = {
    { "cat", 0, "" }, { "wc", 0, "" }, { "sort", 0, "" }, { "uniq", 0, "-f -s -w" },
    { "head", 0, "-n" }, { "tail", 0, "-n" }, { "nl", 0, "-b -n -w -s -v -i" }, { "tac", 0, "-s" },
    { "rev", 0, "" }, { "fold", 0, "-w" }, { "cut", 0, "-d -f -c" },
    { "grep", 1, "" }, { "awk", 1, "-F" }, { "sed", 1, "" },
    { "md5sum", 0, "" }, { "sha1sum", 0, "" }, { "sha256sum", 0, "" }, { "sha512sum", 0, "" },
    { "sha384sum", 0, "" }, { "b2sum", 0, "" }, { "cksum", 0, "" }, { "crc32", 0, "" },
    { "base64", 0, "" }, { "base32", 0, "-w" }, { "xxd", 0, "-s -l" }, { "od", 0, "" },
    { "strings", 0, "" }, { "bc", 0, "" }, { "expand", 0, "-t" }, { "unexpand", 0, "-t" }, { "column", 0, "-s" }, { "paste", 0, "-d" },
};

/* 1 when opt is one of the blank-separated words of vals */
static int in_vals(const char *opt, const char *vals) {
    while (*vals) {
        int k = 0;
        while (vals[k] && vals[k] != ' ' && opt[k] == vals[k]) k++;
        if ((vals[k] == ' ' || !vals[k]) && !opt[k]) return 1;
        while (*vals && *vals != ' ') vals++;
        while (*vals == ' ') vals++;
    }
    return 0;
}

int shpipe_wants_input(const char *stage) {
    char cmd[64];
    int argc = 0, cut = 0, i, pos = 0, del = 0, sq = 0;
    unsigned f;
    (void)shell_parse_line_posix(stage, cmd, (int)sizeof(cmd), g_pw_args, 16, &argc, &cut);
    if (cut & (SHELL_PARSE_OPEN_QUOTE | SHELL_PARSE_WORDS_DROPPED)) return 0;
    for (i = 0; i < argc; i++)
        if (!pp_strcmp(g_pw_args[i], SHPIPE_STDIN) || !pp_strcmp(g_pw_args[i], "-")) return 0;
    if (!pp_strcmp(cmd, "tr")) {
        /* tr [-d] [-s] SET1 [SET2] FILE: the sets come first */
        for (i = 0; i < argc; i++) {
            if (!pp_strcmp(g_pw_args[i], "-d")) del = 1;
            else if (!pp_strcmp(g_pw_args[i], "-s")) sq = 1;
            else pos++;
        }
        return pos == 2 || (pos == 1 && (del || sq));
    }
    for (f = 0; f < sizeof(k_filters) / sizeof(k_filters[0]); f++) {
        if (pp_strcmp(cmd, k_filters[f].name)) continue;
        for (i = 0; i < argc; i++) {
            const char *a = g_pw_args[i];
            if (a[0] == '-' && a[1]) { if (in_vals(a, k_filters[f].vals)) i++; continue; }
            pos++;
        }
        return pos == k_filters[f].need;
    }
    return 0;
}

static void msg3(shpipe_out_fn err, const char *a, const char *m) {
    char t[200];
    int k = 0, j;
    const char *p = "tee: ";
    for (j = 0; p[j]; j++) t[k++] = p[j];
    for (j = 0; a[j] && k < 150; j++) t[k++] = a[j];
    if (m) { t[k++] = ':'; t[k++] = ' '; for (j = 0; m[j] && k < 196; j++) t[k++] = m[j]; }
    t[k] = 0;
    err(t);
}

static char g_tee[FSOPS_FILE_MAX + 1];

int shpipe_tee(const fsops_io_t *io, const char *cwd, char args[][128], int argc,
               const char *in, int n, shpipe_out_fn out, shpipe_out_fn err) {
    int i, app = 0, nf = 0, rc = 0;
    for (i = 0; i < argc; i++) {
        if (!pp_strcmp(args[i], "-a")) app = 1;
        else if (args[i][0] == '-' && args[i][1]) { msg3(err, args[i], "option inconnue"); return 1; }
        else nf++;
    }
    if (!in) { msg3(err, "entree standard absente", "utiliser un pipeline (cmd | tee FICHIER)"); return 1; }
    if (nf > SHPIPE_TEE_FILES) { msg3(err, "trop de fichiers (borne 4)", 0); return 1; }
    for (i = 0; i < argc; i++) {
        char path[FSOPS_PATH_MAX];
        int w;
        if (args[i][0] == '-' && args[i][1]) continue;
        fsops_resolve(cwd, args[i], path, FSOPS_PATH_MAX);
        if (app) {
            int old = fsops_read(io, path, g_tee, FSOPS_FILE_MAX), k;
            if (old < 0) old = 0;
            if (old + n > FSOPS_FILE_MAX) { msg3(err, args[i], "fichier trop grand"); rc = 1; continue; }
            for (k = 0; k < n; k++) g_tee[old + k] = in[k];
            w = fsops_write(io, path, g_tee, old + n);
        } else {
            if (n > FSOPS_FILE_MAX) { msg3(err, args[i], "fichier trop grand"); rc = 1; continue; }
            w = fsops_write(io, path, in, n);
        }
        if (w < 0) { msg3(err, args[i], "ecriture impossible"); rc = 1; }
    }
    if (n > 0) out(in);
    return rc;
}
