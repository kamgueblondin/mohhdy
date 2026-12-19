/* test_lot158_redir.c - Lot 158: POSIX shell I/O redirections
 * (userspace/shell_redir.c). Host only. */
#include <stdio.h>
#include <string.h>
#include "shell_redir.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

typedef struct {
    char path[128];
    char data[4096];
    int  len;
    int  used;
} mem_file_t;

static mem_file_t g_fs[16];

static void fs_reset(void) { memset(g_fs, 0, sizeof(g_fs)); }

static int fs_read(const char *path, char *buf, int max) {
    int i;
    for (i = 0; i < 16; i++) {
        if (g_fs[i].used && strcmp(g_fs[i].path, path) == 0) {
            int n = g_fs[i].len < max ? g_fs[i].len : max;
            memcpy(buf, g_fs[i].data, (size_t)n);
            return n;
        }
    }
    return -1;
}

static int fs_write(const char *path, const char *buf, int len) {
    int i, free_i = -1;
    if (len < 0 || len > 4095) return -1;
    for (i = 0; i < 16; i++) {
        if (g_fs[i].used && strcmp(g_fs[i].path, path) == 0) { free_i = i; break; }
        if (!g_fs[i].used && free_i < 0) free_i = i;
    }
    if (free_i < 0) return -1;
    g_fs[free_i].used = 1;
    strncpy(g_fs[free_i].path, path, 127);
    g_fs[free_i].path[127] = 0;
    memcpy(g_fs[free_i].data, buf, (size_t)len);
    g_fs[free_i].data[len] = 0;
    g_fs[free_i].len = len;
    return len;
}

static const fsops_io_t MEM_IO = { 0, 0, fs_read, fs_write, 0, 0, 0, 0 };

static void test_detection_and_quoting(void) {
    CHECK(shredir_has_redir("echo hi > out.txt") == 1);
    CHECK(shredir_has_redir("echo hi >> out.txt") == 1);
    CHECK(shredir_has_redir("wc -l < in.txt") == 1);
    CHECK(shredir_has_redir("cat <<< 'hello world'") == 1);
    CHECK(shredir_has_redir("cmd 2> err.txt") == 1);
    CHECK(shredir_has_redir("cmd &> both.txt") == 1);
    CHECK(shredir_has_redir("echo 'a > b'") == 0);
    CHECK(shredir_has_redir("echo \"a >> b\"") == 0);
    CHECK(shredir_has_redir("echo a\\>b") == 0);
    CHECK(shredir_has_redir("ls -la /tmp") == 0);
    CHECK(shredir_has_redir(NULL) == 0);
}

static void test_parse_all_forms(void) {
    shredir_spec_t sp;

    CHECK(shredir_parse("echo hello > /tmp/a.txt", &sp) == SHREDIR_OK);
    CHECK(strcmp(sp.cmd, "echo hello") == 0);
    CHECK(sp.count == 1 && sp.has_stdout == 1 && sp.has_stdin == 0);
    CHECK(sp.items[0].kind == SHREDIR_OUT_TRUNC);
    CHECK(strcmp(sp.items[0].target, "/tmp/a.txt") == 0);

    CHECK(shredir_parse("printf 'x\n' >> log.txt 2> err.txt", &sp) == SHREDIR_OK);
    CHECK(strcmp(sp.cmd, "printf 'x\n'") == 0);
    CHECK(sp.count == 2 && sp.has_stdout == 1 && sp.has_stderr == 1);
    CHECK(sp.items[0].kind == SHREDIR_OUT_APPEND && strcmp(sp.items[0].target, "log.txt") == 0);
    CHECK(sp.items[1].kind == SHREDIR_ERR_TRUNC && strcmp(sp.items[1].target, "err.txt") == 0);

    CHECK(shredir_parse("cmd 1> out.txt 2>&1", &sp) == SHREDIR_OK);
    CHECK(strcmp(sp.cmd, "cmd") == 0);
    CHECK(sp.count == 2 && sp.has_stdout == 1 && sp.merge_err == 1);
    CHECK(sp.items[0].kind == SHREDIR_OUT_TRUNC);
    CHECK(sp.items[1].kind == SHREDIR_ERR_TO_OUT);

    CHECK(shredir_parse("cmd &>> all.log", &sp) == SHREDIR_OK);
    CHECK(sp.count == 1 && sp.has_stdout == 1 && sp.has_stderr == 1 && sp.merge_err == 1);
    CHECK(sp.items[0].kind == SHREDIR_BOTH_APPEND && strcmp(sp.items[0].target, "all.log") == 0);

    CHECK(shredir_parse("sort < /data/in.txt > /data/out.txt", &sp) == SHREDIR_OK);
    CHECK(strcmp(sp.cmd, "sort") == 0);
    CHECK(sp.count == 2 && sp.has_stdin == 1 && sp.has_stdout == 1);
    CHECK(sp.items[0].kind == SHREDIR_IN_FILE && strcmp(sp.items[0].target, "/data/in.txt") == 0);
    CHECK(sp.items[1].kind == SHREDIR_OUT_TRUNC && strcmp(sp.items[1].target, "/data/out.txt") == 0);

    CHECK(shredir_parse("wc -w <<< 'one two three'", &sp) == SHREDIR_OK);
    CHECK(strcmp(sp.cmd, "wc -w") == 0);
    CHECK(sp.count == 1 && sp.has_stdin == 1);
    CHECK(sp.items[0].kind == SHREDIR_HERESTRING && strcmp(sp.items[0].target, "one two three") == 0);

    /* Redirection before command words */
    CHECK(shredir_parse("< input.txt grep foo > output.txt", &sp) == SHREDIR_OK);
    CHECK(strcmp(sp.cmd, "grep foo") == 0);
    CHECK(sp.count == 2);

    /* Syntax & quote errors */
    CHECK(shredir_parse("echo hi >", &sp) == SHREDIR_E_SYNTAX);
    CHECK(shredir_parse("> only_file.txt", &sp) == SHREDIR_E_SYNTAX);
    CHECK(shredir_parse("echo 'open > file", &sp) == SHREDIR_E_QUOTE);
    CHECK(shredir_parse("echo hi > 'open", &sp) == SHREDIR_E_QUOTE);
    CHECK(shredir_strerror(SHREDIR_E_SYNTAX) != NULL);
}

static void test_io_execution(void) {
    shredir_spec_t sp;
    char in_buf[512], err_msg[128], check_buf[512];
    int in_len = 0, n;

    fs_reset();
    fs_write("/work/src.txt", "line1\nline2\n", 12);

    /* Read via < relative path */
    CHECK(shredir_parse("cat < src.txt", &sp) == SHREDIR_OK);
    CHECK(shredir_prepare_stdin(&MEM_IO, "/work", &sp, in_buf, (int)sizeof(in_buf), &in_len, err_msg, (int)sizeof(err_msg)) == SHREDIR_OK);
    CHECK(in_len == 12 && strcmp(in_buf, "line1\nline2\n") == 0);

    /* Missing file -> SHREDIR_E_IO */
    CHECK(shredir_parse("cat < nope.txt", &sp) == SHREDIR_OK);
    CHECK(shredir_prepare_stdin(&MEM_IO, "/work", &sp, in_buf, (int)sizeof(in_buf), &in_len, err_msg, (int)sizeof(err_msg)) == SHREDIR_E_IO);
    CHECK(strstr(err_msg, "nope.txt") != NULL);

    /* Herestring <<< adds trailing newline */
    CHECK(shredir_parse("tr a-z A-Z <<< \"mohhdy os\"", &sp) == SHREDIR_OK);
    CHECK(shredir_prepare_stdin(&MEM_IO, "/work", &sp, in_buf, (int)sizeof(in_buf), &in_len, err_msg, (int)sizeof(err_msg)) == SHREDIR_OK);
    CHECK(in_len == 10 && strcmp(in_buf, "mohhdy os\n") == 0);

    /* Truncate > then append >> */
    CHECK(shredir_parse("echo a > out.txt", &sp) == SHREDIR_OK);
    CHECK(shredir_apply_outputs(&MEM_IO, "/work", &sp, "first\n", 6, "", 0, err_msg, (int)sizeof(err_msg)) == SHREDIR_OK);
    CHECK(shredir_parse("echo b >> out.txt", &sp) == SHREDIR_OK);
    CHECK(shredir_apply_outputs(&MEM_IO, "/work", &sp, "second\n", 7, "", 0, err_msg, (int)sizeof(err_msg)) == SHREDIR_OK);
    n = fs_read("/work/out.txt", check_buf, (int)sizeof(check_buf) - 1);
    check_buf[n] = 0;
    CHECK(n == 13 && strcmp(check_buf, "first\nsecond\n") == 0);

    /* Merged stdout + stderr via 2>&1 and &> */
    CHECK(shredir_parse("cmd > merged.txt 2>&1", &sp) == SHREDIR_OK);
    CHECK(shredir_apply_outputs(&MEM_IO, "/work", &sp, "OUT\n", 4, "ERR\n", 4, err_msg, (int)sizeof(err_msg)) == SHREDIR_OK);
    n = fs_read("/work/merged.txt", check_buf, (int)sizeof(check_buf) - 1);
    check_buf[n] = 0;
    CHECK(n == 8 && strcmp(check_buf, "OUT\nERR\n") == 0);

    /* Separate stdout > and stderr 2> */
    CHECK(shredir_parse("cmd > o.txt 2> e.txt", &sp) == SHREDIR_OK);
    CHECK(shredir_apply_outputs(&MEM_IO, "/work", &sp, "ok\n", 3, "warn\n", 5, err_msg, (int)sizeof(err_msg)) == SHREDIR_OK);
    n = fs_read("/work/o.txt", check_buf, (int)sizeof(check_buf) - 1); check_buf[n] = 0;
    CHECK(strcmp(check_buf, "ok\n") == 0);
    n = fs_read("/work/e.txt", check_buf, (int)sizeof(check_buf) - 1); check_buf[n] = 0;
    CHECK(strcmp(check_buf, "warn\n") == 0);
}

int main(void) {
    test_detection_and_quoting();
    test_parse_all_forms();
    test_io_execution();
    printf("test_lot158_redir: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
