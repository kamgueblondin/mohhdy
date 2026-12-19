/* userspace/shell_redir.c - Lot 158: POSIX shell I/O redirections.
 * Freestanding C, no heap, no libc. */
#include "shell_redir.h"

static int sr_len(const char *s) {
    int n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static void sr_copy(char *dst, int cap, const char *src) {
    int i = 0;
    if (!dst || cap <= 0) return;
    if (!src) { dst[0] = 0; return; }
    while (src[i] && i + 1 < cap) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void sr_cat(char *dst, int cap, const char *src) {
    int d = sr_len(dst), i = 0;
    if (!dst || cap <= 0 || !src) return;
    while (src[i] && d + 1 < cap) dst[d++] = src[i++];
    dst[d] = 0;
}

static int sr_is_space(char c) {
    return c == ' ' || c == '\t';
}

static int sr_is_op_stop(char c) {
    return c == 0 || sr_is_space(c) || c == '<' || c == '>' || c == '|' || c == ';' || c == '&';
}

const char *shredir_strerror(int rc) {
    switch (rc) {
    case SHREDIR_OK:       return "ok";
    case SHREDIR_E_SYNTAX: return "redirection: syntaxe invalide";
    case SHREDIR_E_MANY:   return "redirection: trop de redirections";
    case SHREDIR_E_LONG:   return "redirection: cible ou commande trop longue";
    case SHREDIR_E_QUOTE:  return "redirection: guillemet non ferme";
    case SHREDIR_E_IO:     return "redirection: erreur entree/sortie";
    default:               return "redirection: erreur";
    }
}

int shredir_has_redir(const char *line) {
    int i = 0, sq = 0, dq = 0;
    if (!line) return 0;
    while (line[i]) {
        char c = line[i];
        if (!dq && c == '\'') { sq = !sq; i++; continue; }
        if (!sq && c == '"') { dq = !dq; i++; continue; }
        if (!sq && c == '\\' && line[i + 1]) { i += 2; continue; }
        if (!sq && !dq) {
            if (c == '>' || c == '<') return 1;
            if (c == '&' && line[i + 1] == '>') return 1;
        }
        i++;
    }
    return 0;
}

static int parse_word(const char *s, int *pos, char *out, int cap) {
    int i = *pos;
    int k = 0;
    int sq = 0, dq = 0;
    int any = 0;
    while (sr_is_space(s[i])) i++;
    if (!s[i] || (!sq && !dq && (s[i] == '<' || s[i] == '>' || s[i] == '|' || s[i] == ';')))
        return SHREDIR_E_SYNTAX;
    while (s[i]) {
        char c = s[i];
        if (!sq && !dq && sr_is_op_stop(c)) break;
        any = 1;
        if (!dq && c == '\'') { sq = !sq; i++; continue; }
        if (!sq && c == '"') { dq = !dq; i++; continue; }
        if (!sq && c == '\\' && s[i + 1]) {
            i++;
            c = s[i];
        }
        if (k + 1 >= cap) return SHREDIR_E_LONG;
        out[k++] = c;
        i++;
    }
    if (sq || dq) return SHREDIR_E_QUOTE;
    if (!any) return SHREDIR_E_SYNTAX;
    out[k] = 0;
    *pos = i;
    return SHREDIR_OK;
}

static void reset_spec(shredir_spec_t *spec) {
    int i;
    spec->cmd[0] = 0;
    spec->count = 0;
    spec->has_stdout = 0;
    spec->has_stderr = 0;
    spec->has_stdin = 0;
    spec->merge_err = 0;
    for (i = 0; i < SHREDIR_MAX; i++) {
        spec->items[i].kind = SHREDIR_NONE;
        spec->items[i].target[0] = 0;
    }
}

int shredir_parse(const char *line, shredir_spec_t *spec) {
    int i = 0, clen = 0;
    int sq = 0, dq = 0;
    if (!line || !spec) return SHREDIR_E_SYNTAX;
    reset_spec(spec);

    while (line[i]) {
        char c = line[i];

        if (!dq && c == '\'') {
            sq = !sq;
            if (clen + 1 >= SHREDIR_CMD_MAX) return SHREDIR_E_LONG;
            spec->cmd[clen++] = c;
            i++;
            continue;
        }
        if (!sq && c == '"') {
            dq = !dq;
            if (clen + 1 >= SHREDIR_CMD_MAX) return SHREDIR_E_LONG;
            spec->cmd[clen++] = c;
            i++;
            continue;
        }
        if (!sq && c == '\\' && line[i + 1]) {
            if (clen + 2 >= SHREDIR_CMD_MAX) return SHREDIR_E_LONG;
            spec->cmd[clen++] = line[i++];
            spec->cmd[clen++] = line[i++];
            continue;
        }

        if (!sq && !dq) {
            shredir_kind_t kind = SHREDIR_NONE;
            int consume = 0;
            int at_word_start = (i == 0 || sr_is_space(line[i - 1]));

            /* Check fd-prefixed redirections at word start: 0<, 1>, 1>>, 2>, 2>>, 2>&1 */
            if (at_word_start && c == '2' && line[i + 1] == '>') {
                if (line[i + 2] == '&' && line[i + 3] == '1' && sr_is_op_stop(line[i + 4])) {
                    kind = SHREDIR_ERR_TO_OUT;
                    consume = 4;
                } else if (line[i + 2] == '>') {
                    kind = SHREDIR_ERR_APPEND;
                    consume = 3;
                } else {
                    kind = SHREDIR_ERR_TRUNC;
                    consume = 2;
                }
            } else if (at_word_start && c == '1' && line[i + 1] == '>') {
                if (line[i + 2] == '>') { kind = SHREDIR_OUT_APPEND; consume = 3; }
                else { kind = SHREDIR_OUT_TRUNC; consume = 2; }
            } else if (at_word_start && c == '0' && line[i + 1] == '<') {
                if (line[i + 2] == '<' && line[i + 3] == '<') { kind = SHREDIR_HERESTRING; consume = 4; }
                else { kind = SHREDIR_IN_FILE; consume = 2; }
            } else if (c == '&' && line[i + 1] == '>') {
                if (line[i + 2] == '>') { kind = SHREDIR_BOTH_APPEND; consume = 3; }
                else { kind = SHREDIR_BOTH_TRUNC; consume = 2; }
            } else if (c == '>') {
                if (line[i + 1] == '>') { kind = SHREDIR_OUT_APPEND; consume = 2; }
                else { kind = SHREDIR_OUT_TRUNC; consume = 1; }
            } else if (c == '<') {
                if (line[i + 1] == '<' && line[i + 2] == '<') { kind = SHREDIR_HERESTRING; consume = 3; }
                else { kind = SHREDIR_IN_FILE; consume = 1; }
            }

            if (kind != SHREDIR_NONE) {
                shredir_item_t *it;
                if (spec->count >= SHREDIR_MAX) return SHREDIR_E_MANY;
                it = &spec->items[spec->count];
                it->kind = kind;
                it->target[0] = 0;
                i += consume;
                if (kind != SHREDIR_ERR_TO_OUT) {
                    int wrc = parse_word(line, &i, it->target, SHREDIR_PATH_MAX);
                    if (wrc != SHREDIR_OK) return wrc;
                }
                if (kind == SHREDIR_OUT_TRUNC || kind == SHREDIR_OUT_APPEND) spec->has_stdout = 1;
                else if (kind == SHREDIR_ERR_TRUNC || kind == SHREDIR_ERR_APPEND) spec->has_stderr = 1;
                else if (kind == SHREDIR_BOTH_TRUNC || kind == SHREDIR_BOTH_APPEND) {
                    spec->has_stdout = 1;
                    spec->has_stderr = 1;
                    spec->merge_err = 1;
                } else if (kind == SHREDIR_ERR_TO_OUT) {
                    spec->merge_err = 1;
                } else if (kind == SHREDIR_IN_FILE || kind == SHREDIR_HERESTRING) {
                    spec->has_stdin = 1;
                }
                spec->count++;
                /* Keep single space separator if command continues */
                if (clen > 0 && !sr_is_space(spec->cmd[clen - 1])) {
                    if (clen + 1 >= SHREDIR_CMD_MAX) return SHREDIR_E_LONG;
                    spec->cmd[clen++] = ' ';
                }
                continue;
            }
        }

        if (clen + 1 >= SHREDIR_CMD_MAX) return SHREDIR_E_LONG;
        spec->cmd[clen++] = c;
        i++;
    }

    if (sq || dq) return SHREDIR_E_QUOTE;
    while (clen > 0 && sr_is_space(spec->cmd[clen - 1])) clen--;
    {
        int lead = 0;
        while (lead < clen && sr_is_space(spec->cmd[lead])) lead++;
        if (lead > 0) {
            int k;
            for (k = 0; k < clen - lead; k++) spec->cmd[k] = spec->cmd[k + lead];
            clen -= lead;
        }
    }
    spec->cmd[clen] = 0;
    if (clen == 0 && spec->count > 0) return SHREDIR_E_SYNTAX;
    return SHREDIR_OK;
}

static int resolve_path(const char *cwd, const char *target, char *out, int cap) {
    if (!target || !target[0]) return -1;
    if (target[0] == '/') {
        sr_copy(out, cap, target);
        return 0;
    }
    sr_copy(out, cap, (cwd && cwd[0]) ? cwd : "/");
    if (out[sr_len(out) - 1] != '/') sr_cat(out, cap, "/");
    sr_cat(out, cap, target);
    return 0;
}

int shredir_prepare_stdin(const fsops_io_t *io, const char *cwd,
                          const shredir_spec_t *spec,
                          char *in_buf, int in_cap, int *in_len,
                          char *err_msg, int err_cap) {
    int i, last_in = -1;
    if (in_len) *in_len = 0;
    if (in_buf && in_cap > 0) in_buf[0] = 0;
    if (err_msg && err_cap > 0) err_msg[0] = 0;
    if (!spec || !spec->has_stdin) return SHREDIR_OK;

    for (i = 0; i < spec->count; i++) {
        if (spec->items[i].kind == SHREDIR_IN_FILE || spec->items[i].kind == SHREDIR_HERESTRING)
            last_in = i;
    }
    if (last_in < 0) return SHREDIR_OK;

    if (spec->items[last_in].kind == SHREDIR_HERESTRING) {
        const char *w = spec->items[last_in].target;
        int n = sr_len(w);
        int k;
        if (n + 2 > in_cap) n = in_cap - 2;
        if (n < 0) n = 0;
        for (k = 0; k < n; k++) in_buf[k] = w[k];
        in_buf[n++] = '\n';
        in_buf[n] = 0;
        if (in_len) *in_len = n;
        return SHREDIR_OK;
    }

    if (!io || !io->readfile) {
        sr_copy(err_msg, err_cap, "redirection: lecteur indisponible");
        return SHREDIR_E_IO;
    }
    {
        char full[SHREDIR_PATH_MAX + 64];
        int n;
        resolve_path(cwd, spec->items[last_in].target, full, (int)sizeof(full));
        n = io->readfile(full, in_buf, in_cap - 1);
        if (n < 0) {
            sr_copy(err_msg, err_cap, "redirection: impossible de lire ");
            sr_cat(err_msg, err_cap, spec->items[last_in].target);
            return SHREDIR_E_IO;
        }
        in_buf[n] = 0;
        if (in_len) *in_len = n;
    }
    return SHREDIR_OK;
}

static int write_target(const fsops_io_t *io, const char *cwd,
                        const char *target, int append,
                        const char *data, int len,
                        char *err_msg, int err_cap) {
    char full[SHREDIR_PATH_MAX + 64];
    static char existing[SHREDIR_IN_MAX];
    int rc;
    if (!io || !io->writefile) {
        sr_copy(err_msg, err_cap, "redirection: ecriture indisponible");
        return SHREDIR_E_IO;
    }
    resolve_path(cwd, target, full, (int)sizeof(full));
    if (append && io->readfile) {
        int cur = io->readfile(full, existing, SHREDIR_IN_MAX - 1);
        int k;
        if (cur < 0) cur = 0;
        for (k = 0; k < len && cur < SHREDIR_IN_MAX - 1; k++) existing[cur++] = data[k];
        existing[cur] = 0;
        rc = io->writefile(full, existing, cur);
    } else {
        rc = io->writefile(full, data ? data : "", len > 0 ? len : 0);
    }
    if (rc < 0) {
        sr_copy(err_msg, err_cap, "redirection: impossible d'ecrire ");
        sr_cat(err_msg, err_cap, target);
        return SHREDIR_E_IO;
    }
    return SHREDIR_OK;
}

int shredir_apply_outputs(const fsops_io_t *io, const char *cwd,
                          const shredir_spec_t *spec,
                          const char *out_buf, int out_len,
                          const char *err_buf, int err_len,
                          char *err_msg, int err_cap) {
    int i;
    int last_out = -1, last_err = -1;
    static char merged[SHREDIR_IN_MAX];

    if (err_msg && err_cap > 0) err_msg[0] = 0;
    if (!spec) return SHREDIR_OK;

    for (i = 0; i < spec->count; i++) {
        shredir_kind_t k = spec->items[i].kind;
        if (k == SHREDIR_OUT_TRUNC || k == SHREDIR_OUT_APPEND ||
            k == SHREDIR_BOTH_TRUNC || k == SHREDIR_BOTH_APPEND) {
            /* Touch intermediate targets (POSIX creates/truncates earlier targets) */
            if (last_out >= 0) {
                int app = (spec->items[last_out].kind == SHREDIR_OUT_APPEND ||
                           spec->items[last_out].kind == SHREDIR_BOTH_APPEND);
                if (write_target(io, cwd, spec->items[last_out].target, app, "", 0, err_msg, err_cap) != SHREDIR_OK)
                    return SHREDIR_E_IO;
            }
            last_out = i;
            if (k == SHREDIR_BOTH_TRUNC || k == SHREDIR_BOTH_APPEND) last_err = i;
        } else if (k == SHREDIR_ERR_TRUNC || k == SHREDIR_ERR_APPEND) {
            if (last_err >= 0 && last_err != last_out) {
                int app = (spec->items[last_err].kind == SHREDIR_ERR_APPEND);
                if (write_target(io, cwd, spec->items[last_err].target, app, "", 0, err_msg, err_cap) != SHREDIR_OK)
                    return SHREDIR_E_IO;
            }
            last_err = i;
        }
    }

    if (last_out >= 0) {
        int app = (spec->items[last_out].kind == SHREDIR_OUT_APPEND ||
                   spec->items[last_out].kind == SHREDIR_BOTH_APPEND);
        const char *payload = out_buf ? out_buf : "";
        int plen = out_len > 0 ? out_len : 0;
        if (spec->merge_err && err_buf && err_len > 0) {
            int m = 0, k;
            for (k = 0; k < plen && m < SHREDIR_IN_MAX - 1; k++) merged[m++] = payload[k];
            for (k = 0; k < err_len && m < SHREDIR_IN_MAX - 1; k++) merged[m++] = err_buf[k];
            merged[m] = 0;
            payload = merged;
            plen = m;
        }
        if (write_target(io, cwd, spec->items[last_out].target, app, payload, plen, err_msg, err_cap) != SHREDIR_OK)
            return SHREDIR_E_IO;
    }

    if (last_err >= 0 && last_err != last_out) {
        int app = (spec->items[last_err].kind == SHREDIR_ERR_APPEND);
        if (write_target(io, cwd, spec->items[last_err].target, app,
                         err_buf ? err_buf : "", err_len > 0 ? err_len : 0, err_msg, err_cap) != SHREDIR_OK)
            return SHREDIR_E_IO;
    }

    return SHREDIR_OK;
}
