/* Lot 157: ed, patch, pr, csplit (shell_edit.c). Expectations come from
 * GNU ed 1.21, patch 2.7, coreutils pr and csplit on the host, script on a
 * pipe (tests in /workspace notes: 37 differential cases all equal). */
#include <stdio.h>
#include <string.h>
#include "shell_edit.h"

static int checks, fails;
static char out[65536], err[512];
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n  out [%s] err [%s]\n", __FILE__, __LINE__, #c, out, err); } } while (0)

#define NF 24
static char fname[NF][64];
static char fdata[NF][FSOPS_FILE_MAX + 8];
static int flen[NF], nfile;
static int find(const char *p) { int k; for (k = 0; k < nfile; k++) if (fname[k][0] && !strcmp(fname[k], p)) return k; return -1; }
static int m_read(const char *p, char *buf, int max) {
    int k = find(p), n;
    if (k < 0) return -1;
    n = flen[k] < max ? flen[k] : max;
    memcpy(buf, fdata[k], (size_t)n);
    return n;
}
static int m_write(const char *p, const char *buf, int n) {
    int k = find(p);
    if (k < 0) { k = nfile++; strcpy(fname[k], p); }
    memcpy(fdata[k], buf, (size_t)n);
    flen[k] = n;
    return n;
}
static int m_unlink(const char *p) { int k = find(p); if (k < 0) return -1; fname[k][0] = 0; return 0; }
static fsops_io_t io = { 0, 0, m_read, m_write, 0, m_unlink, 0, 0 };
static void put(const char *p, const char *d) { m_write(p, d, (int)strlen(d)); }
static const char *get(const char *p) { static char b[FSOPS_FILE_MAX + 1]; int k = find(p); if (k < 0) return 0; memcpy(b, fdata[k], (size_t)flen[k]); b[flen[k]] = 0; return b; }
static void o_fn(const char *s) { strncat(out, s, sizeof(out) - strlen(out) - 1); }
static void e_fn(const char *s) { strncat(err, s, sizeof(err) - strlen(err) - 1); }

static int run(const char *tool, const char *words, const char *in) {
    static char a[16][128];
    int n = 0, k = 0;
    out[0] = err[0] = 0;
    while (words[k] && n < 16) {
        int j = 0;
        while (words[k] == ' ') k++;
        if (!words[k]) break;
        while (words[k] && words[k] != ' ' && j < 127) a[n][j++] = words[k++];
        a[n++][j] = 0;
    }
    if (in) put("/dev/stdin", in); else m_unlink("/dev/stdin");
    return shed_run(&io, "/w", shed_lookup(tool), a, n, "2026-12-12 20:39", o_fn, e_fn);
}
static void reset(void) {
    nfile = 0;
    put("/w/a.txt", "1\n2\n3\n4\n5\n6\n7\n8\n");
    put("/w/c.txt", "a\nX1\nb\nX2\nc\n");
    put("/w/o.txt", "x\ny\n1\n2\n3\n4\n5\n6\n7\n8\n");
}

static const char *P1 = "--- a/a.txt\n+++ b/a.txt\n@@ -2,7 +2,7 @@\n 2\n 3\n 4\n-5\n+five\n 6\n 7\n 8\n";

int main(void) {
    char buf[4096];
    int n;
    CHECK(shed_lookup("ed") == SHED_ED && shed_lookup("csplit") == SHED_CSPLIT && shed_lookup("vi") < 0);
    CHECK(!strcmp(shed_name(SHED_PATCH), "patch"));

    /* ---- ed ---- */
    reset();
    CHECK(run("ed", "a.txt", "2d\nw\nq\n") == 0 && !strcmp(out, "16\n14\n") && !strcmp(get("/w/a.txt"), "1\n3\n4\n5\n6\n7\n8\n"));
    reset();
    CHECK(run("ed", "-s a.txt", "1,3p\n$p\n=\n.=\n") == 0 && !strcmp(out, "1\n2\n3\n8\n8\n8\n"));
    reset();
    CHECK(run("ed", "-s a.txt", "2,4d\n,p\nu\n,n\n") == 0 && !strcmp(out, "1\n5\n6\n7\n8\n1\t1\n2\t2\n3\t3\n4\t4\n5\t5\n6\t6\n7\t7\n8\t8\n"));
    reset();
    CHECK(run("ed", "-s a.txt", "s/3/three/\n3s/3/three/p\n1p\n") == 2 && !strcmp(out, "?\nthree\n1\n?\n"));
    reset();
    CHECK(run("ed", "-s a.txt", "/5/\n?2?\n+2p\n-p\n") == 0 && !strcmp(out, "5\n2\n4\n3\n"));
    reset();
    CHECK(run("ed", "-s a.txt", "2a\nnew1\nnew2\n.\n0i\ntop\n.\n5c\nC\n.\n,p\nw out.txt\n") == 0 &&
          !strcmp(out, "top\n1\n2\nnew1\nC\n3\n4\n5\n6\n7\n8\n") && !strcmp(get("/w/out.txt"), "top\n1\n2\nnew1\nC\n3\n4\n5\n6\n7\n8\n"));
    reset();
    CHECK(run("ed", "-s a.txt", "g/[246]/d\n,p\nv/1/s/$/!/\n,p\n") == 2 && !strcmp(out, "1\n3\n5\n7\n8\n1\n3!\n5!\n7!\n8!\n?\n"));
    reset();
    CHECK(run("ed", "-s a.txt", "1,2j\n,p\n2,3m0\n,p\n1t$\n,l\nQ\n") == 0 &&
          !strcmp(out, "12\n3\n4\n5\n6\n7\n8\n3\n4\n12\n5\n6\n7\n8\n3$\n4$\n12$\n5$\n6$\n7$\n8$\n3$\n"));
    reset();
    CHECK(run("ed", "-s a.txt", "zz\n9p\n1p\nq\n") == 1 && !strcmp(out, "?\n?\n1\n"));
    reset();
    CHECK(run("ed", "-s a.txt", "1d\nq\nq\n") == 1 && !strcmp(out, "?\n") && !strcmp(get("/w/a.txt"), "1\n2\n3\n4\n5\n6\n7\n8\n"));
    reset();
    CHECK(run("ed", "-s a.txt", "s/\\(.\\)/<\\1>/\n2,4s/./&&/g\n,p\nka\n1p\n'ap\n") == 2 &&
          !strcmp(out, "1\n22\n33\n44\n5\n6\n7\n<8>\n1\n<8>\n?\n"));
    reset();
    CHECK(run("ed", "-s", "a\nhi\nthere\n.\n,p\nw n.txt\nq\n") == 0 && !strcmp(out, "hi\nthere\n") && !strcmp(get("/w/n.txt"), "hi\nthere\n"));
    reset();
    CHECK(run("ed", "a.txt", 0) == 1 && strstr(err, "entree standard") != 0);
    /* the pure helper */
    { int rc0 = shed_ed_exec("a\nb\n", 4, ",s/./X&/\n$a\nc\n.\n", 16, buf, (int)sizeof(buf), &n, 0);
      CHECK(rc0 == 2 && !strcmp(buf, "Xa\nXb\nc\n") && n == 8); }
    CHECK(shed_ed_exec("a\nb", 3, "1d\nu\n2s/b/B/\nQ\n", 15, buf, (int)sizeof(buf), &n, 0) == 0 && !strcmp(buf, "a\nB\n"));

    /* ---- patch ---- */
    reset();
    CHECK(run("patch", "-p1", P1) == 0 && !strcmp(out, "patching file a.txt\n") && !strcmp(get("/w/a.txt"), "1\n2\n3\n4\nfive\n6\n7\n8\n"));
    CHECK(run("patch", "-p1 -R", P1) == 0 && !strcmp(get("/w/a.txt"), "1\n2\n3\n4\n5\n6\n7\n8\n"));
    reset();
    CHECK(run("patch", "-p1 o.txt", P1) == 0 && !strcmp(out, "patching file o.txt\nHunk #1 succeeded at 4 (offset 2 lines).\n") &&
          !strcmp(get("/w/o.txt"), "x\ny\n1\n2\n3\n4\nfive\n6\n7\n8\n") && !strcmp(get("/w/o.txt.orig"), "x\ny\n1\n2\n3\n4\n5\n6\n7\n8\n"));
    reset();
    CHECK(run("patch", "--dry-run -p1", P1) == 0 && !strcmp(out, "checking file a.txt\n") && !strcmp(get("/w/a.txt"), "1\n2\n3\n4\n5\n6\n7\n8\n"));
    reset();
    CHECK(run("patch", "-s -p1", P1) == 0 && out[0] == 0);
    reset();
    CHECK(run("patch", "", "--- a.txt\n+++ a.txt\n@@ -1,3 +1,3 @@\n 1\n-2\n+TWO\n 3\n@@ -7,2 +7,3 @@\n 7\n 8\n+9\n@@ -4,1 +4,1 @@\n-nope\n+X\n") == 1 &&
          !strcmp(out, "patching file a.txt\nHunk #3 FAILED at 5.\n1 out of 3 hunks FAILED -- saving rejects to file a.txt.rej\n") &&
          !strcmp(get("/w/a.txt"), "1\nTWO\n3\n4\n5\n6\n7\n8\n9\n") &&
          !strcmp(get("/w/a.txt.rej"), "--- a.txt\n+++ a.txt\n@@ -5 +5 @@\n-nope\n+X\n"));
    reset();
    CHECK(run("patch", "-p1", "--- /dev/null\n+++ b/new.txt\n@@ -0,0 +1,2 @@\n+hello\n+world\n\\ No newline at end of file\n"
                               "--- a/c.txt\n+++ /dev/null\n@@ -1,5 +0,0 @@\n-a\n-X1\n-b\n-X2\n-c\n") == 0 &&
          !strcmp(out, "patching file new.txt\npatching file c.txt\n") && !strcmp(get("/w/new.txt"), "hello\nworld") && get("/w/c.txt") == 0);
    reset();
    CHECK(run("patch", "-p1", 0) == 2 && strstr(err, "pas de patch") != 0);
    CHECK(run("patch", "", "just text\n") == 2 && strstr(err, "aucun diff") != 0);
    CHECK(run("patch", "-p x", P1) == 2);
    reset();
    put("/w/p.diff", P1);
    CHECK(run("patch", "-p1 -i p.diff", 0) == 0 && !strcmp(get("/w/a.txt"), "1\n2\n3\n4\nfive\n6\n7\n8\n"));

    /* ---- pr ---- */
    reset();
    CHECK(run("pr", "-h HDR -l 12 c.txt", 0) == 0 &&
          !strcmp(out, "\n\n2026-12-12 20:39                       HDR                        Page 1\n\n\na\nX1\n\n\n\n\n\n"
                       "\n\n2026-12-12 20:39                       HDR                        Page 2\n\n\nb\nX2\n\n\n\n\n\n"
                       "\n\n2026-12-12 20:39                       HDR                        Page 3\n\n\nc\n\n\n\n\n\n\n"));
    CHECK(run("pr", "-t -3 -w 30 o.txt", 0) == 0 && !strcmp(out, "x\t  3\t    6\ny\t  4\t    7\n1\t  5\t    8\n2\n"));
    CHECK(run("pr", "-t -n c.txt", 0) == 0 && !strcmp(out, "    1\ta\n    2\tX1\n    3\tb\n    4\tX2\n    5\tc\n"));
    CHECK(run("pr", "-t -d -o 3 c.txt", 0) == 0 && !strcmp(out, "   a\n\n   X1\n\n   b\n\n   X2\n\n   c\n\n"));
    CHECK(run("pr", "-t", "p\nq\n") == 0 && !strcmp(out, "p\nq\n"));
    CHECK(run("pr", "-w 2 c.txt", 0) == 1);
    CHECK(run("pr", "nofile", 0) == 1 && strstr(err, "introuvable") != 0);

    /* ---- csplit ---- */
    reset();
    CHECK(run("csplit", "c.txt /X/ {*}", 0) == 0 && !strcmp(out, "2\n5\n5\n") && !strcmp(get("/w/xx00"), "a\n") &&
          !strcmp(get("/w/xx01"), "X1\nb\n") && !strcmp(get("/w/xx02"), "X2\nc\n"));
    reset();
    CHECK(run("csplit", "c.txt 3 /X/+1", 0) == 0 && !strcmp(out, "5\n5\n2\n") && !strcmp(get("/w/xx01"), "b\nX2\n"));
    reset();
    CHECK(run("csplit", "c.txt /nomatch/", 0) == 1 && !strcmp(out, "12\n") && strstr(err, "match not found") != 0 && get("/w/xx00") == 0);
    reset();
    CHECK(run("csplit", "-k c.txt /X/ /nomatch/", 0) == 1 && !strcmp(get("/w/xx00"), "a\n") && !strcmp(get("/w/xx01"), "X1\nb\nX2\nc\n"));
    reset();
    CHECK(run("csplit", "-f part -n 3 -s a.txt 3 6", 0) == 0 && out[0] == 0 && !strcmp(get("/w/part000"), "1\n2\n") &&
          !strcmp(get("/w/part001"), "3\n4\n5\n") && !strcmp(get("/w/part002"), "6\n7\n8\n"));
    reset();
    CHECK(run("csplit", "a.txt 2 {2}", 0) == 0 && !strcmp(out, "2\n4\n4\n6\n"));
    reset();
    CHECK(run("csplit", "c.txt %X1% /X2/", 0) == 0 && !strcmp(out, "5\n5\n") && !strcmp(get("/w/xx00"), "X1\nb\n"));
    reset();
    CHECK(run("csplit", "a.txt 20", 0) == 1 && strstr(err, "out of range") != 0);
    reset();
    CHECK(run("csplit", "a.txt /5/-1 /7/", 0) == 0 && !strcmp(out, "6\n6\n4\n"));
    reset();
    CHECK(run("csplit", "-z c.txt /a/ /X/ {*}", 0) == 0 && !strcmp(out, "2\n5\n5\n") && !strcmp(get("/w/xx00"), "a\n"));
    CHECK(run("csplit", "c.txt", 0) == 1 && strstr(err, "usage") != 0);

    printf("test_lot157_edit: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
