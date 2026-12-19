/* pipehead.c - Lot 158 (test initrd only): reads up to N lines (default 10,
 * or argv[1]) from stdin via SYS_GETS, prints them, and exits immediately so
 * the kernel closes its read end and signals OS_PIPE_BROKEN upstream. */
#include "../include/os_syscalls.h"

static int sys_gets_line(char *buf, int max) {
    int r;
    asm volatile("int $0x80" : "=a"(r) : "a"(SYS_GETS), "b"(buf), "c"(max) : "memory");
    return r;
}

static void sys_puts_line(const char *s) {
    asm volatile("int $0x80" : : "a"(SYS_PUTS), "b"(s) : "memory");
}

static void sys_exit_now(int code) {
    asm volatile("int $0x80" : : "a"(SYS_EXIT), "b"(code) : "memory");
    for (;;) {}
}

static int parse_n(const char *s) {
    int v = 0;
    if (!s || !*s) return 10;
    if (*s == '-' && s[1] == 'n') s += 2;
    while (*s == ' ') s++;
    if (!*s) return 10;
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s - '0');
        s++;
    }
    return v;
}

int main(int argc, char **argv) {
    static char line[256];
    int want = 10, got = 0;
    if (argc > 1 && argv && argv[1]) {
        if (argv[1][0] == '-' && argv[1][1] == 'n' && argv[1][2] == 0 && argc > 2 && argv[2])
            want = parse_n(argv[2]);
        else
            want = parse_n(argv[1]);
    }
    while (got < want) {
        int r = sys_gets_line(line, (int)sizeof(line));
        if (r == OS_STDIN_EOF) break;
        sys_puts_line(line);
        got++;
    }
    sys_exit_now(0);
    return 0;
}
