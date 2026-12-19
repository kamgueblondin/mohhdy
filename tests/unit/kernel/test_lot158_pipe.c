/* test_lot158_pipe.c - Lot 158: streaming kernel pipes (kernel/pipe.c).
 * Exercises ring-buffer wraparound, >16 KiB streaming, concurrent multi-stage
 * spawn binding, inheritance, EOF on last writer exit, OS_PIPE_BROKEN on last
 * reader exit, rights enforcement, pool bounds, status introspection, and
 * automatic cleanup on task_gone. Host only. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "pipe.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void test_basic_lifecycle(void) {
    int p;
    os_pipe_status_t st;
    char buf[64];

    pipe_reset_all();
    CHECK(pipe_active_count() == 0);
    CHECK(pipe_create(0) == OS_PIPE_BAD);
    CHECK(pipe_create(-5) == OS_PIPE_BAD);

    p = pipe_create(10);
    CHECK(p == 1);
    CHECK(pipe_active_count() == 1);
    CHECK(pipe_has_readers(p) == 1);
    CHECK(pipe_has_writers(p) == 1);
    CHECK(pipe_is_nonblock(p) == 0);

    CHECK(pipe_status(10, p, &st) == OS_PIPE_OK);
    CHECK(st.id == (uint32_t)p);
    CHECK(st.owner_pid == 10);
    CHECK(st.buffered == 0U);
    CHECK(st.capacity == OS_PIPE_BUF);
    CHECK(st.readers == 1U);
    CHECK(st.writers == 1U);
    CHECK(st.bytes_in == 0U);
    CHECK(st.bytes_out == 0U);
    CHECK(st.flags == 0U);

    /* Unrelated PID cannot read, write, query status, set nonblock, or destroy */
    CHECK(pipe_read_nb(99, p, buf, 16) == OS_PIPE_PERM);
    CHECK(pipe_write_nb(99, p, "hi", 2) == OS_PIPE_PERM);
    CHECK(pipe_status(99, p, &st) == OS_PIPE_PERM);
    CHECK(pipe_set_nonblock(99, p, 1) == OS_PIPE_PERM);
    CHECK(pipe_close_read(99, p) == OS_PIPE_PERM);
    CHECK(pipe_close_write(99, p) == OS_PIPE_PERM);
    CHECK(pipe_destroy(99, p) == OS_PIPE_PERM);

    /* Empty pipe with live writer returns OS_PIPE_AGAIN */
    CHECK(pipe_read_nb(10, p, buf, 16) == OS_PIPE_AGAIN);
    CHECK(pipe_status(10, p, &st) == OS_PIPE_OK);
    CHECK(st.blocked_reads == 1U);

    /* Write and read back */
    CHECK(pipe_write_nb(10, p, "hello world", 11) == 11);
    memset(buf, 0, sizeof(buf));
    CHECK(pipe_read_nb(10, p, buf, 5) == 5);
    CHECK(memcmp(buf, "hello", 5) == 0);
    CHECK(pipe_read_nb(10, p, buf, 16) == 6);
    CHECK(memcmp(buf, " world", 6) == 0);
    CHECK(pipe_read_nb(10, p, buf, 16) == OS_PIPE_AGAIN);

    /* Close write end -> EOF (0) */
    CHECK(pipe_close_write(10, p) == OS_PIPE_OK);
    CHECK(pipe_has_writers(p) == 0);
    CHECK(pipe_read_nb(10, p, buf, 16) == 0);
    CHECK(pipe_status(10, p, &st) == OS_PIPE_OK);
    CHECK((st.flags & 2U) != 0U); /* EOF flag */

    CHECK(pipe_destroy(10, p) == OS_PIPE_OK);
    CHECK(pipe_active_count() == 0);
    CHECK(pipe_status(10, p, &st) == OS_PIPE_BAD);
}

static void test_ring_wrap_and_large_stream(void) {
    /* Stream 40 KiB (> 16 KiB old cap, 10x the 4 KiB ring buffer) in chunks */
    int p;
    unsigned char tx[600], rx[257];
    uint32_t total_in = 0, total_out = 0;
    uint32_t target = 40960U;
    os_pipe_status_t st;

    pipe_reset_all();
    p = pipe_create(10);
    CHECK(p > 0);
    CHECK(pipe_bind_next(10, 0, p) == OS_PIPE_OK);
    CHECK(pipe_on_spawn(10, 20) == OS_PIPE_OK);
    CHECK(pipe_bind_next(10, p, 0) == OS_PIPE_OK);
    CHECK(pipe_on_spawn(10, 21) == OS_PIPE_OK);
    CHECK(pipe_close_read(10, p) == OS_PIPE_OK);
    CHECK(pipe_close_write(10, p) == OS_PIPE_OK);
    CHECK(pipe_task_stdout(20) == p);
    CHECK(pipe_task_stdin(21) == p);

    while (total_out < target) {
        if (total_in < target) {
            int burst;
            for (burst = 0; burst < 3 && total_in < target; burst++) {
                uint32_t rem = target - total_in;
                int chunk = rem > sizeof(tx) ? (int)sizeof(tx) : (int)rem;
                int i, w;
                for (i = 0; i < chunk; i++) tx[i] = (unsigned char)((total_in + (uint32_t)i) * 37U + 13U);
                w = pipe_write_nb(20, p, (const char*)tx, chunk);
                if (w > 0) total_in += (uint32_t)w;
                else { CHECK(w == OS_PIPE_AGAIN); break; }
            }
        } else if (pipe_has_writers(p)) {
            pipe_task_gone(20);
        }
        {
            int r = pipe_read_nb(21, p, (char*)rx, (int)sizeof(rx));
            if (r > 0) {
                int i;
                for (i = 0; i < r; i++) {
                    unsigned char want = (unsigned char)((total_out + (uint32_t)i) * 37U + 13U);
                    CHECK(rx[i] == want);
                }
                total_out += (uint32_t)r;
            } else {
                CHECK(r == OS_PIPE_AGAIN || (r == 0 && total_out == target));
            }
        }
    }
    if (pipe_has_writers(p)) pipe_task_gone(20);
    CHECK(pipe_read_nb(21, p, (char*)rx, 16) == 0); /* EOF */
    CHECK(pipe_status(10, p, &st) == OS_PIPE_OK);
    CHECK(st.bytes_in == target);
    CHECK(st.bytes_out == target);
    CHECK(st.buffered == 0U);
    CHECK(st.blocked_writes > 0U);
    pipe_task_gone(21);
    CHECK(pipe_destroy(10, p) == OS_PIPE_OK);
}

static void test_broken_pipe_and_yes_head_pattern(void) {
    /* Simulate pipeyes (pid 30) | pipehead (pid 31):
     * pid 30 fills buffer, pid 31 reads 5 lines and exits -> pid 30 gets OS_PIPE_BROKEN. */
    int p;
    char line[64];
    int lines = 0, w;
    os_pipe_status_t st;

    pipe_reset_all();
    p = pipe_create(10);
    CHECK(pipe_bind_next(10, 0, p) == OS_PIPE_OK);
    CHECK(pipe_on_spawn(10, 30) == OS_PIPE_OK);
    CHECK(pipe_bind_next(10, p, 0) == OS_PIPE_OK);
    CHECK(pipe_on_spawn(10, 31) == OS_PIPE_OK);
    CHECK(pipe_close_read(10, p) == OS_PIPE_OK);
    CHECK(pipe_close_write(10, p) == OS_PIPE_OK);

    /* Writer fills the 4 KiB pipe completely */
    for (;;) {
        w = pipe_write_nb(30, p, "y\n", 2);
        if (w == OS_PIPE_AGAIN) break;
        CHECK(w == 2);
    }
    CHECK(pipe_status(30, p, &st) == OS_PIPE_OK);
    CHECK(st.buffered == OS_PIPE_BUF);

    /* Reader takes 5 lines (10 bytes) and exits */
    while (lines < 5) {
        int r = pipe_read_nb(31, p, line, 2);
        CHECK(r == 2 && line[0] == 'y' && line[1] == '\n');
        lines++;
    }
    pipe_task_gone(31);
    CHECK(pipe_has_readers(p) == 0);

    /* Writer now immediately gets OS_PIPE_BROKEN */
    CHECK(pipe_write_nb(30, p, "y\n", 2) == OS_PIPE_BROKEN);
    CHECK(pipe_record_broken_hit(30) == 1);
    CHECK(pipe_task_broken_hits(30) == 1);
    CHECK(pipe_status(10, p, &st) == OS_PIPE_OK);
    CHECK((st.flags & 4U) != 0U); /* broken flag */
    CHECK(st.broken_writes == 1U);

    pipe_task_gone(30);
    CHECK(pipe_task_stdout(30) == 0);
    CHECK(pipe_task_broken_hits(30) == 0);
    CHECK(pipe_destroy(10, p) == OS_PIPE_OK);
}

static void test_three_stage_concurrent_pipeline(void) {
    /* Stage 0 (pid 40) -> p1 -> Stage 1 (pid 41) -> p2 -> Stage 2 (pid 42) */
    int p1, p2;
    char buf[128], out[128];
    int out_n = 0;

    pipe_reset_all();
    p1 = pipe_create(10);
    p2 = pipe_create(10);
    CHECK(p1 > 0 && p2 > 0 && p1 != p2);

    CHECK(pipe_bind_next(10, 0, p1) == OS_PIPE_OK);
    CHECK(pipe_on_spawn(10, 40) == OS_PIPE_OK);
    CHECK(pipe_bind_next(10, p1, p2) == OS_PIPE_OK);
    CHECK(pipe_on_spawn(10, 41) == OS_PIPE_OK);
    CHECK(pipe_bind_next(10, p2, 0) == OS_PIPE_OK);
    CHECK(pipe_on_spawn(10, 42) == OS_PIPE_OK);

    CHECK(pipe_close_read(10, p1) == OS_PIPE_OK);
    CHECK(pipe_close_write(10, p1) == OS_PIPE_OK);
    CHECK(pipe_close_read(10, p2) == OS_PIPE_OK);
    CHECK(pipe_close_write(10, p2) == OS_PIPE_OK);

    CHECK(pipe_task_stdin(40) == 0 && pipe_task_stdout(40) == p1);
    CHECK(pipe_task_stdin(41) == p1 && pipe_task_stdout(41) == p2);
    CHECK(pipe_task_stdin(42) == p2 && pipe_task_stdout(42) == 0);

    /* Stage 0 writes and exits */
    CHECK(pipe_write_nb(40, p1, "alpha\nbeta\n", 11) == 11);
    pipe_task_gone(40);

    /* Stage 1 uppercases from p1 to p2 and exits */
    for (;;) {
        int r = pipe_read_nb(41, p1, buf, (int)sizeof(buf));
        if (r == 0) break;
        CHECK(r > 0);
        for (int i = 0; i < r; i++) {
            if (buf[i] >= 'a' && buf[i] <= 'z') buf[i] = (char)(buf[i] - 32);
        }
        CHECK(pipe_write_nb(41, p2, buf, r) == r);
    }
    pipe_task_gone(41);

    /* Stage 2 reads from p2 until EOF */
    for (;;) {
        int r = pipe_read_nb(42, p2, out + out_n, (int)sizeof(out) - 1 - out_n);
        if (r == 0) break;
        CHECK(r > 0);
        out_n += r;
    }
    out[out_n] = 0;
    CHECK(strcmp(out, "ALPHA\nBETA\n") == 0);
    pipe_task_gone(42);
    CHECK(pipe_destroy(10, p1) == OS_PIPE_OK);
    CHECK(pipe_destroy(10, p2) == OS_PIPE_OK);
    CHECK(pipe_active_count() == 0);
}

static void test_inheritance_and_pool_bounds(void) {
    int ids[OS_PIPE_MAX + 2];
    int i, p;
    char buf[32];

    pipe_reset_all();
    /* Fill entire pool */
    for (i = 0; i < OS_PIPE_MAX; i++) {
        ids[i] = pipe_create(10);
        CHECK(ids[i] == i + 1);
    }
    CHECK(pipe_active_count() == OS_PIPE_MAX);
    CHECK(pipe_create(10) == OS_PIPE_FULL);

    /* Destroy one and reallocate */
    CHECK(pipe_destroy(10, ids[5]) == OS_PIPE_OK);
    CHECK(pipe_active_count() == OS_PIPE_MAX - 1);
    p = pipe_create(10);
    CHECK(p == ids[5]);

    /* Test child-of-child inheritance when no explicit bind_next is set */
    pipe_reset_all();
    p = pipe_create(10);
    CHECK(pipe_bind_next(10, p, 0) == OS_PIPE_OK);
    CHECK(pipe_on_spawn(10, 50) == OS_PIPE_OK);
    /* Pid 50 spawns grandchild 51 without bind_next -> inherits stdin_pipe p */
    CHECK(pipe_on_spawn(50, 51) == OS_PIPE_OK);
    CHECK(pipe_task_stdin(50) == p);
    CHECK(pipe_task_stdin(51) == p);
    CHECK(pipe_write_nb(10, p, "abcdef", 6) == 6);
    CHECK(pipe_read_nb(50, p, buf, 3) == 3 && memcmp(buf, "abc", 3) == 0);
    CHECK(pipe_read_nb(51, p, buf, 3) == 3 && memcmp(buf, "def", 3) == 0);

    /* Nonblock flag toggle */
    CHECK(pipe_set_nonblock(10, p, 1) == OS_PIPE_OK);
    CHECK(pipe_is_nonblock(p) == 1);
    CHECK(pipe_set_nonblock(10, p, 0) == OS_PIPE_OK);
    CHECK(pipe_is_nonblock(p) == 0);

    /* Owner dies after children exit -> pipe auto-reclaimed */
    pipe_task_gone(50);
    pipe_task_gone(51);
    pipe_task_gone(10);
    CHECK(pipe_active_count() == 0);
}

static void test_bad_args_and_bind_validation(void) {
    int p;
    char buf[8];
    os_pipe_status_t st;

    pipe_reset_all();
    p = pipe_create(10);
    CHECK(pipe_bind_next(0, p, 0) == OS_PIPE_BAD);
    CHECK(pipe_bind_next(10, -1, 0) == OS_PIPE_BAD);
    CHECK(pipe_bind_next(10, 99, 0) == OS_PIPE_BAD);
    CHECK(pipe_bind_next(20, p, 0) == OS_PIPE_PERM);
    CHECK(pipe_bind_next(20, 0, p) == OS_PIPE_PERM);
    CHECK(pipe_bind_next(10, p, 0) == OS_PIPE_OK);
    CHECK(pipe_bind_next(10, 0, 0) == OS_PIPE_OK); /* clears pending bind */
    CHECK(pipe_on_spawn(10, 60) == OS_PIPE_OK);
    CHECK(pipe_task_stdin(60) == 0);

    CHECK(pipe_read_nb(10, p, NULL, 4) == OS_PIPE_BAD);
    CHECK(pipe_read_nb(10, p, buf, -1) == OS_PIPE_BAD);
    CHECK(pipe_read_nb(10, p, buf, 0) == 0);
    CHECK(pipe_write_nb(10, p, NULL, 4) == OS_PIPE_BAD);
    CHECK(pipe_write_nb(10, p, "a", -1) == OS_PIPE_BAD);
    CHECK(pipe_write_nb(10, p, "a", 0) == 0);
    CHECK(pipe_status(10, p, NULL) == OS_PIPE_BAD);
    CHECK(pipe_status(10, 0, &st) == OS_PIPE_BAD);
    CHECK(pipe_destroy(10, p) == OS_PIPE_OK);
}

int main(void) {
    test_basic_lifecycle();
    test_ring_wrap_and_large_stream();
    test_broken_pipe_and_yes_head_pattern();
    test_three_stage_concurrent_pipeline();
    test_inheritance_and_pool_bounds();
    test_bad_args_and_bind_validation();
    printf("test_lot158_pipe: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
