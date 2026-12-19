/* kernel/pipe.h - Lot 158: streaming kernel pipes between Ring 3 tasks.
 * Bounded pool (OS_PIPE_MAX pipes, OS_PIPE_BUF ring buffer each), zero heap.
 * Rights model unchanged: only the owner or attached reader/writer PIDs can
 * operate on a pipe, and task exit releases all ends automatically. */
#ifndef KERNEL_PIPE_H
#define KERNEL_PIPE_H

#include <stdint.h>
#include "../include/os_syscalls.h"

#ifdef __cplusplus
extern "C" {
#endif

void pipe_reset_all(void);
int  pipe_create(int32_t owner_pid);
int  pipe_close_read(int32_t pid, int pipe_id);
int  pipe_close_write(int32_t pid, int pipe_id);
int  pipe_set_nonblock(int32_t pid, int pipe_id, int nonblock);
int  pipe_bind_next(int32_t parent_pid, int in_pipe_id, int out_pipe_id);
void pipe_clear_bind_next(int32_t parent_pid);
int  pipe_on_spawn(int32_t parent_pid, int32_t child_pid);
int  pipe_task_stdin(int32_t pid);
int  pipe_task_stdout(int32_t pid);
int  pipe_read_nb(int32_t pid, int pipe_id, char *dst, int max);
int  pipe_write_nb(int32_t pid, int pipe_id, const char *src, int len);
int  pipe_is_nonblock(int pipe_id);
int  pipe_has_writers(int pipe_id);
int  pipe_has_readers(int pipe_id);
int  pipe_task_broken_hits(int32_t pid);
int  pipe_record_broken_hit(int32_t pid);
int  pipe_destroy(int32_t owner_pid, int pipe_id);
int  pipe_status(int32_t caller_pid, int pipe_id, os_pipe_status_t *out);
void pipe_task_gone(int32_t pid);
int  pipe_active_count(void);

#ifdef __cplusplus
}
#endif

#endif /* KERNEL_PIPE_H */
