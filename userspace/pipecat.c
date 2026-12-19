/* pipecat.c - Lot 158 (test initrd only): streaming pass-through filter.
 * Reads chunks via SYS_STDIN_READ and forwards every byte via SYS_PUTC until
 * EOF (0) or OS_PIPE_BROKEN. */
#include "../include/os_syscalls.h"

static int sys_stdin_read(char *buf, int max) {
    int r;
    asm volatile("int $0x80" : "=a"(r) : "a"(SYS_STDIN_READ), "b"(buf), "c"(max) : "memory");
    return r;
}

static int sys_putc_rc(char c) {
    int r;
    asm volatile("int $0x80" : "=a"(r) : "a"(SYS_PUTC), "b"((unsigned char)c) : "memory");
    return r;
}

static void sys_exit_now(int code) {
    asm volatile("int $0x80" : : "a"(SYS_EXIT), "b"(code) : "memory");
    for (;;) {}
}

int main(void) {
    static char buf[512];
    for (;;) {
        int n = sys_stdin_read(buf, (int)sizeof(buf));
        int i;
        if (n <= 0) break;
        for (i = 0; i < n; i++) {
            if (sys_putc_rc(buf[i]) == OS_PIPE_BROKEN) sys_exit_now(0);
        }
    }
    sys_exit_now(0);
    return 0;
}
