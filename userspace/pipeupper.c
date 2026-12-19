/* pipeupper.c - Lot 157 proof program (test initrd only): a spawned
 * Ring 3 ELF in a shell pipeline. It reads its piped standard input with
 * SYS_STDIN_READ (kernel/out_capture.h), prints it in capitals through
 * SYS_PUTC and ends with a line "pipeupper N bytes". Without a piped
 * input (typed alone at the prompt) it says so and exits. */
#include "../include/os_syscalls.h"

static void put(char c) { asm volatile("int $0x80" : : "a"(1), "b"(c)); }
static void puts_raw(const char *s) { while (*s) put(*s++); }
static int stdin_read(char *buf, int max) {
    int r;
    asm volatile("int $0x80" : "=a"(r) : "a"(SYS_STDIN_READ), "b"(buf), "c"(max) : "memory");
    return r;
}
static void put_uint(unsigned int v) {
    char t[12];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10U); v /= 10U; } while (v);
    while (n) put(t[--n]);
}

int main(void) {
    static char chunk[256];
    unsigned int total = 0;
    int n, k, last = '\n';
    for (;;) {
        n = stdin_read(chunk, (int)sizeof(chunk));
        if (n == OS_STDIN_TTY) { puts_raw("pipeupper: no piped input\n"); return 1; }
        if (n <= 0) break;
        for (k = 0; k < n; k++) {
            char c = chunk[k];
            if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
            put(c);
            last = c;
        }
        total += (unsigned int)n;
    }
    if (last != '\n') put('\n');
    puts_raw("pipeupper ");
    put_uint(total);
    puts_raw(" bytes\n");
    return 0;
}
