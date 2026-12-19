/* test_lot158_stream.c - Lot 158: concurrent ELF streaming pipeline planner
 * and coordinator (userspace/shell_stream.c) driven against the real
 * kernel/pipe.c ring buffers. Host only. */
#include <stdio.h>
static int atoi(const char *s) { int v = 0; while (*s >= 48 && *s <= 57) v = v * 10 + (*s++ - 48); return v; }
#include <string.h>
#include "pipe.h"
#include "shell_stream.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

typedef enum { TASK_NONE = 0, TASK_SEQ, TASK_YES, TASK_UPPER, TASK_HEAD, TASK_COUNT } sim_kind_t;

typedef struct {
    int32_t    pid;
    int        alive;
    sim_kind_t kind;
    int        cur;
    int        limit;
    int        lines;
    int        bytes;
    int        saw_broken;
    char       linebuf[256];
    int        linelen;
} sim_task_t;

typedef struct {
    int32_t    shell_pid;
    int32_t    next_pid;
    sim_task_t tasks[8];
    int        ntasks;
    char       emitted[65536];
    int        emitted_len;
    int        fail_spawn_at;
    int        spawn_calls;
} sim_env_t;

static int sim_pipe_create(void *c) { return pipe_create(((sim_env_t*)c)->shell_pid); }
static int sim_pipe_close_read(void *c, int id) { return pipe_close_read(((sim_env_t*)c)->shell_pid, id); }
static int sim_pipe_close_write(void *c, int id) { return pipe_close_write(((sim_env_t*)c)->shell_pid, id); }
static int sim_pipe_bind_next(void *c, int in_id, int out_id) { return pipe_bind_next(((sim_env_t*)c)->shell_pid, in_id, out_id); }
static int sim_pipe_read(void *c, int id, char *dst, int max) { return pipe_read_nb(((sim_env_t*)c)->shell_pid, id, dst, max); }
static int sim_pipe_write(void *c, int id, const char *src, int len) { return pipe_write_nb(((sim_env_t*)c)->shell_pid, id, src, len); }
static int sim_pipe_status(void *c, int id, os_pipe_status_t *out) { return pipe_status(((sim_env_t*)c)->shell_pid, id, out); }
static int sim_pipe_destroy(void *c, int id) { return pipe_destroy(((sim_env_t*)c)->shell_pid, id); }
static int sim_pipe_set_nonblock(void *c, int id, int nb) { return pipe_set_nonblock(((sim_env_t*)c)->shell_pid, id, nb); }

static void sim_emit(void *c, const char *buf, int len) {
    sim_env_t *e = (sim_env_t*)c;
    int i;
    for (i = 0; i < len && e->emitted_len + 1 < (int)sizeof(e->emitted); i++)
        e->emitted[e->emitted_len++] = buf[i];
    e->emitted[e->emitted_len] = 0;
}

static int sim_spawn(void *c, const char *line) {
    sim_env_t *e = (sim_env_t*)c;
    char argv[SHSTREAM_MAX_ARGV][SHSTREAM_ARG_LEN];
    int argc;
    sim_task_t *t;
    e->spawn_calls++;
    if (e->fail_spawn_at > 0 && e->spawn_calls == e->fail_spawn_at) return -1;
    argc = shstream_parse_argv(line, argv, SHSTREAM_MAX_ARGV);
    if (argc <= 0 || e->ntasks >= 8) return -1;
    t = &e->tasks[e->ntasks++];
    memset(t, 0, sizeof(*t));
    t->pid = e->next_pid++;
    t->alive = 1;
    if (strcmp(argv[0], "pipeseq") == 0) {
        t->kind = TASK_SEQ;
        t->cur = 1;
        t->limit = argc > 1 ? atoi(argv[1]) : 10;
    } else if (strcmp(argv[0], "pipeyes") == 0) {
        t->kind = TASK_YES;
    } else if (strcmp(argv[0], "pipeupper") == 0) {
        t->kind = TASK_UPPER;
    } else if (strcmp(argv[0], "pipehead") == 0) {
        t->kind = TASK_HEAD;
        t->limit = argc > 1 ? atoi(argv[1]) : 10;
    } else if (strcmp(argv[0], "pipecount") == 0) {
        t->kind = TASK_COUNT;
    } else {
        return -1;
    }
    (void)pipe_on_spawn(e->shell_pid, t->pid);
    return t->pid;
}

static void step_task(sim_task_t *t) {
    int inp = pipe_task_stdin(t->pid);
    int outp = pipe_task_stdout(t->pid);
    char buf[256];
    if (!t->alive) return;

    if (t->kind == TASK_SEQ) {
        int batch;
        for (batch = 0; batch < 25 && t->cur <= t->limit; batch++) {
            int n = snprintf(buf, sizeof(buf), "%d\n", t->cur);
            int w = pipe_write_nb(t->pid, outp, buf, n);
            if (w == n) { t->cur++; continue; }
            if (w == OS_PIPE_BROKEN) { t->saw_broken = 1; t->alive = 0; pipe_task_gone(t->pid); return; }
            break;
        }
        if (t->cur > t->limit) { t->alive = 0; pipe_task_gone(t->pid); }
    } else if (t->kind == TASK_YES) {
        int batch;
        for (batch = 0; batch < 32; batch++) {
            int w = pipe_write_nb(t->pid, outp, "y\n", 2);
            if (w == OS_PIPE_BROKEN) { t->saw_broken = 1; t->alive = 0; pipe_task_gone(t->pid); return; }
            if (w == OS_PIPE_AGAIN) break;
        }
    } else if (t->kind == TASK_UPPER) {
        int r = pipe_read_nb(t->pid, inp, buf, 128);
        if (r > 0) {
            int i, off = 0;
            for (i = 0; i < r; i++) if (buf[i] >= 'a' && buf[i] <= 'z') buf[i] = (char)(buf[i] - 32);
            while (off < r) {
                int w = pipe_write_nb(t->pid, outp, buf + off, r - off);
                if (w > 0) off += w;
                else if (w == OS_PIPE_BROKEN) { t->saw_broken = 1; t->alive = 0; pipe_task_gone(t->pid); return; }
                else break;
            }
            t->bytes += r;
        } else if (r == 0) {
            int n = snprintf(buf, sizeof(buf), "pipeupper %d bytes\n", t->bytes);
            (void)pipe_write_nb(t->pid, outp, buf, n);
            t->alive = 0;
            pipe_task_gone(t->pid);
        }
    } else if (t->kind == TASK_HEAD) {
        char ch;
        int steps;
        for (steps = 0; steps < 64 && t->lines < t->limit; steps++) {
            int r = pipe_read_nb(t->pid, inp, &ch, 1);
            if (r == 1) {
                if (ch == '\n') {
                    t->linebuf[t->linelen++] = '\n';
                    (void)pipe_write_nb(t->pid, outp, t->linebuf, t->linelen);
                    t->linelen = 0;
                    t->lines++;
                } else if (t->linelen + 2 < (int)sizeof(t->linebuf)) {
                    t->linebuf[t->linelen++] = ch;
                }
            } else if (r == 0) {
                t->alive = 0; pipe_task_gone(t->pid); return;
            } else break;
        }
        if (t->lines >= t->limit) { t->alive = 0; pipe_task_gone(t->pid); }
    } else if (t->kind == TASK_COUNT) {
        int r = pipe_read_nb(t->pid, inp, buf, 128);
        if (r > 0) {
            int i;
            for (i = 0; i < r; i++) {
                t->bytes++;
                if (buf[i] == '\n') t->lines++;
            }
        } else if (r == 0) {
            int n = snprintf(buf, sizeof(buf), "pipecount lines %d bytes %d\n", t->lines, t->bytes);
            (void)pipe_write_nb(t->pid, outp, buf, n);
            t->alive = 0;
            pipe_task_gone(t->pid);
        }
    }
}

static void sim_yield(void *c) {
    sim_env_t *e = (sim_env_t*)c;
    int i;
    for (i = 0; i < e->ntasks; i++) step_task(&e->tasks[i]);
}

static const shstream_ops_t SIM_OPS = {
    sim_pipe_create, sim_pipe_close_read, sim_pipe_close_write,
    sim_pipe_bind_next, sim_pipe_read, sim_pipe_write,
    sim_pipe_status, sim_pipe_destroy, sim_pipe_set_nonblock,
    sim_spawn, sim_yield, sim_emit
};

static void reset_env(sim_env_t *e) {
    pipe_reset_all();
    memset(e, 0, sizeof(*e));
    e->shell_pid = 10;
    e->next_pid = 100;
}

static void test_planner_and_argv(void) {
    int flags1[] = { 0, 1, 1, 0, 1, 1, 1 };
    int rs = -1, re = -1;
    char argv[SHSTREAM_MAX_ARGV][SHSTREAM_ARG_LEN];

    CHECK(shstream_find_run(flags1, 7, 0, &rs, &re) == 1 && rs == 1 && re == 2);
    CHECK(shstream_find_run(flags1, 7, 3, &rs, &re) == 1 && rs == 4 && re == 6);
    CHECK(shstream_find_run(flags1, 7, 7, &rs, &re) == 0);

    {
        int flags2[] = { 0, 1, 0, 1, 0 };
        CHECK(shstream_find_run(flags2, 5, 0, &rs, &re) == 0);
    }

    CHECK(shstream_parse_argv("argecho one 'two words' \"three four\" five\\ six", argv, SHSTREAM_MAX_ARGV) == 5);
    CHECK(strcmp(argv[0], "argecho") == 0);
    CHECK(strcmp(argv[1], "one") == 0);
    CHECK(strcmp(argv[2], "two words") == 0);
    CHECK(strcmp(argv[3], "three four") == 0);
    CHECK(strcmp(argv[4], "five six") == 0);
    CHECK(shstream_parse_argv("bad 'unclosed", argv, SHSTREAM_MAX_ARGV) == -1);
    CHECK(shstream_parse_argv("a b c", argv, 2) == -1);
}

static void test_large_three_stage_stream(void) {
    /* pipeseq 5000 | pipeupper | pipecount -> 23,893 bytes > 16 KiB! */
    sim_env_t env;
    char stages[3][SHSTREAM_LINE_MAX];
    shstream_stats_t st;

    reset_env(&env);
    strcpy(stages[0], "pipeseq 5000");
    strcpy(stages[1], "pipeupper");
    strcpy(stages[2], "pipecount");

    CHECK(shstream_run(&SIM_OPS, &env, stages, 3, 0, NULL, 0, NULL, 0, &st) == 0);
    CHECK(st.stages == 3);
    CHECK(st.pipes_created == 3);
    CHECK(strstr(env.emitted, "pipecount lines 5001 bytes 23915") != NULL);
    CHECK(pipe_active_count() == 0);
}

static void test_yes_pipehead_broken_pipe(void) {
    sim_env_t env;
    char stages[2][SHSTREAM_LINE_MAX];
    shstream_stats_t st;

    reset_env(&env);
    strcpy(stages[0], "pipeyes");
    strcpy(stages[1], "pipehead 5");

    CHECK(shstream_run(&SIM_OPS, &env, stages, 2, 0, NULL, 0, NULL, 0, &st) == 0);
    CHECK(strcmp(env.emitted, "y\ny\ny\ny\ny\n") == 0);
    CHECK(env.tasks[0].saw_broken == 1);
    CHECK(env.tasks[0].alive == 0);
    CHECK(env.tasks[1].alive == 0);
    CHECK(pipe_active_count() == 0);
}

static void test_fed_input_and_capture_mode(void) {
    sim_env_t env;
    char stages[2][SHSTREAM_LINE_MAX];
    char cap[256];
    shstream_stats_t st;
    const char *in = "alpha\nbeta\ngamma\n";

    reset_env(&env);
    strcpy(stages[0], "pipeupper");
    strcpy(stages[1], "pipecount");

    CHECK(shstream_run(&SIM_OPS, &env, stages, 2, 1, in, (int)strlen(in), cap, (int)sizeof(cap), &st) == 0);
    CHECK(st.bytes_in == (uint32_t)strlen(in));
    CHECK(st.pipes_created == 3);
    CHECK(strstr(cap, "pipecount lines 4 bytes") != NULL);
    CHECK(pipe_active_count() == 0);
}

static void test_spawn_failure_cleans_up_pipes(void) {
    sim_env_t env;
    char stages[3][SHSTREAM_LINE_MAX];
    shstream_stats_t st;

    reset_env(&env);
    env.fail_spawn_at = 2;
    strcpy(stages[0], "pipeseq 10");
    strcpy(stages[1], "pipeupper");
    strcpy(stages[2], "pipecount");

    CHECK(shstream_run(&SIM_OPS, &env, stages, 3, 0, NULL, 0, NULL, 0, &st) == -4);
    CHECK(st.spawn_failed == 2);
    CHECK(pipe_active_count() == 0);
}

int main(void) {
    test_planner_and_argv();
    test_large_three_stage_stream();
    test_yes_pipehead_broken_pipe();
    test_fed_input_and_capture_mode();
    test_spawn_failure_cleans_up_pipes();
    printf("test_lot158_stream: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
