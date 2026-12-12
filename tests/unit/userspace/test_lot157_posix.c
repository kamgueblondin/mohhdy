/* test_lot157_posix.c - Lot 157: fmt, shuf, sum, hexdump, basenc, look,
 * truncate, dd and yes (userspace/shell_posix.c) over an in-memory VFS.
 * The sum, basenc and dd rows were printed by coreutils 9.4 on the same
 * bytes; hexdump -C rows follow util-linux hexdump -C; fmt is a greedy
 * fill (checked by hand: GNU fmt balances lines and may break earlier). */
#include <stdio.h>
#include <string.h>
#include "shell_posix.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

#define NF 8
static char fname[NF][64];
static char fdata[NF][FSOPS_FILE_MAX + 8];
static int flen[NF], nfile;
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
    if (!strncmp(p, "/ro/", 4)) return -8;
    if (k < 0) { if (nfile >= NF) return -6; k = nfile++; strcpy(fname[k], p); }
    memcpy(fdata[k], buf, (size_t)n);
    flen[k] = n;
    return n;
}
static int m_stat(const char *p, os_dirent_t *o) { (void)o; return find(p) >= 0 ? 0 : -1; }
static fsops_io_t io = { m_stat, 0, m_read, m_write, 0, 0, 0, 0 };
static void put(const char *p, const char *data, int n) { m_write(p, data, n < 0 ? (int)strlen(data) : n); }

static char out[70000], err[512];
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
        while (*q && *q != ' ') q++;
        if (*q) *q++ = 0;
        strcpy(args[argc++], p);
        p = q;
    }
    return shpx_run(&io, "/w", shpx_lookup(tool), args, argc, 7U, o_fn, e_fn);
}

static void reset(void) { nfile = 0; }

static void t_lookup(void) {
    CHECK(shpx_lookup("fmt") == SHPX_FMT);
    CHECK(shpx_lookup("yes") == SHPX_YES);
    CHECK(shpx_lookup("hexdump") == SHPX_HEXDUMP);
    CHECK(shpx_lookup("hd") == -1);
    CHECK(!strcmp(shpx_name(SHPX_DD), "dd"));
    CHECK(!strcmp(shpx_name(99), ""));
}

static void t_sum(void) {
    reset();
    put("/w/a.txt", "Hello, world!\nSecond line of text.\n", -1);
    put("/dev/stdin", "abc", -1);
    CHECK(run("sum", "a.txt") == 0 && !strcmp(out, "61607     1 a.txt\n"));
    CHECK(run("sum", "-s a.txt") == 0 && !strcmp(out, "3017 1 a.txt\n"));
    CHECK(run("sum", "") == 0 && !strcmp(out, "16556     1\n"));
    CHECK(run("sum", "-s") == 0 && !strcmp(out, "294 1\n"));
    CHECK(run("sum", "a.txt a.txt") == 0 && !strcmp(out, "61607     1 a.txt\n61607     1 a.txt\n"));
    CHECK(run("sum", "nope") == 1 && strstr(err, "nope: fichier introuvable"));
    CHECK(run("sum", "-q") == 1 && strstr(err, "option inconnue"));
    CHECK(shpx_bsd_sum((const unsigned char*)"", 0) == 0);
    CHECK(shpx_sysv_sum((const unsigned char*)"abc", 3) == 294);
}

static void t_basenc(void) {
    unsigned char bin[16];
    char enc[64];
    reset();
    put("/dev/stdin", "hi", -1);
    CHECK(run("basenc", "--base16") == 0 && !strcmp(out, "6869\n"));
    CHECK(run("basenc", "--base32hex") == 0 && !strcmp(out, "D1KG====\n"));
    put("/dev/stdin", "\xfb\xff", 2);
    CHECK(run("basenc", "--base64url") == 0 && !strcmp(out, "-_8=\n"));
    CHECK(run("basenc", "--base64") == 0 && !strcmp(out, "+/8=\n"));
    put("/dev/stdin", "A", -1);
    CHECK(run("basenc", "--base2msbf") == 0 && !strcmp(out, "01000001\n"));
    CHECK(run("basenc", "--base2lsbf") == 0 && !strcmp(out, "10000010\n"));
    put("/dev/stdin", "hello", -1);
    CHECK(run("basenc", "--base32") == 0 && !strcmp(out, "NBSWY3DP\n"));
    CHECK(run("basenc", "--base32 -w 3") == 0 && !strcmp(out, "NBS\nWY3\nDP\n"));
    CHECK(run("basenc", "--base16 --wrap=0") == 0 && !strcmp(out, "68656C6C6F\n"));
    put("/dev/stdin", "68656c6C6f\n", -1);
    CHECK(run("basenc", "--base16 -d") == 0 && !strcmp(out, "hello"));
    put("/dev/stdin", "NBSWY3DP\n", -1);
    CHECK(run("basenc", "-d --base32") == 0 && !strcmp(out, "hello"));
    put("/dev/stdin", "0100000101000010", -1);
    CHECK(run("basenc", "--base2msbf -d") == 0 && !strcmp(out, "AB"));
    put("/dev/stdin", "6G", -1);
    CHECK(run("basenc", "--base16 -d") == 1 && strstr(err, "entree invalide"));
    CHECK(run("basenc", "") == 1 && strstr(err, "encodage manquant"));
    CHECK(run("basenc", "--base7") == 1 && strstr(err, "option inconnue"));
    CHECK(run("basenc", "--base64 -w x") == 1);
    /* round trips of every byte value through every kind */
    {
        const char *kinds[] = { "base16", "base32", "base32hex", "base64", "base64url", "base2msbf", "base2lsbf" };
        static unsigned char all[256], back[256];
        static char text[4096];
        int k, b, ok = 1;
        for (b = 0; b < 256; b++) all[b] = (unsigned char)b;
        for (k = 0; k < 7; k++) {
            int n = shpx_enc(kinds[k], all, 256, text, (int)sizeof(text));
            int m = n < 0 ? -1 : shpx_dec(kinds[k], text, n, back, 256);
            if (m != 256 || memcmp(all, back, 256) != 0) { ok = 0; printf("  round trip %s\n", kinds[k]); }
        }
        CHECK(ok);
    }
    CHECK(shpx_enc("base64", (const unsigned char*)"abc", 3, enc, 3) == -1);   /* cap short */
    CHECK(shpx_dec("base64", "YW=J", 4, bin, 16) == -1);                       /* data after pad */
    CHECK(shpx_dec("base64", "Y", 1, bin, 16) == -1);                          /* dangling */
    CHECK(shpx_dec("base9", "x", 1, bin, 16) == -1);
}

static void t_hexdump(void) {
    static char forty[41];
    reset();
    put("/w/a.txt", "Hello, world!\nSecond line of text.\n", -1);
    CHECK(run("hexdump", "-C a.txt") == 0);
    CHECK(!strcmp(out,
        "00000000  48 65 6c 6c 6f 2c 20 77  6f 72 6c 64 21 0a 53 65  |Hello, world!.Se|\n"
        "00000010  63 6f 6e 64 20 6c 69 6e  65 20 6f 66 20 74 65 78  |cond line of tex|\n"
        "00000020  74 2e 0a                                          |t..|\n"
        "00000023\n"));
    memset(forty, 'A', 40);
    put("/w/b", forty, 40);
    CHECK(run("hexdump", "-C b") == 0);
    CHECK(!strcmp(out,
        "00000000  41 41 41 41 41 41 41 41  41 41 41 41 41 41 41 41  |AAAAAAAAAAAAAAAA|\n"
        "*\n"
        "00000020  41 41 41 41 41 41 41 41                           |AAAAAAAA|\n"
        "00000028\n"));
    CHECK(run("hexdump", "-C -v b") == 0 && strstr(out, "00000010  41") && !strstr(out, "*"));
    CHECK(run("hexdump", "-C -s 4 -n 3 a.txt") == 0);
    CHECK(!strcmp(out, "00000004  6f 2c 20                                          |o, |\n00000007\n"));
    put("/w/e", "", 0);
    CHECK(run("hexdump", "-C e") == 0 && !strcmp(out, "00000000\n"));
    CHECK(run("hexdump", "a.txt") == 1 && strstr(err, "-C"));
    CHECK(run("hexdump", "-C -n zz a.txt") == 1);
}

static void t_fmt(void) {
    char o[256];
    int n;
    reset();
    put("/dev/stdin", "one two three four five six seven eight\n\n  indented para here and more words\n", -1);
    CHECK(run("fmt", "-w 20") == 0);
    CHECK(!strcmp(out, "one two three four\nfive six seven eight\n\n  indented para here\n  and more words\n"));
    CHECK(run("fmt", "-12") == 0 && !strncmp(out, "one two\nthree four\n", 19));
    n = shpx_fmt("a b.\nc\n", 7, 75, 0, o, (int)sizeof(o));
    o[n < 0 ? 0 : n] = 0;
    CHECK(!strcmp(o, "a b.  c\n"));                       /* two spaces after a sentence */
    n = shpx_fmt("averyveryverylongword x\n", 24, 5, 0, o, (int)sizeof(o));
    o[n < 0 ? 0 : n] = 0;
    CHECK(!strcmp(o, "averyveryverylongword\nx\n"));      /* a long word stays whole */
    n = shpx_fmt("  a\n    b\n", 10, 75, 0, o, (int)sizeof(o));
    o[n < 0 ? 0 : n] = 0;
    CHECK(!strcmp(o, "  a\n    b\n"));                    /* a change of indent ends a paragraph */
    CHECK(shpx_fmt("abc def\n", 8, 75, 0, o, 4) == -1);
    CHECK(run("fmt", "-w 0") == 1 && strstr(err, "largeur invalide"));
    CHECK(run("fmt", "-x") == 1);
}

static void t_shuf(void) {
    int idx[10], k, seen[10], ok = 1;
    reset();
    put("/dev/stdin", "a\nb\nc\nd\n", -1);
    CHECK(run("shuf", "--seed 1") == 0);
    CHECK(strlen(out) == 8 && strchr(out, 'a') && strchr(out, 'd'));
    {
        char first[16];
        strcpy(first, out);
        CHECK(run("shuf", "--seed 1") == 0 && !strcmp(first, out));   /* same seed, same order */
    }
    CHECK(run("shuf", "-n 2 --seed 3") == 0 && strlen(out) == 4);
    CHECK(run("shuf", "-i 5-9 --seed 2") == 0);
    for (k = 5; k <= 9; k++) { char w[4]; sprintf(w, "%d\n", k); if (!strstr(out, w)) ok = 0; }
    CHECK(ok);
    CHECK(run("shuf", "--seed 9 -e x y z") == 0 && strlen(out) == 6 && strchr(out, 'y'));
    CHECK(run("shuf", "-n 0") == 0 && out[0] == 0);
    CHECK(run("shuf", "-i 9-5") == 1 && strstr(err, "intervalle invalide"));
    CHECK(run("shuf", "-i 1-5000") == 1 && strstr(err, "trop grand"));
    CHECK(run("shuf", "-n x") == 1);
    for (k = 0; k < 10; k++) { idx[k] = k; seen[k] = 0; }
    shpx_shuffle(idx, 10, 12345U);
    ok = 1;
    for (k = 0; k < 10; k++) { if (idx[k] < 0 || idx[k] > 9 || seen[idx[k]]++) ok = 0; }
    CHECK(ok);                                             /* a permutation */
    for (k = 0; k < 10; k++) if (idx[k] != k) break;
    CHECK(k < 10);                                         /* and not the identity */
}

static void t_look(void) {
    reset();
    put("/w/words", "apple\nApricot\nbanana\napp\n", -1);
    CHECK(run("look", "ap words") == 0 && !strcmp(out, "apple\napp\n"));
    CHECK(run("look", "-f ap words") == 0 && !strcmp(out, "apple\nApricot\napp\n"));
    CHECK(run("look", "zz words") == 1 && out[0] == 0);
    CHECK(run("look", "") == 2 && strstr(err, "prefixe manquant"));
    put("/dev/stdin", "ban\nbandit\n", -1);
    CHECK(run("look", "band") == 0 && !strcmp(out, "bandit\n"));
}

static void t_truncate(void) {
    reset();
    put("/w/f", "abcdef", -1);
    CHECK(run("truncate", "-s 3 f") == 0 && flen[find("/w/f")] == 3 && !memcmp(fdata[find("/w/f")], "abc", 3));
    CHECK(run("truncate", "-s +2 f") == 0 && flen[find("/w/f")] == 5 && fdata[find("/w/f")][4] == 0);
    CHECK(run("truncate", "-s -4 f") == 0 && flen[find("/w/f")] == 1);
    CHECK(run("truncate", "-s -9 f") == 0 && flen[find("/w/f")] == 0);
    CHECK(run("truncate", "--size=1K new") == 0 && flen[find("/w/new")] == 1024);
    CHECK(run("truncate", "-s 1KB f") == 0 && flen[find("/w/f")] == 1000);
    CHECK(run("truncate", "-s 65K f") == 1 && strstr(err, "64 Kio"));
    CHECK(run("truncate", "-s 2Q f") == 1 && strstr(err, "taille invalide"));
    CHECK(run("truncate", "f") == 1 && strstr(err, "taille manquante"));
    CHECK(run("truncate", "-s 1") == 1 && strstr(err, "fichier manquant"));
    CHECK(shpx_size("2b") == 1024 && shpx_size("3c") == 3 && shpx_size("1M") == 1048576L);
    CHECK(shpx_size("1MB") == 1000000L && shpx_size("") == -1 && shpx_size("K") == -1);
}

static void t_dd(void) {
    reset();
    put("/dev/stdin", "hello world", -1);
    CHECK(run("dd", "bs=4 skip=1 count=2 conv=ucase") == 0);
    CHECK(!strcmp(out, "O WORLD"));
    CHECK(!strcmp(err, "1+1 records in\n1+1 records out\n7 bytes copied\n"));
    put("/dev/stdin", "abcd", -1);
    CHECK(run("dd", "conv=swab status=noxfer") == 0 && !strcmp(out, "badc"));
    CHECK(!strcmp(err, "0+1 records in\n0+1 records out\n"));
    CHECK(run("dd", "status=none conv=lcase") == 0 && err[0] == 0);
    put("/w/src", "0123456789", -1);
    put("/w/dst", "abcdefghij", -1);
    CHECK(run("dd", "if=src of=dst bs=2 seek=1 count=2 conv=notrunc status=none") == 0);
    CHECK(flen[find("/w/dst")] == 10 && !memcmp(fdata[find("/w/dst")], "ab0123ghij", 10));
    CHECK(run("dd", "if=src of=dst bs=2 seek=1 count=1 status=none") == 0);
    CHECK(flen[find("/w/dst")] == 4 && !memcmp(fdata[find("/w/dst")], "ab01", 4));
    CHECK(run("dd", "if=src of=new bs=1 seek=3 status=none") == 0);
    CHECK(flen[find("/w/new")] == 13 && fdata[find("/w/new")][0] == 0 && fdata[find("/w/new")][3] == '0');
    CHECK(run("dd", "if=src skip=99 status=none") == 0 && out[0] == 0);
    CHECK(run("dd", "bs=0") == 1);
    CHECK(run("dd", "conv=ucase,lcase") == 1 && strstr(err, "ensemble"));
    CHECK(run("dd", "conv=sync") == 1 && strstr(err, "conversion inconnue"));
    CHECK(run("dd", "foo=1") == 1 && strstr(err, "operande inconnu"));
    CHECK(run("dd", "if=missing") == 1 && strstr(err, "introuvable"));
    CHECK(run("dd", "if=src of=/ro/x status=none") == 1 && strstr(err, "ecriture refusee"));
}

static void t_yes(void) {
    reset();
    CHECK(run("yes", "") == 0 && strlen(out) == SHPX_YES_MAX && !strncmp(out, "y\ny\n", 4));
    CHECK(run("yes", "ab cd") == 0 && !strncmp(out, "ab cd\nab cd\n", 12));
    CHECK(strlen(out) % 6 == 0 && strlen(out) <= SHPX_YES_MAX && strlen(out) > SHPX_YES_MAX - 6);
}

int main(void) {
    t_lookup();
    t_sum();
    t_basenc();
    t_hexdump();
    t_fmt();
    t_shuf();
    t_look();
    t_truncate();
    t_dd();
    t_yes();
    printf("test_lot157_posix: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
