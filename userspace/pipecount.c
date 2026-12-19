/* pipecount.c - Lot 157 proof program (test initrd only): a spawned
 * Ring 3 ELF that reads its piped standard input one line at a time with
 * SYS_GETS (the kernel serves the line from the pipeline buffer instead of
 * the keyboard and returns OS_STDIN_EOF at the end) and prints
 * "pipecount lines L bytes B longest W first <line>". */
#include "../include/os_syscalls.h"

static void put(char c) { asm volatile("int $0x80" : : "a"(1), "b"(c)); }
static void puts_raw(const char *s) { while (*s) put(*s++); }
static int has_input(void) {
    int r;
    asm volatile("int $0x80" : "=a"(r) : "a"(SYS_STDIN_READ), "b"(0), "c"(0) : "memory");
    return r != OS_STDIN_TTY;
}
static int gets_line(char *buf, int max) {
    int r;
    asm volatile("int $0x80" : "=a"(r) : "a"(5), "b"(buf), "c"(max) : "memory");
    return r;
}
static void put_uint(unsigned int v) {
    char t[12];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10U); v /= 10U; } while (v);
    while (n) put(t[--n]);
}

int main(void) {
    static char line[128], first[128];
    unsigned int lines = 0, bytes = 0, longest = 0;
    int n, k;
    first[0] = 0;
    if (!has_input()) { puts_raw("pipecount: no piped input\n"); return 1; }
    while ((n = gets_line(line, (int)sizeof(line))) >= 0) {
        if (lines == 0) { for (k = 0; k <= n; k++) first[k] = line[k]; }
        lines++;
        bytes += (unsigned int)n + 1U;
        if ((unsigned int)n > longest) longest = (unsigned int)n;
    }
    puts_raw("pipecount lines "); put_uint(lines);
    puts_raw(" bytes "); put_uint(bytes);
    puts_raw(" longest "); put_uint(longest);
    puts_raw(" first "); puts_raw(first);
    put('\n');
    return 0;
}
