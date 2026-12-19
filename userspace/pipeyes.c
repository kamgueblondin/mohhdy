/* pipeyes.c - Lot 158 (test initrd only): streams "y" (or argv[1]) to
 * stdout via SYS_PUTS until OS_PIPE_BROKEN (or max count if argv[2] given).
 * Proves streaming pipes stop an infinite writer cleanly when the downstream
 * reader (e.g. pipehead 5) exits. */
#include "../include/os_syscalls.h"

static int sys_puts_rc(const char *s) {
    int r;
    asm volatile("int $0x80" : "=a"(r) : "a"(SYS_PUTS), "b"(s) : "memory");
    return r;
}

static void sys_exit_now(int code) {
    asm volatile("int $0x80" : : "a"(SYS_EXIT), "b"(code) : "memory");
    for (;;) {}
}

static int parse_int(const char *s) {
    int v = 0;
    if (!s || !*s) return -1;
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s - '0');
        s++;
    }
    return *s ? -1 : v;
}

int main(int argc, char **argv) {
    const char *msg = (argc > 1 && argv && argv[1] && argv[1][0]) ? argv[1] : "y";
    int limit = (argc > 2 && argv && argv[2]) ? parse_int(argv[2]) : -1;
    int sent = 0;
    for (;;) {
        int rc = sys_puts_rc(msg);
        if (rc == OS_PIPE_BROKEN) sys_exit_now(0);
        sent++;
        if (limit >= 0 && sent >= limit) sys_exit_now(0);
    }
    return 0;
}
