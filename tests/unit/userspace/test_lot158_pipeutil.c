/* test_lot158_pipeutil.c - Lot 158: envsubst, colrm, sponge, semver, ini
 * (userspace/shell_pipeutil.c). Host only. */
#include <stdio.h>
#include <string.h>
#include "shell_pipeutil.h"
#include "shell_json.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static char g_out[16384], g_err[1024];
static void cap_out(const char *s) {
    size_t n = strlen(g_out), m = strlen(s);
    if (n + m + 1 < sizeof(g_out)) memcpy(g_out + n, s, m + 1);
}
static void cap_err(const char *s) {
    size_t n = strlen(g_err), m = strlen(s);
    if (n + m + 1 < sizeof(g_err)) memcpy(g_err + n, s, m + 1);
}

typedef struct { char path[128]; char data[4096]; int len; int used; } mf_t;
static mf_t g_fs[8];
static int fs_r(const char *p, char *b, int m) {
    int i;
    for (i = 0; i < 8; i++) if (g_fs[i].used && strcmp(g_fs[i].path, p) == 0) {
        int n = g_fs[i].len < m ? g_fs[i].len : m;
        memcpy(b, g_fs[i].data, (size_t)n);
        return n;
    }
    return -1;
}
static int fs_w(const char *p, const char *b, int l) {
    int i, fi = -1;
    for (i = 0; i < 8; i++) {
        if (g_fs[i].used && strcmp(g_fs[i].path, p) == 0) { fi = i; break; }
        if (!g_fs[i].used && fi < 0) fi = i;
    }
    if (fi < 0 || l > 4095) return -1;
    g_fs[fi].used = 1;
    strncpy(g_fs[fi].path, p, 127); g_fs[fi].path[127] = 0;
    memcpy(g_fs[fi].data, b, (size_t)l); g_fs[fi].data[l] = 0;
    g_fs[fi].len = l;
    return l;
}
static const fsops_io_t MEM_IO = { 0, 0, fs_r, fs_w, 0, 0, 0, 0 };

static const char *mock_env(void *ctx, const char *name) {
    (void)ctx;
    if (strcmp(name, "USER") == 0) return "blondin";
    if (strcmp(name, "OS") == 0) return "Mohhdy";
    if (strcmp(name, "LOT") == 0) return "158";
    return NULL;
}

static void test_envsubst(void) {
    char args[2][128];
    const char *tpl = "Hello $USER on ${OS} lot $LOT ($MISSING)\n";
    g_out[0] = 0; g_err[0] = 0;
    CHECK(shpu_envsubst(mock_env, NULL, args, 0, tpl, (int)strlen(tpl), cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "Hello blondin on Mohhdy lot 158 ()\n") == 0);

    strcpy(args[0], "$USER $LOT");
    g_out[0] = 0;
    CHECK(shpu_envsubst(mock_env, NULL, args, 1, tpl, (int)strlen(tpl), cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "Hello blondin on ${OS} lot 158 ($MISSING)\n") == 0);
}

static void test_colrm(void) {
    char args[2][128];
    const char *txt = "abcdefg\n1234567\n";
    strcpy(args[0], "3"); strcpy(args[1], "5");
    g_out[0] = 0;
    CHECK(shpu_colrm(args, 2, txt, (int)strlen(txt), cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "abfg\n1267\n") == 0);

    strcpy(args[0], "4");
    g_out[0] = 0;
    CHECK(shpu_colrm(args, 1, txt, (int)strlen(txt), cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "abc\n123\n") == 0);
}

static void test_sponge(void) {
    char args[2][128], buf[128];
    int n;
    memset(g_fs, 0, sizeof(g_fs));
    strcpy(args[0], "out.txt");
    CHECK(shpu_sponge(&MEM_IO, "/d", args, 1, "line1\n", 6, cap_out, cap_err) == 0);
    strcpy(args[0], "-a"); strcpy(args[1], "out.txt");
    CHECK(shpu_sponge(&MEM_IO, "/d", args, 2, "line2\n", 6, cap_out, cap_err) == 0);
    n = fs_r("/d/out.txt", buf, (int)sizeof(buf) - 1); buf[n] = 0;
    CHECK(strcmp(buf, "line1\nline2\n") == 0);
}

static void test_semver(void) {
    char args[4][128];

    strcpy(args[0], "valid"); strcpy(args[1], "1.2.3-alpha.1+build.42");
    g_out[0] = 0;
    CHECK(shpu_semver(args, 2, "", 0, cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "valid\n") == 0);

    strcpy(args[1], "01.2.3");
    g_out[0] = 0;
    CHECK(shpu_semver(args, 2, "", 0, cap_out, cap_err) == 1);

    strcpy(args[0], "cmp"); strcpy(args[1], "1.0.0-alpha.1"); strcpy(args[2], "1.0.0-alpha.beta");
    g_out[0] = 0;
    CHECK(shpu_semver(args, 3, "", 0, cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "-1\n") == 0);

    strcpy(args[1], "1.0.0-rc.1"); strcpy(args[2], "1.0.0");
    g_out[0] = 0;
    CHECK(shpu_semver(args, 3, "", 0, cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "-1\n") == 0);

    strcpy(args[0], "bump"); strcpy(args[1], "minor"); strcpy(args[2], "1.2.9");
    g_out[0] = 0;
    CHECK(shpu_semver(args, 3, "", 0, cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "1.3.0\n") == 0);

    strcpy(args[0], "sort");
    {
        const char *vs = "2.0.0\n1.0.0-alpha\n1.0.0\n1.0.0-beta.2\n1.0.0-beta.11\n";
        g_out[0] = 0;
        CHECK(shpu_semver(args, 1, vs, (int)strlen(vs), cap_out, cap_err) == 0);
        CHECK(strcmp(g_out, "1.0.0-alpha\n1.0.0-beta.2\n1.0.0-beta.11\n1.0.0\n2.0.0\n") == 0);
    }
}

static void test_ini_and_json_pipe(void) {
    char args[5][128];
    const char *cfg =
        "# config\n"
        "[net]\n"
        "host = 10.0.2.2\n"
        "port = 8080\n"
        "[pipe]\n"
        "ring = 4096\n";
    memset(g_fs, 0, sizeof(g_fs));
    fs_w("/etc/app.ini", cfg, (int)strlen(cfg));

    strcpy(args[0], "sections"); strcpy(args[1], "/etc/app.ini");
    g_out[0] = 0;
    CHECK(shpu_ini(&MEM_IO, "/", args, 2, "", 0, cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "net\npipe\n") == 0);

    strcpy(args[0], "get"); strcpy(args[1], "net"); strcpy(args[2], "port"); strcpy(args[3], "/etc/app.ini");
    g_out[0] = 0;
    CHECK(shpu_ini(&MEM_IO, "/", args, 4, "", 0, cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "8080\n") == 0);

    strcpy(args[0], "set"); strcpy(args[1], "/etc/app.ini"); strcpy(args[2], "net"); strcpy(args[3], "port"); strcpy(args[4], "9090");
    CHECK(shpu_ini(&MEM_IO, "/", args, 5, "", 0, cap_out, cap_err) == 0);

    strcpy(args[0], "get"); strcpy(args[1], "net"); strcpy(args[2], "port"); strcpy(args[3], "/etc/app.ini");
    g_out[0] = 0;
    CHECK(shpu_ini(&MEM_IO, "/", args, 4, "", 0, cap_out, cap_err) == 0);
    CHECK(strcmp(g_out, "9090\n") == 0);

    strcpy(args[0], "to-json"); strcpy(args[1], "/etc/app.ini");
    g_out[0] = 0;
    CHECK(shpu_ini(&MEM_IO, "/", args, 2, "", 0, cap_out, cap_err) == 0);
    {
        char jbuf[1024], jargs[2][128];
        strncpy(jbuf, g_out, sizeof(jbuf) - 1); jbuf[sizeof(jbuf) - 1] = 0;
        g_out[0] = 0;
        strcpy(jargs[0], "-r"); strcpy(jargs[1], ".net.port");
        CHECK(shjson_cli(NULL, "/", jargs, 2, jbuf, (int)strlen(jbuf), cap_out, cap_err) == 0);
        CHECK(strcmp(g_out, "9090\n") == 0);
    }

    strcpy(args[0], "del"); strcpy(args[1], "/etc/app.ini"); strcpy(args[2], "net"); strcpy(args[3], "port");
    CHECK(shpu_ini(&MEM_IO, "/", args, 4, "", 0, cap_out, cap_err) == 0);
    strcpy(args[0], "get"); strcpy(args[1], "net"); strcpy(args[2], "port"); strcpy(args[3], "/etc/app.ini");
    CHECK(shpu_ini(&MEM_IO, "/", args, 4, "", 0, cap_out, cap_err) == 1);
}

int main(void) {
    test_envsubst();
    test_colrm();
    test_sponge();
    test_semver();
    test_ini_and_json_pipe();
    printf("test_lot158_pipeutil: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
