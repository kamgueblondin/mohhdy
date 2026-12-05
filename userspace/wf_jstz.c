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
 * ICU does). Lot 152: each named zone keeps its rule history from 1970
 * (generated from node v24 / ICU 77): periods with a start minute, a
 * standard offset, a daylight saving amount, the daylight state at the
 * start of the year and up to three yearly transitions ("second Sunday
 * of March at 02:00", "last Sunday of October", "October 9"), picked by
 * the instant and evaluated in its UTC year. Lot 151 applied today's
 * rule to every year. Names (short, long) are kept per offset and
 * daylight state with the date they began (metazone changes), and the
 * generic names (shortGeneric, longGeneric) follow ICU's order.
 *
 * Honest limits (docs/lot152_plan.md): before 1970 the first period
 * applies (ICU knows older offsets); zones outside the table are a
 * RangeError (as an unknown zone is); the generic names use today's
 * metazone for every year (Lisbon before 1996, Kyiv before 1990,
 * Istanbul, Anchorage before 1983 and Algiers before 1981 differ from
 * node in those years), and Vancouver's generic name after its 2026
 * change differs. Freestanding C, no allocation. */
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

/* Lot 152: the rule history. A zone has one or more periods (since a UTC
 * minute: a standard offset, a daylight saving amount, the daylight
 * state at the start of each year and up to three yearly transitions);
 * the period is the last one whose start is not after the instant, and
 * the transitions are taken in the UTC year of the instant, as the
 * generator checked against node at every transition from 1970 to
 * 2037. The last period goes on after 2037 and the first one before
 * 1970 (ICU knows older offsets; the guest does not). */
static const tz_period_t *period_at(int zone, int32_t mins) {
    const tz_zone_t *z = &k_tz_zones[zone];
    int lo = z->p0, hi = z->p0 + z->np - 1;
    while (lo < hi) {           /* the last period with since <= mins */
        int mid = (lo + hi + 1) / 2;
        if (k_tz_periods[mid].since <= mins) lo = mid;
        else hi = mid - 1;
    }
    return &k_tz_periods[lo];
}

static int32_t month_len(int32_t y, int m) {
    static const uint8_t ml[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return ml[m - 1];
}

/* the instant (UTC minutes) of transition t in year y, the local time
 * being read with the offset in effect before it */
static int32_t trans_at(const tz_trans_t *t, int32_t y, int off_before) {
    int32_t day;
    if (t->kind == 0) day = days_from_civil(y, t->mon, t->day);
    else if (t->kind == 1) {
        day = days_from_civil(y, t->mon, t->day);
        day += (t->wd - weekday(day) + 7) % 7;
    } else {
        day = days_from_civil(y, t->mon, month_len(y, t->mon));
        day -= (weekday(day) - t->wd + 7) % 7;
    }
    return day * 1440 + t->time - off_before;
}

/* the daylight state of period p at mins (in its UTC year y) */
static int period_dst(const tz_period_t *p, int32_t y, int32_t mins) {
    int st = p->init, i;
    for (i = 0; i < p->ntr; i++) {
        int32_t a = trans_at(&k_tz_trans[p->tr0 + i], y, p->std + (st ? p->save : 0));
        if (mins >= a) st ^= 1;
    }
    return st;
}

static int in_dst(int zone, int32_t mins) {
    return period_dst(period_at(zone, mins), year_of(mins), mins);
}

static int zone_offset(int zone, int32_t mins, int *dst) {
    const tz_period_t *p = period_at(zone, mins);
    int d = period_dst(p, year_of(mins), mins);
    if (dst) *dst = d;
    return p->std + (d ? p->save : 0);
}

int js_tz_offset(const js_tz_t *z, int32_t mins, int *dst) {
    if (z->zone < 0) {
        if (dst) *dst = 0;
        return z->fixed;
    }
    return zone_offset(z->zone, mins, dst);
}

/* 1 when the zone is in daylight time at some instant of [a, b]: the
 * state only changes at a period start or a yearly transition, so the
 * state at a and right after each such instant inside the window is
 * enough (ICU's generic names look 184 days each way) */
static int dst_in_window(int zone, int32_t a, int32_t b) {
    const tz_zone_t *z = &k_tz_zones[zone];
    int32_t y, ya = year_of(a), yb = year_of(b);
    int i, k;
    if (in_dst(zone, a)) return 1;
    for (i = z->p0; i < z->p0 + z->np; i++) {
        const tz_period_t *p = &k_tz_periods[i];
        int32_t end = i + 1 < z->p0 + z->np ? k_tz_periods[i + 1].since : 0x7fffffff;
        if (p->since > b || end <= a) continue;
        if (p->since > a && in_dst(zone, p->since)) return 1;
        for (y = ya; y <= yb; y++) {
            int st = p->init;
            for (k = 0; k < p->ntr; k++) {
                int32_t c = trans_at(&k_tz_trans[p->tr0 + k], y, p->std + (st ? p->save : 0));
                st ^= 1;
                if (c > a && c <= b && c >= p->since && c < end && in_dst(zone, c)) return 1;
            }
        }
    }
    return 0;
}

/* exposed for the host tests: the period count of a zone and whether
 * daylight time is near (the generic name switch) */
int js_tz_periods(int zone) { return zone >= 0 && zone < TZ_ZONES ? k_tz_zones[zone].np : 0; }
int js_tz_dst_near(const js_tz_t *z, int32_t mins) {
    if (z->zone < 0) return 0;
    return dst_in_window(z->zone, mins - 184 * 1440, mins + 184 * 1440);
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

static int copy_out(const char *s, char *out, int cap) {
    int n = tlen(s), i;
    if (n > cap - 1) n = cap - 1;
    for (i = 0; i < n; i++) out[i] = s[i];
    out[n] = 0;
    return n;
}

/* the short (kind 0) or long (1) name of a named zone for an offset and
 * daylight state at mins, or 0 when it is the plain offset form; the
 * entries of one key are in time order and the last one whose since is
 * not after mins applies (Kyiv summer time was "GMT+3" in German until
 * 1990, Lisbon used the Central European names until 1976) */
static const char *offset_name(int zone, int off, int dst, int lang, int kind, int32_t mins) {
    const tz_name_t *hit = 0;
    int i;
    for (i = 0; i < TZ_NAMES; i++) {
        const tz_name_t *e = &k_tz_names[i];
        if (e->zone == zone && e->off == off && e->dst == dst && e->lang == lang && e->since <= mins) hit = e;
    }
    if (!hit) return 0;
    i = kind ? hit->lname : hit->sname;
    return i ? k_tz_pool[i] : 0;
}

static int str_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

/* Lot 152: shortGeneric / longGeneric, ICU's order (TimeZoneGenericNames):
 * away from daylight time (none at the instant nor within 184 days) the
 * standard name, unless it is the generic name itself; otherwise the
 * metazone's generic name, with the location in parentheses when the
 * metazone's reference zone for the locale has another offset at that
 * instant ("CET (Algiers)" while Paris is on summer time); otherwise the
 * location form ("Germany Time", "heure : Allemagne"); otherwise the
 * offset form. The metazone is today's for every year (zones that
 * changed metazone, as Algiers in 1981 or Lisbon in 1996, keep the
 * current one: docs/lot152_plan.md). */
static int generic_name(const js_tz_t *z, int lang, int kind, int32_t mins, char *out, int cap) {
    const tz_gen_t *e = 0;
    const char *std = 0, *gen;
    int i, dst, off, k = kind == TZN_LONGGENERIC;
    off = js_tz_offset(z, mins, &dst);
    if (z->zone < 0) return offset_form(off, lang == TZL_FR, k, out, cap);
    for (i = 0; i < TZ_GEN; i++)
        if (k_tz_gen[i].zone == z->zone && k_tz_gen[i].lang == lang && k_tz_gen[i].kind == k) { e = &k_tz_gen[i]; break; }
    if (z->zone != 0 && !dst) std = offset_name(z->zone, off, 0, lang, k, mins);
    gen = e ? (e->pgen ? k_tz_pool[e->pgen] : e->name ? k_tz_pool[e->name] : 0) : 0;
    if (std && (!gen || !str_eq(std, gen)) && !js_tz_dst_near(z, mins)) return copy_out(std, out, cap);
    if (e && e->pgen && e->golden >= 0 && zone_offset(e->golden, mins, 0) != off) {
        int n = copy_out(k_tz_pool[e->pgen], out, cap);
        const char *loc = k_tz_pool[e->ploc];
        if (n + tlen(loc) + 4 > cap) return n;
        out[n++] = ' ';
        out[n++] = '(';
        n += copy_out(loc, out + n, cap - n);
        out[n++] = ')';
        out[n] = 0;
        return n;
    }
    if (e && e->pgen) return copy_out(k_tz_pool[e->pgen], out, cap);
    if (e && e->name) return copy_out(k_tz_pool[e->name], out, cap);
    return offset_form(off, lang == TZL_FR, k, out, cap);
}

int js_tz_name(const js_tz_t *z, int lang, int kind, int32_t mins, char *out, int cap) {
    int dst, off = js_tz_offset(z, mins, &dst), fr = lang == TZL_FR;
    if (kind == TZN_SHORTGENERIC || kind == TZN_LONGGENERIC) return generic_name(z, lang, kind, mins, out, cap);
    if (z->zone >= 0 && (kind == TZN_SHORT || kind == TZN_LONG)) {
        const char *s = offset_name(z->zone, off, dst, lang, kind == TZN_LONG, mins);
        if (s) return copy_out(s, out, cap);
    }
    return offset_form(off, fr, kind == TZN_LONG || kind == TZN_LONGOFFSET, out, cap);
}
