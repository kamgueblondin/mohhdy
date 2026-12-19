/* kernel/pipe.c - Lot 158: streaming kernel pipes between Ring 3 tasks.
 * Freestanding C, static bounded storage, no heap, no libc dependency. */
#include "pipe.h"

typedef struct {
    int      in_use;
    int32_t  owner_pid;
    uint32_t head;
    uint32_t tail;
    uint32_t count;
    uint32_t bytes_in;
    uint32_t bytes_out;
    uint32_t blocked_reads;
    uint32_t blocked_writes;
    uint32_t broken_writes;
    int      nonblock;
    int32_t  readers[OS_PIPE_ENDS];
    int      nreaders;
    int32_t  writers[OS_PIPE_ENDS];
    int      nwriters;
    char     buf[OS_PIPE_BUF];
} kpipe_t;

typedef struct {
    int     in_use;
    int32_t pid;
    int     in_pipe;
    int     out_pipe;
    int     broken_hits;
} kpipe_task_t;

typedef struct {
    int     in_use;
    int32_t parent_pid;
    int     in_pipe;
    int     out_pipe;
} kpipe_next_t;

static kpipe_t      g_pipes[OS_PIPE_MAX];
static kpipe_task_t g_tasks[OS_PIPE_BIND_MAX];
static kpipe_next_t g_next[OS_PIPE_BIND_MAX];

static kpipe_t *pipe_slot(int pipe_id) {
    if (pipe_id < 1 || pipe_id > OS_PIPE_MAX) return (kpipe_t*)0;
    if (!g_pipes[pipe_id - 1].in_use) return (kpipe_t*)0;
    return &g_pipes[pipe_id - 1];
}

static int pid_list_has(const int32_t *arr, int n, int32_t pid) {
    int i;
    for (i = 0; i < n; i++) {
        if (arr[i] == pid) return 1;
    }
    return 0;
}

static int pid_list_add(int32_t *arr, int *n, int32_t pid) {
    if (pid <= 0) return 0;
    if (pid_list_has(arr, *n, pid)) return 1;
    if (*n >= OS_PIPE_ENDS) return 0;
    arr[*n] = pid;
    (*n)++;
    return 1;
}

static int pid_list_del(int32_t *arr, int *n, int32_t pid) {
    int i;
    for (i = 0; i < *n; i++) {
        if (arr[i] == pid) {
            arr[i] = arr[*n - 1];
            arr[*n - 1] = 0;
            (*n)--;
            return 1;
        }
    }
    return 0;
}

static kpipe_task_t *task_find(int32_t pid) {
    int i;
    if (pid <= 0) return (kpipe_task_t*)0;
    for (i = 0; i < OS_PIPE_BIND_MAX; i++) {
        if (g_tasks[i].in_use && g_tasks[i].pid == pid) return &g_tasks[i];
    }
    return (kpipe_task_t*)0;
}

static kpipe_task_t *task_alloc(int32_t pid) {
    int i;
    kpipe_task_t *t = task_find(pid);
    if (t) return t;
    for (i = 0; i < OS_PIPE_BIND_MAX; i++) {
        if (!g_tasks[i].in_use) {
            g_tasks[i].in_use = 1;
            g_tasks[i].pid = pid;
            g_tasks[i].in_pipe = 0;
            g_tasks[i].out_pipe = 0;
            g_tasks[i].broken_hits = 0;
            return &g_tasks[i];
        }
    }
    return (kpipe_task_t*)0;
}

static void task_gc(kpipe_task_t *t) {
    if (!t) return;
    if (t->in_pipe == 0 && t->out_pipe == 0) {
        t->in_use = 0;
        t->pid = 0;
        t->broken_hits = 0;
    }
}

static void pipe_clear_slot(kpipe_t *p) {
    int i;
    p->in_use = 0;
    p->owner_pid = 0;
    p->head = 0U;
    p->tail = 0U;
    p->count = 0U;
    p->bytes_in = 0U;
    p->bytes_out = 0U;
    p->blocked_reads = 0U;
    p->blocked_writes = 0U;
    p->broken_writes = 0U;
    p->nonblock = 0;
    p->nreaders = 0;
    p->nwriters = 0;
    for (i = 0; i < OS_PIPE_ENDS; i++) {
        p->readers[i] = 0;
        p->writers[i] = 0;
    }
}

void pipe_reset_all(void) {
    int i;
    for (i = 0; i < OS_PIPE_MAX; i++) pipe_clear_slot(&g_pipes[i]);
    for (i = 0; i < OS_PIPE_BIND_MAX; i++) {
        g_tasks[i].in_use = 0;
        g_tasks[i].pid = 0;
        g_tasks[i].in_pipe = 0;
        g_tasks[i].out_pipe = 0;
        g_tasks[i].broken_hits = 0;
        g_next[i].in_use = 0;
        g_next[i].parent_pid = 0;
        g_next[i].in_pipe = 0;
        g_next[i].out_pipe = 0;
    }
}

int pipe_create(int32_t owner_pid) {
    int i;
    if (owner_pid <= 0) return OS_PIPE_BAD;
    for (i = 0; i < OS_PIPE_MAX; i++) {
        if (!g_pipes[i].in_use) {
            pipe_clear_slot(&g_pipes[i]);
            g_pipes[i].in_use = 1;
            g_pipes[i].owner_pid = owner_pid;
            (void)pid_list_add(g_pipes[i].readers, &g_pipes[i].nreaders, owner_pid);
            (void)pid_list_add(g_pipes[i].writers, &g_pipes[i].nwriters, owner_pid);
            return i + 1;
        }
    }
    return OS_PIPE_FULL;
}

int pipe_close_read(int32_t pid, int pipe_id) {
    kpipe_t *p = pipe_slot(pipe_id);
    kpipe_task_t *t;
    if (pid <= 0 || !p) return OS_PIPE_BAD;
    if (!pid_list_has(p->readers, p->nreaders, pid)) {
        if (p->owner_pid != pid) return OS_PIPE_PERM;
        return OS_PIPE_OK;
    }
    (void)pid_list_del(p->readers, &p->nreaders, pid);
    t = task_find(pid);
    if (t && t->in_pipe == pipe_id) {
        t->in_pipe = 0;
        task_gc(t);
    }
    return OS_PIPE_OK;
}

int pipe_close_write(int32_t pid, int pipe_id) {
    kpipe_t *p = pipe_slot(pipe_id);
    kpipe_task_t *t;
    if (pid <= 0 || !p) return OS_PIPE_BAD;
    if (!pid_list_has(p->writers, p->nwriters, pid)) {
        if (p->owner_pid != pid) return OS_PIPE_PERM;
        return OS_PIPE_OK;
    }
    (void)pid_list_del(p->writers, &p->nwriters, pid);
    t = task_find(pid);
    if (t && t->out_pipe == pipe_id) {
        t->out_pipe = 0;
        task_gc(t);
    }
    return OS_PIPE_OK;
}

int pipe_set_nonblock(int32_t pid, int pipe_id, int nonblock) {
    kpipe_t *p = pipe_slot(pipe_id);
    if (pid <= 0 || !p) return OS_PIPE_BAD;
    if (p->owner_pid != pid &&
        !pid_list_has(p->readers, p->nreaders, pid) &&
        !pid_list_has(p->writers, p->nwriters, pid)) {
        return OS_PIPE_PERM;
    }
    p->nonblock = nonblock ? 1 : 0;
    return OS_PIPE_OK;
}

int pipe_is_nonblock(int pipe_id) {
    kpipe_t *p = pipe_slot(pipe_id);
    return p ? p->nonblock : 0;
}

int pipe_has_writers(int pipe_id) {
    kpipe_t *p = pipe_slot(pipe_id);
    return p ? (p->nwriters > 0) : 0;
}

int pipe_has_readers(int pipe_id) {
    kpipe_t *p = pipe_slot(pipe_id);
    return p ? (p->nreaders > 0) : 0;
}

void pipe_clear_bind_next(int32_t parent_pid) {
    int i;
    for (i = 0; i < OS_PIPE_BIND_MAX; i++) {
        if (g_next[i].in_use && g_next[i].parent_pid == parent_pid) {
            g_next[i].in_use = 0;
            g_next[i].parent_pid = 0;
            g_next[i].in_pipe = 0;
            g_next[i].out_pipe = 0;
        }
    }
}

int pipe_bind_next(int32_t parent_pid, int in_pipe_id, int out_pipe_id) {
    int i, free_idx = -1;
    if (parent_pid <= 0) return OS_PIPE_BAD;
    if (in_pipe_id < 0 || out_pipe_id < 0) return OS_PIPE_BAD;
    if (in_pipe_id == 0 && out_pipe_id == 0) {
        pipe_clear_bind_next(parent_pid);
        return OS_PIPE_OK;
    }
    if (in_pipe_id > 0) {
        kpipe_t *pin = pipe_slot(in_pipe_id);
        if (!pin) return OS_PIPE_BAD;
        if (pin->owner_pid != parent_pid && !pid_list_has(pin->readers, pin->nreaders, parent_pid))
            return OS_PIPE_PERM;
    }
    if (out_pipe_id > 0) {
        kpipe_t *pout = pipe_slot(out_pipe_id);
        if (!pout) return OS_PIPE_BAD;
        if (pout->owner_pid != parent_pid && !pid_list_has(pout->writers, pout->nwriters, parent_pid))
            return OS_PIPE_PERM;
    }
    for (i = 0; i < OS_PIPE_BIND_MAX; i++) {
        if (g_next[i].in_use && g_next[i].parent_pid == parent_pid) {
            g_next[i].in_pipe = in_pipe_id;
            g_next[i].out_pipe = out_pipe_id;
            return OS_PIPE_OK;
        }
        if (!g_next[i].in_use && free_idx < 0) free_idx = i;
    }
    if (free_idx < 0) return OS_PIPE_FULL;
    g_next[free_idx].in_use = 1;
    g_next[free_idx].parent_pid = parent_pid;
    g_next[free_idx].in_pipe = in_pipe_id;
    g_next[free_idx].out_pipe = out_pipe_id;
    return OS_PIPE_OK;
}

int pipe_on_spawn(int32_t parent_pid, int32_t child_pid) {
    int i, in_id = 0, out_id = 0, has_explicit = 0;
    kpipe_task_t *ct;
    if (parent_pid <= 0 || child_pid <= 0 || parent_pid == child_pid) return OS_PIPE_BAD;
    for (i = 0; i < OS_PIPE_BIND_MAX; i++) {
        if (g_next[i].in_use && g_next[i].parent_pid == parent_pid) {
            in_id = g_next[i].in_pipe;
            out_id = g_next[i].out_pipe;
            g_next[i].in_use = 0;
            g_next[i].parent_pid = 0;
            g_next[i].in_pipe = 0;
            g_next[i].out_pipe = 0;
            has_explicit = 1;
            break;
        }
    }
    if (!has_explicit) {
        kpipe_task_t *pt = task_find(parent_pid);
        if (pt) {
            in_id = pt->in_pipe;
            out_id = pt->out_pipe;
        }
    }
    if (in_id == 0 && out_id == 0) return OS_PIPE_OK;
    ct = task_alloc(child_pid);
    if (!ct) return OS_PIPE_FULL;
    if (in_id > 0) {
        kpipe_t *pin = pipe_slot(in_id);
        if (pin && pid_list_add(pin->readers, &pin->nreaders, child_pid)) {
            ct->in_pipe = in_id;
        }
    }
    if (out_id > 0) {
        kpipe_t *pout = pipe_slot(out_id);
        if (pout && pid_list_add(pout->writers, &pout->nwriters, child_pid)) {
            ct->out_pipe = out_id;
        }
    }
    task_gc(ct);
    return OS_PIPE_OK;
}

int pipe_task_stdin(int32_t pid) {
    kpipe_task_t *t = task_find(pid);
    return t ? t->in_pipe : 0;
}

int pipe_task_stdout(int32_t pid) {
    kpipe_task_t *t = task_find(pid);
    return t ? t->out_pipe : 0;
}

int pipe_task_broken_hits(int32_t pid) {
    kpipe_task_t *t = task_find(pid);
    return t ? t->broken_hits : 0;
}

int pipe_record_broken_hit(int32_t pid) {
    kpipe_task_t *t = task_find(pid);
    if (!t) return 0;
    t->broken_hits++;
    return t->broken_hits;
}

int pipe_read_nb(int32_t pid, int pipe_id, char *dst, int max) {
    kpipe_t *p = pipe_slot(pipe_id);
    uint32_t take, k;
    if (pid <= 0 || !p || max < 0 || (max > 0 && !dst)) return OS_PIPE_BAD;
    if (!pid_list_has(p->readers, p->nreaders, pid)) return OS_PIPE_PERM;
    if (max == 0) return 0;
    if (p->count == 0U) {
        if (p->nwriters == 0) return 0; /* EOF */
        p->blocked_reads++;
        return OS_PIPE_AGAIN;
    }
    take = p->count;
    if (take > (uint32_t)max) take = (uint32_t)max;
    for (k = 0; k < take; k++) {
        dst[k] = p->buf[p->tail];
        p->tail = (p->tail + 1U) % OS_PIPE_BUF;
    }
    p->count -= take;
    p->bytes_out += take;
    return (int)take;
}

int pipe_write_nb(int32_t pid, int pipe_id, const char *src, int len) {
    kpipe_t *p = pipe_slot(pipe_id);
    uint32_t avail, take, k;
    if (pid <= 0 || !p || len < 0 || (len > 0 && !src)) return OS_PIPE_BAD;
    if (!pid_list_has(p->writers, p->nwriters, pid)) return OS_PIPE_PERM;
    if (p->nreaders == 0) {
        p->broken_writes++;
        return OS_PIPE_BROKEN;
    }
    if (len == 0) return 0;
    avail = (uint32_t)OS_PIPE_BUF - p->count;
    if (avail == 0U) {
        p->blocked_writes++;
        return OS_PIPE_AGAIN;
    }
    take = avail;
    if (take > (uint32_t)len) take = (uint32_t)len;
    for (k = 0; k < take; k++) {
        p->buf[p->head] = src[k];
        p->head = (p->head + 1U) % OS_PIPE_BUF;
    }
    p->count += take;
    p->bytes_in += take;
    return (int)take;
}

int pipe_destroy(int32_t owner_pid, int pipe_id) {
    kpipe_t *p = pipe_slot(pipe_id);
    int i;
    if (owner_pid <= 0 || !p) return OS_PIPE_BAD;
    if (p->owner_pid != owner_pid) return OS_PIPE_PERM;
    for (i = 0; i < OS_PIPE_BIND_MAX; i++) {
        if (g_tasks[i].in_use) {
            if (g_tasks[i].in_pipe == pipe_id) g_tasks[i].in_pipe = 0;
            if (g_tasks[i].out_pipe == pipe_id) g_tasks[i].out_pipe = 0;
            task_gc(&g_tasks[i]);
        }
        if (g_next[i].in_use) {
            if (g_next[i].in_pipe == pipe_id) g_next[i].in_pipe = 0;
            if (g_next[i].out_pipe == pipe_id) g_next[i].out_pipe = 0;
            if (g_next[i].in_pipe == 0 && g_next[i].out_pipe == 0) {
                g_next[i].in_use = 0;
                g_next[i].parent_pid = 0;
            }
        }
    }
    pipe_clear_slot(p);
    return OS_PIPE_OK;
}

int pipe_status(int32_t caller_pid, int pipe_id, os_pipe_status_t *out) {
    kpipe_t *p = pipe_slot(pipe_id);
    uint32_t flags = 0U;
    if (caller_pid <= 0 || !p || !out) return OS_PIPE_BAD;
    if (p->owner_pid != caller_pid &&
        !pid_list_has(p->readers, p->nreaders, caller_pid) &&
        !pid_list_has(p->writers, p->nwriters, caller_pid)) {
        return OS_PIPE_PERM;
    }
    if (p->nonblock) flags |= 1U;
    if (p->count == 0U && p->nwriters == 0) flags |= 2U;
    if (p->nreaders == 0) flags |= 4U;
    out->id = (uint32_t)pipe_id;
    out->owner_pid = p->owner_pid;
    out->buffered = p->count;
    out->capacity = OS_PIPE_BUF;
    out->readers = (uint32_t)p->nreaders;
    out->writers = (uint32_t)p->nwriters;
    out->bytes_in = p->bytes_in;
    out->bytes_out = p->bytes_out;
    out->blocked_reads = p->blocked_reads;
    out->blocked_writes = p->blocked_writes;
    out->broken_writes = p->broken_writes;
    out->flags = flags;
    return OS_PIPE_OK;
}

void pipe_task_gone(int32_t pid) {
    int i;
    kpipe_task_t *t;
    if (pid <= 0) return;
    pipe_clear_bind_next(pid);
    t = task_find(pid);
    if (t) {
        t->in_use = 0;
        t->pid = 0;
        t->in_pipe = 0;
        t->out_pipe = 0;
        t->broken_hits = 0;
    }
    for (i = 0; i < OS_PIPE_MAX; i++) {
        if (!g_pipes[i].in_use) continue;
        (void)pid_list_del(g_pipes[i].readers, &g_pipes[i].nreaders, pid);
        (void)pid_list_del(g_pipes[i].writers, &g_pipes[i].nwriters, pid);
        if (g_pipes[i].owner_pid == pid && g_pipes[i].nreaders == 0 && g_pipes[i].nwriters == 0) {
            pipe_clear_slot(&g_pipes[i]);
        }
    }
}

int pipe_active_count(void) {
    int i, n = 0;
    for (i = 0; i < OS_PIPE_MAX; i++) {
        if (g_pipes[i].in_use) n++;
    }
    return n;
}
