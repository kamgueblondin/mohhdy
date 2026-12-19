/* userspace/shell_csv.c - Lot 158: freestanding RFC 4180 CSV/TSV tool.
 * Zero heap, no libc, no 64-bit division. */
#include "shell_csv.h"

static int sc_len(const char *s) {
    int n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static void sc_copy(char *dst, int cap, const char *src) {
    int i = 0;
    if (!dst || cap <= 0) return;
    if (!src) { dst[0] = 0; return; }
    while (src[i] && i + 1 < cap) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void sc_cat(char *dst, int cap, const char *src) {
    int d = sc_len(dst), i = 0;
    if (!dst || cap <= 0 || !src) return;
    while (src[i] && d + 1 < cap) dst[d++] = src[i++];
    dst[d] = 0;
}

static int sc_eq(const char *a, const char *b) {
    if (!a || !b) return a == b;
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static int sc_cmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static int sc_substr(const char *hay, const char *needle) {
    int hl = sc_len(hay), nl = sc_len(needle), i, j;
    if (nl == 0) return 1;
    for (i = 0; i + nl <= hl; i++) {
        for (j = 0; j < nl && hay[i + j] == needle[j]; j++) {}
        if (j == nl) return 1;
    }
    return 0;
}

static void sc_fmt_int(int32_t v, char *out, int cap) {
    char tmp[16];
    int k = 0, p = 0;
    uint32_t u;
    if (cap <= 0) return;
    if (v == 0) { out[0] = '0'; out[1] = 0; return; }
    if (v < 0) {
        if (p + 1 < cap) out[p++] = '-';
        u = (uint32_t)(-(v + 1)) + 1U;
    } else {
        u = (uint32_t)v;
    }
    while (u > 0U && k < 15) {
        tmp[k++] = (char)('0' + (u % 10U));
        u /= 10U;
    }
    while (k > 0 && p + 1 < cap) out[p++] = tmp[--k];
    out[p] = 0;
}

static void sc_fmt_dbl(double d, char *out, int cap) {
    int p = 0;
    int32_t iv;
    double frac;
    char ibuf[20];
    if (cap <= 0) return;
    if (d < 0.0) { if (p + 1 < cap) out[p++] = '-'; d = -d; }
    if (d > 2000000000.0) { sc_copy(out + p, cap - p, "0"); return; }
    iv = (int32_t)d;
    frac = d - (double)iv;
    sc_fmt_int(iv, ibuf, (int)sizeof(ibuf));
    { int i = 0; while (ibuf[i] && p + 1 < cap) out[p++] = ibuf[i++]; }
    if (frac > 0.0005 && p + 2 < cap) {
        int last_nz = p, dig = 0;
        out[p++] = '.';
        while (dig < 3 && p + 1 < cap) {
            int dgt;
            frac *= 10.0;
            dgt = (int)frac;
            if (dgt < 0) dgt = 0;
            if (dgt > 9) dgt = 9;
            frac -= (double)dgt;
            out[p] = (char)('0' + dgt);
            if (dgt != 0) last_nz = p + 1;
            p++;
            dig++;
        }
        p = last_nz;
    }
    out[p] = 0;
}

static int sc_parse_num(const char *s, double *out) {
    int i = 0, neg = 0, any = 0;
    double v = 0.0;
    if (!s || !s[0]) return 0;
    while (s[i] == ' ' || s[i] == '\t') i++;
    if (s[i] == '-') { neg = 1; i++; }
    else if (s[i] == '+') i++;
    while (s[i] >= '0' && s[i] <= '9') { v = v * 10.0 + (double)(s[i] - '0'); any = 1; i++; }
    if (s[i] == '.') {
        double scale = 0.1;
        i++;
        while (s[i] >= '0' && s[i] <= '9') { v += (double)(s[i] - '0') * scale; scale *= 0.1; any = 1; i++; }
    }
    while (s[i] == ' ' || s[i] == '\t') i++;
    if (!any || s[i] != 0) return 0;
    *out = neg ? -v : v;
    return 1;
}

static int sc_parse_pos_int(const char *s) {
    int i = 0, v = 0;
    if (!s || !s[0]) return -1;
    while (s[i] >= '0' && s[i] <= '9') { v = v * 10 + (s[i] - '0'); i++; }
    return (i > 0 && s[i] == 0) ? v : -1;
}

static const char *cell_str(const shcsv_table_t *tbl, int r, int c) {
    if (r < 0 || r >= tbl->nrows || c < 0 || c >= tbl->row_cols[r]) return "";
    return tbl->pool + tbl->cells[r][c].off;
}

int shcsv_parse(shcsv_table_t *tbl, const char *src, int len, char delim, int no_header) {
    int pos = 0, r = 0, c = 0;
    if (!tbl || !src || len < 0) return -1;
    tbl->nrows = 0;
    tbl->ncols = 0;
    tbl->pool_used = 0;
    tbl->delim = delim ? delim : ',';
    tbl->no_header = no_header ? 1 : 0;

    while (pos < len && r < SHCSV_MAX_ROWS) {
        if (src[pos] == '\r' || src[pos] == '\n') {
            pos++;
            continue;
        }
        c = 0;
        for (;;) {
            int start_off = tbl->pool_used;
            if (pos < len && src[pos] == '"') {
                pos++;
                while (pos < len) {
                    if (src[pos] == '"') {
                        if (pos + 1 < len && src[pos + 1] == '"') {
                            if (tbl->pool_used + 1 < SHCSV_POOL_MAX) tbl->pool[tbl->pool_used++] = '"';
                            pos += 2;
                        } else {
                            pos++;
                            break;
                        }
                    } else {
                        if (tbl->pool_used + 1 < SHCSV_POOL_MAX) tbl->pool[tbl->pool_used++] = src[pos];
                        pos++;
                    }
                }
            } else {
                while (pos < len && src[pos] != tbl->delim && src[pos] != '\r' && src[pos] != '\n') {
                    if (tbl->pool_used + 1 < SHCSV_POOL_MAX) tbl->pool[tbl->pool_used++] = src[pos];
                    pos++;
                }
            }
            if (tbl->pool_used >= SHCSV_POOL_MAX) return -1;
            tbl->pool[tbl->pool_used] = 0;
            if (c < SHCSV_MAX_COLS) {
                tbl->cells[r][c].off = start_off;
                tbl->cells[r][c].len = tbl->pool_used - start_off;
                c++;
            }
            tbl->pool_used++;

            if (pos < len && src[pos] == tbl->delim) {
                pos++;
                continue;
            }
            if (pos < len && src[pos] == '\r') pos++;
            if (pos < len && src[pos] == '\n') pos++;
            break;
        }
        tbl->row_cols[r] = c;
        if (c > tbl->ncols) tbl->ncols = c;
        r++;
    }
    tbl->nrows = r;
    return 0;
}

int shcsv_find_col(const shcsv_table_t *tbl, const char *spec) {
    int c, idx;
    if (!tbl || !spec || !spec[0]) return -1;
    if (!tbl->no_header && tbl->nrows > 0) {
        for (c = 0; c < tbl->row_cols[0]; c++) {
            if (sc_eq(cell_str(tbl, 0, c), spec)) return c;
        }
    }
    idx = sc_parse_pos_int(spec);
    if (idx >= 1 && idx <= tbl->ncols) return idx - 1;
    return -1;
}

static void emit_csv_field(shcsv_out_fn out, const char *s, char delim) {
    int needs_q = 0, i;
    char buf[512];
    int p = 0;
    for (i = 0; s[i]; i++) {
        if (s[i] == delim || s[i] == '"' || s[i] == '\n' || s[i] == '\r') { needs_q = 1; break; }
    }
    if (!needs_q) { out(s); return; }
    buf[p++] = '"';
    for (i = 0; s[i] && p + 3 < (int)sizeof(buf); i++) {
        if (s[i] == '"') { buf[p++] = '"'; buf[p++] = '"'; }
        else buf[p++] = s[i];
    }
    buf[p++] = '"';
    buf[p] = 0;
    out(buf);
}

static void emit_csv_row(shcsv_out_fn out, const shcsv_table_t *tbl, int r, const int *cols, int ncols) {
    int i;
    char d[2];
    d[0] = tbl->delim; d[1] = 0;
    for (i = 0; i < ncols; i++) {
        if (i > 0) out(d);
        emit_csv_field(out, cell_str(tbl, r, cols[i]), tbl->delim);
    }
    out("\n");
}

static void emit_json_str(shcsv_out_fn out, const char *s) {
    char buf[512];
    int i, p = 0;
    buf[p++] = '"';
    for (i = 0; s[i] && p + 4 < (int)sizeof(buf); i++) {
        char c = s[i];
        if (c == '"' || c == '\\') { buf[p++] = '\\'; buf[p++] = c; }
        else if (c == '\n') { buf[p++] = '\\'; buf[p++] = 'n'; }
        else if (c == '\r') { buf[p++] = '\\'; buf[p++] = 'r'; }
        else if (c == '\t') { buf[p++] = '\\'; buf[p++] = 't'; }
        else buf[p++] = c;
    }
    buf[p++] = '"';
    buf[p] = 0;
    out(buf);
}

static void resolve_path(const char *cwd, const char *arg, char *out, int cap) {
    if (arg[0] == '/') { sc_copy(out, cap, arg); return; }
    sc_copy(out, cap, (cwd && cwd[0]) ? cwd : "/");
    if (out[sc_len(out) - 1] != '/') sc_cat(out, cap, "/");
    sc_cat(out, cap, arg);
}

int shcsv_cli(const fsops_io_t *io, const char *cwd,
              char args[][128], int argc,
              const char *stdin_buf, int stdin_len,
              shcsv_out_fn out, shcsv_out_fn err) {
    static shcsv_table_t tbl;
    static char file_buf[16384];
    char delim = ',';
    int no_header = 0;
    int ai = 0;
    const char *sub;
    const char *file_arg = 0;
    const char *src = 0;
    int slen = 0;
    int data_start;

    while (ai < argc && args[ai][0] == '-') {
        if (sc_eq(args[ai], "-H")) { no_header = 1; ai++; }
        else if (sc_eq(args[ai], "-d") && ai + 1 < argc) {
            if (sc_eq(args[ai + 1], "\\t") || sc_eq(args[ai + 1], "tab")) delim = '\t';
            else delim = args[ai + 1][0];
            ai += 2;
        } else break;
    }
    if (ai >= argc) {
        if (err) err("Usage: csv [-d CHAR] [-H] <headers|select|where|sort|head|tail|stats|fmt|to-json|count> ...\n");
        return 2;
    }
    sub = args[ai++];

    /* Subcommand argument parsing (last optional arg is FILE if not /dev/stdin) */
    {
        const char *sel_spec = 0;
        const char *w_col = 0, *w_op = 0, *w_val = 0;
        const char *s_col = 0;
        int sort_rev = 0, sort_num = 0;
        int limit_n = 10;
        const char *stat_col = 0;

        if (sc_eq(sub, "headers") || sc_eq(sub, "fmt") || sc_eq(sub, "to-json") || sc_eq(sub, "count")) {
            if (ai < argc) file_arg = args[ai++];
        } else if (sc_eq(sub, "select")) {
            if (ai >= argc) { if (err) err("csv select: colonnes requises\n"); return 2; }
            sel_spec = args[ai++];
            if (ai < argc) file_arg = args[ai++];
        } else if (sc_eq(sub, "where")) {
            if (ai + 2 >= argc) { if (err) err("csv where: COL OP VAL requis\n"); return 2; }
            w_col = args[ai++]; w_op = args[ai++]; w_val = args[ai++];
            if (ai < argc) file_arg = args[ai++];
        } else if (sc_eq(sub, "sort")) {
            while (ai < argc && args[ai][0] == '-') {
                if (sc_eq(args[ai], "-r")) sort_rev = 1;
                else if (sc_eq(args[ai], "-n")) sort_num = 1;
                else if (sc_eq(args[ai], "-rn") || sc_eq(args[ai], "-nr")) { sort_rev = 1; sort_num = 1; }
                else { if (err) err("csv sort: option inconnue\n"); return 2; }
                ai++;
            }
            if (ai >= argc) { if (err) err("csv sort: colonne requise\n"); return 2; }
            s_col = args[ai++];
            if (ai < argc) file_arg = args[ai++];
        } else if (sc_eq(sub, "head") || sc_eq(sub, "tail")) {
            if (ai < argc && sc_eq(args[ai], "-n") && ai + 1 < argc) {
                limit_n = sc_parse_pos_int(args[ai + 1]);
                if (limit_n < 0) limit_n = 10;
                ai += 2;
            }
            if (ai < argc) file_arg = args[ai++];
        } else if (sc_eq(sub, "stats")) {
            if (ai + 1 < argc) { stat_col = args[ai++]; file_arg = args[ai++]; }
            else if (ai < argc) {
                if (sc_eq(args[ai], "/dev/stdin") || sc_eq(args[ai], "-")) file_arg = args[ai++];
                else if (io && io->readfile) {
                    char full[192];
                    resolve_path(cwd, args[ai], full, (int)sizeof(full));
                    if (io->readfile(full, file_buf, 16) >= 0) file_arg = args[ai++];
                    else stat_col = args[ai++];
                } else stat_col = args[ai++];
            }
        } else {
            if (err) err("csv: sous-commande inconnue\n");
            return 2;
        }

        if (!file_arg || sc_eq(file_arg, "/dev/stdin") || sc_eq(file_arg, "-")) {
            src = stdin_buf ? stdin_buf : "";
            slen = stdin_len > 0 ? stdin_len : 0;
        } else {
            char full[192];
            if (!io || !io->readfile) { if (err) err("csv: lecteur indisponible\n"); return 1; }
            resolve_path(cwd, file_arg, full, (int)sizeof(full));
            slen = io->readfile(full, file_buf, (int)sizeof(file_buf) - 1);
            if (slen < 0) { if (err) err("csv: fichier introuvable\n"); return 1; }
            file_buf[slen] = 0;
            src = file_buf;
        }

        if (shcsv_parse(&tbl, src, slen, delim, no_header) != 0) {
            if (err) err("csv: erreur de parsing\n");
            return 1;
        }
        data_start = tbl.no_header ? 0 : 1;

        if (sc_eq(sub, "count")) {
            char b1[20], b2[20];
            int data_rows = tbl.nrows > data_start ? (tbl.nrows - data_start) : 0;
            sc_fmt_int(data_rows, b1, (int)sizeof(b1));
            sc_fmt_int(tbl.ncols, b2, (int)sizeof(b2));
            if (out) { out("rows "); out(b1); out(" cols "); out(b2); out("\n"); }
            return 0;
        }

        if (sc_eq(sub, "headers")) {
            int c;
            for (c = 0; c < tbl.ncols; c++) {
                char idx[16];
                sc_fmt_int(c + 1, idx, (int)sizeof(idx));
                if (out) {
                    out(idx); out(": ");
                    if (!tbl.no_header && tbl.nrows > 0) out(cell_str(&tbl, 0, c));
                    else { out("col"); out(idx); }
                    out("\n");
                }
            }
            return 0;
        }

        if (sc_eq(sub, "select")) {
            int cols[SHCSV_MAX_COLS], nc = 0, i = 0, r;
            char tok[64];
            while (sel_spec[i] && nc < SHCSV_MAX_COLS) {
                int k = 0, ci;
                while (sel_spec[i] && sel_spec[i] != ',' && k + 1 < (int)sizeof(tok)) tok[k++] = sel_spec[i++];
                tok[k] = 0;
                if (sel_spec[i] == ',') i++;
                ci = shcsv_find_col(&tbl, tok);
                if (ci < 0) { if (err) err("csv select: colonne inconnue\n"); return 1; }
                cols[nc++] = ci;
            }
            for (r = 0; r < tbl.nrows; r++) emit_csv_row(out, &tbl, r, cols, nc);
            return 0;
        }

        if (sc_eq(sub, "where")) {
            int ci = shcsv_find_col(&tbl, w_col);
            int all_cols[SHCSV_MAX_COLS], c, r;
            double rhs_num = 0.0;
            int rhs_is_num = sc_parse_num(w_val, &rhs_num);
            if (ci < 0) { if (err) err("csv where: colonne inconnue\n"); return 1; }
            for (c = 0; c < tbl.ncols; c++) all_cols[c] = c;
            if (!tbl.no_header && tbl.nrows > 0) emit_csv_row(out, &tbl, 0, all_cols, tbl.ncols);
            for (r = data_start; r < tbl.nrows; r++) {
                const char *v = cell_str(&tbl, r, ci);
                double lhs_num = 0.0;
                int both_num = rhs_is_num && sc_parse_num(v, &lhs_num);
                int match = 0;
                if (sc_eq(w_op, "==") || sc_eq(w_op, "=")) match = both_num ? (lhs_num == rhs_num) : sc_eq(v, w_val);
                else if (sc_eq(w_op, "!=")) match = both_num ? (lhs_num != rhs_num) : !sc_eq(v, w_val);
                else if (sc_eq(w_op, "~")) match = sc_substr(v, w_val);
                else if (sc_eq(w_op, "!~")) match = !sc_substr(v, w_val);
                else if (sc_eq(w_op, "<")) match = both_num ? (lhs_num < rhs_num) : (sc_cmp(v, w_val) < 0);
                else if (sc_eq(w_op, "<=")) match = both_num ? (lhs_num <= rhs_num) : (sc_cmp(v, w_val) <= 0);
                else if (sc_eq(w_op, ">")) match = both_num ? (lhs_num > rhs_num) : (sc_cmp(v, w_val) > 0);
                else if (sc_eq(w_op, ">=")) match = both_num ? (lhs_num >= rhs_num) : (sc_cmp(v, w_val) >= 0);
                else { if (err) err("csv where: operateur inconnu\n"); return 2; }
                if (match) emit_csv_row(out, &tbl, r, all_cols, tbl.ncols);
            }
            return 0;
        }

        if (sc_eq(sub, "sort")) {
            int ci = shcsv_find_col(&tbl, s_col);
            int order[SHCSV_MAX_ROWS], all_cols[SHCSV_MAX_COLS];
            int ndata = 0, c, r, a, b;
            if (ci < 0) { if (err) err("csv sort: colonne inconnue\n"); return 1; }
            for (c = 0; c < tbl.ncols; c++) all_cols[c] = c;
            for (r = data_start; r < tbl.nrows; r++) order[ndata++] = r;
            for (a = 0; a < ndata - 1; a++) {
                for (b = a + 1; b < ndata; b++) {
                    const char *va = cell_str(&tbl, order[a], ci);
                    const char *vb = cell_str(&tbl, order[b], ci);
                    int cmp = 0;
                    if (sort_num) {
                        double da = 0.0, db = 0.0;
                        int oa = sc_parse_num(va, &da), ob = sc_parse_num(vb, &db);
                        if (oa && ob) cmp = (da < db) ? -1 : ((da > db) ? 1 : 0);
                        else cmp = sc_cmp(va, vb);
                    } else {
                        cmp = sc_cmp(va, vb);
                    }
                    if (sort_rev) cmp = -cmp;
                    if (cmp > 0) { int t = order[a]; order[a] = order[b]; order[b] = t; }
                }
            }
            if (!tbl.no_header && tbl.nrows > 0) emit_csv_row(out, &tbl, 0, all_cols, tbl.ncols);
            for (a = 0; a < ndata; a++) emit_csv_row(out, &tbl, order[a], all_cols, tbl.ncols);
            return 0;
        }

        if (sc_eq(sub, "head") || sc_eq(sub, "tail")) {
            int all_cols[SHCSV_MAX_COLS], c, r, start, end;
            int is_tail = sc_eq(sub, "tail");
            for (c = 0; c < tbl.ncols; c++) all_cols[c] = c;
            if (!tbl.no_header && tbl.nrows > 0) emit_csv_row(out, &tbl, 0, all_cols, tbl.ncols);
            if (!is_tail) {
                start = data_start;
                end = data_start + limit_n;
                if (end > tbl.nrows) end = tbl.nrows;
            } else {
                end = tbl.nrows;
                start = tbl.nrows - limit_n;
                if (start < data_start) start = data_start;
            }
            for (r = start; r < end; r++) emit_csv_row(out, &tbl, r, all_cols, tbl.ncols);
            return 0;
        }

        if (sc_eq(sub, "stats")) {
            int c0 = 0, c1 = tbl.ncols;
            int c;
            if (stat_col) {
                c0 = shcsv_find_col(&tbl, stat_col);
                if (c0 < 0) { if (err) err("csv stats: colonne inconnue\n"); return 1; }
                c1 = c0 + 1;
            }
            for (c = c0; c < c1; c++) {
                int r, non_empty = 0, nnum = 0, nuniq = 0;
                double mn = 0.0, mx = 0.0, sum = 0.0;
                char buf[32];
                const char *cname = (!tbl.no_header && tbl.nrows > 0) ? cell_str(&tbl, 0, c) : "col";
                for (r = data_start; r < tbl.nrows; r++) {
                    const char *v = cell_str(&tbl, r, c);
                    double dv = 0.0;
                    int prev, dup = 0;
                    if (v[0]) non_empty++;
                    if (sc_parse_num(v, &dv)) {
                        if (nnum == 0 || dv < mn) mn = dv;
                        if (nnum == 0 || dv > mx) mx = dv;
                        sum += dv;
                        nnum++;
                    }
                    for (prev = data_start; prev < r; prev++) {
                        if (sc_eq(cell_str(&tbl, prev, c), v)) { dup = 1; break; }
                    }
                    if (!dup) nuniq++;
                }
                if (out) {
                    out(cname); out(": count=");
                    sc_fmt_int(tbl.nrows > data_start ? tbl.nrows - data_start : 0, buf, (int)sizeof(buf)); out(buf);
                    out(" nonempty="); sc_fmt_int(non_empty, buf, (int)sizeof(buf)); out(buf);
                    out(" unique="); sc_fmt_int(nuniq, buf, (int)sizeof(buf)); out(buf);
                    if (nnum > 0) {
                        out(" min="); sc_fmt_dbl(mn, buf, (int)sizeof(buf)); out(buf);
                        out(" max="); sc_fmt_dbl(mx, buf, (int)sizeof(buf)); out(buf);
                        out(" sum="); sc_fmt_dbl(sum, buf, (int)sizeof(buf)); out(buf);
                        out(" avg="); sc_fmt_dbl(sum / (double)nnum, buf, (int)sizeof(buf)); out(buf);
                    }
                    out("\n");
                }
            }
            return 0;
        }

        if (sc_eq(sub, "fmt")) {
            int widths[SHCSV_MAX_COLS], c, r, k;
            for (c = 0; c < tbl.ncols; c++) {
                widths[c] = 1;
                for (r = 0; r < tbl.nrows; r++) {
                    int l = sc_len(cell_str(&tbl, r, c));
                    if (l > widths[c]) widths[c] = l;
                }
                if (widths[c] > 32) widths[c] = 32;
            }
            for (r = 0; r < tbl.nrows; r++) {
                for (c = 0; c < tbl.ncols; c++) {
                    const char *v = cell_str(&tbl, r, c);
                    int l = sc_len(v);
                    if (c > 0) out(" | ");
                    out(v);
                    for (k = l; k < widths[c]; k++) out(" ");
                }
                out("\n");
                if (r == 0 && !tbl.no_header) {
                    for (c = 0; c < tbl.ncols; c++) {
                        if (c > 0) out("-+-");
                        for (k = 0; k < widths[c]; k++) out("-");
                    }
                    out("\n");
                }
            }
            return 0;
        }

        if (sc_eq(sub, "to-json")) {
            int r, c;
            out("[");
            for (r = data_start; r < tbl.nrows; r++) {
                if (r > data_start) out(",");
                out("{");
                for (c = 0; c < tbl.ncols; c++) {
                    char def_col[16];
                    const char *kname;
                    const char *val = cell_str(&tbl, r, c);
                    double dv = 0.0;
                    if (c > 0) out(",");
                    if (!tbl.no_header && tbl.nrows > 0) kname = cell_str(&tbl, 0, c);
                    else {
                        def_col[0] = 'c';
                        sc_fmt_int(c + 1, def_col + 1, (int)sizeof(def_col) - 1);
                        kname = def_col;
                    }
                    emit_json_str(out, kname);
                    out(":");
                    if (sc_eq(val, "true") || sc_eq(val, "false") || sc_eq(val, "null")) out(val);
                    else if (sc_parse_num(val, &dv)) out(val);
                    else emit_json_str(out, val);
                }
                out("}");
            }
            out("]\n");
            return 0;
        }
    }
    return 0;
}
