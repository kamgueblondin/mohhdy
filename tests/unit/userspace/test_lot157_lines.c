/* test_lot157_lines.c - Lot 157: POSIX grep, head, tail, sort and wc
 * (userspace/shell_lines.c) over an in-memory VFS. Every expected output
 * below was printed by GNU grep 3.11 and coreutils 9.4 (LC_ALL=C) on the
 * same files. */
#include <stdio.h>
#include <string.h>
#include "shell_lines.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n  out [%s] err [%s]\n", __FILE__, __LINE__, #c, out, err); } } while (0)

#define NF 16
static char fname[NF][64];
static char fdata[NF][FSOPS_FILE_MAX + 8];
static int flen[NF], nfile;
static char out[140000], err[512];
static int find(const char *p) { int k; for (k = 0; k < nfile; k++) if (!strcmp(fname[k], p)) return k; return -1; }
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
static fsops_io_t io = { 0, 0, m_read, m_write, 0, 0, 0, 0 };
static char big[16384];
static void put(const char *p, const char *d) { m_write(p, d, (int)strlen(d)); }
static void o_fn(const char *s) { strncat(out, s, sizeof(out) - strlen(out) - 1); }
static void e_fn(const char *s) { strncat(err, s, sizeof(err) - strlen(err) - 1); }
static int run(const char *tool, const char *words) {
    static char args[16][128];
    char tmp[512], *p, *q;
    int argc = 0;
    out[0] = 0; err[0] = 0;
    strcpy(tmp, words);
    p = tmp;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        q = p;
        if (*p == '\'') { p++; q = p; while (*q && *q != '\'') q++; }
        else while (*q && *q != ' ') q++;
        if (*q) *q++ = 0;
        strcpy(args[argc++], p);
        p = q;
    }
    return shln_run(&io, "/w", shln_lookup(tool), args, argc, o_fn, e_fn);
}

static void setup(void) {
    nfile = 0;
    put("/w/f.txt", "alpha 10\nBeta 2\ngamma 33\nbeta 2\nalphabet 1\n");
    put("/w/g.txt", "x\ny");
}

static void t_grep(void) {
    setup();
    CHECK(run("grep", "-n -i beta f.txt") == 0 && !strcmp(out, "2:Beta 2\n4:beta 2\n"));
    CHECK(run("grep", "-c alpha f.txt") == 0 && !strcmp(out, "2\n"));
    CHECK(run("grep", "-w alpha f.txt") == 0 && !strcmp(out, "alpha 10\n"));
    CHECK(run("grep", "-x 'beta 2' f.txt") == 0 && !strcmp(out, "beta 2\n"));
    CHECK(run("grep", "-o -E [0-9]+ f.txt") == 0 && !strcmp(out, "10\n2\n33\n2\n1\n"));
    CHECK(run("grep", "-v a f.txt") == 1 && out[0] == 0);
    CHECK(run("grep", "-l x f.txt g.txt") == 0 && !strcmp(out, "g.txt\n"));
    CHECK(run("grep", "-E a(l|m) f.txt g.txt") == 0);
    CHECK(!strcmp(out, "f.txt:alpha 10\nf.txt:gamma 33\nf.txt:alphabet 1\n"));
    CHECK(run("grep", "zz f.txt") == 1 && out[0] == 0);
    CHECK(run("grep", "-h a f.txt g.txt") == 0 && !strncmp(out, "alpha 10\n", 9));
    CHECK(run("grep", "-H -c y g.txt") == 0 && !strcmp(out, "g.txt:1\n"));
    CHECK(run("grep", "-F a.p f.txt") == 1);                 /* fixed: the dot is a dot */
    CHECK(run("grep", "a.p f.txt") == 0 && !strcmp(out, "alpha 10\nalphabet 1\n"));   /* alp */
    CHECK(run("grep", "l.h f.txt") == 0 && !strcmp(out, "alpha 10\nalphabet 1\n"));
    CHECK(run("grep", "-F -i -o ALP f.txt") == 0 && !strcmp(out, "alp\nalp\n"));
    CHECK(run("grep", "-q gamma f.txt nope") == 0 && out[0] == 0);  /* -q: a match wins */
    CHECK(run("grep", "gamma f.txt nope") == 2 && !strcmp(out, "f.txt:gamma 33\n"));
    CHECK(strstr(err, "nope: fichier introuvable") != 0);
    CHECK(run("grep", "-e -x f.txt") == 1);                  /* -e: a pattern that starts with - */
    CHECK(run("grep", "-n -v -e a g.txt") == 0 && !strcmp(out, "1:x\n2:y\n"));
    CHECK(run("grep", "-E a( f.txt") == 2 && strstr(err, "motif invalide"));
    CHECK(run("grep", "") == 2 && strstr(err, "motif manquant"));
    CHECK(run("grep", "-Z a f.txt") == 2 && strstr(err, "option inconnue: -Z"));
    CHECK(run("grep", "-e") == 2);
    put("/dev/stdin", "one\ntwo\nthree\n");
    CHECK(run("grep", "-c o") == 0 && !strcmp(out, "2\n"));
    CHECK(run("grep", "-n t -") == 0 && !strcmp(out, "2:two\n3:three\n"));
    CHECK(run("grep", "-w -o -E t[a-z]* f.txt -") == 0);     /* names shown for two inputs */
    CHECK(!strcmp(out, "(standard input):two\n(standard input):three\n"));
}

static void t_head_tail(void) {
    setup();
    CHECK(run("head", "-n 2 f.txt") == 0 && !strcmp(out, "alpha 10\nBeta 2\n"));
    CHECK(run("head", "-n -3 f.txt") == 0 && !strcmp(out, "alpha 10\nBeta 2\n"));
    CHECK(run("head", "-c 5 f.txt") == 0 && !strcmp(out, "alpha"));
    CHECK(run("head", "-2 f.txt") == 0 && !strcmp(out, "alpha 10\nBeta 2\n"));
    CHECK(run("head", "-n2 f.txt") == 0 && !strcmp(out, "alpha 10\nBeta 2\n"));
    CHECK(run("tail", "-n 2 f.txt") == 0 && !strcmp(out, "beta 2\nalphabet 1\n"));
    CHECK(run("tail", "-n +4 f.txt") == 0 && !strcmp(out, "beta 2\nalphabet 1\n"));
    CHECK(run("tail", "+4 f.txt") == 0 && !strcmp(out, "beta 2\nalphabet 1\n"));
    CHECK(run("tail", "-c 3 f.txt") == 0 && !strcmp(out, " 1\n"));
    CHECK(run("tail", "-c +43 f.txt") == 0 && !strcmp(out, "\n"));
    CHECK(run("head", "-n1 f.txt g.txt") == 0 && !strcmp(out, "==> f.txt <==\nalpha 10\n\n==> g.txt <==\nx\n"));
    CHECK(run("tail", "-n 1 g.txt") == 0 && !strcmp(out, "y"));
    CHECK(run("head", "-q -n 1 f.txt g.txt") == 0 && !strcmp(out, "alpha 10\nx\n"));
    CHECK(run("head", "-v -n 1 g.txt") == 0 && !strcmp(out, "==> g.txt <==\nx\n"));
    CHECK(run("head", "-n 99 g.txt") == 0 && !strcmp(out, "x\ny"));
    CHECK(run("tail", "-n 0 f.txt") == 0 && out[0] == 0);
    CHECK(run("head", "-n x f.txt") == 1 && strstr(err, "nombre invalide"));
    CHECK(run("tail", "-z f.txt") == 1 && strstr(err, "option inconnue"));
    CHECK(run("head", "nope") == 1 && strstr(err, "introuvable"));
    put("/dev/stdin", "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n");
    CHECK(run("head", "") == 0 && strlen(out) == 21);        /* 10 lines by default */
    CHECK(run("tail", "-n 3") == 0 && !strcmp(out, "10\n11\n12\n"));
    CHECK(run("tail", "-v -n 1 -") == 0 && !strcmp(out, "==> standard input <==\n12\n"));
}

static void t_sort(void) {
    shln_sort_t o;
    setup();
    CHECK(run("sort", "f.txt") == 0 && !strcmp(out, "Beta 2\nalpha 10\nalphabet 1\nbeta 2\ngamma 33\n"));
    CHECK(run("sort", "-f f.txt") == 0 && !strcmp(out, "alpha 10\nalphabet 1\nBeta 2\nbeta 2\ngamma 33\n"));
    CHECK(run("sort", "-k2 -n f.txt") == 0 && !strcmp(out, "alphabet 1\nBeta 2\nbeta 2\nalpha 10\ngamma 33\n"));
    CHECK(run("sort", "-r -u -k2,2n f.txt") == 0 && !strcmp(out, "gamma 33\nalpha 10\nBeta 2\nalphabet 1\n"));
    CHECK(run("sort", "-t a -k2 f.txt") == 0 && !strcmp(out, "Beta 2\nbeta 2\nalpha 10\nalphabet 1\ngamma 33\n"));
    CHECK(run("sort", "-r f.txt") == 0 && !strcmp(out, "gamma 33\nbeta 2\nalphabet 1\nalpha 10\nBeta 2\n"));
    CHECK(run("sort", "f.txt g.txt") == 0 && !strcmp(out, "Beta 2\nalpha 10\nalphabet 1\nbeta 2\ngamma 33\nx\ny\n"));
    put("/w/n.txt", "10\n9\n-3\n2.5\n2.25\n  7\nabc\n");
    CHECK(run("sort", "-n n.txt") == 0 && !strcmp(out, "-3\nabc\n2.25\n2.5\n  7\n9\n10\n"));
    put("/w/d.txt", "b\na\nb\na\n");
    CHECK(run("sort", "-u d.txt") == 0 && !strcmp(out, "a\nb\n"));
    CHECK(run("sort", "-k 0 f.txt") == 2 && strstr(err, "cle invalide"));
    CHECK(run("sort", "-k 3,2 f.txt") == 2);
    CHECK(run("sort", "-k2q f.txt") == 2);
    CHECK(run("sort", "-k 2,2 -n f.txt") == 0 && !strncmp(out, "alphabet 1\n", 11));
    CHECK(run("sort", "-t ab f.txt") == 2 && strstr(err, "separateur invalide"));
    CHECK(run("sort", "-q f.txt") == 2);
    memset(&o, 0, sizeof(o));
    o.sep = -1;
    CHECK(shln_sort_cmp(&o, "a", 1, "b", 1) < 0);
    CHECK(shln_sort_cmp(&o, "ab", 2, "a", 1) > 0);
    o.numeric = 1;
    CHECK(shln_sort_cmp(&o, " 10", 3, "9", 1) > 0);
    CHECK(shln_sort_cmp(&o, "-1.5", 4, "-1.25", 5) < 0);
    o.numeric = 0; o.key1 = 2; o.sep = ':';
    CHECK(shln_sort_cmp(&o, "z:a:9", 5, "a:b:1", 5) < 0);
    o.key2 = 2;
    CHECK(shln_sort_cmp(&o, "z:a:9", 5, "a:a:1", 5) == 0);
}

static void t_wc(void) {
    setup();
    CHECK(run("wc", "f.txt") == 0 && !strcmp(out, " 5 10 43 f.txt\n"));
    CHECK(run("wc", "-l f.txt") == 0 && !strcmp(out, "5 f.txt\n"));
    CHECK(run("wc", "f.txt g.txt") == 0 && !strcmp(out, " 5 10 43 f.txt\n 1  2  3 g.txt\n 6 12 46 total\n"));
    put("/dev/stdin", "alpha 10\nBeta 2\ngamma 33\nbeta 2\nalphabet 1\n");
    CHECK(run("wc", "-l") == 0 && !strcmp(out, "5\n"));
    CHECK(run("wc", "-w") == 0 && !strcmp(out, "10\n"));
    CHECK(run("wc", "") == 0 && !strcmp(out, "      5      10      43\n"));
    put("/w/u.txt", "\xc3\xa9t\xc3\xa9\n");
    CHECK(run("wc", "-m u.txt") == 0 && !strcmp(out, "4 u.txt\n"));
    CHECK(run("wc", "-c u.txt") == 0 && !strcmp(out, "6 u.txt\n"));
    CHECK(run("wc", "-lc u.txt") == 0 && !strcmp(out, "1 6 u.txt\n"));
    CHECK(run("wc", "f.txt nope") == 1 && strstr(out, " total") && strstr(err, "nope"));
    CHECK(run("wc", "-x") == 1 && strstr(err, "option inconnue"));
}

static void t_bounds(void) {
    static char big[FSOPS_FILE_MAX];
    int k, o = 0;
    setup();
    /* 3000 lines, beyond the 32 lines of the historical commands */
    for (k = 0; k < 3000; k++) o += sprintf(big + o, "l%04d\n", k);
    m_write("/w/big", big, o);
    CHECK(run("wc", "-l big") == 0 && !strcmp(out, "3000 big\n"));
    CHECK(run("tail", "-n 1 big") == 0 && !strcmp(out, "l2999\n"));
    CHECK(run("grep", "-c 9$ big") == 0 && !strcmp(out, "300\n"));
    CHECK(run("sort", "-r big") == 0 && !strncmp(out, "l2999\nl2998\n", 12) && strlen(out) == (size_t)o);
    o = 0;
    for (k = 0; k < 5000; k++) o += sprintf(big + o, "%d\n", k % 10);
    m_write("/w/many", big, o);
    CHECK(run("sort", "many") == 2 && strstr(err, "4096"));
    for (k = 0; k < FSOPS_FILE_MAX; k++) big[k] = 'a';
    m_write("/w/full", big, FSOPS_FILE_MAX);
    CHECK(run("wc", "-c full") == 0 && !strcmp(out, "65536 full\n"));
}

static void t_historical(void) {
    char a[4][128];
    strcpy(a[0], "x"); strcpy(a[1], "f");
    CHECK(shln_historical(SHLN_GREP, a, 2) == 1);
    CHECK(shln_historical(SHLN_GREP, a, 1) == 0);
    strcpy(a[0], "-i");
    CHECK(shln_historical(SHLN_GREP, a, 2) == 0);
    strcpy(a[0], "-2"); strcpy(a[1], "f");
    CHECK(shln_historical(SHLN_HEAD, a, 2) == 1);
    strcpy(a[0], "-n"); strcpy(a[1], "3"); strcpy(a[2], "f");
    CHECK(shln_historical(SHLN_TAIL, a, 3) == 1);
    strcpy(a[0], "-c");
    CHECK(shln_historical(SHLN_TAIL, a, 3) == 0);
    strcpy(a[0], "f");
    CHECK(shln_historical(SHLN_SORT, a, 1) == 1);
    CHECK(shln_historical(SHLN_WC, a, 1) == 1);
    strcpy(a[0], "-l");
    CHECK(shln_historical(SHLN_WC, a, 1) == 0);
    CHECK(shln_lookup("wc") == SHLN_WC && shln_lookup("cat") == -1);
}

int main(void) {
    t_grep();
    t_head_tail();
    t_sort();
    t_wc();
    t_bounds();
    t_historical();
    /* head and tail take any number of lines (no line table) */
    {
        int k;
        for (k = 0; k < 6000 * 2; k += 2) { big[k] = 'y'; big[k + 1] = '\n'; }
        big[k] = 0;
        put("/w/y.txt", big);
        CHECK(run("head", "-n 2 y.txt") == 0 && !strcmp(out, "y\ny\n"));
        CHECK(run("tail", "-n 1 y.txt") == 0 && !strcmp(out, "y\n"));
        CHECK(run("tail", "-n +5999 y.txt") == 0 && !strcmp(out, "y\ny\n"));
        CHECK(run("head", "-n -5999 y.txt") == 0 && !strcmp(out, "y\n"));
    }
    printf("test_lot157_lines: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
