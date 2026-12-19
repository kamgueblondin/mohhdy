/* userspace/shell_diff3.c - Lot 158: 3-way merge (diff3) and diffstat.
 * Freestanding C, static bounded tables, no heap, no libc. */
#include "shell_diff3.h"

static int d3_len(const char *s) {
    int n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static void d3_copy(char *dst, int cap, const char *src) {
    int i = 0;
    if (!dst || cap <= 0) return;
    if (!src) { dst[0] = 0; return; }
    while (src[i] && i + 1 < cap) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void d3_cat(char *dst, int cap, const char *src) {
    int d = d3_len(dst), i = 0;
    if (!dst || cap <= 0 || !src) return;
    while (src[i] && d + 1 < cap) dst[d++] = src[i++];
    dst[d] = 0;
}

static int d3_eq(const char *a, const char *b) {
    if (!a || !b) return a == b;
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static int d3_starts(const char *s, const char *pfx) {
    while (*pfx && *s == *pfx) { s++; pfx++; }
    return *pfx == 0;
}

static void d3_fmt_int(int v, char *out, int cap) {
    char tmp[16];
    int k = 0, p = 0;
    if (cap <= 0) return;
    if (v == 0) { out[0] = '0'; out[1] = 0; return; }
    if (v < 0) { if (p + 1 < cap) out[p++] = '-'; v = -v; }
    while (v > 0 && k < 15) { tmp[k++] = (char)('0' + (v % 10)); v /= 10; }
    while (k > 0 && p + 1 < cap) out[p++] = tmp[--k];
    out[p] = 0;
}

static void resolve_path(const char *cwd, const char *arg, char *out, int cap) {
    if (arg[0] == '/') { d3_copy(out, cap, arg); return; }
    d3_copy(out, cap, (cwd && cwd[0]) ? cwd : "/");
    if (out[d3_len(out) - 1] != '/') d3_cat(out, cap, "/");
    d3_cat(out, cap, arg);
}

static int split_lines(const char *src, int len, char out[][SHD3_LINE_LEN], int max_l) {
    int i = 0, n = 0;
    if (!src || len <= 0) return 0;
    while (i < len && n < max_l) {
        int k = 0;
        while (i < len && src[i] != '\n') {
            if (src[i] != '\r' && k + 1 < SHD3_LINE_LEN) out[n][k++] = src[i];
            i++;
        }
        if (i < len && src[i] == '\n') i++;
        out[n][k] = 0;
        n++;
    }
    return n;
}

/* Compute LCS match map: for each line i in base[0..nb-1], map[i] = matched index in side[0..ns-1] or -1. */
static uint16_t g_dp[SHD3_MAX_LINES + 1][SHD3_MAX_LINES + 1];

static void compute_lcs_map(char base[][SHD3_LINE_LEN], int nb,
                            char side[][SHD3_LINE_LEN], int ns,
                            int *map_base_to_side) {
    int i, j;
    for (i = 0; i <= nb; i++) g_dp[i][ns] = 0;
    for (j = 0; j <= ns; j++) g_dp[nb][j] = 0;
    for (i = nb - 1; i >= 0; i--) {
        for (j = ns - 1; j >= 0; j--) {
            if (d3_eq(base[i], side[j])) {
                g_dp[i][j] = (uint16_t)(g_dp[i + 1][j + 1] + 1U);
            } else {
                uint16_t a = g_dp[i + 1][j];
                uint16_t b = g_dp[i][j + 1];
                g_dp[i][j] = a >= b ? a : b;
            }
        }
    }
    for (i = 0; i < nb; i++) map_base_to_side[i] = -1;
    i = 0; j = 0;
    while (i < nb && j < ns) {
        if (d3_eq(base[i], side[j])) {
            map_base_to_side[i] = j;
            i++; j++;
        } else if (g_dp[i + 1][j] >= g_dp[i][j + 1]) {
            i++;
        } else {
            j++;
        }
    }
}

static int span_equal(char a[][SHD3_LINE_LEN], int a0, int a1,
                      char b[][SHD3_LINE_LEN], int b0, int b1) {
    int k;
    if ((a1 - a0) != (b1 - b0)) return 0;
    for (k = 0; k < (a1 - a0); k++) {
        if (!d3_eq(a[a0 + k], b[b0 + k])) return 0;
    }
    return 1;
}

static void emit_span(shd3_out_fn out, char lines[][SHD3_LINE_LEN], int lo, int hi, int *cnt) {
    int i;
    for (i = lo; i < hi; i++) {
        if (out) { out(lines[i]); out("\n"); }
        if (cnt) (*cnt)++;
    }
}

int shd3_merge_texts(const char *mine, int mine_len,
                     const char *older, int older_len,
                     const char *yours, int yours_len,
                     const char *lbl_mine, const char *lbl_older, const char *lbl_yours,
                     int show_base,
                     shd3_out_fn out, shd3_result_t *res) {
    static char lm[SHD3_MAX_LINES][SHD3_LINE_LEN];
    static char lo[SHD3_MAX_LINES][SHD3_LINE_LEN];
    static char ly[SHD3_MAX_LINES][SHD3_LINE_LEN];
    static int map_m[SHD3_MAX_LINES], map_y[SHD3_MAX_LINES];
    int nm, no, ny;
    int bo = 0, bm = 0, by = 0;
    int clean = 0, conflicts = 0, out_lines = 0;

    nm = split_lines(mine, mine_len, lm, SHD3_MAX_LINES);
    no = split_lines(older, older_len, lo, SHD3_MAX_LINES);
    ny = split_lines(yours, yours_len, ly, SHD3_MAX_LINES);

    compute_lcs_map(lo, no, lm, nm, map_m);
    compute_lcs_map(lo, no, ly, ny, map_y);

    while (bo < no || bm < nm || by < ny) {
        /* Advance synchronized anchor lines where older[bo] matches both mine[bm] and yours[by] */
        if (bo < no && map_m[bo] == bm && map_y[bo] == by) {
            if (out) { out(lo[bo]); out("\n"); }
            out_lines++;
            bo++; bm++; by++;
            continue;
        }
        /* Find the next common anchor where all three resynchronize */
        {
            int next_o = bo, next_m = nm, next_y = ny;
            while (next_o < no) {
                if (map_m[next_o] >= bm && map_y[next_o] >= by) {
                    next_m = map_m[next_o];
                    next_y = map_y[next_o];
                    break;
                }
                next_o++;
            }
            if (next_o == no) { next_m = nm; next_y = ny; }

            {
                int m_changed = !span_equal(lo, bo, next_o, lm, bm, next_m);
                int y_changed = !span_equal(lo, bo, next_o, ly, by, next_y);
                int same_both = span_equal(lm, bm, next_m, ly, by, next_y);

                if (!m_changed && !y_changed) {
                    emit_span(out, lo, bo, next_o, &out_lines);
                } else if (m_changed && !y_changed) {
                    emit_span(out, lm, bm, next_m, &out_lines);
                    clean++;
                } else if (!m_changed && y_changed) {
                    emit_span(out, ly, by, next_y, &out_lines);
                    clean++;
                } else if (same_both) {
                    emit_span(out, lm, bm, next_m, &out_lines);
                    clean++;
                } else {
                    conflicts++;
                    if (out) {
                        out("<<<<<<< "); out(lbl_mine ? lbl_mine : "MINE"); out("\n");
                    }
                    out_lines++;
                    emit_span(out, lm, bm, next_m, &out_lines);
                    if (show_base) {
                        if (out) {
                            out("||||||| "); out(lbl_older ? lbl_older : "OLDER"); out("\n");
                        }
                        out_lines++;
                        emit_span(out, lo, bo, next_o, &out_lines);
                    }
                    if (out) out("=======\n");
                    out_lines++;
                    emit_span(out, ly, by, next_y, &out_lines);
                    if (out) {
                        out(">>>>>>> "); out(lbl_yours ? lbl_yours : "YOURS"); out("\n");
                    }
                    out_lines++;
                }
            }
            bo = next_o;
            bm = next_m;
            by = next_y;
        }
    }

    if (res) {
        res->clean_hunks = clean;
        res->conflict_hunks = conflicts;
        res->out_lines = out_lines;
    }
    return conflicts > 0 ? 1 : 0;
}

int shd3_cli(const fsops_io_t *io, const char *cwd,
             char args[][128], int argc,
             shd3_out_fn out, shd3_out_fn err) {
    static char b_mine[16384], b_older[16384], b_yours[16384];
    const char *labels[3] = { 0, 0, 0 };
    const char *files[3] = { 0, 0, 0 };
    int nlbl = 0, nfiles = 0, show_base = 0, ai = 0;
    int lm, lo, ly;
    char full[192];

    while (ai < argc) {
        if (d3_eq(args[ai], "-m") || d3_eq(args[ai], "-E")) { ai++; }
        else if (d3_eq(args[ai], "-A") || d3_eq(args[ai], "-3")) { show_base = 1; ai++; }
        else if (d3_eq(args[ai], "-L") && ai + 1 < argc) {
            if (nlbl < 3) labels[nlbl++] = args[ai + 1];
            ai += 2;
        } else if (nfiles < 3) {
            files[nfiles++] = args[ai++];
        } else {
            ai++;
        }
    }
    if (nfiles < 3) {
        if (err) err("Usage: diff3 [-m] [-A] [-L L1] [-L L2] [-L L3] MINE OLDER YOURS\n");
        return 2;
    }
    if (!io || !io->readfile) { if (err) err("diff3: lecteur indisponible\n"); return 2; }

    resolve_path(cwd, files[0], full, (int)sizeof(full));
    lm = io->readfile(full, b_mine, (int)sizeof(b_mine) - 1);
    if (lm < 0) { if (err) err("diff3: fichier MINE introuvable\n"); return 2; }
    b_mine[lm] = 0;

    resolve_path(cwd, files[1], full, (int)sizeof(full));
    lo = io->readfile(full, b_older, (int)sizeof(b_older) - 1);
    if (lo < 0) { if (err) err("diff3: fichier OLDER introuvable\n"); return 2; }
    b_older[lo] = 0;

    resolve_path(cwd, files[2], full, (int)sizeof(full));
    ly = io->readfile(full, b_yours, (int)sizeof(b_yours) - 1);
    if (ly < 0) { if (err) err("diff3: fichier YOURS introuvable\n"); return 2; }
    b_yours[ly] = 0;

    return shd3_merge_texts(b_mine, lm, b_older, lo, b_yours, ly,
                            labels[0] ? labels[0] : files[0],
                            labels[1] ? labels[1] : files[1],
                            labels[2] ? labels[2] : files[2],
                            show_base, out, 0);
}

/* ---- diffstat ---- */
typedef struct {
    char name[96];
    int  adds;
    int  dels;
} ds_file_t;

static void strip_prefix(const char *src, int plevel, char *dst, int cap) {
    int i = 0, skipped = 0;
    while (src[i] && src[i] != '\t' && src[i] != ' ' && src[i] != '\r' && src[i] != '\n') i++;
    {
        int end = i, s = 0;
        while (skipped < plevel && s < end) {
            if (src[s] == '/') skipped++;
            s++;
        }
        if (skipped < plevel) s = 0;
        {
            int k = 0;
            while (s + k < end && k + 1 < cap) { dst[k] = src[s + k]; k++; }
            dst[k] = 0;
        }
    }
}

int shd3_diffstat_cli(const fsops_io_t *io, const char *cwd,
                      char args[][128], int argc,
                      const char *in, int in_len,
                      shd3_out_fn out, shd3_out_fn err) {
    static ds_file_t files[SHD3_MAX_FILES];
    static char fbuf[16384];
    int nfiles = 0, cur = -1;
    int plevel = 0, ai = 0;
    const char *src = in ? in : "";
    int slen = in_len > 0 ? in_len : 0;
    int i = 0, max_name = 0, max_chg = 0, tot_add = 0, tot_del = 0;

    while (ai < argc) {
        if (d3_eq(args[ai], "-p") && ai + 1 < argc) {
            plevel = args[ai + 1][0] - '0';
            if (plevel < 0 || plevel > 9) plevel = 0;
            ai += 2;
        } else if (!d3_eq(args[ai], "/dev/stdin") && !d3_eq(args[ai], "-")) {
            char full[192];
            if (!io || !io->readfile) { if (err) err("diffstat: lecteur indisponible\n"); return 1; }
            resolve_path(cwd, args[ai], full, (int)sizeof(full));
            slen = io->readfile(full, fbuf, (int)sizeof(fbuf) - 1);
            if (slen < 0) { if (err) err("diffstat: fichier introuvable\n"); return 1; }
            fbuf[slen] = 0;
            src = fbuf;
            ai++;
        } else {
            ai++;
        }
    }

    while (i < slen) {
        char line[256];
        int k = 0;
        while (i < slen && src[i] != '\n' && k + 1 < (int)sizeof(line)) {
            if (src[i] != '\r') line[k++] = src[i];
            i++;
        }
        if (i < slen && src[i] == '\n') i++;
        line[k] = 0;

        if (d3_starts(line, "+++ ")) {
            char nm[96];
            strip_prefix(line + 4, plevel, nm, (int)sizeof(nm));
            if (d3_eq(nm, "/dev/null")) continue;
            if (nfiles < SHD3_MAX_FILES) {
                cur = nfiles++;
                d3_copy(files[cur].name, 96, nm);
                files[cur].adds = 0;
                files[cur].dels = 0;
                if (d3_len(nm) > max_name) max_name = d3_len(nm);
            }
        } else if (cur >= 0) {
            if (line[0] == '+' && !d3_starts(line, "+++")) {
                files[cur].adds++;
                tot_add++;
            } else if (line[0] == '-' && !d3_starts(line, "---")) {
                files[cur].dels++;
                tot_del++;
            }
        }
    }

    if (nfiles == 0) {
        if (out) out(" 0 files changed\n");
        return 0;
    }

    for (i = 0; i < nfiles; i++) {
        int chg = files[i].adds + files[i].dels;
        if (chg > max_chg) max_chg = chg;
    }

    for (i = 0; i < nfiles; i++) {
        int chg = files[i].adds + files[i].dels;
        int pad, k, nplus = files[i].adds, nminus = files[i].dels;
        char nb[16];
        if (max_chg > 30) {
            nplus = (files[i].adds * 30) / max_chg;
            nminus = (files[i].dels * 30) / max_chg;
            if (files[i].adds > 0 && nplus == 0) nplus = 1;
            if (files[i].dels > 0 && nminus == 0) nminus = 1;
        }
        if (out) {
            out(" ");
            out(files[i].name);
            for (pad = d3_len(files[i].name); pad < max_name; pad++) out(" ");
            out(" | ");
            d3_fmt_int(chg, nb, (int)sizeof(nb));
            out(nb);
            out(" ");
            for (k = 0; k < nplus; k++) out("+");
            for (k = 0; k < nminus; k++) out("-");
            out("\n");
        }
    }

    {
        char nf[16], na[16], nd[16];
        d3_fmt_int(nfiles, nf, (int)sizeof(nf));
        d3_fmt_int(tot_add, na, (int)sizeof(na));
        d3_fmt_int(tot_del, nd, (int)sizeof(nd));
        if (out) {
            out(" "); out(nf); out(nfiles == 1 ? " file changed, " : " files changed, ");
            out(na); out(" insertions(+), ");
            out(nd); out(" deletions(-)\n");
        }
    }
    return 0;
}
