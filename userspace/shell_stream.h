/* userspace/shell_stream.h - Lot 158: concurrent Ring 3 ELF streaming
 * pipeline planner and coordinator. Freestanding C, no heap. */
#ifndef SHELL_STREAM_H
#define SHELL_STREAM_H

#include <stdint.h>
#include "../include/os_syscalls.h"
#define SHSTREAM_MAX_STAGES 8
#define SHSTREAM_LINE_MAX   512
#define SHSTREAM_MAX_ARGV   16
#define SHSTREAM_ARG_LEN    128

typedef struct {
    int  (*pipe_create)(void *ctx);
    int  (*pipe_close_read)(void *ctx, int pipe_id);
    int  (*pipe_close_write)(void *ctx, int pipe_id);
    int  (*pipe_bind_next)(void *ctx, int in_id, int out_id);
    int  (*pipe_read)(void *ctx, int pipe_id, char *dst, int max);
    int  (*pipe_write)(void *ctx, int pipe_id, const char *src, int len);
    int  (*pipe_status)(void *ctx, int pipe_id, os_pipe_status_t *out);
    int  (*pipe_destroy)(void *ctx, int pipe_id);
    int  (*pipe_set_nonblock)(void *ctx, int pipe_id, int nb);
    int  (*spawn_stage)(void *ctx, const char *stage_line);
    void (*yield_cpu)(void *ctx);
    void (*emit)(void *ctx, const char *buf, int len);
} shstream_ops_t;

typedef struct {
    int      stages;
    int      pipes_created;
    uint32_t bytes_in;
    uint32_t bytes_out;
    uint32_t yields;
    int      truncated;
    int      spawn_failed;
} shstream_stats_t;

/* Find the first contiguous run [run_start .. run_end] of >= 2 ELF stages
 * starting at or after index from. Returns 1 if found, 0 otherwise. */
int shstream_find_run(const int *is_elf, int n, int from, int *run_start, int *run_end);

/* Parse a stage command line into POSIX-quoted argv tokens.
 * Returns argc (0..max_argv), or -1 on unclosed quote / overflow. */
int shstream_parse_argv(const char *line, char argv_buf[][SHSTREAM_ARG_LEN], int max_argv);

/* Run stages[0..count-1] concurrently with streaming kernel pipes between them.
 * If has_in != 0, feeds in_buf[0..in_len) into stage 0's stdin pipe (even if
 * in_len == 0, providing an immediate EOF stdin pipe).
 * If cap_buf != NULL, captures up to cap_max-1 bytes of stage[count-1]'s output
 * into cap_buf (NUL-terminated) instead of calling ops->emit; otherwise streams
 * stage[count-1]'s output chunks directly to ops->emit.
 * Returns 0 on success, < 0 on pipe/spawn error. */
int shstream_run(const shstream_ops_t *ops, void *ctx,
                 char stages[][SHSTREAM_LINE_MAX], int count,
                 int has_in, const char *in_buf, int in_len,
                 char *cap_buf, int cap_max,
                 shstream_stats_t *stats);

#endif /* SHELL_STREAM_H */
