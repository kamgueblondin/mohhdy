/* out_capture.c - Lot 46: bounded capture of the output of the programs a
 * desktop window launches (see out_capture.h). */
#include "out_capture.h"

static int32_t g_owner;
static char g_buf[OS_OUTCAP_MAX];
static uint32_t g_n;          /* bytes kept, not read yet */
static uint32_t g_total;      /* bytes seen since begin */
static uint32_t g_dropped;    /* bytes past the bound */
static uint32_t g_untracked;  /* children not tracked (pid table full) */
static int32_t g_pids[OS_OUTCAP_PIDS];
static int g_npids;
/* Lot 157: piped standard input and the pass-through mode */
static char g_in[OS_OUTCAP_IN_MAX];
static uint32_t g_in_n, g_in_pos;
static int g_in_set, g_pass;

void out_cap_reset(void) {
    g_owner = 0; g_n = 0; g_total = 0; g_dropped = 0; g_untracked = 0; g_npids = 0;
    g_in_n = 0; g_in_pos = 0; g_in_set = 0; g_pass = 0;
}

int out_cap_begin(int32_t owner) {
    if (owner <= 0) return OS_OUTCAP_BAD;
    if (g_owner > 0 && g_owner != owner) return OS_OUTCAP_BUSY;
    out_cap_reset();
    g_owner = owner;
    return 0;
}

int out_cap_end(int32_t owner) {
    int d;
    if (owner <= 0 || owner != g_owner) return OS_OUTCAP_BAD;
    d = (int)g_dropped;
    out_cap_reset();
    return d;
}

int32_t out_cap_owner(void) { return g_owner; }

int out_cap_tracked(int32_t pid) {
    int k;
    if (g_owner <= 0 || pid <= 0) return 0;
    for (k = 0; k < g_npids; k++) if (g_pids[k] == pid) return 1;
    return 0;
}

int out_cap_child(int32_t parent, int32_t child) {
    if (g_owner <= 0 || child <= 0 || child == g_owner) return 0;
    if (parent != g_owner && !out_cap_tracked(parent)) return 0;
    if (out_cap_tracked(child)) return 1;
    if (g_npids >= OS_OUTCAP_PIDS) { g_untracked++; return 0; }
    g_pids[g_npids++] = child;
    return 1;
}

int out_cap_put(int32_t pid, char c) {
    if (g_pass || !out_cap_tracked(pid)) return 0;
    g_total++;
    if (g_n < OS_OUTCAP_MAX) g_buf[g_n++] = c;
    else g_dropped++;
    return 1;
}

int out_cap_read(int32_t caller, char *dst, int max) {
    uint32_t k, take;
    if (caller <= 0 || caller != g_owner || !dst || max <= 0) return OS_OUTCAP_BAD;
    take = g_n;
    if (take > (uint32_t)(max - 1)) take = (uint32_t)(max - 1);
    for (k = 0; k < take; k++) dst[k] = g_buf[k];
    dst[take] = 0;
    /* keep the unread rest at the front (a caller with a small buffer reads
     * it in several calls) */
    for (k = take; k < g_n; k++) g_buf[k - take] = g_buf[k];
    g_n -= take;
    return (int)take;
}

uint32_t out_cap_dropped(void) { return g_dropped; }
uint32_t out_cap_untracked(void) { return g_untracked; }
uint32_t out_cap_total(void) { return g_total; }
int out_cap_pid_count(void) { return g_owner > 0 ? g_npids : 0; }
int32_t out_cap_pid_at(int k) { return (k >= 0 && k < g_npids) ? g_pids[k] : 0; }

/* Lot 46 review: a task that registers a service is a daemon (a driver
 * restarted from a window, networker): it leaves the capture, its output
 * goes to the console and it does not count as a program still running. */
int out_cap_forget(int32_t pid) {
    int k;
    if (g_owner <= 0 || pid <= 0) return 0;
    for (k = 0; k < g_npids; k++) {
        if (g_pids[k] == pid) {
            g_pids[k] = g_pids[g_npids - 1];
            g_npids--;
            return 1;
        }
    }
    return 0;
}

/* Lot 46 review: the owner is gone (exit, kill, fault): the capture is
 * released at once, not at the next SYS_OUT_CAPTURE call. */
int out_cap_task_gone(int32_t pid) {
    if (g_owner > 0 && pid == g_owner) { out_cap_reset(); return 1; }
    return out_cap_forget(pid) ? 2 : 0;
}

int out_cap_begin_mode(int32_t owner, int pass) {
    int rc = out_cap_begin(owner);
    if (rc == 0) g_pass = pass ? 1 : 0;
    return rc;
}

int out_cap_passthrough(void) { return g_owner > 0 && g_pass; }

int out_cap_set_input(int32_t owner, const char *src, int n) {
    int k;
    if (owner <= 0 || owner != g_owner || n < 0 || (n > 0 && !src)) return OS_OUTCAP_BAD;
    if (!src) {            /* no buffer: the tasks read the keyboard again */
        g_in_n = g_in_pos = 0;
        g_in_set = 0;
        return 0;
    }
    if (n > OS_OUTCAP_IN_MAX) n = OS_OUTCAP_IN_MAX;
    for (k = 0; k < n; k++) g_in[k] = src[k];
    g_in_n = (uint32_t)n;
    g_in_pos = 0;
    g_in_set = 1;
    return n;
}

int out_cap_has_input(int32_t pid) { return g_in_set && out_cap_tracked(pid); }

int out_cap_in_read(int32_t pid, char *dst, int max) {
    uint32_t k = 0;
    if (!out_cap_has_input(pid)) return OS_STDIN_TTY;
    if (!dst || max <= 0) return 0;
    while (k < (uint32_t)max && g_in_pos < g_in_n) dst[k++] = g_in[g_in_pos++];
    return (int)k;
}

int out_cap_in_line(int32_t pid, char *dst, int max) {
    int k = 0;
    if (!out_cap_has_input(pid)) return OS_STDIN_TTY;
    if (!dst || max <= 0) return OS_STDIN_EOF;
    if (g_in_pos >= g_in_n) { dst[0] = 0; return OS_STDIN_EOF; }
    while (g_in_pos < g_in_n && k < max - 1) {
        char c = g_in[g_in_pos];
        if (c == '\n') { g_in_pos++; break; }
        dst[k++] = c;
        g_in_pos++;
    }
    dst[k] = 0;
    return k;
}

uint32_t out_cap_in_left(void) { return g_in_set ? g_in_n - g_in_pos : 0U; }
