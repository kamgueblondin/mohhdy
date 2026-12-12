/* shell_arcmeta.c - Lot 154: archive metadata (see shell_arcmeta.h). */
#include "shell_arcmeta.h"

static sham_clock_fn g_clock;

void sham_set_clock(sham_clock_fn fn) { g_clock = fn; }

long sham_now(void) {
    long t;
    if (!g_clock) return 0;
    t = g_clock();
    return t > 0 ? t : 0;
}

/* Howard Hinnant's days_from_civil, in longs */
long sham_days(int y, int m, int d) {
    long yy = (long)y - (m <= 2 ? 1 : 0);
    long era = (yy >= 0 ? yy : yy - 399) / 400;
    long yoe = yy - era * 400;
    long mp = (long)m + (m > 2 ? -3 : 9);
    long doy = (153 * mp + 2) / 5 + (long)d - 1;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static int days_in_month(int y, int m) {
    static const unsigned char dm[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return dm[m - 1];
}

long sham_epoch(int y, int mo, int d, int h, int mi, int s) {
    if (y < 1970 || y > 2037 || mo < 1 || mo > 12 || d < 1 || d > days_in_month(y, mo)) return -1;
    if (h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 60) return -1;
    return sham_days(y, mo, d) * 86400L + (long)h * 3600L + (long)mi * 60L + (long)s;
}

static int num(const char *s, int n) {
    int v = 0, i;
    for (i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return -1;
        v = v * 10 + (s[i] - '0');
    }
    return v;
}

long sham_epoch_utc14(const char *u) {
    int y, mo, d, h, mi, s;
    long t;
    if (!u) return 0;
    y = num(u, 4); mo = num(u + 4, 2); d = num(u + 6, 2);
    h = num(u + 8, 2); mi = num(u + 10, 2); s = num(u + 12, 2);
    if (y < 0 || mo < 0 || d < 0 || h < 0 || mi < 0 || s < 0) return 0;
    t = sham_epoch(y, mo, d, h, mi, s);
    return t < 0 ? 0 : t;
}

void sham_civil(long t, int v[6]) {
    long z, era, doe, yoe, y, doy, mp, d, m, sod;
    if (t < 0) t = 0;
    z = t / 86400L;
    sod = t % 86400L;
    z += 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = yoe + era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp + (mp < 10 ? 3 : -9);
    v[0] = (int)(y + (m <= 2 ? 1 : 0));
    v[1] = (int)m;
    v[2] = (int)d;
    v[3] = (int)(sod / 3600);
    v[4] = (int)(sod / 60 % 60);
    v[5] = (int)(sod % 60);
}

static void put2(char *o, int v) { o[0] = (char)('0' + v / 10 % 10); o[1] = (char)('0' + v % 10); }

void sham_fmt_time(long t, char out[17]) {
    int v[6];
    sham_civil(t, v);
    out[0] = (char)('0' + v[0] / 1000 % 10);
    out[1] = (char)('0' + v[0] / 100 % 10);
    put2(out + 2, v[0] % 100);
    out[4] = '-';
    put2(out + 5, v[1]);
    out[7] = '-';
    put2(out + 8, v[2]);
    out[10] = ' ';
    put2(out + 11, v[3]);
    out[13] = ':';
    put2(out + 14, v[4]);
    out[16] = 0;
}

void sham_mode_str(char type, unsigned mode, char out[11]) {
    static const char rwx[] = "rwxrwxrwx";
    int i;
    switch (type) {
    case '5': out[0] = 'd'; break;
    case '2': out[0] = 'l'; break;
    case '1': out[0] = 'h'; break;
    case '3': out[0] = 'c'; break;
    case '4': out[0] = 'b'; break;
    case '6': out[0] = 'p'; break;
    default: out[0] = '-'; break;
    }
    for (i = 0; i < 9; i++) out[1 + i] = (mode & (0400u >> i)) ? rwx[i] : '-';
    if (mode & 04000u) out[3] = (mode & 0100u) ? 's' : 'S';
    if (mode & 02000u) out[6] = (mode & 0010u) ? 's' : 'S';
    if (mode & 01000u) out[9] = (mode & 0001u) ? 't' : 'T';
    out[10] = 0;
}

char sham_type_of_mode(unsigned st_mode) {
    switch (st_mode & 0170000u) {
    case 0040000u: return '5';
    case 0120000u: return '2';
    case 0020000u: return '3';
    case 0060000u: return '4';
    case 0010000u: return '6';
    default: return '0';
    }
}

unsigned sham_dos_date(long t) {
    int v[6];
    if (t < 315532800L) return 0x0021u;        /* before 1980-01-01: the DOS epoch */
    sham_civil(t, v);
    if (v[0] > 2107) return (127u << 9) | (12u << 5) | 31u;
    return ((unsigned)(v[0] - 1980) << 9) | ((unsigned)v[1] << 5) | (unsigned)v[2];
}

unsigned sham_dos_time(long t) {
    int v[6];
    if (t < 315532800L) return 0;
    sham_civil(t, v);
    if (v[0] > 2107) return (23u << 11) | (59u << 5) | 29u;
    return ((unsigned)v[3] << 11) | ((unsigned)v[4] << 5) | (unsigned)(v[5] / 2);
}

long sham_from_dos(unsigned date, unsigned time) {
    int y = (int)(date >> 9) + 1980, mo = (int)((date >> 5) & 15u), d = (int)(date & 31u);
    int h = (int)(time >> 11), mi = (int)((time >> 5) & 63u), s = (int)(time & 31u) * 2;
    if (s > 59) return -1;
    return sham_epoch(y, mo, d, h, mi, s);
}
