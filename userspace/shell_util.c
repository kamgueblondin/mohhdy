/* shell_util.c - pure helpers of the guest shell (see shell_util.h). */
#include "shell_util.h"

int shell_parse_line(const char *input, char *command, int cmd_max,
                     char args[][SHELL_ARG_MAX_LEN], int max_args,
                     int *arg_count, int *truncated) {
    int i = 0, cmd_len = 0, char_idx = 0, in_word = 0, in_quotes = 0, cut = 0;
    *arg_count = 0;
    if (cmd_max > 0) command[0] = '\0';
    if (!input) {
        if (truncated) *truncated = 0;
        return 0;
    }
    while (input[i] == ' ' || input[i] == '\t') i++;
    while (input[i] != '\0' && input[i] != ' ' && input[i] != '\t') {
        if (cmd_len < cmd_max - 1) command[cmd_len++] = input[i];
        else cut |= SHELL_PARSE_COMMAND_CUT;
        i++;
    }
    if (cmd_max > 0) command[cmd_len] = '\0';
    for (; input[i] != '\0'; i++) {
        char c = input[i];
        /* Same rules as the historical parser: a blank ends a word outside
         * quotes and is skipped inside quotes; a quote starts a word. */
        if (c == ' ' || c == '\t') {
            if (in_word && !in_quotes) {
                args[*arg_count][char_idx] = '\0';
                (*arg_count)++;
                in_word = 0;
                char_idx = 0;
            }
            continue;
        }
        if (!in_word) {
            if (*arg_count >= max_args) {
                cut |= SHELL_PARSE_WORDS_DROPPED;
                break;
            }
            in_word = 1;
            char_idx = 0;
        }
        if (c == '"') {
            in_quotes = !in_quotes;
            continue;
        }
        if (char_idx < SHELL_ARG_MAX_LEN - 1) args[*arg_count][char_idx++] = c;
        else cut |= SHELL_PARSE_WORD_CUT;
    }
    if (in_word) {
        args[*arg_count][char_idx] = '\0';
        (*arg_count)++;
    }
    if (truncated) *truncated = cut;
    return cmd_len > 0 ? 1 : 0;
}

/* Lot 156: one word of a POSIX-quoted line from in[*pos]; 0 at the end */
static int posix_word(const char *in, int *pos, char *out, int max, int *cut, int *open) {
    int i = *pos, k = 0, have = 0;
    char q = 0;
    while (in[i] == ' ' || in[i] == '\t') i++;
    if (!in[i]) { *pos = i; return 0; }
    for (; in[i]; i++) {
        char c = in[i];
        if (!q && (c == ' ' || c == '\t')) break;
        if (!q && (c == '\'' || c == '"')) { q = c; have = 1; continue; }
        if (q && c == q) { q = 0; continue; }
        if (q == '"' && c == '\\' && (in[i + 1] == '"' || in[i + 1] == '\\' || in[i + 1] == '$' || in[i + 1] == '`')) c = in[++i];
        else if (!q && c == '\\' && in[i + 1]) c = in[++i];
        have = 1;
        if (k < max - 1) out[k++] = c;
        else *cut |= SHELL_PARSE_WORD_CUT;
    }
    if (q) *open = 1;
    out[k] = 0;
    *pos = i;
    return have;
}

int shell_parse_line_posix(const char *input, char *command, int cmd_max,
                           char args[][SHELL_ARG_MAX_LEN], int max_args,
                           int *arg_count, int *truncated) {
    int pos = 0, cut = 0, open = 0, got;
    char first[SHELL_ARG_MAX_LEN];
    *arg_count = 0;
    if (cmd_max > 0) command[0] = 0;
    if (!input) { if (truncated) *truncated = 0; return 0; }
    got = posix_word(input, &pos, first, SHELL_ARG_MAX_LEN, &cut, &open);
    if (!got) { if (truncated) *truncated = 0; return 0; }
    {
        int k;
        for (k = 0; first[k] && k < cmd_max - 1; k++) command[k] = first[k];
        if (first[k]) cut |= SHELL_PARSE_COMMAND_CUT;
        if (cmd_max > 0) command[k] = 0;
    }
    for (;;) {
        char w[SHELL_ARG_MAX_LEN];
        int k;
        if (!posix_word(input, &pos, w, SHELL_ARG_MAX_LEN, &cut, &open)) break;
        if (*arg_count >= max_args) { cut |= SHELL_PARSE_WORDS_DROPPED; break; }
        for (k = 0; w[k]; k++) args[*arg_count][k] = w[k];
        args[*arg_count][k] = 0;
        (*arg_count)++;
    }
    if (open) cut |= SHELL_PARSE_OPEN_QUOTE;
    if (truncated) *truncated = cut;
    return command[0] ? 1 : 0;
}

int shell_posix_quoting(const char *c) {
    static const char *const k_cmds[] = { "awk", "sed", "printf", "tr", "cut", "column", "join", "numfmt",
                                          "expr", "calc", "grep", "find", "split", "paste", "seq", "od", "xargs", "csplit", "jq", "csv", "envsubst", "colrm", "sponge", "semver", "ini", "diff3", "diffstat", "cronexpr", "urlparse", 0 };
    int i, j;
    if (!c) return 0;
    for (i = 0; k_cmds[i]; i++) {
        for (j = 0; k_cmds[i][j] && c[j] == k_cmds[i][j]; j++) {}
        if (!k_cmds[i][j] && !c[j]) return 1;
    }
    return 0;
}

void shell_ai_latency(uint32_t ticks, uint32_t hz, uint32_t tokens,
                      uint32_t *total_ms, uint32_t *per_token_ms) {
    uint32_t ms;
    if (hz == 0) hz = 100U;
    /* ticks * 1000 / hz without overflowing 32 bits for long runs. */
    ms = (ticks / hz) * 1000U + ((ticks % hz) * 1000U) / hz;
    if (total_ms) *total_ms = ms;
    if (per_token_ms) *per_token_ms = tokens ? ms / tokens : 0U;
}

/* Lot 157 (see shell_util.h) */
static int qu_word_is(const char *in, const char *w) {
    int k;
    for (k = 0; w[k]; k++) if (in[k] != w[k]) return 0;
    return in[k] == 0 || in[k] == ' ' || in[k] == '\t' || in[k] == '?' || in[k] == ',';
}

int shell_is_question(const char *in, int first_is_command) {
    static const char *const k_open[] = { "comment", "pourquoi", "qu'est-ce", "explain", "what", "how", "why", 0 };
    int i, k;
    if (!in) return 0;
    while (*in == ' ' || *in == '\t') in++;
    if (!*in || first_is_command) return 0;
    for (k = 0; k_open[k]; k++) if (qu_word_is(in, k_open[k])) return 1;
    i = 0;
    while (in[i]) {
        int start, end, j, url = 0;
        while (in[i] == ' ' || in[i] == '\t') i++;
        start = i;
        while (in[i] && in[i] != ' ' && in[i] != '\t') i++;
        end = i;
        for (j = start; j + 2 < end; j++)
            if (in[j] == ':' && in[j + 1] == '/' && in[j + 2] == '/') { url = 1; break; }
        if (url) continue;
        /* a question mark ends the word (trailing ? ! . ) are allowed) */
        for (j = start; j < end; j++) {
            if (in[j] != '?') continue;
            {
                int q = j + 1;
                while (q < end && (in[q] == '?' || in[q] == '!' || in[q] == '.' || in[q] == ')' || in[q] == '"')) q++;
                if (q == end) return 1;
            }
        }
    }
    return 0;
}

int shell_spawn_argv(const char *prog, char args[][SHELL_ARG_MAX_LEN], int n, char **out, int max_out) {
    int k, total = 0, len;
    if (!prog || !out || n < 0 || max_out < 2 || (n > 0 && !args)) return -1;
    if (n + 2 > max_out || n + 1 > 16) return -1;
    for (len = 0; prog[len]; len++) {}
    if (len > 255) return -1;
    total = len + 1;
    out[0] = (char *)prog;
    for (k = 0; k < n; k++) {
        for (len = 0; len < SHELL_ARG_MAX_LEN && args[k][len]; len++) {}
        if (len >= SHELL_ARG_MAX_LEN) return -1;   /* not terminated */
        total += len + 1;
        out[k + 1] = args[k];
    }
    if (total >= 1024) return -1;
    out[n + 1] = 0;
    return n + 1;
}
