/* wf_jstz.c - Lot 151 (US-031): time zones for Intl.DateTimeFormat and
 * Date.prototype.toLocaleString (wf_jsintl.c).
 *
 * Why: pages show times "in New York" or in the reader's zone with the
 * timeZone option; Lot 150 refused nothing and printed UTC for every
 * zone, so such a page showed the wrong hour without a word.
 *
 * What: a zone is UTC, a fixed offset ("+04:00", "-0330", "+05"), an
 * Etc/GMT+N zone, or one of the IANA zones of wf_jstz_data.h (about 80
 * of the most used ones and their old names, matched without case, as
 * ICU does). Each named zone has a standard offset and a rule kind:
 * none, the United States rule (second Sunday of March 02:00 local to
 * first Sunday of November 02:00 local, since 2007), the European Union
 * rule (last Sunday of March to last Sunday of October at 01:00 UTC,
 * since 1996), south-east Australia (first Sunday of October 02:00 to
 * first Sunday of April 03:00, since 2008) and New Zealand (last Sunday
 * of September 02:00 to first Sunday of April 03:00, since 2007).
 *
 * Honest limits (docs/lot151_plan.md): the current rule is used for
 * every year, so dates before the rule began (or before a zone dropped
 * or changed its daylight saving time, as Mexico in 2022 or Brazil in
 * 2019) get today's offset; zones outside the table are a RangeError
 * (as an unknown zone is); names are the ones ICU 77 gives in 2026
 * for the seven Intl locales, the generic names (shortGeneric,
 * longGeneric) are not there. Freestanding C, no tables of transitions,
 * no allocation. */
#include "wf_jsi.h"
#include "wf_jstz.h"
#include "wf_jstz_data.h"

static int tlen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static char tlc(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static int eq_ci(const char *a, int an, const char *b) {
    int i;
    for (i = 0; i < an; i++) if (!b[i] || tlc(a[i]) != tlc(b[i])) return 0;
    return b[an] == 0;
}

static void put_canon(js_tz_t *z, const char *s) {
    int i;
    for (i = 0; s[i] && i < (int)sizeof(z->canon) - 1; i++) z->canon[i] = s[i];
    z->canon[i] = 0;
}

static int digit(char c) { return c >= '0' && c <= '9'; }

/* "+hh", "+hhmm", "+hh:mm" (and '-'): the minutes, or 0x7fff */
static int parse_offset(const char *s, int n) {
    int sign, h, m = 0;
    if (n < 3 || (s[0] != '+' && s[0] != '-') || !digit(s[1]) || !digit(s[2])) return 0x7fff;
    sign = s[0] == '-' ? -1 : 1;
    h = (s[1] - '0') * 10 + (s[2] - '0');
    if (n == 3) {
    } else if (n == 5 && digit(s[3]) && digit(s[4])) m = (s[3] - '0') * 10 + (s[4] - '0');
    else if (n == 6 && s[3] == ':' && digit(s[4]) && digit(s[5])) m = (s[4] - '0') * 10 + (s[5] - '0');
    else return 0x7fff;
    if (h > 23 || m > 59) return 0x7fff;
    return sign * (h * 60 + m);
}

int js_tz_lookup(const char *s, int n, js_tz_t *z) {
    int i, off;
    z->zone = -1;
    z->fixed = 0;
    z->canon[0] = 0;
    if (n <= 0 || n > 40) return 0;
    off = parse_offset(s, n);
    if (off != 0x7fff) {
        int a = off < 0 ? -off : off;
        z->fixed = (int16_t)off;
        z->canon[0] = off < 0 ? '-' : '+';
        z->canon[1] = (char)('0' + a / 600);
        z->canon[2] = (char)('0' + a / 60 % 10);
        z->canon[3] = ':';
        z->canon[4] = (char)('0' + a % 60 / 10);
        z->canon[5] = (char)('0' + a % 10);
        z->canon[6] = 0;
        return 1;
    }
    for (i = 0; i < TZ_ZONES; i++)
        if (eq_ci(s, n, k_tz_zones[i].name)) {
            z->zone = (int16_t)i;
            put_canon(z, k_tz_zones[i].canon);
            return 1;
        }
    for (i = 0; i < TZ_ALIASES; i++)
        if (eq_ci(s, n, k_tz_aliases[i].name)) {
            z->zone = (int16_t)k_tz_aliases[i].zone;
            put_canon(z, k_tz_aliases[i].canon);
            return 1;
        }
    /* Etc/GMT+N (N hours west, so the offset is -N) and Etc/GMT-N */
    if ((n == 9 || n == 10) && tlc(s[0]) == 'e' && tlc(s[1]) == 't' && tlc(s[2]) == 'c' && s[3] == '/' && tlc(s[4]) == 'g' &&
        tlc(s[5]) == 'm' && tlc(s[6]) == 't' && (s[7] == '+' || s[7] == '-') && digit(s[8]) && (n == 9 || digit(s[9])) &&
        !(n == 10 && s[8] == '0')) {
        int k, v = s[8] - '0';
        if (n == 10) v = v * 10 + (s[9] - '0');
        if (v == 0 || v > (s[7] == '-' ? 14 : 12)) return 0;
        z->fixed = (int16_t)(s[7] == '-' ? v * 60 : -v * 60);
        for (k = 0; k < n; k++) z->canon[k] = k < 7 ? "Etc/GMT"[k] : s[k];
        z->canon[n] = 0;
        return 1;
    }
    return 0;
}

/* days since 1970-01-01 of y-m-d (proleptic Gregorian) */
static int32_t days_from_civil(int32_t y, int32_t m, int32_t d) {
    int32_t era, yoe, doy, doe;
    y -= m <= 2;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static int weekday(int32_t days) { return (int)(((days % 7) + 11) % 7); }     /* 0 Sunday */

/* the day of the nth (1..) Sunday of month m, or the last one (n 0) */
static int32_t sunday(int32_t y, int32_t m, int n) {
    int32_t d;
    if (n == 0) {
        int32_t next = m == 12 ? days_from_civil(y + 1, 1, 1) : days_from_civil(y, m + 1, 1);
        d = next - 1;
        return d - weekday(d);
    }
    d = days_from_civil(y, m, 1);
    d += (7 - weekday(d)) % 7;
    return d + (n - 1) * 7;
}

static int32_t year_of(int32_t mins) {
    int32_t days = mins >= 0 ? mins / 1440 : -((-mins + 1439) / 1440);
    int32_t z = days + 719468, era, doe, yoe, y, doy, mp, m;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = yoe + era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    m = mp < 10 ? mp + 3 : mp - 9;
    return y + (m <= 2);
}

/* 1 when daylight time is in effect at mins (minutes since the epoch,
 * UTC) in zone i; the transitions fall on whole minutes */
static int in_dst(int i, int32_t mins) {
    int32_t y = year_of(mins), std = k_tz_zones[i].std, a, b;
    switch (k_tz_zones[i].rule) {
    case TZR_US:
        a = sunday(y, 3, 2) * 1440 + 120 - std;
        b = sunday(y, 11, 1) * 1440 + 120 - (std + 60);
        return mins >= a && mins < b;
    case TZR_EU:
        a = sunday(y, 3, 0) * 1440 + 60;
        b = sunday(y, 10, 0) * 1440 + 60;
        return mins >= a && mins < b;
    case TZR_AU:     /* southern: daylight time spans the new year */
        b = sunday(y, 4, 1) * 1440 + 180 - (std + 60);
        a = sunday(y, 10, 1) * 1440 + 120 - std;
        return mins < b || mins >= a;
    case TZR_NZ:
        b = sunday(y, 4, 1) * 1440 + 180 - (std + 60);
        a = sunday(y, 9, 0) * 1440 + 120 - std;
        return mins < b || mins >= a;
    default:
        return 0;
    }
}

int js_tz_offset(const js_tz_t *z, int32_t mins, int *dst) {
    int d = 0, off;
    if (z->zone < 0) {
        if (dst) *dst = 0;
        return z->fixed;
    }
    d = in_dst(z->zone, mins);
    off = k_tz_zones[z->zone].std + (d ? 60 : 0);
    if (dst) *dst = d;
    return off;
}

/* GMT+5:30 / GMT-05:00 / UTC-5 (fr writes the minus as U+2212); "GMT" or "UTC" alone
 * never comes from here (the zero offset is "GMT+0") */
static int offset_form(int off, int fr, int longf, char *out, int cap) {
    int k = 0, a = off < 0 ? -off : off, h = a / 60, m = a % 60;
    const char *p = fr ? "UTC" : "GMT";
    if (cap < 16) return 0;
    while (*p) out[k++] = *p++;
    if (off < 0 && fr) { out[k++] = (char)0xE2; out[k++] = (char)0x88; out[k++] = (char)0x92; }
    else out[k++] = off < 0 ? '-' : '+';
    if (longf || h >= 10) out[k++] = (char)('0' + h / 10);
    out[k++] = (char)('0' + h % 10);
    if (longf || m) {
        out[k++] = ':';
        out[k++] = (char)('0' + m / 10);
        out[k++] = (char)('0' + m % 10);
    }
    out[k] = 0;
    return k;
}

int js_tz_name(const js_tz_t *z, int lang, int kind, int32_t mins, char *out, int cap) {
    int dst, off = js_tz_offset(z, mins, &dst), i, fr = lang == TZL_FR;
    if (z->zone >= 0 && (kind == TZN_SHORT || kind == TZN_LONG)) {
        for (i = 0; i < TZ_NAMES; i++) {
            const tz_name_t *e = &k_tz_names[i];
            if (e->zone == z->zone && e->dst == dst && e->lang == lang) {
                int id = kind == TZN_SHORT ? e->sname : e->lname, n;
                const char *s;
                if (!id) break;
                s = k_tz_pool[id];
                n = tlen(s);
                if (n > cap - 1) n = cap - 1;
                for (i = 0; i < n; i++) out[i] = s[i];
                out[n] = 0;
                return n;
            }
        }
    }
    return offset_form(off, fr, kind == TZN_LONG || kind == TZN_LONGOFFSET, out, cap);
}
