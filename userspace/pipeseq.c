/* pipeseq.c - Lot 158 (test initrd only): emits numbers 1..N (or start..end)
 * one per line via SYS_PUTS. Used to stream > 16 KiB through concurrent Ring 3
 * ELF pipelines (e.g. pipeseq 5000 | pipeupper | pipecount). */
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

static int parse_int(const char *s, int defv) {
    int v = 0, neg = 0;
    if (!s || !*s) return defv;
    if (*s == '-') { neg = 1; s++; }
    if (!(*s >= '0' && *s <= '9')) return defv;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
    return neg ? -v : v;
}

static void fmt_line(char *out, const char *pfx, int n) {
    char tmp[16];
    int k = 0, p = 0;
    if (pfx) {
        while (pfx[p] && p < 32) { out[p] = pfx[p]; p++; }
    }
    if (n == 0) { out[p++] = '0'; out[p] = 0; return; }
    if (n < 0) { out[p++] = '-'; n = -n; }
    while (n > 0 && k < 15) { tmp[k++] = (char)('0' + (n % 10)); n /= 10; }
    while (k > 0) out[p++] = tmp[--k];
    out[p] = 0;
}

int main(int argc, char **argv) {
    int first = 1, last = 10, i;
    const char *pfx = 0;
    char buf[64];
    if (argc == 2 && argv && argv[1]) {
        last = parse_int(argv[1], 10);
    } else if (argc >= 3 && argv && argv[1] && argv[2]) {
        first = parse_int(argv[1], 1);
        last = parse_int(argv[2], 10);
        if (argc >= 4 && argv[3]) pfx = argv[3];
    }
    for (i = first; i <= last; i++) {
        fmt_line(buf, pfx, i);
        if (sys_puts_rc(buf) == OS_PIPE_BROKEN) sys_exit_now(0);
    }
    sys_exit_now(0);
    return 0;
}
