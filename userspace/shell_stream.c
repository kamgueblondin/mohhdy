/* userspace/shell_stream.c - Lot 158: concurrent Ring 3 ELF streaming
 * pipeline planner and coordinator. Freestanding C, no heap, no libc. */
#include "shell_stream.h"

int shstream_find_run(const int *is_elf, int n, int from, int *run_start, int *run_end) {
    int i;
    if (!is_elf || n <= 1 || from < 0) return 0;
    for (i = from; i < n; i++) {
        if (is_elf[i]) {
            int j = i;
            while (j + 1 < n && is_elf[j + 1]) j++;
            if (j > i) {
                if (run_start) *run_start = i;
                if (run_end) *run_end = j;
                return 1;
            }
            i = j;
        }
    }
    return 0;
}

int shstream_parse_argv(const char *line, char argv_buf[][SHSTREAM_ARG_LEN], int max_argv) {
    int argc = 0;
    int i = 0;
    if (!line || !argv_buf || max_argv <= 0) return -1;
    while (line[i]) {
        int k = 0;
        int sq = 0, dq = 0;
        int had_token = 0;
        while (line[i] == ' ' || line[i] == '\t') i++;
        if (!line[i]) break;
        if (argc >= max_argv) return -1;
        while (line[i]) {
            char c = line[i];
            if (!sq && !dq && (c == ' ' || c == '\t')) break;
            had_token = 1;
            if (!dq && c == '\'') { sq = !sq; i++; continue; }
            if (!sq && c == '"') { dq = !dq; i++; continue; }
            if (!sq && c == '\\' && line[i + 1]) {
                i++;
                c = line[i];
            }
            if (k + 1 >= SHSTREAM_ARG_LEN) return -1;
            argv_buf[argc][k++] = c;
            i++;
        }
        if (sq || dq) return -1;
        if (had_token) {
            argv_buf[argc][k] = 0;
            argc++;
        }
    }
    return argc;
}

static void zero_stats(shstream_stats_t *st) {
    if (!st) return;
    st->stages = 0;
    st->pipes_created = 0;
    st->bytes_in = 0U;
    st->bytes_out = 0U;
    st->yields = 0U;
    st->truncated = 0;
    st->spawn_failed = 0;
}

int shstream_run(const shstream_ops_t *ops, void *ctx,
                 char stages[][SHSTREAM_LINE_MAX], int count,
                 int has_in, const char *in_buf, int in_len,
                 char *cap_buf, int cap_max,
                 shstream_stats_t *stats) {
    int p_in = 0;
    int p_out = 0;
    int p_mid[SHSTREAM_MAX_STAGES];
    int i, rc = 0;
    int in_sent = 0;
    int in_closed = 0;
    int out_eof = 0;
    int cap_len = 0;
    char chunk[512];
    shstream_stats_t local_st;

    zero_stats(&local_st);
    for (i = 0; i < SHSTREAM_MAX_STAGES; i++) p_mid[i] = 0;
    if (cap_buf && cap_max > 0) cap_buf[0] = 0;

    if (!ops || !stages || count < 2 || count > SHSTREAM_MAX_STAGES) {
        if (stats) {
            stats->stages = 0; stats->pipes_created = 0; stats->bytes_in = 0U;
            stats->bytes_out = 0U; stats->yields = 0U; stats->truncated = 0;
            stats->spawn_failed = 0;
        }
        return -1;
    }
    if (in_len < 0) in_len = 0;
    local_st.stages = count;

    if (has_in) {
        p_in = ops->pipe_create(ctx);
        if (p_in <= 0) { rc = -2; goto cleanup; }
        local_st.pipes_created++;
    }
    for (i = 0; i < count - 1; i++) {
        p_mid[i] = ops->pipe_create(ctx);
        if (p_mid[i] <= 0) { rc = -2; goto cleanup; }
        local_st.pipes_created++;
    }
    p_out = ops->pipe_create(ctx);
    if (p_out <= 0) { rc = -2; goto cleanup; }
    local_st.pipes_created++;

    for (i = 0; i < count; i++) {
        int sin_p = (i == 0) ? p_in : p_mid[i - 1];
        int sout_p = (i == count - 1) ? p_out : p_mid[i];
        int pid;
        if (ops->pipe_bind_next(ctx, sin_p, sout_p) != OS_PIPE_OK) {
            rc = -3;
            goto cleanup;
        }
        pid = ops->spawn_stage(ctx, stages[i]);
        if (pid <= 0) {
            (void)ops->pipe_bind_next(ctx, 0, 0);
            local_st.spawn_failed = i + 1;
            rc = -4;
            goto cleanup;
        }
    }

    for (i = 0; i < count - 1; i++) {
        (void)ops->pipe_close_read(ctx, p_mid[i]);
        (void)ops->pipe_close_write(ctx, p_mid[i]);
    }
    if (p_in > 0) {
        (void)ops->pipe_close_read(ctx, p_in);
        (void)ops->pipe_set_nonblock(ctx, p_in, 1);
        if (in_len == 0 || !in_buf) {
            (void)ops->pipe_close_write(ctx, p_in);
            in_closed = 1;
        }
    } else {
        in_closed = 1;
    }
    (void)ops->pipe_close_write(ctx, p_out);
    (void)ops->pipe_set_nonblock(ctx, p_out, 1);

    while (!out_eof || !in_closed) {
        int progress = 0;

        if (!in_closed && p_in > 0) {
            int rem = in_len - in_sent;
            if (rem > 0) {
                int w = ops->pipe_write(ctx, p_in, in_buf + in_sent, rem > 512 ? 512 : rem);
                if (w > 0) {
                    in_sent += w;
                    local_st.bytes_in += (uint32_t)w;
                    progress = 1;
                } else if (w == OS_PIPE_BROKEN || w < OS_PIPE_AGAIN) {
                    (void)ops->pipe_close_write(ctx, p_in);
                    in_closed = 1;
                    progress = 1;
                }
            }
            if (!in_closed && in_sent >= in_len) {
                (void)ops->pipe_close_write(ctx, p_in);
                in_closed = 1;
                progress = 1;
            }
        }

        if (!out_eof) {
            int r = ops->pipe_read(ctx, p_out, chunk, (int)sizeof(chunk));
            if (r > 0) {
                local_st.bytes_out += (uint32_t)r;
                if (cap_buf && cap_max > 0) {
                    int k;
                    for (k = 0; k < r; k++) {
                        if (cap_len + 1 < cap_max) cap_buf[cap_len++] = chunk[k];
                        else local_st.truncated = 1;
                    }
                    cap_buf[cap_len] = 0;
                } else if (ops->emit) {
                    ops->emit(ctx, chunk, r);
                }
                progress = 1;
            } else if (r == 0 || r < OS_PIPE_AGAIN) {
                out_eof = 1;
                progress = 1;
            }
        }

        if (!progress && (!out_eof || !in_closed)) {
            if (ops->yield_cpu) ops->yield_cpu(ctx);
            local_st.yields++;
            if (local_st.yields > 200000U) {
                rc = -5;
                break;
            }
        }
    }

    {
        int settle;
        for (settle = 0; settle < 4096; settle++) {
            int any_live = 0;
            for (i = 0; i < count - 1; i++) {
                os_pipe_status_t pst;
                if (ops->pipe_status(ctx, p_mid[i], &pst) == OS_PIPE_OK) {
                    if (pst.readers > 0U || pst.writers > 0U) any_live = 1;
                }
            }
            if (p_in > 0) {
                os_pipe_status_t pst;
                if (ops->pipe_status(ctx, p_in, &pst) == OS_PIPE_OK) {
                    if (pst.readers > 0U || pst.writers > 0U) any_live = 1;
                }
            }
            if (!any_live) break;
            if (ops->yield_cpu) ops->yield_cpu(ctx);
            local_st.yields++;
        }
    }

cleanup:
    if (p_in > 0) (void)ops->pipe_destroy(ctx, p_in);
    for (i = 0; i < count - 1; i++) {
        if (p_mid[i] > 0) (void)ops->pipe_destroy(ctx, p_mid[i]);
    }
    if (p_out > 0) (void)ops->pipe_destroy(ctx, p_out);
    if (stats) {
        stats->stages = local_st.stages;
        stats->pipes_created = local_st.pipes_created;
        stats->bytes_in = local_st.bytes_in;
        stats->bytes_out = local_st.bytes_out;
        stats->yields = local_st.yields;
        stats->truncated = local_st.truncated;
        stats->spawn_failed = local_st.spawn_failed;
    }
    return rc;
}
