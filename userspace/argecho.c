/* argecho.c - Lot 157 proof program (test initrd only): prints the argv
 * the kernel gave it (kernel/exec_args.h, start.s): "argecho argc N",
 * then "argv[K]=<TEXT>" per argument, so a shell test sees each
 * argument, quoted words kept whole, in a pipeline too. */
static void put(char c) { asm volatile("int $0x80" : : "a"(1), "b"(c)); }
static void puts_raw(const char *s) { while (*s) put(*s++); }
static void put_uint(unsigned int v) {
    char t[12];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10U); v /= 10U; } while (v);
    while (n) put(t[--n]);
}

int main(int argc, char **argv) {
    int k;
    puts_raw("argecho argc ");
    put_uint((unsigned int)argc);
    put('\n');
    for (k = 0; k < argc && k < 32; k++) {
        puts_raw("argv[");
        put_uint((unsigned int)k);
        puts_raw("]=<");
        puts_raw(argv[k] ? argv[k] : "(null)");
        puts_raw(">\n");
    }
    puts_raw(argc > 0 && argv[argc] == 0 ? "argecho end null\n" : "argecho end bad\n");
    return argc;
}
