/* test_lot157_stdin.c - Lot 157: the piped standard input of the
 * captured programs (kernel/out_capture.c): only the owner sets it, only
 * its captured descendants read it, from one shared offset, by chunks
 * (SYS_STDIN_READ) or by lines (SYS_GETS); the pass-through mode keeps the
 * output on the console; the bound is OS_OUTCAP_IN_MAX. */
#include <stdio.h>
#include <string.h>
#include "../../../kernel/out_capture.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void t_owner_only(void) {
    out_cap_reset();
    CHECK(out_cap_set_input(5, "x", 1) == OS_OUTCAP_BAD);       /* no capture */
    CHECK(out_cap_begin(5) == 0);
    CHECK(out_cap_set_input(6, "x", 1) == OS_OUTCAP_BAD);       /* not the owner */
    CHECK(out_cap_set_input(5, 0, 3) == OS_OUTCAP_BAD);         /* no bytes for 3 */
    CHECK(out_cap_set_input(5, "x", -1) == OS_OUTCAP_BAD);
    CHECK(out_cap_set_input(0, "x", 1) == OS_OUTCAP_BAD);
    CHECK(out_cap_set_input(5, "abc", 3) == 3);
    CHECK(out_cap_has_input(5) == 0);                            /* the owner reads the keyboard */
    CHECK(out_cap_end(5) == 0);
}

static void t_descendants_only(void) {
    char b[16];
    out_cap_reset();
    CHECK(out_cap_begin(5) == 0);
    CHECK(out_cap_set_input(5, "hello\n", 6) == 6);
    CHECK(out_cap_child(5, 9) == 1);
    CHECK(out_cap_child(9, 10) == 1);          /* grandchild joins */
    CHECK(out_cap_child(7, 11) == 0);          /* stranger */
    CHECK(out_cap_has_input(9) == 1);
    CHECK(out_cap_has_input(10) == 1);
    CHECK(out_cap_has_input(11) == 0);
    CHECK(out_cap_in_read(11, b, 16) == OS_STDIN_TTY);
    CHECK(out_cap_in_line(11, b, 16) == OS_STDIN_TTY);
    /* one shared offset, as one open file: the grandchild goes on */
    CHECK(out_cap_in_read(9, b, 2) == 2 && memcmp(b, "he", 2) == 0);
    CHECK(out_cap_in_read(10, b, 16) == 4 && memcmp(b, "llo\n", 4) == 0);
    CHECK(out_cap_in_read(9, b, 16) == 0);    /* end */
    CHECK(out_cap_in_read(9, b, 16) == 0);    /* stays at the end */
    CHECK(out_cap_in_left() == 0U);
    CHECK(out_cap_end(5) == 0);
    CHECK(out_cap_has_input(9) == 0);          /* closed with the capture */
    CHECK(out_cap_in_read(9, b, 16) == OS_STDIN_TTY);
}

static void t_lines(void) {
    char b[8];
    const char *in = "one\n\ntwo words\nlast";
    out_cap_reset();
    CHECK(out_cap_begin(3) == 0);
    CHECK(out_cap_child(3, 4) == 1);
    CHECK(out_cap_set_input(3, in, (int)strlen(in)) == (int)strlen(in));
    CHECK(out_cap_in_left() == (uint32_t)strlen(in));
    CHECK(out_cap_in_line(4, b, 8) == 3 && strcmp(b, "one") == 0);
    CHECK(out_cap_in_line(4, b, 8) == 0 && strcmp(b, "") == 0);       /* empty line, not the end */
    CHECK(out_cap_in_line(4, b, 8) == 7 && strcmp(b, "two wor") == 0); /* cut at max - 1 */
    CHECK(out_cap_in_line(4, b, 8) == 2 && strcmp(b, "ds") == 0);     /* the rest of the line */
    CHECK(out_cap_in_line(4, b, 8) == 4 && strcmp(b, "last") == 0);   /* no final newline */
    CHECK(out_cap_in_line(4, b, 8) == OS_STDIN_EOF && b[0] == 0);
    CHECK(out_cap_in_line(4, b, 8) == OS_STDIN_EOF);
    CHECK(out_cap_in_line(4, 0, 8) == OS_STDIN_EOF);
    CHECK(out_cap_in_line(4, b, 0) == OS_STDIN_EOF);
    /* lines and chunks share the offset */
    CHECK(out_cap_set_input(3, "ab\ncd\n", 6) == 6);
    CHECK(out_cap_in_line(4, b, 8) == 2);
    CHECK(out_cap_in_read(4, b, 8) == 3 && memcmp(b, "cd\n", 3) == 0);
    CHECK(out_cap_end(3) == 0);
}

static void t_empty_and_unset(void) {
    char b[8];
    out_cap_reset();
    CHECK(out_cap_begin(3) == 0);
    CHECK(out_cap_child(3, 4) == 1);
    CHECK(out_cap_has_input(4) == 0);
    CHECK(out_cap_in_read(4, b, 8) == OS_STDIN_TTY);   /* no input set: keyboard */
    CHECK(out_cap_set_input(3, "", 0) == 0);            /* an empty pipe: end at once */
    CHECK(out_cap_has_input(4) == 1);
    CHECK(out_cap_in_read(4, b, 8) == 0);
    CHECK(out_cap_in_line(4, b, 8) == OS_STDIN_EOF);
    CHECK(out_cap_set_input(3, 0, 0) == 0);             /* removed: keyboard again */
    CHECK(out_cap_has_input(4) == 0);
    CHECK(out_cap_in_read(4, b, 8) == OS_STDIN_TTY);
    CHECK(out_cap_set_input(3, "z", 1) == 1);           /* set again, offset back to 0 */
    CHECK(out_cap_in_read(4, b, 8) == 1 && b[0] == 'z');
    CHECK(out_cap_set_input(3, "yy", 2) == 2);
    CHECK(out_cap_in_read(4, b, 8) == 2 && b[0] == 'y');
    CHECK(out_cap_end(3) == 0);
}

static void t_bound(void) {
    static char big[OS_OUTCAP_IN_MAX + 100], got[OS_OUTCAP_IN_MAX + 100];
    int k, n, total = 0;
    for (k = 0; k < (int)sizeof(big); k++) big[k] = (char)('a' + k % 26);
    out_cap_reset();
    CHECK(out_cap_begin(3) == 0);
    CHECK(out_cap_child(3, 4) == 1);
    CHECK(out_cap_set_input(3, big, (int)sizeof(big)) == OS_OUTCAP_IN_MAX);
    while ((n = out_cap_in_read(4, got + total, 1000)) > 0) total += n;
    CHECK(total == OS_OUTCAP_IN_MAX);
    CHECK(memcmp(got, big, OS_OUTCAP_IN_MAX) == 0);
    CHECK(out_cap_end(3) == 0);
}

static void t_passthrough(void) {
    char b[16];
    out_cap_reset();
    CHECK(out_cap_begin_mode(3, 1) == 0);
    CHECK(out_cap_passthrough() == 1);
    CHECK(out_cap_child(3, 4) == 1);
    CHECK(out_cap_put(4, 'x') == 0);            /* printed on the console */
    CHECK(out_cap_total() == 0U);
    CHECK(out_cap_read(3, b, 16) == 0);
    CHECK(out_cap_set_input(3, "in", 2) == 2);
    CHECK(out_cap_in_read(4, b, 16) == 2);      /* input still served */
    CHECK(out_cap_begin_mode(9, 0) == OS_OUTCAP_BUSY);
    CHECK(out_cap_end(3) == 0);
    CHECK(out_cap_passthrough() == 0);
    /* a normal capture after a pass-through one captures again */
    CHECK(out_cap_begin_mode(3, 0) == 0);
    CHECK(out_cap_child(3, 4) == 1);
    CHECK(out_cap_put(4, 'y') == 1);
    CHECK(out_cap_read(3, b, 16) == 1 && b[0] == 'y');
    CHECK(out_cap_end(3) == 0);
}

static void t_owner_gone(void) {
    char b[4];
    out_cap_reset();
    CHECK(out_cap_begin(3) == 0);
    CHECK(out_cap_child(3, 4) == 1);
    CHECK(out_cap_set_input(3, "q", 1) == 1);
    CHECK(out_cap_task_gone(4) == 2);           /* the reader left */
    CHECK(out_cap_in_read(4, b, 4) == OS_STDIN_TTY);
    CHECK(out_cap_child(3, 5) == 1);
    CHECK(out_cap_has_input(5) == 1);
    CHECK(out_cap_task_gone(3) == 1);           /* the owner left: all released */
    CHECK(out_cap_has_input(5) == 0);
    CHECK(out_cap_in_left() == 0U);
}

int main(void) {
    t_owner_only();
    t_descendants_only();
    t_lines();
    t_empty_and_unset();
    t_bound();
    t_passthrough();
    t_owner_gone();
    printf("test_lot157_stdin: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
