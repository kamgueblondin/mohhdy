/* Lot 150 (US-031): an Intl subset in the JavaScript engine
 * (wf_jsintl.c), on the host: NumberFormat (decimal, percent, currency,
 * compact, scientific, engineering, sign display, digit options,
 * formatToParts), PluralRules (cardinal and ordinal), ListFormat,
 * RelativeTimeFormat, DateTimeFormat (styles, component sets,
 * formatToParts; UTC only) and Collator, with Number.toLocaleString,
 * String.localeCompare and Date.toLocale*String going through them. Five
 * locales are written out by hand from what node v24 prints: en-US,
 * en-GB, fr-FR, de-DE and es-ES; any other falls back to en-US. The cases
 * compare the console lines joined with '|' with what node prints for the
 * same source (expectations produced by node with TZ=UTC). The last tests
 * check the guest-only behaviour: the fallback, the bound format and
 * compare functions kept by the object, and the arena use. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsi.h"

#define ARENA (3u * 1024u * 1024u)
static unsigned char g_mem[ARENA];
static js_vm_t g_vm;
static char g_out[8192];

static void fresh(void) { TEST_ASSERT_EQUAL(0, js_init(&g_vm, g_mem, ARENA)); }

static const char *run(const char *src) {
    int rc, n, i, k = 0;
    const char *log;
    js_log_clear(&g_vm);
    js_set_budget(&g_vm, 6000000u);
    rc = js_eval(&g_vm, src, (int)strlen(src), 0);
    if (rc == JS_OK) {
        js_set_budget(&g_vm, 6000000u);
        rc = js_run_jobs(&g_vm);
    }
    log = js_log_text(&g_vm, &n);
    while (n > 0 && log[n - 1] == '\n') n--;
    for (i = 0; i < n && k < (int)sizeof(g_out) - 1; i++) g_out[k++] = log[i] == '\n' ? '|' : log[i];
    g_out[k] = 0;
    if (rc != JS_OK) snprintf(g_out + k, sizeof(g_out) - (size_t)k, "!%s", js_last_error(&g_vm));
    return g_out;
}

typedef struct { const char *src, *want; } acase_t;

static void run_cases(const acase_t *c) {
    int i;
    for (i = 0; c[i].src; i++) {
        const char *got;
        fresh();
        got = run(c[i].src);
        if (strcmp(got, c[i].want) != 0) printf("  case %d: %s\n    got  %s\n    want %s\n", i, c[i].src, got, c[i].want);
        TEST_ASSERT_EQUAL_STRING(c[i].want, got);
    }
}


static const acase_t k_intl_number[] = {
    { "const f = (l, o, x) => new Intl.NumberFormat(l, o).format(x); console.log(f('en-US', {}, 1234567.891), f('fr-FR'"
      ", {}, 1234567.891), f('de-DE', {}, 1234567.891), f('es-ES', {}, 1234.5), f('es-ES', {}, 12345.5), f('en-GB', "
      "{}, -0.0005))",
      "1,234,567.891 1\342\200\257234\342\200\257567,891 1.234.567,891 1234,5 12.345,5 -0.001" },
    { "const f = (l, o, x) => new Intl.NumberFormat(l, o).format(x); console.log(f('en-US', { style: 'currency', "
      "currency: 'USD' }, 1234.5), f('en-GB', { style: 'currency', currency: 'GBP' }, -3), f('de-DE', { style: "
      "'currency', currency: 'EUR' }, 0.125), f('en-US', { style: 'currency', currency: 'JPY' }, 1234.5), f('fr-FR', "
      "{ style: 'currency', currency: 'USD' }, 9.99), f('en-US', { style: 'currency', currency: 'CHF' }, 5))",
      "$1,234.50 -\302\2433.00 0,13\302\240\342\202\254 \302\2451,235 9,99\302\240$US CHF\302\2405.00" },
    { "const f = (l, o, x) => new Intl.NumberFormat(l, o).format(x); console.log(f('en-US', { style: 'percent' "
      "}, 0.256), f('fr-FR', { style: 'percent', minimumFractionDigits: 1 }, 0.256), f('de-DE', { style: 'percent' "
      "}, -1.5), f('en-US', { maximumFractionDigits: 0 }, 2.5), f('en-US', { maximumFractionDigits: 0 }, 3.5), "
      "f('en-US', { minimumFractionDigits: 2 }, 1))",
      "26% 25,6\302\240% -150\302\240% 3 4 1.00" },
    { "const f = (l, o, x) => new Intl.NumberFormat(l, o).format(x); console.log(f('en-US', { notation: 'compact' "
      "}, 1234), f('en-US', { notation: 'compact' }, 1250000), f('en-US', { notation: 'compact', compactDisplay: "
      "'long' }, 2.5e9), f('fr-FR', { notation: 'compact' }, 1234), f('de-DE', { notation: 'compact' }, 1234567), "
      "f('es-ES', { notation: 'compact' }, 15000), f('en-US', { notation: 'compact' }, 999999))",
      "1.2K 1.3M 2.5 billion 1,2\302\240k 1,2\302\240Mio. 15\302\240mil 1M" },
    { "const f = (l, o, x) => new Intl.NumberFormat(l, o).format(x); console.log(f('en-US', { notation: 'scientific' "
      "}, 123456), f('en-US', { notation: 'engineering' }, 123456), f('fr-FR', { notation: 'scientific' }, 0.00012), "
      "f('en-US', { signDisplay: 'always' }, 5), f('en-US', { signDisplay: 'exceptZero' }, 0), f('en-US', { signDisplay"
      ": 'never' }, -5), f('en-US', { useGrouping: false }, 1234567))",
      "1.235E5 123.456E3 1,2E-4 +5 0 5 1234567" },
    { "const f = (l, o, x) => new Intl.NumberFormat(l, o).format(x); console.log(f('en-US', {}, NaN), f('en-US', "
      "{}, Infinity), f('fr-FR', {}, -Infinity), f('en-US', {}, -0), f('en-US', { minimumIntegerDigits: 3 }, 7), "
      "f('en-US', { maximumSignificantDigits: 3 }, 123456), f('en-US', { minimumSignificantDigits: 5 }, 1.5), f('en-US'"
      ", {}, 1e21), f('en-US', {}, 0.1 + 0.2))",
      "NaN \342\210\236 -\342\210\236 -0 007 123,000 1.5000 1,000,000,000,000,000,000,000 0.3" },
    { "console.log((1234.5).toLocaleString(), (1234.5).toLocaleString('de-DE'), (1234.5).toLocaleString('fr-FR', "
      "{ style: 'currency', currency: 'EUR' }), (0.5).toLocaleString('en-US', { style: 'percent' }), (12345.678).toLoca"
      "leString(undefined, { maximumFractionDigits: 1 }))",
      "1,234.5 1.234,5 1\342\200\257234,50\302\240\342\202\254 50% 12,345.7" },
    { "const nf = new Intl.NumberFormat('de-DE', { style: 'currency', currency: 'EUR' }); const r = nf.resolvedOptions("
      "); console.log(r.locale, r.numberingSystem, r.style, r.currency, r.minimumFractionDigits, r.maximumFractionDigit"
      "s, r.useGrouping, r.notation, r.signDisplay, [1, 22].map(nf.format).join(' / '))",
      "de-DE latn currency EUR 2 2 auto standard auto 1,00\302\240\342\202\254 / 22,00\302\240\342\202\254" },
    { "const p = new Intl.NumberFormat('en-US', { style: 'currency', currency: 'USD' }).formatToParts(-1234.5); "
      "console.log(p.map(x => x.type + ':' + x.value).join(','))",
      "minusSign:-,currency:$,integer:1,group:,,integer:234,decimal:.,fraction:50" },
    { 0, 0 }
};

static const acase_t k_intl_plural[] = {
    { "const p = new Intl.PluralRules('en-US'); console.log([0, 1, 2, 1.5].map(n => p.select(n)).join()); const "
      "o = new Intl.PluralRules('en-US', { type: 'ordinal' }); console.log([1, 2, 3, 4, 11, 12, 13, 21, 22, 23, "
      "101, 111].map(n => o.select(n)).join())",
      "other,one,other,other|one,two,few,other,other,other,other,one,two,few,one,other" },
    { "const fr = new Intl.PluralRules('fr-FR'); const de = new Intl.PluralRules('de-DE'); console.log([0, 1, 1.5, "
      "2, 1000000].map(n => fr.select(n)).join(), [0, 1, 1.5, 2].map(n => de.select(n)).join(), new Intl.PluralRules('f"
      "r', { type: 'ordinal' }).select(1), new Intl.PluralRules('fr', { type: 'ordinal' }).select(2))",
      "one,one,one,other,many other,one,other,other one other" },
    { "const p = new Intl.PluralRules('en-US', { type: 'ordinal' }); const suf = { one: 'st', two: 'nd', few: 'rd', "
      "other: 'th' }; console.log([1, 2, 3, 4, 42, 113].map(n => n + suf[p.select(n)]).join(' '), p.resolvedOptions().t"
      "ype, p.resolvedOptions().pluralCategories.join())",
      "1st 2nd 3rd 4th 42nd 113th ordinal one,two,few,other" },
    { 0, 0 }
};

static const acase_t k_intl_list[] = {
    { "const l = (loc, o, a) => new Intl.ListFormat(loc, o).format(a); console.log(l('en-US', {}, ['a', 'b', 'c']), "
      "l('en-GB', {}, ['a', 'b', 'c']), l('fr-FR', {}, ['a', 'b', 'c']), l('de-DE', { type: 'disjunction' }, ['a', "
      "'b', 'c']), l('es-ES', {}, ['a', 'b']), l('en-US', { type: 'disjunction' }, ['x', 'y']), l('en-US', {}, "
      "['solo']), l('en-US', {}, []))",
      "a, b, and c a, b and c a, b et c a, b oder c a y b x or y solo " },
    { "const lf = new Intl.ListFormat('en-US'); console.log(lf.formatToParts(['x', 'y', 'z']).map(p => p.type + "
      "'=' + p.value).join('|'), lf.resolvedOptions().type, lf.resolvedOptions().style)",
      "element=x|literal=, |element=y|literal=, and |element=z conjunction long" },
    { 0, 0 }
};

static const acase_t k_intl_relative[] = {
    { "const r = new Intl.RelativeTimeFormat('en-US'); console.log(r.format(-1, 'day'), r.format(2, 'hours'), r.format("
      "1, 'month'), r.format(-3, 'year'), r.format(0, 'second'), r.format(1.5, 'week'))",
      "1 day ago in 2 hours in 1 month 3 years ago in 0 seconds in 1.5 weeks" },
    { "const r = new Intl.RelativeTimeFormat('en-US', { numeric: 'auto' }); console.log(r.format(-1, 'day'), r.format(0"
      ", 'day'), r.format(1, 'day'), r.format(1, 'week'), r.format(-1, 'year'), r.format(0, 'second'), r.format(2, "
      "'day'))",
      "yesterday today tomorrow next week last year now in 2 days" },
    { "const f = l => new Intl.RelativeTimeFormat(l, { numeric: 'auto' }); console.log(f('fr-FR').format(-1, 'day'), "
      "f('fr-FR').format(3, 'month'), f('de-DE').format(-2, 'day'), f('de-DE').format(1, 'day'), f('es-ES').format(-5, "
      "'minute'), f('es-ES').format(1, 'day'))",
      "hier dans 3 mois vorgestern morgen hace 5 minutos ma\303\261ana" },
    { "for (const f of [() => new Intl.RelativeTimeFormat('en').format(1, 'fortnight'), () => Intl.RelativeTimeFormat()"
      ", () => new Intl.NumberFormat('en', { style: 'currency' })]) try { f(); console.log('ok') } catch (e) { "
      "console.log(e.constructor.name) }",
      "RangeError|TypeError|TypeError" },
    { 0, 0 }
};

static const acase_t k_intl_date[] = {
    { "const d = new Date(Date.UTC(2026, 2, 5, 14, 7, 9)); const o = { timeZone: 'UTC' }; console.log(d.toLocaleDateStr"
      "ing('en-US', o), d.toLocaleDateString('en-GB', o), d.toLocaleDateString('fr-FR', o), d.toLocaleDateString('de-DE"
      "', o), d.toLocaleDateString('es-ES', o))",
      "3/5/2026 05/03/2026 05/03/2026 5.3.2026 5/3/2026" },
    { "const d = new Date(Date.UTC(2026, 2, 5, 14, 7, 9)); const o = { timeZone: 'UTC' }; console.log(d.toLocaleTimeStr"
      "ing('en-US', o), d.toLocaleTimeString('fr-FR', o), d.toLocaleString('en-US', o), d.toLocaleString('de-DE', "
      "o))",
      "2:07:09 PM 14:07:09 3/5/2026, 2:07:09 PM 5.3.2026, 14:07:09" },
    { "const d = new Date(Date.UTC(2026, 11, 24, 9, 0, 0)); const f = (l, o) => new Intl.DateTimeFormat(l, Object.assig"
      "n({ timeZone: 'UTC' }, o)).format(d); console.log(f('en-US', { dateStyle: 'full' }), '/', f('fr-FR', { dateStyle"
      ": 'long' }), '/', f('de-DE', { dateStyle: 'medium' }), '/', f('es-ES', { dateStyle: 'full' }), '/', f('en-GB', "
      "{ dateStyle: 'short' }))",
      "Thursday, December 24, 2026 / 24 d\303\251cembre 2026 / 24.12.2026 / jueves, 24 de diciembre de 2026 / 24/12/202"
      "6" },
    { "const d = new Date(Date.UTC(2026, 0, 2, 23, 5, 0)); const f = (l, o) => new Intl.DateTimeFormat(l, Object.assign"
      "({ timeZone: 'UTC' }, o)).format(d); console.log(f('en-US', { weekday: 'long', month: 'long', day: 'numeric' "
      "}), '/', f('fr-FR', { month: 'short', year: 'numeric' }), '/', f('en-US', { hour: 'numeric', minute: '2-digit' "
      "}), '/', f('en-US', { hour: '2-digit', minute: '2-digit', hour12: false }))",
      "Friday, January 2 / janv. 2026 / 11:05 PM / 23:05" },
    { "const fmt = new Intl.DateTimeFormat('en-US', { timeZone: 'UTC' }); console.log(fmt.format(0), fmt.resolvedOption"
      "s().timeZone, fmt.resolvedOptions().locale, fmt.formatToParts(Date.UTC(2020, 6, 4)).map(p => p.type + ':' "
      "+ p.value).join(','))",
      "1/1/1970 UTC en-US month:7,literal:/,day:4,literal:/,year:2020" },
    { 0, 0 }
};

static const acase_t k_intl_collator[] = {
    { "console.log(['b', 'a', 'C', 'A', '\\u00e9', 'e', 'z'].sort(new Intl.Collator('en').compare).join(), 'a'.localeCo"
      "mpare('B'), 'a'.localeCompare('A'), 'r\\u00e9sum\\u00e9'.localeCompare('resume'), 'a'.localeCompare('a'), "
      "['\\u00e9clair', 'eclair', 'Eclair', 'ecole'].sort((x, y) => x.localeCompare(y)).join())",
      "a,A,b,C,e,\303\251,z -1 -1 1 0 eclair,Eclair,\303\251clair,ecole" },
    { "const c = new Intl.Collator('en', { sensitivity: 'base' }); console.log(c.compare('a', 'A'), c.compare('a', "
      "'\\u00e1'), c.compare('a', 'b'), new Intl.Collator('en', { sensitivity: 'accent' }).compare('a', '\\u00e1'), "
      "new Intl.Collator('en', { numeric: true }).compare('item10', 'item9'), ['x10', 'x9', 'x1'].sort(new Intl.Collato"
      "r(undefined, { numeric: true }).compare).join())",
      "0 0 -1 -1 1 x1,x9,x10" },
    { 0, 0 }
};

static const acase_t k_intl_statics[] = {
    { "console.log(Intl.getCanonicalLocales(['EN-us', 'fr-fr']).join(), Intl.NumberFormat.supportedLocalesOf(['fr-FR', "
      "'xx-YY']).join(), Object.prototype.toString.call(Intl), typeof Intl.Collator, new Intl.NumberFormat().resolvedOp"
      "tions().locale, Intl.DateTimeFormat.name)",
      "en-US,fr-FR fr-FR [object Intl] function en-US DateTimeFormat" },
    { 0, 0 }
};

static const acase_t k_intl_defaults[] = {
    { "const d = new Date(Date.UTC(2026, 0, 15, 10, 5)); console.log(d.toLocaleString(), d.toLocaleDateString(), "
      "d.toLocaleTimeString(), new Date(NaN).toLocaleString(), new Date(Date.UTC(2026, 6, 4, 0, 0, 9)).toLocaleTimeStri"
      "ng())",
      "1/15/2026, 10:05:00 AM 1/15/2026 10:05:00 AM Invalid Date 12:00:09 AM" },
    { "console.log((12345.678).toLocaleString(), (0).toLocaleString(), (-1e6).toLocaleString(), ['b', 'a', 'B', "
      "'A'].sort((x, y) => x.localeCompare(y)).join(''), 'a'.localeCompare('b', 'fr'), 'Z'.localeCompare('a'))",
      "12,345.678 0 -1,000,000 aAbB -1 1" },
    { 0, 0 }
};

static const acase_t k_intl_datematrix[] = {
    { "const d = new Date(Date.UTC(2026, 0, 2, 23, 5)); for (const l of ['en-US', 'en-GB', 'fr-FR', 'de-DE', 'es-ES']) "
      "{ const r = []; for (const w of ['long', 'short']) for (const m of ['long', 'short', 'numeric']) { r.push(new "
      "Intl.DateTimeFormat(l, { timeZone: 'UTC', weekday: w, month: m, day: 'numeric' }).format(d)); r.push(new "
      "Intl.DateTimeFormat(l, { timeZone: 'UTC', weekday: w, year: 'numeric', month: m, day: 'numeric' }).format(d)) "
      "} console.log(r.join(' ; ')) }",
      "Friday, January 2 ; Friday, January 2, 2026 ; Friday, Jan 2 ; Friday, Jan 2, 2026 ; Friday, 1/2 ; Friday, "
      "1/2/2026 ; Fri, January 2 ; Fri, January 2, 2026 ; Fri, Jan 2 ; Fri, Jan 2, 2026 ; Fri, 1/2 ; Fri, 1/2/2026|Frid"
      "ay 2 January ; Friday, 2 January 2026 ; Friday 2 Jan ; Friday, 2 Jan 2026 ; Friday 02/01 ; Friday, 02/01/2026 "
      "; Fri 2 January ; Fri, 2 January 2026 ; Fri 2 Jan ; Fri, 2 Jan 2026 ; Fri 02/01 ; Fri, 02/01/2026|vendredi "
      "2 janvier ; vendredi 2 janvier 2026 ; vendredi 2 janv. ; vendredi 2 janv. 2026 ; vendredi 02/01 ; vendredi "
      "02/01/2026 ; ven. 2 janvier ; ven. 2 janvier 2026 ; ven. 2 janv. ; ven. 2 janv. 2026 ; ven. 02/01 ; ven. "
      "02/01/2026|Freitag, 2. Januar ; Freitag, 2. Januar 2026 ; Freitag, 2. Jan. ; Freitag, 2. Jan. 2026 ; Freitag, "
      "2.1. ; Freitag, 2.1.2026 ; Fr., 2. Januar ; Fr., 2. Januar 2026 ; Fr., 2. Jan. ; Fr., 2. Jan. 2026 ; Fr., "
      "2.1. ; Fr., 2.1.2026|viernes, 2 de enero ; viernes, 2 de enero de 2026 ; viernes, 2 ene ; viernes, 2 de "
      "ene de 2026 ; viernes, 2/1 ; viernes, 2/1/2026 ; vie, 2 de enero ; vie, 2 de enero de 2026 ; vie, 2 ene "
      "; vie, 2 ene 2026 ; vie, 2/1 ; vie, 2/1/2026" },
    { "const d = new Date(Date.UTC(2026, 6, 14, 8, 3, 7)); for (const l of ['en-US', 'en-GB', 'fr-FR', 'de-DE', "
      "'es-ES']) { const r = []; for (const ds of ['full', 'long', 'medium', 'short']) r.push(new Intl.DateTimeFormat(l"
      ", { timeZone: 'UTC', dateStyle: ds }).format(d)); for (const ts of ['medium', 'short']) r.push(new Intl.DateTime"
      "Format(l, { timeZone: 'UTC', timeStyle: ts }).format(d)); r.push(new Intl.DateTimeFormat(l, { timeZone: "
      "'UTC', dateStyle: 'medium', timeStyle: 'short' }).format(d)); console.log(r.join(' ; ')) }",
      "Tuesday, July 14, 2026 ; July 14, 2026 ; Jul 14, 2026 ; 7/14/26 ; 8:03:07 AM ; 8:03 AM ; Jul 14, 2026, 8:03 "
      "AM|Tuesday, 14 July 2026 ; 14 July 2026 ; 14 Jul 2026 ; 14/07/2026 ; 08:03:07 ; 08:03 ; 14 Jul 2026, 08:03|mardi"
      " 14 juillet 2026 ; 14 juillet 2026 ; 14 juil. 2026 ; 14/07/2026 ; 08:03:07 ; 08:03 ; 14 juil. 2026, 08:03|Dienst"
      "ag, 14. Juli 2026 ; 14. Juli 2026 ; 14.07.2026 ; 14.07.26 ; 08:03:07 ; 08:03 ; 14.07.2026, 08:03|martes, "
      "14 de julio de 2026 ; 14 de julio de 2026 ; 14 jul 2026 ; 14/7/26 ; 8:03:07 ; 8:03 ; 14 jul 2026, 8:03" },
    { "const d = Date.UTC(2026, 6, 14, 18, 3, 7); for (const l of ['en-US', 'en-GB', 'fr-FR', 'de-DE', 'es-ES']) "
      "console.log(new Intl.DateTimeFormat(l, { timeZone: 'UTC', dateStyle: 'short', timeStyle: 'short' }).formatToPart"
      "s(d).map(p => p.type + '=' + p.value).join(','), new Intl.DateTimeFormat(l, { timeZone: 'UTC', weekday: "
      "'long', month: 'long', day: 'numeric', year: 'numeric' }).formatToParts(d).map(p => p.type[0] + p.value).join(''"
      "))",
      "month=7,literal=/,day=14,literal=/,year=26,literal=, ,hour=6,literal=:,minute=03,literal=\342\200\257,dayPeriod="
      "PM wTuesdayl, mJulyl d14l, y2026|day=14,literal=/,month=07,literal=/,year=2026,literal=, ,hour=18,literal=:,minu"
      "te=03 wTuesdayl, d14l mJulyl y2026|day=14,literal=/,month=07,literal=/,year=2026,literal= ,hour=18,literal=:,min"
      "ute=03 wmardil d14l mjuilletl y2026|day=14,literal=.,month=07,literal=.,year=26,literal=, ,hour=18,literal=:,min"
      "ute=03 wDienstagl, d14l. mJulil y2026|day=14,literal=/,month=7,literal=/,year=26,literal=, ,hour=18,literal=:,mi"
      "nute=03 wmartesl, d14l de mjuliol de y2026" },
    { 0, 0 }
};

static const acase_t k_intl_numbermatrix[] = {
    { "const xs = [0, 7, -12.5, 1234.5678, 1e6, 0.000123, 98765432.1]; for (const l of ['en-US', 'en-GB', 'fr-FR', "
      "'de-DE', 'es-ES']) console.log(xs.map(x => new Intl.NumberFormat(l).format(x)).join(' ; '), '#', xs.map(x "
      "=> new Intl.NumberFormat(l, { style: 'currency', currency: 'EUR' }).format(x)).join(' ; '))",
      "0 ; 7 ; -12.5 ; 1,234.568 ; 1,000,000 ; 0 ; 98,765,432.1 # \342\202\2540.00 ; \342\202\2547.00 ; -\342\202\25412"
      ".50 ; \342\202\2541,234.57 ; \342\202\2541,000,000.00 ; \342\202\2540.00 ; \342\202\25498,765,432.10|0 ; "
      "7 ; -12.5 ; 1,234.568 ; 1,000,000 ; 0 ; 98,765,432.1 # \342\202\2540.00 ; \342\202\2547.00 ; -\342\202\25412.50 "
      "; \342\202\2541,234.57 ; \342\202\2541,000,000.00 ; \342\202\2540.00 ; \342\202\25498,765,432.10|0 ; 7 ; "
      "-12,5 ; 1\342\200\257234,568 ; 1\342\200\257000\342\200\257000 ; 0 ; 98\342\200\257765\342\200\257432,1 "
      "# 0,00\302\240\342\202\254 ; 7,00\302\240\342\202\254 ; -12,50\302\240\342\202\254 ; 1\342\200\257234,57\302\240"
      "\342\202\254 ; 1\342\200\257000\342\200\257000,00\302\240\342\202\254 ; 0,00\302\240\342\202\254 ; 98\342\200\257"
      "765\342\200\257432,10\302\240\342\202\254|0 ; 7 ; -12,5 ; 1.234,568 ; 1.000.000 ; 0 ; 98.765.432,1 # 0,00\302\240"
      "\342\202\254 ; 7,00\302\240\342\202\254 ; -12,50\302\240\342\202\254 ; 1.234,57\302\240\342\202\254 ; 1.000.000,"
      "00\302\240\342\202\254 ; 0,00\302\240\342\202\254 ; 98.765.432,10\302\240\342\202\254|0 ; 7 ; -12,5 ; 1234,568 "
      "; 1.000.000 ; 0 ; 98.765.432,1 # 0,00\302\240\342\202\254 ; 7,00\302\240\342\202\254 ; -12,50\302\240\342\202\254"
      " ; 1234,57\302\240\342\202\254 ; 1.000.000,00\302\240\342\202\254 ; 0,00\302\240\342\202\254 ; 98.765.432,10\302"
      "\240\342\202\254" },
    { "const xs = [0, 999, 1000, 1500, 12345, 999999, 1e6, 2.5e7, 1e9, 3.3e12]; for (const l of ['en-US', 'fr-FR', "
      "'de-DE', 'es-ES']) console.log(xs.map(x => new Intl.NumberFormat(l, { notation: 'compact' }).format(x)).join(' "
      "; '), '#', xs.map(x => new Intl.NumberFormat(l, { notation: 'compact', compactDisplay: 'long' }).format(x)).join"
      "(' ; '))",
      "0 ; 999 ; 1K ; 1.5K ; 12K ; 1M ; 1M ; 25M ; 1B ; 3.3T # 0 ; 999 ; 1 thousand ; 1.5 thousand ; 12 thousand "
      "; 1 million ; 1 million ; 25 million ; 1 billion ; 3.3 trillion|0 ; 999 ; 1\302\240k ; 1,5\302\240k ; 12\302\240"
      "k ; 1\302\240M ; 1\302\240M ; 25\302\240M ; 1\302\240Md ; 3,3\302\240Bn # 0 ; 999 ; mille ; 1,5 millier "
      "; 12 mille ; 1 million ; 1 million ; 25 millions ; 1 milliard ; 3,3 billions|0 ; 999 ; 1000 ; 1500 ; 12.345 "
      "; 999.999 ; 1\302\240Mio. ; 25\302\240Mio. ; 1\302\240Mrd. ; 3,3\302\240Bio. # 0 ; 999 ; 1 Tausend ; 1,5 "
      "Tausend ; 12 Tausend ; 1 Million ; 1 Million ; 25 Millionen ; 1 Milliarde ; 3,3 Billionen|0 ; 999 ; 1\302\240mil"
      " ; 1,5\302\240mil ; 12\302\240mil ; 1\302\240M ; 1\302\240M ; 25\302\240M ; 1000\302\240M ; 3,3\302\240B "
      "# 0 ; 999 ; 1 mil ; 1,5 mil ; 12 mil ; 1 mill\303\263n ; 1 mill\303\263n ; 25 millones ; 1 mil millones "
      "; 3,3 billones" },
    { 0, 0 }
};

static const acase_t k_intl_relmatrix[] = {
    { "for (const l of ['en-US', 'fr-FR', 'de-DE', 'es-ES']) { const a = new Intl.RelativeTimeFormat(l), b = new "
      "Intl.RelativeTimeFormat(l, { numeric: 'auto' }); const r = []; for (const u of ['second', 'minute', 'hour', "
      "'day', 'week', 'month', 'quarter', 'year']) { r.length = 0; for (const v of [-2, -1, 1, 2]) r.push(a.format(v, "
      "u), b.format(v, u)); console.log(r.join(' ; ')) } }",
      "2 seconds ago ; 2 seconds ago ; 1 second ago ; 1 second ago ; in 1 second ; in 1 second ; in 2 seconds ; "
      "in 2 seconds|2 minutes ago ; 2 minutes ago ; 1 minute ago ; 1 minute ago ; in 1 minute ; in 1 minute ; in "
      "2 minutes ; in 2 minutes|2 hours ago ; 2 hours ago ; 1 hour ago ; 1 hour ago ; in 1 hour ; in 1 hour ; in "
      "2 hours ; in 2 hours|2 days ago ; 2 days ago ; 1 day ago ; yesterday ; in 1 day ; tomorrow ; in 2 days ; "
      "in 2 days|2 weeks ago ; 2 weeks ago ; 1 week ago ; last week ; in 1 week ; next week ; in 2 weeks ; in 2 "
      "weeks|2 months ago ; 2 months ago ; 1 month ago ; last month ; in 1 month ; next month ; in 2 months ; in "
      "2 months|2 quarters ago ; 2 quarters ago ; 1 quarter ago ; last quarter ; in 1 quarter ; next quarter ; "
      "in 2 quarters ; in 2 quarters|2 years ago ; 2 years ago ; 1 year ago ; last year ; in 1 year ; next year "
      "; in 2 years ; in 2 years|il y a 2 secondes ; il y a 2 secondes ; il y a 1 seconde ; il y a 1 seconde ; "
      "dans 1 seconde ; dans 1 seconde ; dans 2 secondes ; dans 2 secondes|il y a 2 minutes ; il y a 2 minutes "
      "; il y a 1 minute ; il y a 1 minute ; dans 1 minute ; dans 1 minute ; dans 2 minutes ; dans 2 minutes|il "
      "y a 2 heures ; il y a 2 heures ; il y a 1 heure ; il y a 1 heure ; dans 1 heure ; dans 1 heure ; dans 2 "
      "heures ; dans 2 heures|il y a 2 jours ; avant-hier ; il y a 1 jour ; hier ; dans 1 jour ; demain ; dans "
      "2 jours ; apr\303\250s-demain|il y a 2 semaines ; il y a 2 semaines ; il y a 1 semaine ; la semaine derni\303\250"
      "re ; dans 1 semaine ; la semaine prochaine ; dans 2 semaines ; dans 2 semaines|il y a 2 mois ; il y a 2 "
      "mois ; il y a 1 mois ; le mois dernier ; dans 1 mois ; le mois prochain ; dans 2 mois ; dans 2 mois|il y "
      "a 2 trimestres ; il y a 2 trimestres ; il y a 1 trimestre ; le trimestre dernier ; dans 1 trimestre ; le "
      "trimestre prochain ; dans 2 trimestres ; dans 2 trimestres|il y a 2 ans ; il y a 2 ans ; il y a 1 an ; l\342\200"
      "\231ann\303\251e derni\303\250re ; dans 1 an ; l\342\200\231ann\303\251e prochaine ; dans 2 ans ; dans 2 "
      "ans|vor 2 Sekunden ; vor 2 Sekunden ; vor 1 Sekunde ; vor 1 Sekunde ; in 1 Sekunde ; in 1 Sekunde ; in 2 "
      "Sekunden ; in 2 Sekunden|vor 2 Minuten ; vor 2 Minuten ; vor 1 Minute ; vor 1 Minute ; in 1 Minute ; in "
      "1 Minute ; in 2 Minuten ; in 2 Minuten|vor 2 Stunden ; vor 2 Stunden ; vor 1 Stunde ; vor 1 Stunde ; in "
      "1 Stunde ; in 1 Stunde ; in 2 Stunden ; in 2 Stunden|vor 2 Tagen ; vorgestern ; vor 1 Tag ; gestern ; in "
      "1 Tag ; morgen ; in 2 Tagen ; \303\274bermorgen|vor 2 Wochen ; vor 2 Wochen ; vor 1 Woche ; letzte Woche "
      "; in 1 Woche ; n\303\244chste Woche ; in 2 Wochen ; in 2 Wochen|vor 2 Monaten ; vor 2 Monaten ; vor 1 Monat "
      "; letzten Monat ; in 1 Monat ; n\303\244chsten Monat ; in 2 Monaten ; in 2 Monaten|vor 2 Quartalen ; vor "
      "2 Quartalen ; vor 1 Quartal ; letztes Quartal ; in 1 Quartal ; n\303\244chstes Quartal ; in 2 Quartalen "
      "; in 2 Quartalen|vor 2 Jahren ; vor 2 Jahren ; vor 1 Jahr ; letztes Jahr ; in 1 Jahr ; n\303\244chstes Jahr "
      "; in 2 Jahren ; in 2 Jahren|hace 2 segundos ; hace 2 segundos ; hace 1 segundo ; hace 1 segundo ; dentro "
      "de 1 segundo ; dentro de 1 segundo ; dentro de 2 segundos ; dentro de 2 segundos|hace 2 minutos ; hace 2 "
      "minutos ; hace 1 minuto ; hace 1 minuto ; dentro de 1 minuto ; dentro de 1 minuto ; dentro de 2 minutos "
      "; dentro de 2 minutos|hace 2 horas ; hace 2 horas ; hace 1 hora ; hace 1 hora ; dentro de 1 hora ; dentro "
      "de 1 hora ; dentro de 2 horas ; dentro de 2 horas|hace 2 d\303\255as ; anteayer ; hace 1 d\303\255a ; ayer "
      "; dentro de 1 d\303\255a ; ma\303\261ana ; dentro de 2 d\303\255as ; pasado ma\303\261ana|hace 2 semanas "
      "; hace 2 semanas ; hace 1 semana ; la semana pasada ; dentro de 1 semana ; la pr\303\263xima semana ; dentro "
      "de 2 semanas ; dentro de 2 semanas|hace 2 meses ; hace 2 meses ; hace 1 mes ; el mes pasado ; dentro de "
      "1 mes ; el pr\303\263ximo mes ; dentro de 2 meses ; dentro de 2 meses|hace 2 trimestres ; hace 2 trimestres "
      "; hace 1 trimestre ; el trimestre pasado ; dentro de 1 trimestre ; el pr\303\263ximo trimestre ; dentro "
      "de 2 trimestres ; dentro de 2 trimestres|hace 2 a\303\261os ; hace 2 a\303\261os ; hace 1 a\303\261o ; el "
      "a\303\261o pasado ; dentro de 1 a\303\261o ; el pr\303\263ximo a\303\261o ; dentro de 2 a\303\261os ; dentro "
      "de 2 a\303\261os" },
    { 0, 0 }
};

void test_intl_number(void) { run_cases(k_intl_number); }
void test_intl_plural(void) { run_cases(k_intl_plural); }
void test_intl_list(void) { run_cases(k_intl_list); }
void test_intl_relative(void) { run_cases(k_intl_relative); }
void test_intl_date(void) { run_cases(k_intl_date); }
void test_intl_collator(void) { run_cases(k_intl_collator); }
void test_intl_statics(void) { run_cases(k_intl_statics); }
void test_intl_defaults(void) { run_cases(k_intl_defaults); }
void test_intl_date_matrix(void) { run_cases(k_intl_datematrix); }
void test_intl_number_matrix(void) { run_cases(k_intl_numbermatrix); }
void test_intl_relative_matrix(void) { run_cases(k_intl_relmatrix); }

/* a locale outside the five falls back to en-US (node knows them all:
 * this is the guest's documented limit); a region we lack keeps the
 * language when we have it */
void test_intl_fallback(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("1,234.5 en-US|fr de en-US|1\342\200\257234,5",
        run("console.log(new Intl.NumberFormat('ja-JP').format(1234.5), new Intl.NumberFormat('ja-JP').resolvedOptions().locale);"
            " console.log(new Intl.NumberFormat('fr').resolvedOptions().locale, new Intl.DateTimeFormat('de').resolvedOptions().locale,"
            " new Intl.Collator('zz').resolvedOptions().locale);"
            " console.log(new Intl.NumberFormat(['xx', 'fr-FR']).format(1234.5))"));
    fresh();
    /* Lot 151: the timeZone option is honoured now (wf_jstz.c, as node);
     * without it the zone is the guest clock's, UTC */
    TEST_ASSERT_EQUAL_STRING("Europe/Paris UTC",
        run("console.log(new Intl.DateTimeFormat('en-US', { timeZone: 'Europe/Paris' }).resolvedOptions().timeZone,"
            " new Intl.DateTimeFormat().resolvedOptions().timeZone)"));
}

/* format and compare are bound once per object and kept by it */
void test_intl_bound(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("true true 1,5|a,b,c",
        run("const nf = new Intl.NumberFormat('de-DE'), c = new Intl.Collator('en'); console.log(nf.format === nf.format,"
            " c.compare === c.compare, [1.5].map(nf.format).join()); console.log(['c', 'a', 'b'].sort(c.compare).join())"));
}

/* formatting in a loop does not grow the arena past the strings kept */
void test_intl_arena(void) {
    uint32_t before;
    fresh();
    before = js_mem_free(&g_vm);
    TEST_ASSERT_EQUAL_STRING("2000",
        run("const nf = new Intl.NumberFormat('fr-FR', { style: 'currency', currency: 'EUR' }), dt = new Intl.DateTimeFormat('de-DE', { dateStyle: 'full' });"
            " let n = 0; for (let i = 0; i < 1000; i++) { if (nf.format(i * 1.25).length > 0) n++; if (dt.format(i * 86400000).length > 0) n++ } console.log(n)"));
    js_gc(&g_vm);
    TEST_ASSERT_TRUE(js_mem_free(&g_vm) + 256u * 1024u > before);
}

int main(void) {
    unity_init();
    RUN_TEST(test_intl_number);
    RUN_TEST(test_intl_plural);
    RUN_TEST(test_intl_list);
    RUN_TEST(test_intl_relative);
    RUN_TEST(test_intl_date);
    RUN_TEST(test_intl_collator);
    RUN_TEST(test_intl_statics);
    RUN_TEST(test_intl_defaults);
    RUN_TEST(test_intl_date_matrix);
    RUN_TEST(test_intl_number_matrix);
    RUN_TEST(test_intl_relative_matrix);
    RUN_TEST(test_intl_fallback);
    RUN_TEST(test_intl_bound);
    RUN_TEST(test_intl_arena);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
