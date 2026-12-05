/* wf_jsintl.c - Lot 150 (US-031): a small Intl for the JavaScript subset.
 *
 * Why: pages format prices, counts, dates and "3 days ago" through Intl
 * and toLocaleString; Lot 113..115 had only a fixed en-US grouping in
 * Number.prototype.toLocaleString and no Intl object at all, so such
 * scripts threw at the first `new Intl.NumberFormat`.
 *
 * What: Intl.NumberFormat (decimal, percent, currency; fraction and
 * significant digits, minimumIntegerDigits, useGrouping, signDisplay,
 * compact short and long, scientific and engineering; format,
 * formatToParts, resolvedOptions), Intl.PluralRules (cardinal and
 * ordinal), Intl.ListFormat (conjunction, disjunction, unit),
 * Intl.RelativeTimeFormat (numeric always / auto), Intl.DateTimeFormat
 * (dateStyle, timeStyle, the common component sets) and Intl.Collator
 * (sensitivity, numeric, ignorePunctuation), plus getCanonicalLocales
 * and supportedLocalesOf. Number.prototype.toLocaleString(locales,
 * options) goes through NumberFormat and String.prototype.localeCompare
 * through the collator (wf_jslib2.c).
 *
 * Locale data: en-US, en-GB, fr-FR, de-DE and es-ES (Lot 150), written by hand
 * from what node v24 (ICU 77) prints for the same calls (the host test
 * compares strings with node's output byte for byte, including U+00A0
 * and U+202F). Another language falls back to en-US and says so in
 * resolvedOptions().locale. Rounding is half-expand on the shortest
 * decimal form of the binary64 value, as ICU does.
 *
 * Lot 151: it-IT and pt-BR, written the same way (numbers, compact words, plural
 * rules, lists, relative time, dates and the zone names); the timeZone
 * option (UTC, fixed offsets, Etc/GMT+N and about 80 IANA zones with their daylight time rules, wf_jstz.c) and
 * timeZoneName short / long / shortOffset / longOffset, also in
 * timeStyle long and full; a 24-hour clock pads the hour as ICU does.
 *
 * Not done (honest, docs/lot150_plan.md, docs/lot151_plan.md): other
 * locales and numbering systems; style 'unit'; currencyDisplay 'name';
 * the generic zone names; zone history (a zone's current rule is used
 * for every year);
 * short and narrow list and relative-time styles use the long words;
 * Intl.Segmenter, DisplayNames, DurationFormat; collation is a Latin
 * primary / accent / case key, not the full UCA.
 *
 * Bounds: digits strings of at most 120 characters, list formats of at
 * most 1024 items. Freestanding C, no FPU. */
#include "wf_jsi.h"
#include "wf_jstz.h"

static int cslen(const char *s) { int n = 0; while (s[n]) n++; return n; }
#define KEY(vm, s) js_intern((vm), (s), cslen(s))

enum { LG_ENUS = 0, LG_ENGB, LG_FR, LG_DE, LG_ES, LG_IT, LG_PT, LG_COUNT };
static const char *const k_lang_tag[LG_COUNT] = { "en-US", "en-GB", "fr-FR", "de-DE", "es-ES", "it-IT", "pt-BR" };

enum { IK_NUMBER = 0, IK_PLURAL, IK_LIST, IK_RELTIME, IK_DATE, IK_COLLATOR, IK_COUNT };
static const char *const k_ik_names[IK_COUNT] = { "NumberFormat", "PluralRules", "ListFormat", "RelativeTimeFormat", "DateTimeFormat", "Collator" };

#define NBSP "\xC2\xA0"
#define NNBSP "\xE2\x80\xAF"

/* the options of one Intl object (a JK_LEAF block in x1) */
typedef struct {
    uint8_t kind, lang;
    char locale[24];
    /* NumberFormat (also used by PluralRules and RelativeTimeFormat for the number) */
    uint8_t style, curdisp, notation, compact_long, sign, grouping, use_sig, digits_set;
    char currency[4];
    uint8_t min_int, min_fd, max_fd, min_sd, max_sd;
    /* PluralRules / ListFormat / RelativeTimeFormat */
    uint8_t ptype, ltype, lstyle, numeric_auto, rstyle;
    /* DateTimeFormat */
    uint8_t date_style, time_style, weekday, year, month, day, hour, minute, second, hour12;
    /* Collator */
    uint8_t sensitivity, coll_numeric, ignore_punct, usage;
    /* Lot 151: DateTimeFormat timeZone and timeZoneName (TZN_*) */
    uint8_t tzname;
    js_tz_t tz;
} ir_t;

enum { ST_DECIMAL = 0, ST_PERCENT, ST_CURRENCY };
enum { CD_SYMBOL = 0, CD_NARROW, CD_CODE };
enum { NO_STANDARD = 0, NO_COMPACT, NO_SCIENTIFIC, NO_ENGINEERING };
enum { SD_AUTO = 0, SD_ALWAYS, SD_NEVER, SD_EXCEPTZERO, SD_NEGATIVE };
enum { GR_AUTO = 0, GR_ALWAYS, GR_MIN2, GR_OFF };

/* ---- locale resolution ---- */

static char lc(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }
static char uc(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c; }

/* canonical case of a BCP 47 tag (language lower, script title, region
 * upper); 0 when it is not well formed */
static int canon_tag(const char *s, int n, char *out, int max) {
    int i = 0, k = 0, part = 0;
    if (n <= 0 || n >= max) return 0;
    while (i < n) {
        int j = i, len;
        while (j < n && s[j] != '-' && s[j] != '_') j++;
        len = j - i;
        if (len < 1 || len > 8) return 0;
        if (part) out[k++] = '-';
        for (; i < j; i++) {
            char c = s[i];
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return 0;
            if (part == 0) c = lc(c);
            else if (len == 2) c = uc(c);
            else if (len == 4) c = (i == j - 4) ? uc(c) : lc(c);
            else c = lc(c);
            out[k++] = c;
        }
        if (part == 0 && (len < 2 || len > 3)) return 0;
        part++;
        i = j + 1;
        if (j == n - 1) return 0;
    }
    out[k] = 0;
    return k;
}

static int lang_of(const char *tag, char *resolved) {
    char l0 = tag[0], l1 = tag[1];
    const char *reg = 0;
    int i, lg = -1;
    if (!tag[0] || !tag[1] || (tag[2] && tag[2] != '-')) goto dflt;
    for (i = 2; tag[i]; i++) {
        if (tag[i] == '-' && tag[i + 1] && tag[i + 2] && (tag[i + 3] == 0 || tag[i + 3] == '-') &&
            tag[i + 1] >= 'A' && tag[i + 1] <= 'Z') { reg = tag + i + 1; break; }
    }
    if (l0 == 'e' && l1 == 'n') lg = (reg && reg[0] == 'G' && reg[1] == 'B') ? LG_ENGB : LG_ENUS;
    else if (l0 == 'f' && l1 == 'r') lg = LG_FR;
    else if (l0 == 'd' && l1 == 'e') lg = LG_DE;
    else if (l0 == 'e' && l1 == 's') lg = LG_ES;
    else if (l0 == 'i' && l1 == 't') lg = LG_IT;
    else if (l0 == 'p' && l1 == 't') lg = LG_PT;
    if (lg < 0) goto dflt;
    if (!resolved) return lg;
    /* the language, and the region when it is the one the data is for */
    resolved[0] = l0;
    resolved[1] = l1;
    resolved[2] = 0;
    if (reg && ((lg == LG_ENUS && reg[0] == 'U' && reg[1] == 'S') || lg == LG_ENGB ||
                (lg == LG_FR && reg[0] == 'F' && reg[1] == 'R') || (lg == LG_DE && reg[0] == 'D' && reg[1] == 'E') ||
                (lg == LG_ES && reg[0] == 'E' && reg[1] == 'S') || (lg == LG_IT && reg[0] == 'I' && reg[1] == 'T') ||
                (lg == LG_PT && reg[0] == 'B' && reg[1] == 'R'))) {
        resolved[2] = '-';
        resolved[3] = reg[0];
        resolved[4] = reg[1];
        resolved[5] = 0;
    }
    return lg;
dflt:
    if (!resolved) return -1;      /* a probe: not one of the seven */
    for (i = 0; k_lang_tag[LG_ENUS][i]; i++) resolved[i] = k_lang_tag[LG_ENUS][i];
    resolved[i] = 0;
    return LG_ENUS;
}

/* the locale of a locales argument (string or array): the first entry
 * whose language the data has, else the first entry (which then falls
 * back to en-US); every entry is checked (a bad tag is a RangeError, as
 * in node). *tag gets the canonical form; 0 after an error */
#define LOC_LIST_MAX 16
static int one_locale(js_vm_t *vm, jv v, char *tag, int max) {
    uint32_t s;
    if (v.t != JT_STR && v.t != JT_OBJ) { js_throw_err(vm, JE_TYPE, "Language ID should be string or object."); return 0; }
    s = js_to_string(vm, v);
    if (vm->ctl) return 0;
    if (!canon_tag(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, tag, max)) {
        js_throw_err2(vm, JE_RANGE, "Incorrect locale information provided: ", s);
        return 0;
    }
    return 1;
}

static int first_locale(js_vm_t *vm, jv locales, char *tag, int max) {
    char cand[64];
    uint32_t len = 0, i;
    int found = 0, k;
    tag[0] = 0;
    if (locales.t == JT_UNDEF) return 1;
    if (locales.t != JT_OBJ) return one_locale(vm, locales, tag, max);
    js_length_of(vm, locales, &len);
    if (vm->ctl) return 0;
    if (len > LOC_LIST_MAX) len = LOC_LIST_MAX;
    for (i = 0; i < len; i++) {
        jv v = js_get_v(vm, locales, jv_int((int32_t)i));
        if (vm->ctl) return 0;
        if (!one_locale(vm, v, cand, (int)sizeof(cand))) return 0;
        if (found) continue;
        if (i == 0 || lang_of(cand, 0) >= 0) {
            for (k = 0; cand[k] && k < max - 1; k++) tag[k] = cand[k];
            tag[k] = 0;
            if (lang_of(cand, 0) >= 0) found = 1;
        }
    }
    return 1;
}

/* ---- option readers ---- */

/* the index of the string option in allowed[] (dflt when absent); -2 after an error */
static int opt_str(js_vm_t *vm, jv opts, const char *name, const char *const *allowed, int dflt, const char *ctor) {
    jv v;
    uint32_t s;
    int i;
    if (opts.t != JT_OBJ) return dflt;
    v = js_get_c(vm, opts, name);
    if (vm->ctl) return -2;
    if (v.t == JT_UNDEF) return dflt;
    s = js_to_string(vm, v);
    if (vm->ctl) return -2;
    for (i = 0; allowed[i]; i++)
        if (js_str_eq(vm, s, js_str_c(vm, allowed[i]))) return i;
    {
        js_sb_t sb;
        js_sb_init(vm, &sb);
        js_sb_put(vm, &sb, "Value ", 6);
        js_sb_str(vm, &sb, s);
        js_sb_put(vm, &sb, " out of range for Intl.", 23);
        js_sb_put(vm, &sb, ctor, cslen(ctor));
        js_sb_put(vm, &sb, " options property ", 18);
        js_sb_put(vm, &sb, name, cslen(name));
        js_throw_err2(vm, JE_RANGE, "", js_sb_finish(vm, &sb));
    }
    return -2;
}

/* a number option in lo..hi; dflt when absent; -2 after an error */
static int opt_num(js_vm_t *vm, jv opts, const char *name, int lo, int hi, int dflt) {
    jv v;
    jf64 n;
    int32_t k;
    if (opts.t != JT_OBJ) return dflt;
    v = js_get_c(vm, opts, name);
    if (vm->ctl) return -2;
    if (v.t == JT_UNDEF) return dflt;
    n = js_to_number(vm, v);
    if (vm->ctl) return -2;
    if (jf_isnan(n) || jf_lt(n, jf_from_i32(lo)) || jf_lt(jf_from_i32(hi), n)) {
        js_throw_err2(vm, JE_RANGE, "", js_str_cat(vm, js_str_c(vm, name), js_str_c(vm, " value is out of range.")));
        return -2;
    }
    k = jf_to_i32(jf_floor(n));
    return (int)k;
}

static int opt_bool(js_vm_t *vm, jv opts, const char *name, int dflt) {
    jv v;
    if (opts.t != JT_OBJ) return dflt;
    v = js_get_c(vm, opts, name);
    if (vm->ctl) return -2;
    if (v.t == JT_UNDEF) return dflt;
    return js_truthy(vm, v);
}

/* ---- decimal digits of a binary64 ---- */

#define DG_MAX 120
typedef struct { char d[DG_MAX]; int n; int p; } dec_t;   /* value = 0.d[0..n) * 10^p */

static void dec_of(jf64 x, dec_t *o) {
    char b[48];
    int len = jf_format(jf_abs(x), b, (int)sizeof(b)), i, seen_point = 0, ip = 0, e = 0, neg = 0, lead = 1;
    o->n = 0;
    o->p = 0;
    for (i = 0; i < len; i++) {
        char c = b[i];
        if (c == '.') { seen_point = 1; continue; }
        if (c == 'e') {
            i++;
            if (b[i] == '-') { neg = 1; i++; } else if (b[i] == '+') i++;
            for (; i < len; i++) e = e * 10 + (b[i] - '0');
            break;
        }
        if (lead && c == '0') { if (seen_point) o->p--; continue; }
        lead = 0;
        if (o->n < DG_MAX) o->d[o->n++] = c;
        if (!seen_point) ip++;
    }
    if (o->n) o->p += ip;
    else o->p = 1;
    o->p += neg ? -e : e;
    while (o->n && o->d[o->n - 1] == '0') o->n--;
    if (!o->n) o->p = 1;
}

/* keep k digits (half-expand) */
static void dec_round_keep(dec_t *o, int k) {
    int i;
    if (k >= o->n) return;
    if (k < 0) { o->n = 0; o->p = 1; return; }
    if (o->d[k] >= '5') {
        i = k - 1;
        while (i >= 0 && o->d[i] == '9') { o->d[i] = '0'; i--; }
        if (i < 0) { o->d[0] = '1'; o->n = 1; o->p++; return; }
        o->d[i]++;
    }
    o->n = k;
    while (o->n && o->d[o->n - 1] == '0') o->n--;
    if (!o->n) o->p = 1;
}

static void dec_round_frac(dec_t *o, int f) { if (o->n) dec_round_keep(o, o->p + f); }
static void dec_round_sig(dec_t *o, int s) { if (o->n) dec_round_keep(o, s); }
static int dec_zero(const dec_t *o) { return o->n == 0; }

/* ---- per-locale number data ---- */

typedef struct {
    const char *dec, *group, *pct;            /* pct: between the number and % */
    int min_group;                            /* 2: no separator in a 4-digit integer */
    int cur_suffix;                           /* 1: the symbol after the number, with NBSP;
                                                 2 (Lot 151, pt): before it, with NBSP */
    const char *exp;                          /* the scientific exponent separator */
} nloc_t;

static const nloc_t k_nloc[LG_COUNT] = {
    { ".", ",", "", 1, 0, "E" },
    { ".", ",", "", 1, 0, "E" },
    { ",", NNBSP, NBSP, 1, 1, "E" },
    { ",", ".", NBSP, 1, 1, "E" },
    { ",", ".", NBSP, 2, 1, "E" },
    { ",", ".", "", 2, 1, "E" },
    { ",", ".", "", 1, 2, "E" },
};

static const char *cur_symbol(int lg, const char *code, int disp) {
    int eur = code[0] == 'E' && code[1] == 'U' && code[2] == 'R', usd = code[0] == 'U' && code[1] == 'S' && code[2] == 'D';
    int gbp = code[0] == 'G' && code[1] == 'B' && code[2] == 'P', jpy = code[0] == 'J' && code[1] == 'P' && code[2] == 'Y';
    int brl = code[0] == 'B' && code[1] == 'R' && code[2] == 'L';     /* Lot 151 */
    if (disp == CD_CODE) return 0;
    if (eur) return "\xE2\x82\xAC";
    if (disp == CD_NARROW) {
        if (usd) return "$";
        if (gbp) return "\xC2\xA3";
        if (jpy) return "\xC2\xA5";
        if (brl) return "R$";
        return 0;
    }
    if (brl) return lg == LG_ES || lg == LG_IT ? 0 : "R$";
    switch (lg) {
    case LG_ENUS: return usd ? "$" : gbp ? "\xC2\xA3" : jpy ? "\xC2\xA5" : 0;
    case LG_ENGB: return usd ? "US$" : gbp ? "\xC2\xA3" : jpy ? "JP\xC2\xA5" : 0;
    case LG_FR: return usd ? "$US" : gbp ? "\xC2\xA3GB" : 0;
    case LG_DE: return usd ? "$" : gbp ? "\xC2\xA3" : jpy ? "\xC2\xA5" : 0;
    case LG_IT: return gbp ? "\xC2\xA3" : 0;      /* USD and JPY: the code */
    case LG_PT: return usd ? "US$" : gbp ? "\xC2\xA3" : jpy ? "JP\xC2\xA5" : 0;
    default: return usd ? "US$" : 0;
    }
}

static int cur_digits(const char *code) {
    static const char *const zero[] = { "JPY", "KRW", "VND", "CLP", "ISK", "HUF", "TWD", "UGX", "XAF", "XOF", 0 };
    int i;
    for (i = 0; zero[i]; i++) if (code[0] == zero[i][0] && code[1] == zero[i][1] && code[2] == zero[i][2]) return 0;
    return 2;
}

/* compact patterns: for 10^3 .. 10^14, the divisor exponent and the
 * short suffix (shift 0: not compacted) */
typedef struct { int8_t shift; const char *s; } cpat_t;
static const cpat_t k_cshort[LG_COUNT][12] = {
    { {3,"K"},{3,"K"},{3,"K"},{6,"M"},{6,"M"},{6,"M"},{9,"B"},{9,"B"},{9,"B"},{12,"T"},{12,"T"},{12,"T"} },
    { {3,"k"},{3,"k"},{3,"k"},{6,"m"},{6,"m"},{6,"m"},{9,"bn"},{9,"bn"},{9,"bn"},{12,"tn"},{12,"tn"},{12,"tn"} },
    { {3,NBSP "k"},{3,NBSP "k"},{3,NBSP "k"},{6,NBSP "M"},{6,NBSP "M"},{6,NBSP "M"},{9,NBSP "Md"},{9,NBSP "Md"},{9,NBSP "Md"},
      {12,NBSP "Bn"},{12,NBSP "Bn"},{12,NBSP "Bn"} },
    { {0,""},{0,""},{0,""},{6,NBSP "Mio."},{6,NBSP "Mio."},{6,NBSP "Mio."},{9,NBSP "Mrd."},{9,NBSP "Mrd."},{9,NBSP "Mrd."},
      {12,NBSP "Bio."},{12,NBSP "Bio."},{12,NBSP "Bio."} },
    { {3,NBSP "mil"},{3,NBSP "mil"},{3,NBSP "mil"},{6,NBSP "M"},{6,NBSP "M"},{6,NBSP "M"},{6,NBSP "M"},{9,NBSP "mil" NBSP "M"},
      {9,NBSP "mil" NBSP "M"},{12,NBSP "B"},{12,NBSP "B"},{12,NBSP "B"} },
    { {3,"K"},{3,"K"},{3,"K"},{6,NBSP "Mln"},{6,NBSP "Mln"},{6,NBSP "Mln"},{9,NBSP "Mld"},{9,NBSP "Mld"},{9,NBSP "Mld"},
      {12,NBSP "Bln"},{12,NBSP "Bln"},{12,NBSP "Bln"} },
    { {3,NBSP "mil"},{3,NBSP "mil"},{3,NBSP "mil"},{6,NBSP "mi"},{6,NBSP "mi"},{6,NBSP "mi"},{9,NBSP "bi"},{9,NBSP "bi"},{9,NBSP "bi"},
      {12,NBSP "tri"},{12,NBSP "tri"},{12,NBSP "tri"} },
};

/* long words: [lang][group 0..3 thousand, million, billion, trillion][0 one, 1 other] */
static const char *const k_clong[LG_COUNT][4][2] = {
    { {" thousand", " thousand"}, {" million", " million"}, {" billion", " billion"}, {" trillion", " trillion"} },
    { {" thousand", " thousand"}, {" million", " million"}, {" billion", " billion"}, {" trillion", " trillion"} },
    { {" millier", " mille"}, {" million", " millions"}, {" milliard", " milliards"}, {" billion", " billions"} },
    { {" Tausend", " Tausend"}, {" Million", " Millionen"}, {" Milliarde", " Milliarden"}, {" Billion", " Billionen"} },
    { {" mil", " mil"}, {" mill\xC3\xB3n", " millones"}, {" mil millones", " mil millones"}, {" bill\xC3\xB3n", " billones"} },
    { {" mille", " mila"}, {" milione", " milioni"}, {" miliardo", " miliardi"}, {" mille miliardi", " mila miliardi"} },
    { {" mil", " mil"}, {" milh\xC3\xA3o", " milh\xC3\xB5" "es"}, {" bilh\xC3\xA3o", " bilh\xC3\xB5" "es"},
      {" trilh\xC3\xA3o", " trilh\xC3\xB5" "es"} },
};

/* ---- plural rules (CLDR operands from the formatted digits) ---- */

enum { PL_ZERO = 0, PL_ONE, PL_TWO, PL_FEW, PL_MANY, PL_OTHER };
static const char *const k_pl_names[] = { "zero", "one", "two", "few", "many", "other" };

/* i: integer part (mod 10^6 is enough, plus "is zero"), v: visible fraction digits */
static int plural_of(int lg, int ordinal, const dec_t *x, int vis_frac) {
    uint32_t i_mod = 0;          /* integer part mod 1000000 */
    int k, i_digits = x->p > 0 ? x->p : 0, i_zero = 1, v = vis_frac;
    for (k = 0; k < i_digits; k++) {
        int dgt = k < x->n ? x->d[k] - '0' : 0;
        if (dgt) i_zero = 0;
        i_mod = (i_mod * 10u + (uint32_t)dgt) % 1000000u;
    }
    if (ordinal) {
        if (lg == LG_ENUS || lg == LG_ENGB) {
            uint32_t n10 = i_mod % 10u, n100 = i_mod % 100u;
            if (v) return PL_OTHER;
            if (n10 == 1 && n100 != 11) return PL_ONE;
            if (n10 == 2 && n100 != 12) return PL_TWO;
            if (n10 == 3 && n100 != 13) return PL_FEW;
            return PL_OTHER;
        }
        if (lg == LG_FR) return (!v && !i_zero && i_mod == 1 && i_digits == 1) ? PL_ONE : PL_OTHER;
        if (lg == LG_IT)       /* it: many for 8, 11, 80 and 800 (l'8, l'11) */
            return (!v && i_digits <= 3 && (i_mod == 8 || i_mod == 11 || i_mod == 80 || i_mod == 800)) ? PL_MANY : PL_OTHER;
        return PL_OTHER;
    }
    switch (lg) {
    case LG_FR:
        if (i_zero || (i_mod == 1 && i_digits == 1)) return PL_ONE;
        if (!v && !i_zero && i_mod == 0) return PL_MANY;
        return PL_OTHER;
    case LG_PT:      /* pt: one for an integer part 0 or 1 (0,5 and 1,5 too) */
        if (i_digits <= 1 && (i_zero || i_mod == 1)) return PL_ONE;
        if (!v && !i_zero && i_mod == 0) return PL_MANY;
        return PL_OTHER;
    case LG_IT:      /* one for 1, many for a non-zero multiple of a million */
        if (!v && i_mod == 1 && i_digits == 1) return PL_ONE;
        if (!v && !i_zero && i_mod == 0) return PL_MANY;
        return PL_OTHER;
    case LG_ES:
        if (!v && i_mod == 1 && i_digits == 1) return PL_ONE;
        if (v == 0 && x->n == 0) return PL_OTHER;      /* 0 */
        if (!v && !i_zero && i_mod == 0) return PL_MANY;
        return PL_OTHER;
    default:      /* en, de: one for i = 1 and v = 0 */
        return (!v && i_mod == 1 && i_digits == 1) ? PL_ONE : PL_OTHER;
    }
}

/* ---- number formatting into parts ---- */

enum { PT_MINUS = 0, PT_PLUS, PT_INTEGER, PT_GROUP, PT_DECIMAL, PT_FRACTION, PT_PERCENT, PT_CURRENCY, PT_LITERAL,
       PT_COMPACT, PT_EXPSEP, PT_EXPINT, PT_NAN, PT_INF, PT_EXPMINUS, PT_COUNT };
static const char *const k_pt_names[PT_COUNT] = { "minusSign", "plusSign", "integer", "group", "decimal", "fraction",
    "percentSign", "currency", "literal", "compact", "exponentSeparator", "exponentInteger", "nan", "infinity", "exponentMinusSign" };

#define NP_MAX 48
typedef struct {
    char buf[512];
    int len;
    int n;
    uint8_t type[NP_MAX];
    uint16_t off[NP_MAX], plen[NP_MAX];
    dec_t num;          /* the rounded digits (for the plural category) */
    int vis_frac;
} nparts_t;

static void np_add(nparts_t *p, int type, const char *s, int n) {
    int i;
    if (n <= 0) return;
    if (p->n > 0 && p->type[p->n - 1] == type && type == PT_INTEGER) {
        /* integer digits split by groups stay separate parts */
    }
    if (p->n >= NP_MAX || p->len + n > (int)sizeof(p->buf)) return;
    p->type[p->n] = (uint8_t)type;
    p->off[p->n] = (uint16_t)p->len;
    p->plen[p->n] = (uint16_t)n;
    for (i = 0; i < n; i++) p->buf[p->len++] = s[i];
    p->n++;
}
static void np_adds(nparts_t *p, int type, const char *s) { np_add(p, type, s, cslen(s)); }

/* the integer digits of x (at least min_int), grouped */
static void np_integer(nparts_t *p, const dec_t *x, int lg, int min_int, int grouping, int min_group) {
    char dg[DG_MAX + 24];
    int n = 0, i, start;
    const char *gs = k_nloc[lg].group;
    if (x->p > 0) {
        for (i = 0; i < x->p && n < DG_MAX + 20; i++) dg[n++] = i < x->n ? x->d[i] : '0';
    }
    if (n < min_int) {
        int pad = min_int - n;
        for (i = n - 1; i >= 0; i--) dg[i + pad] = dg[i];
        for (i = 0; i < pad; i++) dg[i] = '0';
        n = min_int;
    }
    if (n == 0) dg[n++] = '0';
    if (grouping == GR_OFF || n < 4 || (min_group == 2 && n < 5)) { np_add(p, PT_INTEGER, dg, n); return; }
    start = n % 3 ? n % 3 : 3;
    np_add(p, PT_INTEGER, dg, start);
    for (i = start; i < n; i += 3) {
        np_adds(p, PT_GROUP, gs);
        np_add(p, PT_INTEGER, dg + i, 3);
    }
}

static int np_fraction(nparts_t *p, const dec_t *x, int lg, int min_fd) {
    char f[DG_MAX + 110];
    int n = 0, i;
    for (i = x->p; i < x->n && n < (int)sizeof(f) - 1; i++) f[n++] = i < 0 ? '0' : x->d[i];
    while (n < min_fd && n < (int)sizeof(f) - 1) f[n++] = '0';
    if (n) {
        np_adds(p, PT_DECIMAL, k_nloc[lg].dec);
        np_add(p, PT_FRACTION, f, n);
    }
    return n;
}

static void apply_digits(const ir_t *r, dec_t *x, int compact_auto) {
    if (compact_auto) {
        int ip = x->p > 0 ? x->p : 0;
        if (ip <= 1) dec_round_sig(x, 2);
        else dec_round_frac(x, 0);
        return;
    }
    if (r->use_sig) dec_round_sig(x, r->max_sd);
    else dec_round_frac(x, r->max_fd);
}

static int min_frac_shown(const ir_t *r, const dec_t *x, int compact_auto) {
    if (compact_auto) return 0;
    if (r->use_sig) {
        int have = x->n, need = r->min_sd - (x->n ? (x->p > x->n ? x->p : x->n) : 1), fd;
        (void)have;
        fd = x->n > x->p ? x->n - x->p : 0;
        if (need > 0) fd += need;
        return fd;
    }
    return r->min_fd;
}

static void fmt_number(const ir_t *r, jf64 x, nparts_t *p) {
    int lg = r->lang, neg = jf_signbit(x), zero, compact_auto, cg = -1, plural_cat, exp10 = 0, i, minfd;
    int sym_suffix = k_nloc[lg].cur_suffix == 1, sym_space = k_nloc[lg].cur_suffix == 2, show_minus, show_plus;
    const char *sym = 0;
    char code[4];
    dec_t d;
    p->len = 0;
    p->n = 0;
    p->vis_frac = 0;
    code[0] = r->currency[0]; code[1] = r->currency[1]; code[2] = r->currency[2]; code[3] = 0;
    if (r->style == ST_CURRENCY) sym = cur_symbol(lg, code, r->curdisp);
    if (jf_isnan(x)) {
        if (r->sign == SD_ALWAYS) np_adds(p, PT_PLUS, "+");
        np_adds(p, PT_NAN, "NaN");
        p->num.n = 0; p->num.p = 1;
        return;
    }
    dec_of(x, &d);
    if (r->style == ST_PERCENT && d.n) d.p += 2;
    compact_auto = r->notation == NO_COMPACT && !r->digits_set;
    if (jf_isinf(x)) {
        d.n = 0;
    } else if (r->notation == NO_SCIENTIFIC || r->notation == NO_ENGINEERING) {
        if (d.n) {
            exp10 = d.p - 1;
            if (r->notation == NO_ENGINEERING) {
                int m = exp10 % 3;
                if (m < 0) m += 3;
                exp10 -= m;
            }
            d.p -= exp10;
            apply_digits(r, &d, 0);
            if (r->notation == NO_SCIENTIFIC && d.p > 1) { exp10 += d.p - 1; d.p = 1; }
            if (r->notation == NO_ENGINEERING && d.p > 3) { exp10 += 3; d.p -= 3; }
        }
    } else if (r->notation == NO_COMPACT) {
        int pass;
        for (pass = 0; pass < 2; pass++) {
            dec_t t = d;
            int mag = t.n ? t.p - 1 : 0, shift = 0;
            if (mag >= 3) {
                int idx = mag > 14 ? 11 : mag - 3;
                shift = k_cshort[lg][idx].shift;
                cg = shift ? idx : -1;
                if (r->compact_long && mag >= 3) { shift = mag > 14 ? 12 : (mag / 3) * 3; cg = shift / 3 - 1 + 100; }
            } else {
                cg = -1;
            }
            if (t.n) t.p -= shift;
            apply_digits(r, &t, compact_auto);
            if (pass == 0 && t.n && t.p + shift - 1 > mag && mag + 1 >= 3 && mag + 1 <= 14) {
                /* 999999 rounds up to the next pattern: format the rounded value again */
                d = t;
                d.p += shift;
                continue;
            }
            d = t;
            break;
        }
    } else {
        apply_digits(r, &d, 0);
    }
    zero = dec_zero(&d) && !jf_isinf(x);
    show_minus = neg && (r->sign == SD_AUTO || r->sign == SD_ALWAYS || ((r->sign == SD_EXCEPTZERO || r->sign == SD_NEGATIVE) && !zero));
    show_plus = !neg && (r->sign == SD_ALWAYS || (r->sign == SD_EXCEPTZERO && !zero));
    if (r->sign == SD_ALWAYS && neg) show_minus = 1;
    if (r->sign == SD_NEVER) show_minus = show_plus = 0;
    if (show_minus) np_adds(p, PT_MINUS, "-");
    if (show_plus) np_adds(p, PT_PLUS, "+");
    if (r->style == ST_CURRENCY && !sym_suffix) {
        if (sym) { np_adds(p, PT_CURRENCY, sym); if (sym_space) np_adds(p, PT_LITERAL, NBSP); }
        else { np_add(p, PT_CURRENCY, code, 3); np_adds(p, PT_LITERAL, NBSP); }
    }
    if (jf_isinf(x)) {
        np_adds(p, PT_INF, "\xE2\x88\x9E");
        minfd = 0;
    } else {
        int grouping = r->grouping, min_group = k_nloc[lg].min_group;
        if (r->notation == NO_COMPACT && grouping == GR_AUTO) min_group = 2;
        if (grouping == GR_MIN2) min_group = 2;
        if (grouping == GR_ALWAYS) min_group = 1;
        np_integer(p, &d, lg, r->min_int, grouping, min_group);
        minfd = min_frac_shown(r, &d, compact_auto);
        p->vis_frac = np_fraction(p, &d, lg, minfd);
    }
    p->num = d;
    if (r->notation == NO_SCIENTIFIC || r->notation == NO_ENGINEERING) {
        char e[12];
        int en = 0, ev = exp10 < 0 ? -exp10 : exp10;
        np_adds(p, PT_EXPSEP, k_nloc[lg].exp);
        if (exp10 < 0) np_adds(p, PT_EXPMINUS, "-");
        do { e[en++] = (char)('0' + ev % 10); ev /= 10; } while (ev);
        for (i = 0; i < en / 2; i++) { char t = e[i]; e[i] = e[en - 1 - i]; e[en - 1 - i] = t; }
        np_add(p, PT_EXPINT, e, en);
    }
    if (cg >= 100) {
        plural_cat = plural_of(lg, 0, &d, p->vis_frac);
        if ((lg == LG_FR || lg == LG_IT) && cg == 100 && d.n == 1 && d.d[0] == '1' && d.p == 1 && !p->vis_frac) {
            /* fr, it: exactly one thousand is "mille", the number is not written */
            p->n = 0; p->len = 0;
            if (show_minus) np_adds(p, PT_MINUS, "-");
            np_adds(p, PT_COMPACT, "mille");
        } else {
            const char *w = k_clong[lg][cg - 100][plural_cat == PL_ONE ? 0 : 1];
            np_adds(p, PT_LITERAL, " ");
            np_adds(p, PT_COMPACT, w + 1);
        }
    } else if (cg >= 0) {
        const char *s = k_cshort[lg][cg].s;
        if (s[0] == (char)0xC2) { np_add(p, PT_LITERAL, s, 2); np_adds(p, PT_COMPACT, s + 2); }
        else np_adds(p, PT_COMPACT, s);
    }
    if (r->style == ST_PERCENT) {
        np_adds(p, PT_LITERAL, k_nloc[lg].pct);
        np_adds(p, PT_PERCENT, "%");
    }
    if (r->style == ST_CURRENCY && sym_suffix) {
        np_adds(p, PT_LITERAL, NBSP);
        if (sym) np_adds(p, PT_CURRENCY, sym);
        else np_add(p, PT_CURRENCY, code, 3);
    }
}

static uint32_t np_string(js_vm_t *vm, const nparts_t *p) { return js_str_new(vm, p->buf, p->len); }

static jv np_parts(js_vm_t *vm, const nparts_t *p) {
    uint32_t arr = js_array_new(vm, (uint32_t)(p->n ? p->n : 1)), i;
    for (i = 0; arr && i < (uint32_t)p->n && !vm->ctl; i++) {
        uint32_t o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
        if (!o) return jv_undef();
        js_define(vm, o, KEY(vm, "type"), jv_str(KEY(vm, k_pt_names[p->type[i]])), P_DEFAULT);
        js_define(vm, o, vm->s_value, jv_str(js_str_new(vm, p->buf + p->off[i], p->plen[i])), P_DEFAULT);
        js_array_push(vm, arr, jv_obj(o));
    }
    return arr && !vm->ctl ? jv_obj(arr) : jv_undef();
}

/* ---- reading NumberFormat options ---- */

static int read_number_opts(js_vm_t *vm, ir_t *r, jv opts, const char *ctor) {
    static const char *const styles[] = { "decimal", "percent", "currency", "unit", 0 };
    static const char *const cds[] = { "symbol", "narrowSymbol", "code", "name", 0 };
    static const char *const nots[] = { "standard", "compact", "scientific", "engineering", 0 };
    static const char *const cdisp[] = { "short", "long", 0 };
    static const char *const signs[] = { "auto", "always", "never", "exceptZero", "negative", 0 };
    int v, cd = 2, dmin, dmax, mnfd, mxfd, mnsd, mxsd;
    jv g;
    if (opts.t != JT_OBJ && opts.t != JT_UNDEF) {
        uint32_t o = js_to_object(vm, opts);
        if (vm->ctl) return 0;
        opts = jv_obj(o);
    }
    v = opt_str(vm, opts, "style", styles, 0, ctor);
    if (v == -2) return 0;
    if (v == 3) { js_throw_err(vm, JE_RANGE, "Intl.NumberFormat style 'unit' is not available in the guest"); return 0; }
    r->style = (uint8_t)v;
    if (opts.t == JT_OBJ) {
        jv c = js_get_c(vm, opts, "currency");
        if (vm->ctl) return 0;
        if (c.t != JT_UNDEF) {
            uint32_t s = js_to_string(vm, c);
            int i;
            if (vm->ctl) return 0;
            if (JSTR(vm, s)->len != 3) { js_throw_err2(vm, JE_RANGE, "Invalid currency code : ", s); return 0; }
            for (i = 0; i < 3; i++) {
                char ch = uc(JSTR(vm, s)->s[i]);
                if (ch < 'A' || ch > 'Z') { js_throw_err2(vm, JE_RANGE, "Invalid currency code : ", s); return 0; }
                r->currency[i] = ch;
            }
            r->currency[3] = 0;
        }
    }
    if (r->style == ST_CURRENCY && !r->currency[0]) { js_throw_err(vm, JE_TYPE, "Currency code is required with currency style."); return 0; }
    v = opt_str(vm, opts, "currencyDisplay", cds, 0, ctor);
    if (v == -2) return 0;
    r->curdisp = (uint8_t)(v == 3 ? CD_CODE : v);
    v = opt_str(vm, opts, "notation", nots, 0, ctor);
    if (v == -2) return 0;
    r->notation = (uint8_t)v;
    v = opt_str(vm, opts, "compactDisplay", cdisp, 0, ctor);
    if (v == -2) return 0;
    r->compact_long = (uint8_t)v;
    v = opt_str(vm, opts, "signDisplay", signs, 0, ctor);
    if (v == -2) return 0;
    r->sign = (uint8_t)v;
    v = opt_num(vm, opts, "minimumIntegerDigits", 1, 21, 1);
    if (v == -2) return 0;
    r->min_int = (uint8_t)v;
    if (r->style == ST_CURRENCY) cd = cur_digits(r->currency);
    dmin = r->style == ST_CURRENCY ? cd : 0;
    dmax = r->style == ST_CURRENCY ? cd : r->style == ST_PERCENT ? 0 : 3;
    mnfd = opt_num(vm, opts, "minimumFractionDigits", 0, 100, -1);
    if (mnfd == -2) return 0;
    mxfd = opt_num(vm, opts, "maximumFractionDigits", 0, 100, -1);
    if (mxfd == -2) return 0;
    mnsd = opt_num(vm, opts, "minimumSignificantDigits", 1, 21, -1);
    if (mnsd == -2) return 0;
    mxsd = opt_num(vm, opts, "maximumSignificantDigits", 1, 21, -1);
    if (mxsd == -2) return 0;
    r->digits_set = (uint8_t)(mnfd >= 0 || mxfd >= 0 || mnsd >= 0 || mxsd >= 0);
    if (mnsd >= 0 || mxsd >= 0) {
        r->use_sig = 1;
        r->min_sd = (uint8_t)(mnsd >= 0 ? mnsd : 1);
        r->max_sd = (uint8_t)(mxsd >= 0 ? mxsd : 21);
        if (r->min_sd > r->max_sd) { js_throw_err(vm, JE_RANGE, "maximumSignificantDigits value is out of range."); return 0; }
    }
    if (mnfd < 0 && mxfd < 0) { mnfd = dmin; mxfd = dmax; }
    else if (mnfd < 0) { mnfd = dmin < mxfd ? dmin : mxfd; }
    else if (mxfd < 0) { mxfd = dmax > mnfd ? dmax : mnfd; }
    else if (mnfd > mxfd) { js_throw_err(vm, JE_RANGE, "maximumFractionDigits value is out of range."); return 0; }
    r->min_fd = (uint8_t)mnfd;
    r->max_fd = (uint8_t)mxfd;
    r->grouping = GR_AUTO;
    if (opts.t == JT_OBJ) {
        g = js_get_c(vm, opts, "useGrouping");
        if (vm->ctl) return 0;
        if (g.t == JT_BOOL) r->grouping = g.a ? GR_ALWAYS : GR_OFF;     /* true is "always" (ECMA-402) */
        else if (g.t == JT_STR) {
            if (js_str_eq(vm, g.a, js_str_c(vm, "always"))) r->grouping = GR_ALWAYS;
            else if (js_str_eq(vm, g.a, js_str_c(vm, "min2"))) r->grouping = GR_MIN2;
            else if (js_str_eq(vm, g.a, js_str_c(vm, "auto"))) r->grouping = GR_AUTO;
            else if (js_str_eq(vm, g.a, js_str_c(vm, "false")) || js_str_eq(vm, g.a, js_str_c(vm, "")))
                r->grouping = GR_OFF;
            else { js_throw_err2(vm, JE_RANGE, "Value out of range for Intl.NumberFormat options property useGrouping: ", g.a); return 0; }
        } else if (g.t != JT_UNDEF) r->grouping = js_truthy(vm, g) ? GR_ALWAYS : GR_OFF;
        if (r->notation == NO_COMPACT && g.t == JT_UNDEF) r->grouping = GR_MIN2;
    }
    return 1;
}

/* ---- ListFormat data ---- */

/* [lang][type conjunction, disjunction, unit]: pair, middle, end */
static const char *const k_list[LG_COUNT][3][3] = {
    { {" and ", ", ", ", and "}, {" or ", ", ", ", or "}, {", ", ", ", ", "} },
    { {" and ", ", ", " and "}, {" or ", ", ", " or "}, {", ", ", ", ", "} },
    { {" et ", ", ", " et "}, {" ou ", ", ", " ou "}, {" et ", ", ", " et "} },
    { {" und ", ", ", " und "}, {" oder ", ", ", " oder "}, {", ", ", ", " und "} },
    { {" y ", ", ", " y "}, {" o ", ", ", " o "}, {" y ", ", ", " y "} },
    { {" e ", ", ", " e "}, {" o ", ", ", " o "}, {" e ", ", ", " e "} },
    { {" e ", ", ", " e "}, {" ou ", ", ", " ou "}, {" e ", ", ", " e "} },
};

static char lcb(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

/* es: y -> e before an /i/ sound, o -> u before an /o/ sound (CLDR) */
static const char *es_join(const char *sep, uint32_t next, js_vm_t *vm) {
    const char *s = JSTR(vm, next)->s;
    uint32_t n = JSTR(vm, next)->len;
    if (sep[1] == 'y' && sep[2] == ' ') {
        if (n >= 1 && lcb(s[0]) == 'i' && !(n >= 2 && (lcb(s[1]) == 'a' || lcb(s[1]) == 'e' || lcb(s[1]) == 'o' || lcb(s[1]) == 'u')))
            return " e ";
        if (n >= 2 && lcb(s[0]) == 'h' && lcb(s[1]) == 'i' &&
            !(n >= 3 && (lcb(s[2]) == 'a' || lcb(s[2]) == 'e' || lcb(s[2]) == 'o' || lcb(s[2]) == 'u')))
            return " e ";
    }
    if (sep[1] == 'o' && sep[2] == ' ') {
        if (n >= 1 && (lcb(s[0]) == 'o' || s[0] == '8')) return " u ";
        if (n >= 2 && lcb(s[0]) == 'h' && lcb(s[1]) == 'o') return " u ";
        if (n >= 2 && s[0] == '1' && s[1] == '1' && (n == 2 || s[2] < '0' || s[2] > '9')) return " u ";
    }
    return sep;
}

/* ---- RelativeTimeFormat data ---- */

enum { RU_SECOND = 0, RU_MINUTE, RU_HOUR, RU_DAY, RU_WEEK, RU_MONTH, RU_QUARTER, RU_YEAR, RU_COUNT };
static const char *const k_ru_names[RU_COUNT] = { "second", "minute", "hour", "day", "week", "month", "quarter", "year" };

/* [lang][unit][one, other] word */
static const char *const k_rt_words[LG_COUNT][RU_COUNT][2] = {
    { {"second","seconds"},{"minute","minutes"},{"hour","hours"},{"day","days"},{"week","weeks"},{"month","months"},
      {"quarter","quarters"},{"year","years"} },
    { {"second","seconds"},{"minute","minutes"},{"hour","hours"},{"day","days"},{"week","weeks"},{"month","months"},
      {"quarter","quarters"},{"year","years"} },
    { {"seconde","secondes"},{"minute","minutes"},{"heure","heures"},{"jour","jours"},{"semaine","semaines"},{"mois","mois"},
      {"trimestre","trimestres"},{"an","ans"} },
    { {"Sekunde","Sekunden"},{"Minute","Minuten"},{"Stunde","Stunden"},{"Tag","Tagen"},{"Woche","Wochen"},{"Monat","Monaten"},
      {"Quartal","Quartalen"},{"Jahr","Jahren"} },
    { {"segundo","segundos"},{"minuto","minutos"},{"hora","horas"},{"d\xC3\xAD" "a","d\xC3\xAD" "as"},{"semana","semanas"},
      {"mes","meses"},{"trimestre","trimestres"},{"a\xC3\xB1o","a\xC3\xB1os"} },
    { {"secondo","secondi"},{"minuto","minuti"},{"ora","ore"},{"giorno","giorni"},{"settimana","settimane"},{"mese","mesi"},
      {"trimestre","trimestri"},{"anno","anni"} },
    { {"segundo","segundos"},{"minuto","minutos"},{"hora","horas"},{"dia","dias"},{"semana","semanas"},
      {"m\xC3\xAAs","meses"},{"trimestre","trimestres"},{"ano","anos"} },
};
/* [lang] future prefix, past prefix, past suffix */
static const char *const k_rt_frame[LG_COUNT][3] = {
    { "in ", "", " ago" }, { "in ", "", " ago" }, { "dans ", "il y a ", "" }, { "in ", "vor ", "" }, { "dentro de ", "hace ", "" },
    { "tra ", "", " fa" }, { "em ", "h\xC3\xA1 ", "" }
};
/* numeric:'auto' words: [lang][unit][-2, -1, 0, 1, 2] (0: none) */
static const char *const k_rt_auto[LG_COUNT][RU_COUNT][5] = {
    { {0,0,"now",0,0},{0,0,"this minute",0,0},{0,0,"this hour",0,0},{0,"yesterday","today","tomorrow",0},
      {0,"last week","this week","next week",0},{0,"last month","this month","next month",0},
      {0,"last quarter","this quarter","next quarter",0},{0,"last year","this year","next year",0} },
    { {0,0,"now",0,0},{0,0,"this minute",0,0},{0,0,"this hour",0,0},{0,"yesterday","today","tomorrow",0},
      {0,"last week","this week","next week",0},{0,"last month","this month","next month",0},
      {0,"last quarter","this quarter","next quarter",0},{0,"last year","this year","next year",0} },
    { {0,0,"maintenant",0,0},{0,0,"cette minute-ci",0,0},{0,0,"cette heure-ci",0,0},
      {"avant-hier","hier","aujourd\xE2\x80\x99hui","demain","apr\xC3\xA8s-demain"},
      {0,"la semaine derni\xC3\xA8re","cette semaine","la semaine prochaine",0},{0,"le mois dernier","ce mois-ci","le mois prochain",0},
      {0,"le trimestre dernier","ce trimestre","le trimestre prochain",0},
      {0,"l\xE2\x80\x99" "ann\xC3\xA9" "e derni\xC3\xA8re","cette ann\xC3\xA9" "e","l\xE2\x80\x99" "ann\xC3\xA9" "e prochaine",0} },
    { {0,0,"jetzt",0,0},{0,0,"in dieser Minute",0,0},{0,0,"in dieser Stunde",0,0},
      {"vorgestern","gestern","heute","morgen","\xC3\xBC" "bermorgen"},
      {0,"letzte Woche","diese Woche","n\xC3\xA4" "chste Woche",0},{0,"letzten Monat","diesen Monat","n\xC3\xA4" "chsten Monat",0},
      {0,"letztes Quartal","dieses Quartal","n\xC3\xA4" "chstes Quartal",0},{0,"letztes Jahr","dieses Jahr","n\xC3\xA4" "chstes Jahr",0} },
    { {0,0,"ahora",0,0},{0,0,"este minuto",0,0},{0,0,"esta hora",0,0},{"anteayer","ayer","hoy","ma\xC3\xB1" "ana","pasado ma\xC3\xB1" "ana"},
      {0,"la semana pasada","esta semana","la pr\xC3\xB3xima semana",0},{0,"el mes pasado","este mes","el pr\xC3\xB3ximo mes",0},
      {0,"el trimestre pasado","este trimestre","el pr\xC3\xB3ximo trimestre",0},{0,"el a\xC3\xB1o pasado","este a\xC3\xB1o","el pr\xC3\xB3ximo a\xC3\xB1o",0} },
    { {0,0,"ora",0,0},{0,0,"questo minuto",0,0},{0,0,"quest\xE2\x80\x99ora",0,0},
      {"l\xE2\x80\x99" "altro ieri","ieri","oggi","domani","dopodomani"},
      {0,"settimana scorsa","questa settimana","settimana prossima",0},{0,"mese scorso","questo mese","mese prossimo",0},
      {0,"trimestre scorso","questo trimestre","trimestre prossimo",0},{0,"anno scorso","quest\xE2\x80\x99" "anno","anno prossimo",0} },
    { {0,0,"agora",0,0},{0,0,"este minuto",0,0},{0,0,"esta hora",0,0},
      {"anteontem","ontem","hoje","amanh\xC3\xA3","depois de amanh\xC3\xA3"},
      {0,"semana passada","esta semana","pr\xC3\xB3xima semana",0},{0,"m\xC3\xAAs passado","este m\xC3\xAAs","pr\xC3\xB3ximo m\xC3\xAAs",0},
      {0,"\xC3\xBAltimo trimestre","este trimestre","pr\xC3\xB3ximo trimestre",0},{0,"ano passado","este ano","pr\xC3\xB3ximo ano",0} },
};

/* ---- DateTimeFormat data ---- */

static const char *const k_mon_long[LG_COUNT][12] = {
    { "January","February","March","April","May","June","July","August","September","October","November","December" },
    { "January","February","March","April","May","June","July","August","September","October","November","December" },
    { "janvier","f\xC3\xA9vrier","mars","avril","mai","juin","juillet","ao\xC3\xBBt","septembre","octobre","novembre","d\xC3\xA9" "cembre" },
    { "Januar","Februar","M\xC3\xA4rz","April","Mai","Juni","Juli","August","September","Oktober","November","Dezember" },
    { "enero","febrero","marzo","abril","mayo","junio","julio","agosto","septiembre","octubre","noviembre","diciembre" },
    { "gennaio","febbraio","marzo","aprile","maggio","giugno","luglio","agosto","settembre","ottobre","novembre","dicembre" },
    { "janeiro","fevereiro","mar\xC3\xA7o","abril","maio","junho","julho","agosto","setembro","outubro","novembro","dezembro" },
};
static const char *const k_mon_short[LG_COUNT][12] = {
    { "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec" },
    { "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sept","Oct","Nov","Dec" },
    { "janv.","f\xC3\xA9vr.","mars","avr.","mai","juin","juil.","ao\xC3\xBBt","sept.","oct.","nov.","d\xC3\xA9" "c." },
    { "Jan.","Feb.","M\xC3\xA4rz","Apr.","Mai","Juni","Juli","Aug.","Sept.","Okt.","Nov.","Dez." },
    { "ene","feb","mar","abr","may","jun","jul","ago","sept","oct","nov","dic" },
    { "gen","feb","mar","apr","mag","giu","lug","ago","set","ott","nov","dic" },
    { "jan.","fev.","mar.","abr.","mai.","jun.","jul.","ago.","set.","out.","nov.","dez." },
};
/* de: a month alone (standalone short) */
static const char *const k_de_mon_alone[12] = { "Jan","Feb","M\xC3\xA4r","Apr","Mai","Jun","Jul","Aug","Sep","Okt","Nov","Dez" };
static const char *const k_wd_long[LG_COUNT][7] = {
    { "Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday" },
    { "Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday" },
    { "dimanche","lundi","mardi","mercredi","jeudi","vendredi","samedi" },
    { "Sonntag","Montag","Dienstag","Mittwoch","Donnerstag","Freitag","Samstag" },
    { "domingo","lunes","martes","mi\xC3\xA9rcoles","jueves","viernes","s\xC3\xA1" "bado" },
    { "domenica","luned\xC3\xAC","marted\xC3\xAC","mercoled\xC3\xAC","gioved\xC3\xAC","venerd\xC3\xAC","sabato" },
    { "domingo","segunda-feira","ter\xC3\xA7" "a-feira","quarta-feira","quinta-feira","sexta-feira","s\xC3\xA1" "bado" },
};
static const char *const k_wd_short[LG_COUNT][7] = {
    { "Sun","Mon","Tue","Wed","Thu","Fri","Sat" },
    { "Sun","Mon","Tue","Wed","Thu","Fri","Sat" },
    { "dim.","lun.","mar.","mer.","jeu.","ven.","sam." },
    { "So.","Mo.","Di.","Mi.","Do.","Fr.","Sa." },
    { "dom","lun","mar","mi\xC3\xA9","jue","vie","s\xC3\xA1" "b" },
    { "dom","lun","mar","mer","gio","ven","sab" },
    { "dom.","seg.","ter.","qua.","qui.","sex.","s\xC3\xA1" "b." },
};
static const char *const k_de_wd_alone[7] = { "So","Mo","Di","Mi","Do","Fr","Sa" };

enum { DS_NONE = 0, DS_FULL, DS_LONG, DS_MEDIUM, DS_SHORT };
enum { DC_NONE = 0, DC_NUMERIC, DC_2DIGIT, DC_SHORT, DC_LONG, DC_NARROW };

/* the formatted date and its typed parts (formatToParts): a field part
 * is marked by its end offset; the text between two fields is a literal */
enum { DP_LITERAL = 0, DP_WEEKDAY, DP_YEAR, DP_MONTH, DP_DAY, DP_HOUR, DP_MINUTE, DP_SECOND, DP_PERIOD, DP_TZNAME, DP_COUNT };
static const char *const k_dp_names[DP_COUNT] = { "literal", "weekday", "year", "month", "day", "hour", "minute", "second", "dayPeriod",
                                                  "timeZoneName" };
#define SB_MAXP 40
typedef struct { char b[240]; int n; uint8_t pt[SB_MAXP]; uint8_t pe[SB_MAXP]; int np; } sbuf_t;
static void sb_s(sbuf_t *s, const char *t) { while (*t && s->n < (int)sizeof(s->b) - 1) s->b[s->n++] = *t++; }
static void sb_i(sbuf_t *s, int v, int pad2) {
    char t[12];
    int k = 0;
    if (v < 0) { sb_s(s, "-"); v = -v; }
    do { t[k++] = (char)('0' + v % 10); v /= 10; } while (v);
    if (pad2 && k < 2) t[k++] = '0';
    while (k > 0 && s->n < (int)sizeof(s->b) - 1) s->b[s->n++] = t[--k];
}

/* close a field that began at start: the text before it is a literal part */
static void sb_mark(sbuf_t *s, int type, int start) {
    int last = s->np ? s->pe[s->np - 1] : 0;
    if (start > last && s->np < SB_MAXP) { s->pt[s->np] = DP_LITERAL; s->pe[s->np++] = (uint8_t)start; }
    if (s->n > start && s->np < SB_MAXP) { s->pt[s->np] = (uint8_t)type; s->pe[s->np++] = (uint8_t)s->n; }
}
static void sb_fi(sbuf_t *s, int type, int v, int pad2) { int st = s->n; sb_i(s, v, pad2); sb_mark(s, type, st); }
static void sb_fs(sbuf_t *s, int type, const char *t) { int st = s->n; sb_s(s, t); sb_mark(s, type, st); }
static void sb_end(sbuf_t *s) { sb_mark(s, DP_LITERAL, s->n); s->b[s->n] = 0; }

static void civil(int32_t z, int32_t *y, int32_t *m, int32_t *d) {
    int32_t era, doe, yoe, doy, mp;
    z += 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    *y = yoe + era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp < 10 ? mp + 3 : mp - 9;
    *y += *m <= 2;
}

typedef struct { int32_t y, mo, d, h, mi, s, wd; } dfields_t;

static int fields_of(jf64 t, dfields_t *f) {
    jf64 day;
    int32_t dn, ms, m1;
    if (!jf_isfinite(t)) return 0;
    day = jf_floor(jf_div(t, jf_from_i32(86400000)));
    dn = jf_to_i32(day);
    ms = jf_to_i32(jf_sub(t, jf_mul(day, jf_from_i32(86400000))));
    civil(dn, &f->y, &m1, &f->d);
    f->mo = m1 - 1;
    f->h = ms / 3600000;
    f->mi = ms / 60000 % 60;
    f->s = ms / 1000 % 60;
    f->wd = ((dn % 7) + 11) % 7;
    return 1;
}

static int uses_12h(const ir_t *r) {
    if (r->hour12 == 1) return 1;
    if (r->hour12 == 2) return 0;
    return r->lang == LG_ENUS;
}

/* the time part: secs 1 with seconds; style: hour 2-digit or not */
static void put_time(sbuf_t *s, const ir_t *r, const dfields_t *f, int secs, int hour_only, int hour2) {
    int lg = r->lang, h12 = uses_12h(r);
    int h = h12 ? (f->h % 12 == 0 ? 12 : f->h % 12) : f->h;
    /* Lot 151: a 24-hour clock pads the hour (HH) except in Spanish (H),
     * as ICU's patterns do; a 12-hour clock pads only for 2-digit */
    int pad_h = h12 ? hour2 : (lg == LG_ES || (lg == LG_IT && hour_only) ? hour2 : 1);   /* it: "H" alone */
    const char *per = lg == LG_ENGB ? (f->h < 12 ? "am" : "pm") : lg == LG_ES ? (f->h < 12 ? "a." NNBSP "m." : "p." NNBSP "m.")
                                    : (f->h < 12 ? "AM" : "PM");
    if (!h12 && secs && (r->tzname == TZN_SHORT || r->tzname == TZN_LONG) && !r->time_style && !hour2) pad_h = 0;   /* ICU's "H:mm:ss z" (O and v pad) */
    sb_fi(s, DP_HOUR, h, pad_h);
    if (hour_only) {
        if (h12) { sb_s(s, NNBSP); sb_fs(s, DP_PERIOD, per); }
        else if (lg == LG_FR) sb_s(s, " h");
        else if (lg == LG_DE) sb_s(s, " Uhr");
        return;
    }
    sb_s(s, ":");
    sb_fi(s, DP_MINUTE, f->mi, 1);
    if (secs) { sb_s(s, ":"); sb_fi(s, DP_SECOND, f->s, 1); }
    if (h12) {
        sb_s(s, NNBSP);
        sb_fs(s, DP_PERIOD, per);
    }
}

/* the date part for a style */
static void put_date_style(sbuf_t *s, int lg, int style, const dfields_t *f) {
    switch (style) {
    case DS_SHORT:
        switch (lg) {
        case LG_ENUS: sb_fi(s, DP_MONTH, f->mo + 1, 0); sb_s(s, "/"); sb_fi(s, DP_DAY, f->d, 0); sb_s(s, "/"); sb_fi(s, DP_YEAR, f->y % 100, 1); return;
        case LG_ENGB: case LG_FR: case LG_PT: sb_fi(s, DP_DAY, f->d, 1); sb_s(s, "/"); sb_fi(s, DP_MONTH, f->mo + 1, 1); sb_s(s, "/"); sb_fi(s, DP_YEAR, f->y, 0); return;
        case LG_DE: sb_fi(s, DP_DAY, f->d, 1); sb_s(s, "."); sb_fi(s, DP_MONTH, f->mo + 1, 1); sb_s(s, "."); sb_fi(s, DP_YEAR, f->y % 100, 1); return;
        case LG_IT: sb_fi(s, DP_DAY, f->d, 1); sb_s(s, "/"); sb_fi(s, DP_MONTH, f->mo + 1, 1); sb_s(s, "/"); sb_fi(s, DP_YEAR, f->y % 100, 1); return;
        default: sb_fi(s, DP_DAY, f->d, 0); sb_s(s, "/"); sb_fi(s, DP_MONTH, f->mo + 1, 0); sb_s(s, "/"); sb_fi(s, DP_YEAR, f->y % 100, 1); return;
        }
    case DS_MEDIUM:
        switch (lg) {
        case LG_ENUS: sb_fs(s, DP_MONTH, k_mon_short[lg][f->mo]); sb_s(s, " "); sb_fi(s, DP_DAY, f->d, 0); sb_s(s, ", "); sb_fi(s, DP_YEAR, f->y, 0); return;
        case LG_DE: sb_fi(s, DP_DAY, f->d, 1); sb_s(s, "."); sb_fi(s, DP_MONTH, f->mo + 1, 1); sb_s(s, "."); sb_fi(s, DP_YEAR, f->y, 0); return;
        case LG_PT: sb_fi(s, DP_DAY, f->d, 0); sb_s(s, " de "); sb_fs(s, DP_MONTH, k_mon_short[lg][f->mo]); sb_s(s, " de "); sb_fi(s, DP_YEAR, f->y, 0); return;
        default: sb_fi(s, DP_DAY, f->d, 0); sb_s(s, " "); sb_fs(s, DP_MONTH, k_mon_short[lg][f->mo]); sb_s(s, " "); sb_fi(s, DP_YEAR, f->y, 0); return;
        }
    case DS_LONG: case DS_FULL:
        if (style == DS_FULL) {
            sb_fs(s, DP_WEEKDAY, k_wd_long[lg][f->wd]);
            sb_s(s, lg == LG_FR || lg == LG_IT ? " " : ", ");
        }
        switch (lg) {
        case LG_ENUS: sb_fs(s, DP_MONTH, k_mon_long[lg][f->mo]); sb_s(s, " "); sb_fi(s, DP_DAY, f->d, 0); sb_s(s, ", "); sb_fi(s, DP_YEAR, f->y, 0); return;
        case LG_DE: sb_fi(s, DP_DAY, f->d, 0); sb_s(s, ". "); sb_fs(s, DP_MONTH, k_mon_long[lg][f->mo]); sb_s(s, " "); sb_fi(s, DP_YEAR, f->y, 0); return;
        case LG_ES: case LG_PT: sb_fi(s, DP_DAY, f->d, 0); sb_s(s, " de "); sb_fs(s, DP_MONTH, k_mon_long[lg][f->mo]); sb_s(s, " de "); sb_fi(s, DP_YEAR, f->y, 0); return;
        default: sb_fi(s, DP_DAY, f->d, 0); sb_s(s, " "); sb_fs(s, DP_MONTH, k_mon_long[lg][f->mo]); sb_s(s, " "); sb_fi(s, DP_YEAR, f->y, 0); return;
        }
    default:     /* the default: year, month and day numeric */
        switch (lg) {
        case LG_ENUS: sb_fi(s, DP_MONTH, f->mo + 1, 0); sb_s(s, "/"); sb_fi(s, DP_DAY, f->d, 0); sb_s(s, "/"); sb_fi(s, DP_YEAR, f->y, 0); return;
        case LG_ENGB: case LG_FR: case LG_IT: case LG_PT: sb_fi(s, DP_DAY, f->d, 1); sb_s(s, "/"); sb_fi(s, DP_MONTH, f->mo + 1, 1); sb_s(s, "/"); sb_fi(s, DP_YEAR, f->y, 0); return;
        case LG_DE: sb_fi(s, DP_DAY, f->d, 0); sb_s(s, "."); sb_fi(s, DP_MONTH, f->mo + 1, 0); sb_s(s, "."); sb_fi(s, DP_YEAR, f->y, 0); return;
        default: sb_fi(s, DP_DAY, f->d, 0); sb_s(s, "/"); sb_fi(s, DP_MONTH, f->mo + 1, 0); sb_s(s, "/"); sb_fi(s, DP_YEAR, f->y, 0); return;
        }
    }
}

static const char *joiner(int lg, int date_style) {
    if (date_style == DS_LONG || date_style == DS_FULL) {
        switch (lg) {
        case LG_ENUS: case LG_ENGB: return " at ";
        case LG_FR: return " \xC3\xA0 ";
        case LG_DE: return " um ";
        case LG_IT: return " alle ore ";
        case LG_PT: return " \xC3\xA0s ";
        default: return date_style == DS_LONG ? " a las " : ", ";
        }
    }
    if (lg == LG_FR && date_style == DS_SHORT) return " ";
    return ", ";
}

/* Lot 151: month and day (and the year) all numeric or 2-digit. The
 * locale pattern when every field asks for "numeric" (en-GB, fr and it
 * pad there: dd/MM/y); otherwise each field takes the width it asks
 * for, as ICU adjusts the best pattern to the skeleton, except that the
 * fr and es month-day patterns keep their widths (dd/MM, d/M), de has
 * dd.MM. for a 2-digit month, and it pads day and month unless the year
 * is 2-digit. The year is the full year, or 2 digits for
 * year: '2-digit'. */
static void put_num_date(sbuf_t *s, int lg, int y, int mo, int d, const dfields_t *f) {
    int dflt = lg == LG_ENGB || lg == LG_FR || lg == LG_IT || lg == LG_PT, pm, pd;
    if (mo == DC_NUMERIC && d == DC_NUMERIC) pm = pd = dflt;
    else if ((lg == LG_IT && y != DC_2DIGIT) || (!y && lg == LG_FR) || (!y && lg == LG_DE && mo == DC_2DIGIT)) pm = pd = 1;
    else if (!y && lg == LG_ES) pm = pd = 0;
    else { pm = mo == DC_2DIGIT; pd = d == DC_2DIGIT; }
    if (lg == LG_ENUS) { sb_fi(s, DP_MONTH, f->mo + 1, pm); sb_s(s, "/"); sb_fi(s, DP_DAY, f->d, pd); }
    else if (lg == LG_DE) { sb_fi(s, DP_DAY, f->d, pd); sb_s(s, "."); sb_fi(s, DP_MONTH, f->mo + 1, pm); sb_s(s, "."); }
    else { sb_fi(s, DP_DAY, f->d, pd); sb_s(s, "/"); sb_fi(s, DP_MONTH, f->mo + 1, pm); }
    if (!y) return;
    if (lg != LG_DE) sb_s(s, "/");
    if (y == DC_2DIGIT) sb_fi(s, DP_YEAR, f->y % 100, 1);
    else sb_fi(s, DP_YEAR, f->y, 0);
}

/* the component sets with a pattern of their own; 0 when none matched */
static int put_components(sbuf_t *s, const ir_t *r, const dfields_t *f) {
    int lg = r->lang, y = r->year, mo = r->month, d = r->day, w = r->weekday;
    int has_time = r->hour || r->minute || r->second;
    if (has_time && (y || mo || d || w)) {
        /* Lot 152: date and time components together. ICU joins the date
         * skeleton's pattern and the time pattern with the dateTimeFormat
         * of the date's width: " at " (a las, a, um, alle ore, as) after a
         * long month, a space in fr after a numeric date and in en-US and
         * fr after a lone weekday, ", " otherwise. Lot 151 printed the
         * whole numeric date and time for any such set. */
        ir_t q = *r;
        const char *jn = ", ";
        int st = s->n;
        q.hour = q.minute = q.second = 0;
        q.tzname = 0;
        if (!put_components(s, &q, f)) { s->n = st; return 0; }
        if (mo == DC_LONG) jn = joiner(lg, w == DC_LONG && y && d ? DS_FULL : DS_LONG);
        else if (w && !mo && !d && !y) {
            int hour_only = r->hour && !r->minute && !r->second;
            jn = lg == LG_FR || lg == LG_ENUS || (!hour_only && (lg == LG_ENGB || lg == LG_IT)) ? " " : ", ";
        }
        else if (lg == LG_FR && mo != DC_SHORT && mo != DC_LONG) jn = " ";
        sb_s(s, jn);
        put_time(s, r, f, r->second != 0, r->hour && !r->minute && !r->second, r->hour == DC_2DIGIT);
        return 1;
    }
    if (has_time) {
        put_time(s, r, f, r->second != 0, r->hour && !r->minute && !r->second, r->hour == DC_2DIGIT);
        return 1;
    }
    if (w && mo && d && !(y && mo == DC_LONG && w == DC_LONG)) {
        /* the weekday, then the same month-day or date pattern without it:
         * en-GB drops the comma without a year, fr never has one */
        ir_t q = *r;
        if (lg == LG_ES && w == DC_LONG && mo == DC_SHORT && y) {   /* viernes, 2 de ene de 2026 */
            sb_fs(s, DP_WEEKDAY, k_wd_long[lg][f->wd]);
            sb_s(s, ", ");
            sb_fi(s, DP_DAY, f->d, 0);
            sb_s(s, " de ");
            sb_fs(s, DP_MONTH, k_mon_short[lg][f->mo]);
            sb_s(s, " de ");
            sb_fi(s, DP_YEAR, f->y, 0);
            return 1;
        }
        sb_fs(s, DP_WEEKDAY, w == DC_LONG ? k_wd_long[lg][f->wd] : k_wd_short[lg][f->wd]);
        sb_s(s, lg == LG_FR || lg == LG_IT || (lg == LG_ENGB && !y) ? " " : ", ");
        q.weekday = 0;
        return put_components(s, &q, f);
    }
    if (w && !y && !mo && !d) { sb_fs(s, DP_WEEKDAY, w == DC_LONG ? k_wd_long[lg][f->wd] : lg == LG_DE ? k_de_wd_alone[f->wd] : k_wd_short[lg][f->wd]); return 1; }
    if (y && !mo && !d && !w) { if (y == DC_2DIGIT) sb_fi(s, DP_YEAR, f->y % 100, 1); else sb_fi(s, DP_YEAR, f->y, 0); return 1; }
    if (d && !mo && !y && !w) { sb_fi(s, DP_DAY, f->d, d == DC_2DIGIT); return 1; }
    if (mo && !y && !d && !w) {
        if (mo == DC_LONG) sb_fs(s, DP_MONTH, k_mon_long[lg][f->mo]);
        else if (mo == DC_SHORT) sb_fs(s, DP_MONTH, lg == LG_DE ? k_de_mon_alone[f->mo] : lg == LG_FR || lg == LG_ES || lg == LG_ENGB ? k_mon_short[lg][f->mo] : k_mon_short[lg][f->mo]);
        else sb_fi(s, DP_MONTH, f->mo + 1, mo == DC_2DIGIT);
        return 1;
    }
    if (y && mo && !d && !w) {
        if (mo == DC_LONG || mo == DC_SHORT) {
            const char *mn = mo == DC_LONG ? k_mon_long[lg][f->mo] : k_mon_short[lg][f->mo];
            sb_fs(s, DP_MONTH, mn);
            sb_s(s, (lg == LG_ES && mo == DC_LONG) || lg == LG_PT ? " de " : " ");
        } else {
            /* M/y in es, MM/y in en-GB, fr and it, as the skeleton asks elsewhere */
            int pad = lg == LG_ENGB || lg == LG_FR || lg == LG_IT || lg == LG_PT ? 1 : lg == LG_ES ? 0 : mo == DC_2DIGIT;
            sb_fi(s, DP_MONTH, f->mo + 1, pad);
            sb_s(s, "/");
        }
        sb_fi(s, DP_YEAR, f->y, 0);
        return 1;
    }
    if (mo && d && !y && !w) {
        if (mo == DC_LONG || mo == DC_SHORT) {
            const char *mn = mo == DC_LONG ? k_mon_long[lg][f->mo] : k_mon_short[lg][f->mo];
            if (lg == LG_ENUS) { sb_fs(s, DP_MONTH, mn); sb_s(s, " "); sb_fi(s, DP_DAY, f->d, 0); }
            else if (lg == LG_DE) { sb_fi(s, DP_DAY, f->d, 0); sb_s(s, ". "); sb_fs(s, DP_MONTH, mn); }
            else if ((lg == LG_ES && mo == DC_LONG) || lg == LG_PT) { sb_fi(s, DP_DAY, f->d, 0); sb_s(s, " de "); sb_fs(s, DP_MONTH, mn); }
            else { sb_fi(s, DP_DAY, f->d, 0); sb_s(s, " "); sb_fs(s, DP_MONTH, mn); }
            return 1;
        }
        put_num_date(s, lg, 0, mo, d, f);
        return 1;
    }
    if (y && mo && d) {
        if (mo == DC_LONG) {
            if (w == DC_LONG) { put_date_style(s, lg, DS_FULL, f); return 1; }
            if (!w) { put_date_style(s, lg, DS_LONG, f); return 1; }
        }
        if (mo == DC_SHORT) {
            if (w == DC_SHORT) {
                sb_fs(s, DP_WEEKDAY, k_wd_short[lg][f->wd]);
                if (lg == LG_DE) sb_s(s, ",");
                sb_s(s, lg == LG_FR || lg == LG_DE || lg == LG_IT ? " " : ", ");
                if (lg == LG_ENUS) { sb_fs(s, DP_MONTH, k_mon_short[lg][f->mo]); sb_s(s, " "); sb_fi(s, DP_DAY, f->d, 0); sb_s(s, ", "); }
                else if (lg == LG_DE) { sb_fi(s, DP_DAY, f->d, 0); sb_s(s, ". "); sb_fs(s, DP_MONTH, k_mon_short[lg][f->mo]); sb_s(s, " "); }
                else { sb_fi(s, DP_DAY, f->d, 0); sb_s(s, " "); sb_fs(s, DP_MONTH, k_mon_short[lg][f->mo]); sb_s(s, " "); }
                sb_fi(s, DP_YEAR, f->y, 0);
                return 1;
            }
            if (!w) {
                if (lg == LG_DE) { sb_fi(s, DP_DAY, f->d, 0); sb_s(s, ". "); sb_fs(s, DP_MONTH, k_mon_short[lg][f->mo]); sb_s(s, " "); sb_fi(s, DP_YEAR, f->y, 0); }
                else put_date_style(s, lg, DS_MEDIUM, f);
                return 1;
            }
        }
        if ((mo == DC_NUMERIC || mo == DC_2DIGIT) && (d == DC_NUMERIC || d == DC_2DIGIT) && !w) {
            put_num_date(s, lg, y, mo, d, f);
            return 1;
        }
    }
    return 0;
}

/* format() prints U+202F (CLDR, kept by formatToParts) as a plain space,
 * as V8 does for web compatibility */
static void sb_flatten(sbuf_t *s) {
    int i, k = 0;
    for (i = 0; i < s->n; i++) {
        if (i + 2 < s->n && (uint8_t)s->b[i] == 0xE2 && (uint8_t)s->b[i + 1] == 0x80 && (uint8_t)s->b[i + 2] == 0xAF) { s->b[k++] = ' '; i += 2; }
        else s->b[k++] = s->b[i];
    }
    s->n = k;
    s->b[k] = 0;
    s->np = 0;
}

/* Lot 151: the zone name after the time (timeStyle long: short name,
 * full: long name) or after the date (the timeZoneName option) */
static void put_zone(sbuf_t *s, const ir_t *r, int kind, int32_t mins, int after_time) {
    char nm[96];
    int n = js_tz_name(&r->tz, r->lang, kind, mins, nm, (int)sizeof(nm)), st;
    int paren = r->lang == LG_ES && (r->time_style == DS_FULL || (!r->time_style && (kind == TZN_LONG || kind == TZN_LONGGENERIC) && r->second));
    if (n <= 0) return;
    sb_s(s, after_time || r->lang == LG_FR ? " " : ", ");
    if (paren) sb_s(s, "(");
    st = s->n;
    sb_s(s, nm);
    sb_mark(s, DP_TZNAME, st);
    if (paren) sb_s(s, ")");
}

/* minutes since the epoch (rounded down) of a finite time value, for
 * the zone rules: the calendar repeats every 400 years (146097 days, a
 * whole number of weeks), so a far date is moved by whole cycles into
 * the int32 range of minutes first */
static int32_t minutes_of(jf64 t) {
    jf64 day = jf_floor(jf_div(t, jf_from_i32(86400000)));
    int32_t d = jf_to_i32(day), ms = jf_to_i32(jf_sub(t, jf_mul(day, jf_from_i32(86400000))));
    while (d > 146097 * 4) d -= 146097;
    while (d < -146097 * 4) d += 146097;
    return d * 1440 + ms / 60000;
}

static void fmt_date(const ir_t *r, jf64 t, sbuf_t *s) {
    dfields_t f;
    int32_t mins = 0;
    s->n = 0;
    s->np = 0;
    if (jf_isfinite(t)) {
        int off;
        mins = minutes_of(t);
        off = js_tz_offset(&r->tz, mins, 0);
        if (off) t = jf_add(t, jf_from_i32(off * 60000));
    }
    if (!fields_of(t, &f)) { sb_s(s, "Invalid Date"); sb_end(s); return; }
    if (r->date_style || r->time_style) {
        if (r->date_style) put_date_style(s, r->lang, r->date_style, &f);
        if (r->date_style && r->time_style) sb_s(s, joiner(r->lang, r->date_style));
        if (r->time_style) put_time(s, r, &f, r->time_style <= DS_MEDIUM, 0, 0);
        if (r->time_style == DS_LONG || r->time_style == DS_FULL)
            put_zone(s, r, r->time_style == DS_FULL ? TZN_LONG : TZN_SHORT, mins, 1);
    } else if (!put_components(s, r, &f)) {
        /* another component set: the date part numeric, then the time */
        int has_date = r->year || r->month || r->day || r->weekday, has_time = r->hour || r->minute || r->second;
        if (has_date || !has_time) {
            if (r->weekday) { sb_fs(s, DP_WEEKDAY, r->weekday == DC_LONG ? k_wd_long[r->lang][f.wd] : k_wd_short[r->lang][f.wd]); sb_s(s, ", "); }
            put_date_style(s, r->lang, DS_NONE, &f);
        }
        if (has_date && has_time) sb_s(s, ", ");
        if (has_time) put_time(s, r, &f, r->second != 0, 0, r->hour == DC_2DIGIT);
        if (r->tzname) put_zone(s, r, r->tzname, mins, has_time);
    } else if (r->tzname) put_zone(s, r, r->tzname, mins, r->hour || r->minute || r->second);
    sb_end(s);
}

/* ---- Collator: a primary key (letters without accents, no case),
 * then accents, then case (lower first), as the root collation orders
 * Latin text ---- */

/* fold one code point: base letter (lower case ASCII or the code point),
 * accent weight (0 none) and case (1 upper) */
static uint32_t fold_cp(uint32_t cp, int *accent, int *upper) {
    static const char base_c0[] = "aaaaaaaceeeeiiiidnooooo*ouuuuyts";   /* U+00C0..U+00DF */
    static const uint8_t acc_c0[] = { 2,1,3,4,5,6,9,7,2,1,3,5,2,1,3,5,9,4,2,1,3,4,5,0,8,2,1,3,5,1,9,9 };
    *accent = 0;
    *upper = 0;
    if (cp >= 'A' && cp <= 'Z') { *upper = 1; return cp + 32; }
    if (cp < 0x80) return cp;
    if (cp >= 0xC0 && cp <= 0xFF && cp != 0xD7 && cp != 0xF7) {
        uint32_t k = cp & 0x1Fu;
        if (cp == 0xDF) { *accent = 9; return 's'; }
        if (cp == 0xFF) { *accent = 5; return 'y'; }
        *upper = cp < 0xE0;
        *accent = acc_c0[k];
        return (uint32_t)(unsigned char)base_c0[k];
    }
    if (cp >= 0x100 && cp <= 0x17F) {
        static const char ext[] = "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiijjjjkkkllllllllllnnnnnnnnnoooooooorrrrrrsssssssstttttt"
                                  "uuuuuuuuuuuuwwyyyzzzzzzs";
        uint32_t k = cp - 0x100;
        if (k < sizeof(ext) - 1) {
            *upper = !(k & 1u);
            *accent = 1 + (int)(k >> 1) % 7;
            return (uint32_t)(unsigned char)ext[k];
        }
    }
    return cp;
}

static int next_cp(const char *s, int n, int *i, uint32_t *cp) {
    uint8_t c;
    int l, k;
    if (*i >= n) return 0;
    c = (uint8_t)s[*i];
    if (c < 0x80) { *cp = c; (*i)++; return 1; }
    l = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    if (l == 1 || *i + l > n) { *cp = c; (*i)++; return 1; }
    *cp = (uint32_t)c & (0x7Fu >> l);
    for (k = 1; k < l; k++) *cp = (*cp << 6) | ((uint8_t)s[*i + k] & 63u);
    *i += l;
    return 1;
}

static int is_punct(uint32_t c) {
    return c < 0x80 && !((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'));
}

/* compare at one level: 0 primary, 1 accents, 2 case */
static int coll_level(const char *a, int an, const char *b, int bn, int level, int numeric, int ign) {
    int i = 0, j = 0;
    for (;;) {
        uint32_t ca = 0, cb = 0, fa, fb;
        int ha, hb, aa, ab, ua, ub;
        do { ha = next_cp(a, an, &i, &ca); } while (ha && ign && (is_punct(ca) || ca == ' '));
        do { hb = next_cp(b, bn, &j, &cb); } while (hb && ign && (is_punct(cb) || cb == ' '));
        if (!ha || !hb) return ha - hb;
        if (numeric && ca >= '0' && ca <= '9' && cb >= '0' && cb <= '9') {
            /* digit runs by value: skip leading zeros, longer is bigger, then digit by digit */
            int si = i - 1, sj = j - 1, ei, ej, la, lb, k;
            while (si < an && a[si] == '0' && si + 1 < an && a[si + 1] >= '0' && a[si + 1] <= '9') si++;
            while (sj < bn && b[sj] == '0' && sj + 1 < bn && b[sj + 1] >= '0' && b[sj + 1] <= '9') sj++;
            ei = si; while (ei < an && a[ei] >= '0' && a[ei] <= '9') ei++;
            ej = sj; while (ej < bn && b[ej] >= '0' && b[ej] <= '9') ej++;
            la = ei - si; lb = ej - sj;
            if (level == 0) {
                if (la != lb) return la < lb ? -1 : 1;
                for (k = 0; k < la; k++) if (a[si + k] != b[sj + k]) return a[si + k] < b[sj + k] ? -1 : 1;
            }
            i = ei; j = ej;
            continue;
        }
        fa = fold_cp(ca, &aa, &ua);
        fb = fold_cp(cb, &ab, &ub);
        if (level == 0) {
            /* punctuation and spaces before digits before letters */
            int ka = fa == ' ' ? 0 : is_punct(fa) ? 1 : (fa >= '0' && fa <= '9') ? 2 : 3;
            int kb = fb == ' ' ? 0 : is_punct(fb) ? 1 : (fb >= '0' && fb <= '9') ? 2 : 3;
            if (ka != kb) return ka < kb ? -1 : 1;
            if (fa != fb) return fa < fb ? -1 : 1;
        } else if (level == 1) {
            if (aa != ab) return aa < ab ? -1 : 1;
        } else {
            if (ua != ub) return ua < ub ? -1 : 1;
        }
    }
}

enum { SE_BASE = 0, SE_ACCENT, SE_CASE, SE_VARIANT };

static int coll_compare(const ir_t *r, const char *a, int an, const char *b, int bn) {
    int c = coll_level(a, an, b, bn, 0, r->coll_numeric, r->ignore_punct);
    if (c) return c;
    if (r->sensitivity == SE_ACCENT || r->sensitivity == SE_VARIANT) {
        c = coll_level(a, an, b, bn, 1, r->coll_numeric, r->ignore_punct);
        if (c) return c;
    }
    if (r->sensitivity == SE_CASE || r->sensitivity == SE_VARIANT) {
        c = coll_level(a, an, b, bn, 2, r->coll_numeric, r->ignore_punct);
        if (c) return c;
    }
    if (r->sensitivity == SE_VARIANT && !r->ignore_punct) {
        int i;
        for (i = 0; i < an && i < bn; i++) if (a[i] != b[i]) return (uint8_t)a[i] < (uint8_t)b[i] ? -1 : 1;
        return an == bn ? 0 : an < bn ? -1 : 1;
    }
    return 0;
}

/* ---- objects ---- */

static ir_t *rec_of(js_vm_t *vm, jv thisv, int kind, const char *method) {
    js_obj_t *o;
    if (thisv.t == JT_OBJ) {
        o = JOBJ(vm, thisv.a);
        if (o->cls == JS_CLASS_INTL && (int)o->x0 == kind && o->x1) return (ir_t *)JPTR(vm, o->x1);
    }
    {
        js_sb_t sb;
        js_sb_init(vm, &sb);
        js_sb_put(vm, &sb, "Method Intl.", 12);
        js_sb_put(vm, &sb, k_ik_names[kind], cslen(k_ik_names[kind]));
        js_sb_put(vm, &sb, ".prototype.", 11);
        js_sb_put(vm, &sb, method, cslen(method));
        js_sb_put(vm, &sb, " called on incompatible receiver", 32);
        js_throw_err2(vm, JE_TYPE, "", js_sb_finish(vm, &sb));
    }
    return 0;
}

static uint32_t rec_new(js_vm_t *vm, int kind, ir_t **out) {
    uint32_t o, r;
    r = js_alloc_k(vm, (uint32_t)sizeof(ir_t), JK_LEAF);
    if (!r) return 0;
    o = js_obj_new(vm, JS_CLASS_INTL, vm->p_intl[kind]);
    if (!o) return 0;
    JOBJ(vm, o)->x0 = (uint32_t)kind;
    JOBJ(vm, o)->x1 = r;
    *out = (ir_t *)JPTR(vm, r);
    (*out)->kind = (uint8_t)kind;
    return o;
}

static int set_locale(js_vm_t *vm, ir_t *r, jv locales) {
    char tag[64];
    int i;
    if (!first_locale(vm, locales, tag, (int)sizeof(tag))) return 0;
    r->lang = (uint8_t)lang_of(tag[0] ? tag : "en-US", tag);
    for (i = 0; tag[i] && i < (int)sizeof(r->locale) - 1; i++) r->locale[i] = tag[i];
    r->locale[i] = 0;
    return 1;
}

static jv intl_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t kind) {
    ir_t *r;
    uint32_t o;
    jv opts = JARG(1);
    int v;
    (void)thisv;
    if (!vm->in_new && kind != IK_NUMBER && kind != IK_DATE && kind != IK_COLLATOR) {
        js_sb_t sb;
        js_sb_init(vm, &sb);
        js_sb_put(vm, &sb, "Constructor Intl.", 17);
        js_sb_put(vm, &sb, k_ik_names[kind], cslen(k_ik_names[kind]));
        js_sb_put(vm, &sb, " requires 'new'", 15);
        return js_throw_err2(vm, JE_TYPE, "", js_sb_finish(vm, &sb));
    }
    o = rec_new(vm, (int)kind, &r);
    if (!o) return jv_undef();
    if (!set_locale(vm, r, JARG(0))) return jv_undef();
    r = (ir_t *)JPTR(vm, JOBJ(vm, o)->x1);
    if (opts.t != JT_UNDEF && opts.t != JT_OBJ && kind != IK_NUMBER) {
        uint32_t ob = js_to_object(vm, opts);
        if (vm->ctl) return jv_undef();
        opts = jv_obj(ob);
    }
    switch (kind) {
    case IK_NUMBER:
        if (!read_number_opts(vm, r, opts, "NumberFormat")) return jv_undef();
        break;
    case IK_PLURAL: {
        static const char *const types[] = { "cardinal", "ordinal", 0 };
        v = opt_str(vm, opts, "type", types, 0, "PluralRules");
        if (v == -2) return jv_undef();
        r->ptype = (uint8_t)v;
        if (!read_number_opts(vm, r, opts, "PluralRules")) return jv_undef();
        r->style = ST_DECIMAL;
        r->grouping = GR_OFF;
        break;
    }
    case IK_LIST: {
        static const char *const types[] = { "conjunction", "disjunction", "unit", 0 };
        static const char *const styles[] = { "long", "short", "narrow", 0 };
        v = opt_str(vm, opts, "type", types, 0, "ListFormat");
        if (v == -2) return jv_undef();
        r->ltype = (uint8_t)v;
        v = opt_str(vm, opts, "style", styles, 0, "ListFormat");
        if (v == -2) return jv_undef();
        r->lstyle = (uint8_t)v;
        break;
    }
    case IK_RELTIME: {
        static const char *const nums[] = { "always", "auto", 0 };
        static const char *const styles[] = { "long", "short", "narrow", 0 };
        v = opt_str(vm, opts, "numeric", nums, 0, "RelativeTimeFormat");
        if (v == -2) return jv_undef();
        r->numeric_auto = (uint8_t)v;
        v = opt_str(vm, opts, "style", styles, 0, "RelativeTimeFormat");
        if (v == -2) return jv_undef();
        r->rstyle = (uint8_t)v;
        r->style = ST_DECIMAL;
        r->min_int = 1;
        r->max_fd = 3;
        break;
    }
    case IK_DATE: {
        static const char *const dstyles[] = { "none", "full", "long", "medium", "short", 0 };
        static const char *const wds[] = { "none", "x", "x", "short", "long", "narrow", 0 };
        static const char *const nums[] = { "none", "numeric", "2-digit", 0 };
        static const char *const mons[] = { "none", "numeric", "2-digit", "short", "long", "narrow", 0 };
        int has_comp;
        v = opt_str(vm, opts, "dateStyle", dstyles, 0, "DateTimeFormat");
        if (v == -2) return jv_undef();
        r->date_style = (uint8_t)v;
        v = opt_str(vm, opts, "timeStyle", dstyles, 0, "DateTimeFormat");
        if (v == -2) return jv_undef();
        r->time_style = (uint8_t)v;
        v = opt_str(vm, opts, "weekday", wds, 0, "DateTimeFormat");
        if (v == -2) return jv_undef();
        r->weekday = (uint8_t)(v == DC_NARROW ? DC_SHORT : v);
        v = opt_str(vm, opts, "year", nums, 0, "DateTimeFormat");
        if (v == -2) return jv_undef();
        r->year = (uint8_t)v;
        v = opt_str(vm, opts, "month", mons, 0, "DateTimeFormat");
        if (v == -2) return jv_undef();
        r->month = (uint8_t)(v == DC_NARROW ? DC_SHORT : v);
        v = opt_str(vm, opts, "day", nums, 0, "DateTimeFormat");
        if (v == -2) return jv_undef();
        r->day = (uint8_t)v;
        v = opt_str(vm, opts, "hour", nums, 0, "DateTimeFormat");
        if (v == -2) return jv_undef();
        r->hour = (uint8_t)v;
        v = opt_str(vm, opts, "minute", nums, 0, "DateTimeFormat");
        if (v == -2) return jv_undef();
        r->minute = (uint8_t)v;
        v = opt_str(vm, opts, "second", nums, 0, "DateTimeFormat");
        if (v == -2) return jv_undef();
        r->second = (uint8_t)v;
        if (opts.t == JT_OBJ) {
            jv h = js_get_c(vm, opts, "hour12");
            if (vm->ctl) return jv_undef();
            if (h.t != JT_UNDEF) r->hour12 = (uint8_t)(js_truthy(vm, h) ? 1 : 2);
        }
        /* Lot 151: the time zone (wf_jstz.c); the guest clock is UTC */
        js_tz_lookup("UTC", 3, &r->tz);
        if (opts.t == JT_OBJ) {
            jv z = js_get_c(vm, opts, "timeZone");
            if (vm->ctl) return jv_undef();
            if (z.t != JT_UNDEF) {
                uint32_t zs = js_to_string(vm, z);
                if (vm->ctl) return jv_undef();
                r = (ir_t *)JPTR(vm, JOBJ(vm, o)->x1);
                if (!js_tz_lookup(JSTR(vm, zs)->s, (int)JSTR(vm, zs)->len, &r->tz)) {
                    js_sb_t sb;
                    js_sb_init(vm, &sb);
                    js_sb_put(vm, &sb, "Invalid time zone specified: ", 29);
                    js_sb_str(vm, &sb, zs);
                    js_throw_err2(vm, JE_RANGE, "", js_sb_finish(vm, &sb));
                    return jv_undef();
                }
            }
        }
        {
            static const char *const tzn[] = { "\x01", "short", "long", "shortOffset", "longOffset", "shortGeneric", "longGeneric", 0 };
            v = opt_str(vm, opts, "timeZoneName", tzn, 0, "DateTimeFormat");
            if (v == -2) return jv_undef();
            r = (ir_t *)JPTR(vm, JOBJ(vm, o)->x1);
            r->tzname = (uint8_t)v;
        }
        has_comp = r->weekday || r->year || r->month || r->day || r->hour || r->minute || r->second || r->tzname;
        if ((r->date_style || r->time_style) && has_comp)
            return js_throw_err(vm, JE_TYPE, "Can't set option dateStyle or timeStyle with other date-time options");
        break;
    }
    default: {      /* IK_COLLATOR */
        static const char *const sens[] = { "base", "accent", "case", "variant", 0 };
        static const char *const usages[] = { "sort", "search", 0 };
        v = opt_str(vm, opts, "usage", usages, 0, "Collator");
        if (v == -2) return jv_undef();
        r->usage = (uint8_t)v;
        v = opt_str(vm, opts, "sensitivity", sens, SE_VARIANT, "Collator");
        if (v == -2) return jv_undef();
        r->sensitivity = (uint8_t)v;
        v = opt_bool(vm, opts, "numeric", 0);
        if (v == -2) return jv_undef();
        r->coll_numeric = (uint8_t)v;
        v = opt_bool(vm, opts, "ignorePunctuation", 0);
        if (v == -2) return jv_undef();
        r->ignore_punct = (uint8_t)v;
        break;
    }
    }
    return jv_obj(o);
}

/* ---- NumberFormat methods: format 0 (bound getter), formatToParts 1, resolvedOptions 2 ---- */

static jv nf_format_value(js_vm_t *vm, const ir_t *r, jv v, int parts) {
    nparts_t *np;
    uint32_t blk, s;
    jf64 x = js_to_number(vm, v);
    if (vm->ctl) return jv_undef();
    blk = js_alloc_k(vm, (uint32_t)sizeof(nparts_t), JK_LEAF);
    if (!blk) return jv_undef();
    np = (nparts_t *)JPTR(vm, blk);
    fmt_number(r, x, np);
    if (parts) return np_parts(vm, np);
    s = np_string(vm, np);
    return s ? jv_str(s) : jv_undef();
}

static jv nf_bound(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t obj) {
    ir_t *r = rec_of(vm, jv_obj(obj), IK_NUMBER, "format");
    (void)thisv;
    if (!r) return jv_undef();
    return nf_format_value(vm, r, JARG(0), 0);
}

static void put_str_prop(js_vm_t *vm, uint32_t o, const char *k, const char *v) {
    js_define(vm, o, KEY(vm, k), jv_str(js_str_c(vm, v)), P_DEFAULT);
}
static void put_int_prop(js_vm_t *vm, uint32_t o, const char *k, int v) { js_define(vm, o, KEY(vm, k), jv_int(v), P_DEFAULT); }

static jv nf_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    static const char *const names[] = { "format", "formatToParts", "resolvedOptions" };
    ir_t *r = rec_of(vm, thisv, IK_NUMBER, names[m]);
    uint32_t o;
    if (!r) return jv_undef();
    if (m == 0) {
        if (!JOBJ(vm, thisv.a)->x2) JOBJ(vm, thisv.a)->x2 = js_native_new(vm, "", nf_bound, 1, thisv.a);
        return JOBJ(vm, thisv.a)->x2 ? jv_obj(JOBJ(vm, thisv.a)->x2) : jv_undef();
    }
    if (m == 1) return nf_format_value(vm, r, JARG(0), 1);
    o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    if (!o) return jv_undef();
    r = (ir_t *)JPTR(vm, JOBJ(vm, thisv.a)->x1);
    put_str_prop(vm, o, "locale", r->locale);
    put_str_prop(vm, o, "numberingSystem", "latn");
    put_str_prop(vm, o, "style", r->style == ST_PERCENT ? "percent" : r->style == ST_CURRENCY ? "currency" : "decimal");
    if (r->style == ST_CURRENCY) {
        put_str_prop(vm, o, "currency", r->currency);
        put_str_prop(vm, o, "currencyDisplay", r->curdisp == CD_CODE ? "code" : r->curdisp == CD_NARROW ? "narrowSymbol" : "symbol");
        put_str_prop(vm, o, "currencySign", "standard");
    }
    put_int_prop(vm, o, "minimumIntegerDigits", r->min_int);
    if (!r->use_sig) {
        put_int_prop(vm, o, "minimumFractionDigits", r->min_fd);
        put_int_prop(vm, o, "maximumFractionDigits", r->max_fd);
    } else {
        put_int_prop(vm, o, "minimumSignificantDigits", r->min_sd);
        put_int_prop(vm, o, "maximumSignificantDigits", r->max_sd);
    }
    if (r->grouping == GR_OFF) js_define(vm, o, KEY(vm, "useGrouping"), jv_bool(0), P_DEFAULT);
    else put_str_prop(vm, o, "useGrouping", r->grouping == GR_ALWAYS ? "always" : r->grouping == GR_MIN2 ? "min2" : "auto");
    put_str_prop(vm, o, "notation", r->notation == NO_COMPACT ? "compact" : r->notation == NO_SCIENTIFIC ? "scientific" :
                                    r->notation == NO_ENGINEERING ? "engineering" : "standard");
    if (r->notation == NO_COMPACT) put_str_prop(vm, o, "compactDisplay", r->compact_long ? "long" : "short");
    put_str_prop(vm, o, "signDisplay", r->sign == SD_ALWAYS ? "always" : r->sign == SD_NEVER ? "never" :
                                       r->sign == SD_EXCEPTZERO ? "exceptZero" : r->sign == SD_NEGATIVE ? "negative" : "auto");
    put_str_prop(vm, o, "roundingMode", "halfExpand");
    return jv_obj(o);
}

/* ---- PluralRules: select 0, resolvedOptions 1 ---- */

static int plural_cat(js_vm_t *vm, const ir_t *r, jf64 x) {
    nparts_t *np;
    uint32_t blk = js_alloc_k(vm, (uint32_t)sizeof(nparts_t), JK_LEAF);
    if (!blk) return PL_OTHER;
    np = (nparts_t *)JPTR(vm, blk);
    fmt_number(r, jf_abs(x), np);
    return plural_of(r->lang, r->ptype, &np->num, np->vis_frac);
}

static jv pr_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    ir_t *r = rec_of(vm, thisv, IK_PLURAL, m ? "resolvedOptions" : "select");
    uint32_t o, cats;
    int k, lg;
    jf64 x;
    if (!r) return jv_undef();
    if (m == 0) {
        x = js_to_number(vm, JARG(0));
        if (vm->ctl) return jv_undef();
        if (!jf_isfinite(x)) return jv_str(KEY(vm, "other"));
        r = (ir_t *)JPTR(vm, JOBJ(vm, thisv.a)->x1);
        return jv_str(KEY(vm, k_pl_names[plural_cat(vm, r, x)]));
    }
    o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    if (!o) return jv_undef();
    r = (ir_t *)JPTR(vm, JOBJ(vm, thisv.a)->x1);
    lg = r->lang;
    put_str_prop(vm, o, "locale", r->locale);
    put_str_prop(vm, o, "type", r->ptype ? "ordinal" : "cardinal");
    put_int_prop(vm, o, "minimumIntegerDigits", r->min_int);
    put_int_prop(vm, o, "minimumFractionDigits", r->min_fd);
    put_int_prop(vm, o, "maximumFractionDigits", r->max_fd);
    cats = js_array_new(vm, 4);
    if (!cats) return jv_undef();
    for (k = 0; k <= PL_OTHER; k++) {
        int has;
        if (r->ptype) has = (lg <= LG_ENGB) ? (k == PL_ONE || k == PL_TWO || k == PL_FEW || k == PL_OTHER) :
                            lg == LG_FR ? (k == PL_ONE || k == PL_OTHER) : lg == LG_IT ? (k == PL_MANY || k == PL_OTHER) : k == PL_OTHER;
        else has = k == PL_ONE || k == PL_OTHER || (k == PL_MANY && (lg == LG_FR || lg == LG_ES || lg == LG_IT || lg == LG_PT));
        if (has) js_array_push(vm, cats, jv_str(KEY(vm, k_pl_names[k])));
    }
    js_define(vm, o, KEY(vm, "pluralCategories"), jv_obj(cats), P_DEFAULT);
    return jv_obj(o);
}

/* ---- ListFormat: format 0, formatToParts 1, resolvedOptions 2 ---- */

static jv lf_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    static const char *const names[] = { "format", "formatToParts", "resolvedOptions" };
    ir_t *r = rec_of(vm, thisv, IK_LIST, names[m]);
    uint32_t arr = 0, n, i, out = 0;
    js_sb_t sb;
    if (!r) return jv_undef();
    if (m == 2) {
        uint32_t o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
        static const char *const types[] = { "conjunction", "disjunction", "unit" };
        static const char *const styles[] = { "long", "short", "narrow" };
        if (!o) return jv_undef();
        put_str_prop(vm, o, "locale", r->locale);
        put_str_prop(vm, o, "type", types[r->ltype]);
        put_str_prop(vm, o, "style", styles[r->lstyle]);
        return jv_obj(o);
    }
    if (JARG(0).t != JT_UNDEF) {
        js_iter_values(vm, argv[0], &arr);
        if (vm->ctl) return jv_undef();
    }
    n = arr ? JOBJ(vm, arr)->alen : 0;
    if (n > 1024) return js_throw_err(vm, JE_RANGE, "list too long for the guest (1024 items)");
    for (i = 0; i < n; i++)
        if (js_array_get(vm, arr, i).t != JT_STR) return js_throw_err(vm, JE_TYPE, "Iterable yielded a value that is not a string");
    r = (ir_t *)JPTR(vm, JOBJ(vm, thisv.a)->x1);
    if (m == 1) {
        out = js_array_new(vm, n * 2u + 1u);
        if (!out) return jv_undef();
    }
    js_sb_init(vm, &sb);
    for (i = 0; i < n && !vm->ctl; i++) {
        uint32_t item = js_array_get(vm, arr, i).a;
        if (i) {
            const char *sep = n == 2 ? k_list[r->lang][r->ltype][0] : i == n - 1 ? k_list[r->lang][r->ltype][2] : k_list[r->lang][r->ltype][1];
            if (r->lang == LG_ES) sep = es_join(sep, item, vm);
            if (m == 1) {
                uint32_t o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
                if (!o) return jv_undef();
                put_str_prop(vm, o, "type", "literal");
                put_str_prop(vm, o, "value", sep);
                js_array_push(vm, out, jv_obj(o));
            } else {
                js_sb_put(vm, &sb, sep, cslen(sep));
            }
        }
        if (m == 1) {
            uint32_t o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
            if (!o) return jv_undef();
            put_str_prop(vm, o, "type", "element");
            js_define(vm, o, vm->s_value, jv_str(item), P_DEFAULT);
            js_array_push(vm, out, jv_obj(o));
        } else {
            js_sb_str(vm, &sb, item);
        }
    }
    if (vm->ctl) return jv_undef();
    if (m == 1) return jv_obj(out);
    return jv_str(js_sb_finish(vm, &sb));
}

/* ---- RelativeTimeFormat: format 0, formatToParts 1, resolvedOptions 2 ---- */

static int unit_of(js_vm_t *vm, uint32_t s) {
    int k;
    js_str_t *p = JSTR(vm, s);
    for (k = 0; k < RU_COUNT; k++) {
        int l = cslen(k_ru_names[k]), i;
        if ((int)p->len != l && (int)p->len != l + 1) continue;
        for (i = 0; i < l; i++) if (p->s[i] != k_ru_names[k][i]) break;
        if (i < l) continue;
        if ((int)p->len == l + 1 && p->s[l] != 's') continue;
        return k;
    }
    return -1;
}

static jv rtf_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    static const char *const names[] = { "format", "formatToParts", "resolvedOptions" };
    ir_t *r = rec_of(vm, thisv, IK_RELTIME, names[m]);
    jf64 x;
    uint32_t us, blk;
    int unit, past, lg, cat, k;
    nparts_t *np;
    js_sb_t sb;
    const char *word;
    if (!r) return jv_undef();
    if (m == 2) {
        uint32_t o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
        static const char *const styles[] = { "long", "short", "narrow" };
        if (!o) return jv_undef();
        put_str_prop(vm, o, "locale", r->locale);
        put_str_prop(vm, o, "style", styles[r->rstyle]);
        put_str_prop(vm, o, "numeric", r->numeric_auto ? "auto" : "always");
        put_str_prop(vm, o, "numberingSystem", "latn");
        return jv_obj(o);
    }
    x = js_to_number(vm, JARG(0));
    if (vm->ctl) return jv_undef();
    us = js_to_string(vm, JARG(1));
    if (vm->ctl) return jv_undef();
    if (!jf_isfinite(x)) return js_throw_err(vm, JE_RANGE, "Invalid value: the value must be finite");
    unit = unit_of(vm, us);
    if (unit < 0) return js_throw_err2(vm, JE_RANGE, "Invalid unit argument for format() '", js_str_cat(vm, us, js_str_c(vm, "'")));
    r = (ir_t *)JPTR(vm, JOBJ(vm, thisv.a)->x1);
    lg = r->lang;
    past = jf_signbit(x);
    if (r->numeric_auto) {
        int32_t iv;
        if (jf_is_i32(x, &iv) || jf_iszero(x)) {
            if (jf_iszero(x)) iv = 0;
            if (iv >= -2 && iv <= 2 && k_rt_auto[lg][unit][iv + 2]) {
                const char *w = k_rt_auto[lg][unit][iv + 2];
                if (m == 1) {
                    uint32_t arr = js_array_new(vm, 1), o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
                    if (!arr || !o) return jv_undef();
                    put_str_prop(vm, o, "type", "literal");
                    put_str_prop(vm, o, "value", w);
                    js_array_push(vm, arr, jv_obj(o));
                    return jv_obj(arr);
                }
                return jv_str(js_str_c(vm, w));
            }
        }
    }
    blk = js_alloc_k(vm, (uint32_t)sizeof(nparts_t), JK_LEAF);
    if (!blk) return jv_undef();
    np = (nparts_t *)JPTR(vm, blk);
    r = (ir_t *)JPTR(vm, JOBJ(vm, thisv.a)->x1);
    {
        ir_t num = *r;
        num.style = ST_DECIMAL;
        num.min_int = 1;
        num.min_fd = 0;
        num.max_fd = 3;
        num.grouping = GR_AUTO;
        num.notation = NO_STANDARD;
        num.sign = SD_NEVER;
        num.use_sig = 0;
        fmt_number(&num, jf_abs(x), np);
    }
    cat = plural_of(lg, 0, &np->num, np->vis_frac);
    word = k_rt_words[lg][unit][cat == PL_ONE ? 0 : 1];
    if (m == 1) {
        uint32_t arr = js_array_new(vm, 4), o;
        const char *pre = past ? k_rt_frame[lg][1] : k_rt_frame[lg][0];
        if (!arr) return jv_undef();
        if (pre[0]) {
            o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
            if (!o) return jv_undef();
            put_str_prop(vm, o, "type", "literal");
            put_str_prop(vm, o, "value", pre);
            js_array_push(vm, arr, jv_obj(o));
        }
        for (k = 0; k < np->n; k++) {
            o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
            if (!o) return jv_undef();
            js_define(vm, o, KEY(vm, "type"), jv_str(KEY(vm, k_pt_names[np->type[k]])), P_DEFAULT);
            js_define(vm, o, vm->s_value, jv_str(js_str_new(vm, np->buf + np->off[k], np->plen[k])), P_DEFAULT);
            js_define(vm, o, KEY(vm, "unit"), jv_str(KEY(vm, k_ru_names[unit])), P_DEFAULT);
            js_array_push(vm, arr, jv_obj(o));
        }
        o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
        if (!o) return jv_undef();
        {
            js_sb_t t;
            js_sb_init(vm, &t);
            js_sb_ch(vm, &t, ' ');
            js_sb_put(vm, &t, word, cslen(word));
            if (past) js_sb_put(vm, &t, k_rt_frame[lg][2], cslen(k_rt_frame[lg][2]));
            put_str_prop(vm, o, "type", "literal");
            js_define(vm, o, vm->s_value, jv_str(js_sb_finish(vm, &t)), P_DEFAULT);
        }
        js_array_push(vm, arr, jv_obj(o));
        return jv_obj(arr);
    }
    js_sb_init(vm, &sb);
    {
        const char *pre = past ? k_rt_frame[lg][1] : k_rt_frame[lg][0];
        js_sb_put(vm, &sb, pre, cslen(pre));
    }
    np = (nparts_t *)JPTR(vm, blk);
    js_sb_put(vm, &sb, np->buf, np->len);
    js_sb_ch(vm, &sb, ' ');
    js_sb_put(vm, &sb, word, cslen(word));
    if (past) js_sb_put(vm, &sb, k_rt_frame[lg][2], cslen(k_rt_frame[lg][2]));
    return jv_str(js_sb_finish(vm, &sb));
}

/* ---- DateTimeFormat: format 0 (bound getter), resolvedOptions 1, formatToParts 2 ---- */

static jf64 time_arg(js_vm_t *vm, jv v, int *ok) {
    *ok = 1;
    if (v.t == JT_UNDEF) return jf_from_u64(((uint64_t)vm->date_now_hi << 32) | vm->date_now_lo);   /* the fixed guest clock */
    if (v.t == JT_OBJ && JOBJ(vm, v.a)->cls == JS_CLASS_DATE) return ((jf64)JOBJ(vm, v.a)->x1 << 32) | JOBJ(vm, v.a)->x0;
    {
        jf64 x = js_to_number(vm, v);
        if (vm->ctl) { *ok = 0; return JF_NAN; }
        return x;
    }
}

static jv dtf_format(js_vm_t *vm, uint32_t obj, jv v) {
    ir_t *r;
    sbuf_t s;
    int ok;
    jf64 t = time_arg(vm, v, &ok);
    if (!ok) return jv_undef();
    r = (ir_t *)JPTR(vm, JOBJ(vm, obj)->x1);
    if (!jf_isfinite(t)) return js_throw_err(vm, JE_RANGE, "Invalid time value");
    fmt_date(r, t, &s);
    sb_flatten(&s);
    return jv_str(js_str_new(vm, s.b, s.n));
}

static jv dtf_bound(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t obj) {
    (void)thisv;
    if (!rec_of(vm, jv_obj(obj), IK_DATE, "format")) return jv_undef();
    return dtf_format(vm, obj, JARG(0));
}

static jv dtf_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    static const char *const names[] = { "format", "resolvedOptions", "formatToParts" };
    static const char *const dst[] = { 0, "full", "long", "medium", "short" };
    static const char *const comp[] = { 0, "numeric", "2-digit", "short", "long", "narrow" };
    ir_t *r = rec_of(vm, thisv, IK_DATE, names[m]);
    uint32_t o;
    if (!r) return jv_undef();
    if (m == 0) {
        if (!JOBJ(vm, thisv.a)->x2) JOBJ(vm, thisv.a)->x2 = js_native_new(vm, "", dtf_bound, 1, thisv.a);
        return JOBJ(vm, thisv.a)->x2 ? jv_obj(JOBJ(vm, thisv.a)->x2) : jv_undef();
    }
    if (m == 2) {     /* the typed parts sb_mark recorded while formatting */
        sbuf_t sb;
        int ok, k, at = 0;
        jf64 t = time_arg(vm, JARG(0), &ok);
        uint32_t arr;
        if (!ok) return jv_undef();
        if (!jf_isfinite(t)) return js_throw_err(vm, JE_RANGE, "Invalid time value");
        fmt_date((ir_t *)JPTR(vm, JOBJ(vm, thisv.a)->x1), t, &sb);
        arr = js_array_new(vm, sb.np);
        if (!arr) return jv_undef();
        for (k = 0; k < sb.np && !vm->ctl; k++) {
            uint32_t p = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
            if (!p) return jv_undef();
            put_str_prop(vm, p, "type", k_dp_names[sb.pt[k]]);
            js_define(vm, p, vm->s_value, jv_str(js_str_new(vm, sb.b + at, sb.pe[k] - at)), P_DEFAULT);
            js_array_push(vm, arr, jv_obj(p));
            at = sb.pe[k];
        }
        return jv_obj(arr);
    }
    o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    if (!o) return jv_undef();
    r = (ir_t *)JPTR(vm, JOBJ(vm, thisv.a)->x1);
    put_str_prop(vm, o, "locale", r->locale);
    put_str_prop(vm, o, "calendar", "gregory");
    put_str_prop(vm, o, "numberingSystem", "latn");
    put_str_prop(vm, o, "timeZone", r->tz.canon);
    if (r->hour || r->time_style) {
        js_define(vm, o, KEY(vm, "hourCycle"), jv_str(js_str_c(vm, uses_12h(r) ? "h12" : "h23")), P_DEFAULT);
        js_define(vm, o, KEY(vm, "hour12"), jv_bool(uses_12h(r)), P_DEFAULT);
    }
    if (r->date_style || r->time_style) {
        if (r->date_style) put_str_prop(vm, o, "dateStyle", dst[r->date_style]);
        if (r->time_style) put_str_prop(vm, o, "timeStyle", dst[r->time_style]);
    } else {
        int any = r->weekday || r->year || r->month || r->day || r->hour || r->minute || r->second;
        if (r->weekday) put_str_prop(vm, o, "weekday", comp[r->weekday]);
        if (r->year || !any) put_str_prop(vm, o, "year", r->year ? comp[r->year] : "numeric");
        int mo2 = 0, d2 = 0;
        if ((r->month == DC_NUMERIC || r->month == DC_2DIGIT || r->day || !any) && !vm->ctl) {
            /* Lot 151: numeric or 2-digit as the pattern prints it: format
             * 5 January 2026 (noon UTC) and read the month and day widths */
            sbuf_t sb;
            int k, at = 0;
            fmt_date(r, jf_add(jf_mul(jf_from_i32(20458), jf_from_i32(86400000)), jf_from_i32(43200000)), &sb);
            for (k = 0; k < sb.np; k++) {
                int w = sb.pe[k] - at;
                if (sb.pt[k] == DP_MONTH && w == 2 && sb.b[at] == '0') mo2 = 1;
                if (sb.pt[k] == DP_DAY && w == 2 && sb.b[at] == '0') d2 = 1;
                at = sb.pe[k];
            }
            r = (ir_t *)JPTR(vm, JOBJ(vm, thisv.a)->x1);
        }
        if (r->month || !any)
            put_str_prop(vm, o, "month", (r->month == DC_NUMERIC || r->month == DC_2DIGIT || !any) ? (mo2 ? "2-digit" : "numeric")
                                                                                                   : comp[r->month]);
        if (r->day || !any) put_str_prop(vm, o, "day", d2 ? "2-digit" : "numeric");
        if (r->hour) put_str_prop(vm, o, "hour", r->hour == DC_2DIGIT || (!uses_12h(r) && r->lang != LG_ES && !(r->lang == LG_IT && !r->minute && !r->second)) ? "2-digit" : "numeric");
        if (r->minute) put_str_prop(vm, o, "minute", "2-digit");
        if (r->second) put_str_prop(vm, o, "second", "2-digit");
        if (r->tzname) {
            static const char *const tzn[] = { 0, "short", "long", "shortOffset", "longOffset", "shortGeneric", "longGeneric" };
            put_str_prop(vm, o, "timeZoneName", tzn[r->tzname]);
        }
    }
    return jv_obj(o);
}

/* ---- Collator: compare 0 (bound getter), resolvedOptions 1 ---- */

static jv coll_bound(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t obj) {
    ir_t *r = rec_of(vm, jv_obj(obj), IK_COLLATOR, "compare");
    uint32_t a, b;
    (void)thisv;
    if (!r) return jv_undef();
    a = js_to_string(vm, JARG(0));
    if (vm->ctl) return jv_undef();
    b = js_to_string(vm, JARG(1));
    if (vm->ctl) return jv_undef();
    r = (ir_t *)JPTR(vm, JOBJ(vm, obj)->x1);
    return jv_int(coll_compare(r, JSTR(vm, a)->s, (int)JSTR(vm, a)->len, JSTR(vm, b)->s, (int)JSTR(vm, b)->len));
}

static jv coll_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    static const char *const sens[] = { "base", "accent", "case", "variant" };
    ir_t *r = rec_of(vm, thisv, IK_COLLATOR, m ? "resolvedOptions" : "compare");
    uint32_t o;
    (void)argv; (void)argc;
    if (!r) return jv_undef();
    if (m == 0) {
        if (!JOBJ(vm, thisv.a)->x2) JOBJ(vm, thisv.a)->x2 = js_native_new(vm, "", coll_bound, 2, thisv.a);
        return JOBJ(vm, thisv.a)->x2 ? jv_obj(JOBJ(vm, thisv.a)->x2) : jv_undef();
    }
    o = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    if (!o) return jv_undef();
    r = (ir_t *)JPTR(vm, JOBJ(vm, thisv.a)->x1);
    put_str_prop(vm, o, "locale", r->locale);
    put_str_prop(vm, o, "usage", r->usage ? "search" : "sort");
    put_str_prop(vm, o, "sensitivity", sens[r->sensitivity]);
    js_define(vm, o, KEY(vm, "ignorePunctuation"), jv_bool(r->ignore_punct), P_DEFAULT);
    put_str_prop(vm, o, "collation", "default");
    js_define(vm, o, KEY(vm, "numeric"), jv_bool(r->coll_numeric), P_DEFAULT);
    put_str_prop(vm, o, "caseFirst", "false");
    return jv_obj(o);
}

/* String.prototype.localeCompare(that, locales, options) */
jv js_intl_locale_compare(js_vm_t *vm, uint32_t a, uint32_t b, jv locales, jv options) {
    jv args[2], c;
    args[0] = locales;
    args[1] = options;
    if (locales.t == JT_UNDEF && options.t == JT_UNDEF) {
        ir_t r;
        int i;
        for (i = 0; i < (int)sizeof(r); i++) ((char *)&r)[i] = 0;
        r.sensitivity = SE_VARIANT;
        return jv_int(coll_compare(&r, JSTR(vm, a)->s, (int)JSTR(vm, a)->len, JSTR(vm, b)->s, (int)JSTR(vm, b)->len));
    }
    {
        int saved = vm->in_new;
        vm->in_new = 1;
        c = intl_ctor(vm, jv_undef(), args, 2, IK_COLLATOR);
        vm->in_new = saved;
    }
    if (vm->ctl) return jv_undef();
    {
        ir_t *r = (ir_t *)JPTR(vm, JOBJ(vm, c.a)->x1);
        return jv_int(coll_compare(r, JSTR(vm, a)->s, (int)JSTR(vm, a)->len, JSTR(vm, b)->s, (int)JSTR(vm, b)->len));
    }
}

/* Number.prototype.toLocaleString(locales, options) */
jv js_intl_number_locale(js_vm_t *vm, jf64 x, jv locales, jv options) {
    jv args[2], nf;
    int saved = vm->in_new;
    args[0] = locales;
    args[1] = options;
    vm->in_new = 1;
    nf = intl_ctor(vm, jv_undef(), args, 2, IK_NUMBER);
    vm->in_new = saved;
    if (vm->ctl) return jv_undef();
    return nf_format_value(vm, (ir_t *)JPTR(vm, JOBJ(vm, nf.a)->x1), jv_num(x), 0);
}

/* Date.prototype.toLocaleString / DateString / TimeString (which 0, 1, 2) */
jv js_intl_date_locale(js_vm_t *vm, jf64 t, int which, jv locales, jv options) {
    jv args[2], df;
    ir_t *r;
    sbuf_t s;
    int saved = vm->in_new;
    args[0] = locales;
    args[1] = options;
    vm->in_new = 1;
    df = intl_ctor(vm, jv_undef(), args, 2, IK_DATE);
    vm->in_new = saved;
    if (vm->ctl) return jv_undef();
    r = (ir_t *)JPTR(vm, JOBJ(vm, df.a)->x1);
    if (!(r->weekday || r->year || r->month || r->day || r->hour || r->minute || r->second || r->date_style || r->time_style)) {
        if (which != 2) { r->year = DC_NUMERIC; r->month = DC_NUMERIC; r->day = DC_NUMERIC; }
        if (which != 1) { r->hour = DC_NUMERIC; r->minute = DC_NUMERIC; r->second = DC_NUMERIC; }
    }
    if (!jf_isfinite(t)) return jv_str(js_str_c(vm, "Invalid Date"));
    fmt_date(r, t, &s);
    sb_flatten(&s);
    return jv_str(js_str_new(vm, s.b, s.n));
}

/* ---- Intl statics: getCanonicalLocales, supportedLocalesOf (magic: kind) ---- */

static jv intl_static(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t out = js_array_new(vm, 4), arr = 0, i;
    jv v = JARG(0);
    (void)thisv;
    if (!out) return jv_undef();
    if (v.t == JT_UNDEF) return jv_obj(out);
    if (v.t == JT_STR) {
        arr = js_array_new(vm, 1);
        if (!arr) return jv_undef();
        js_array_push(vm, arr, v);
    } else {
        js_iter_values(vm, v, &arr);
        if (vm->ctl || !arr) return jv_undef();
    }
    for (i = 0; i < JOBJ(vm, arr)->alen && !vm->ctl; i++) {
        jv e = js_array_get(vm, arr, i);
        char tag[64], res[24];
        uint32_t s, k;
        int dup = 0;
        if (e.t != JT_STR && e.t != JT_OBJ) return js_throw_err(vm, JE_TYPE, "Language ID should be string or object.");
        s = js_to_string(vm, e);
        if (vm->ctl) return jv_undef();
        if (!canon_tag(JSTR(vm, s)->s, (int)JSTR(vm, s)->len, tag, (int)sizeof(tag)))
            return js_throw_err2(vm, JE_RANGE, "Incorrect locale information provided: ", s);
        if (m != 0xFFu) {
            int lg = lang_of(tag, res);
            if (lg == LG_ENUS && !(tag[0] == 'e' && tag[1] == 'n')) continue;
        }
        s = js_str_c(vm, tag);
        for (k = 0; k < JOBJ(vm, out)->alen; k++) if (js_str_eq(vm, js_array_get(vm, out, k).a, s)) dup = 1;
        if (!dup) js_array_push(vm, out, jv_str(s));
    }
    return vm->ctl ? jv_undef() : jv_obj(out);
}

/* ---- realm setup ---- */

static void getter(js_vm_t *vm, uint32_t proto, const char *name, js_native_fn fn, uint32_t magic) {
    uint32_t g = js_native_new(vm, name, fn, 0, magic);
    if (g) js_define_accessor(vm, proto, KEY(vm, name), g, 0, P_CONF);
}

int js_intl_init(js_vm_t *vm) {
    uint32_t intl = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object), c[IK_COUNT];
    int k;
    if (!intl) return -1;
    for (k = 0; k < IK_COUNT; k++) {
        uint32_t proto = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
        js_sb_t sb;
        if (!proto) return -1;
        c[k] = js_native_new(vm, k_ik_names[k], intl_ctor, 0, (uint32_t)k);
        if (!c[k]) return -1;
        vm->p_intl[k] = proto;
        js_define(vm, c[k], vm->s_prototype, jv_obj(proto), 0);
        js_define(vm, proto, vm->s_constructor, jv_obj(c[k]), P_HIDDEN);
        js_sb_init(vm, &sb);
        js_sb_put(vm, &sb, "Intl.", 5);
        js_sb_put(vm, &sb, k_ik_names[k], cslen(k_ik_names[k]));
        js_define(vm, proto, vm->sym_to_string_tag, jv_str(js_intern_str(vm, js_sb_finish(vm, &sb))), P_CONF);
        js_define(vm, intl, KEY(vm, k_ik_names[k]), jv_obj(c[k]), P_HIDDEN);
        js_def_native(vm, c[k], "supportedLocalesOf", intl_static, 1, (uint32_t)k);
    }
    getter(vm, vm->p_intl[IK_NUMBER], "format", nf_method, 0);
    js_def_native(vm, vm->p_intl[IK_NUMBER], "formatToParts", nf_method, 1, 1);
    js_def_native(vm, vm->p_intl[IK_NUMBER], "resolvedOptions", nf_method, 0, 2);
    js_def_native(vm, vm->p_intl[IK_PLURAL], "select", pr_method, 1, 0);
    js_def_native(vm, vm->p_intl[IK_PLURAL], "resolvedOptions", pr_method, 0, 1);
    js_def_native(vm, vm->p_intl[IK_LIST], "format", lf_method, 1, 0);
    js_def_native(vm, vm->p_intl[IK_LIST], "formatToParts", lf_method, 1, 1);
    js_def_native(vm, vm->p_intl[IK_LIST], "resolvedOptions", lf_method, 0, 2);
    js_def_native(vm, vm->p_intl[IK_RELTIME], "format", rtf_method, 2, 0);
    js_def_native(vm, vm->p_intl[IK_RELTIME], "formatToParts", rtf_method, 2, 1);
    js_def_native(vm, vm->p_intl[IK_RELTIME], "resolvedOptions", rtf_method, 0, 2);
    getter(vm, vm->p_intl[IK_DATE], "format", dtf_method, 0);
    js_def_native(vm, vm->p_intl[IK_DATE], "resolvedOptions", dtf_method, 0, 1);
    js_def_native(vm, vm->p_intl[IK_DATE], "formatToParts", dtf_method, 1, 2);
    getter(vm, vm->p_intl[IK_COLLATOR], "compare", coll_method, 0);
    js_def_native(vm, vm->p_intl[IK_COLLATOR], "resolvedOptions", coll_method, 0, 1);
    js_def_native(vm, intl, "getCanonicalLocales", intl_static, 1, 0xFFu);
    js_define(vm, intl, vm->sym_to_string_tag, jv_str(KEY(vm, "Intl")), P_CONF);
    js_define(vm, vm->global, KEY(vm, "Intl"), jv_obj(intl), P_HIDDEN);
    return vm->ctl == CTL_ABORT ? -1 : 0;
}
