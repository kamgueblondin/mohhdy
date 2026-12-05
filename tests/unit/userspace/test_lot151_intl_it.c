/* Lot 151 (US-031): the it-IT locale of the Intl subset (wf_jsintl.c),
 * on the host, and the numeric date widths and useGrouping fixes found
 * while writing it. The tables compare the console lines joined with '|'
 * with what node v24 (ICU 77) prints for the same source, TZ=UTC:
 * NumberFormat (grouping from five digits, the code for USD and JPY,
 * compact K / Mln / Mld / Bln and the long words with "mille" for one
 * thousand, formatToParts), PluralRules (one / many / other, ordinal
 * many for 8, 11, 80 and 800), ListFormat, RelativeTimeFormat (tra / fa,
 * ieri, domani, l'altro ieri), DateTimeFormat (the four styles and
 * " alle ore ", the component sets, formatToParts, resolvedOptions) and
 * the zone names of the table zones in Italian; then, in the six
 * locales, every numeric / 2-digit month-day-year combination with the
 * widths resolvedOptions() reports, and useGrouping: true ("always"). */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsi.h"

#define ARENA (3u * 1024u * 1024u)
static unsigned char g_mem[ARENA];
static js_vm_t g_vm;
static char g_out[16384];

static void fresh(void) { TEST_ASSERT_EQUAL(0, js_init(&g_vm, g_mem, ARENA)); }

static const char *run(const char *src) {
    int rc, n, i, k = 0;
    const char *log;
    js_log_clear(&g_vm);
    js_set_budget(&g_vm, 40000000u);
    rc = js_eval(&g_vm, src, (int)strlen(src), 0);
    if (rc == JS_OK) {
        js_set_budget(&g_vm, 40000000u);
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

static const acase_t k_it_base[] = {
    { "const L='it-IT'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(JSON.stringify([nf({},12"
      "34567.891),nf({},1234.5),nf({},12345.5),nf({},-0.5),nf({style:'percent'},0.256),nf({style:'currency',currency:'E"
      "UR'},1234.5),nf({style:'currency',currency:'USD'},1234.5),nf({style:'currency',currency:'GBP'},1234.5),nf({style"
      ":'currency',currency:'JPY'},1234.5),nf({style:'currency',currency:'USD',currencyDisplay:'code'},1234.5),nf({styl"
      "e:'currency',currency:'USD',currencyDisplay:'narrowSymbol'},1234.5),nf({notation:'scientific'},12345),nf({notati"
      "on:'engineering'},12345)]));",
      "[\"1.234.567,891\",\"1234,5\",\"12.345,5\",\"-0,5\",\"26%\",\"1234,50\302\240\342\202\254\",\"1234,50\302\240USD"
      "\",\"1234,50\302\240\302\243\",\"1235\302\240JPY\",\"1234,50\302\240USD\",\"1234,50\302\240$\",\"1,235E4\",\"12,"
      "345E3\"]" },
    { "const L='it-IT'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); const cs=[];for(const x of [1234,123"
      "45,123456,1234567,12345678,123456789,1234567890,12345678901,123456789012,1234567890123,12345678901234,1234567890"
      "12345])cs.push(nf({notation:'compact'},x)+' / '+nf({notation:'compact',compactDisplay:'long'},x));console.log(JS"
      "ON.stringify(cs));",
      "[\"1,2K / 1,2 mila\",\"12K / 12 mila\",\"123K / 123 mila\",\"1,2\302\240Mln / 1,2 milioni\",\"12\302\240Mln "
      "/ 12 milioni\",\"123\302\240Mln / 123 milioni\",\"1,2\302\240Mld / 1,2 miliardi\",\"12\302\240Mld / 12 miliardi\""
      ",\"123\302\240Mld / 123 miliardi\",\"1,2\302\240Bln / 1,2 mila miliardi\",\"12\302\240Bln / 12 mila miliardi\",\""
      "123\302\240Bln / 123 mila miliardi\"]" },
    { "const L='it-IT'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(JSON.stringify([1000,100"
      "0000,2000000,1e9,2e9,1e12,2e12].map(x=>nf({notation:'compact',compactDisplay:'long'},x))));",
      "[\"mille\",\"1 milione\",\"2 milioni\",\"1 miliardo\",\"2 miliardi\",\"1 mille miliardi\",\"2 mila miliardi\"]" },
    { "const L='it-IT'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); const pr=new Intl.PluralRules(L),po="
      "new Intl.PluralRules(L,{type:'ordinal'});console.log([0,1,2,5,8,11,1e6,1.5,'1.0'].map(x=>pr.select(x)).join(),[0"
      ",1,2,3,8,11,80,800,1e6].map(x=>po.select(x)).join(), pr.resolvedOptions().pluralCategories.join(), po.resolvedOp"
      "tions().pluralCategories.join());",
      "other,one,other,other,other,other,many,other,one other,other,other,other,many,many,many,many,other one,many,othe"
      "r many,other" },
    { "const L='it-IT'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); for(const t of ['conjunction','disju"
      "nction','unit'])console.log(t,new Intl.ListFormat(L,{type:t}).format(['a','b','c']),new Intl.ListFormat(L,{type:"
      "t}).format(['a','b']));",
      "conjunction a, b e c a e b|disjunction a, b o c a o b|unit a, b e c a e b" },
    { "const L='it-IT'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); const rt=new Intl.RelativeTimeFormat"
      "(L),ra=new Intl.RelativeTimeFormat(L,{numeric:'auto'}); for(const u of ['second','minute','hour','day','week','m"
      "onth','quarter','year'])console.log(u,rt.format(1,u),rt.format(3,u),rt.format(-1,u),rt.format(-3,u),'|',ra.forma"
      "t(0,u),ra.format(1,u),ra.format(-1,u),ra.format(2,u),ra.format(-2,u));",
      "second tra 1 secondo tra 3 secondi 1 secondo fa 3 secondi fa | ora tra 1 secondo 1 secondo fa tra 2 secondi "
      "2 secondi fa|minute tra 1 minuto tra 3 minuti 1 minuto fa 3 minuti fa | questo minuto tra 1 minuto 1 minuto "
      "fa tra 2 minuti 2 minuti fa|hour tra 1 ora tra 3 ore 1 ora fa 3 ore fa | quest\342\200\231ora tra 1 ora "
      "1 ora fa tra 2 ore 2 ore fa|day tra 1 giorno tra 3 giorni 1 giorno fa 3 giorni fa | oggi domani ieri dopodomani "
      "l\342\200\231altro ieri|week tra 1 settimana tra 3 settimane 1 settimana fa 3 settimane fa | questa settimana "
      "settimana prossima settimana scorsa tra 2 settimane 2 settimane fa|month tra 1 mese tra 3 mesi 1 mese fa "
      "3 mesi fa | questo mese mese prossimo mese scorso tra 2 mesi 2 mesi fa|quarter tra 1 trimestre tra 3 trimestri "
      "1 trimestre fa 3 trimestri fa | questo trimestre trimestre prossimo trimestre scorso tra 2 trimestri 2 trimestri"
      " fa|year tra 1 anno tra 3 anni 1 anno fa 3 anni fa | quest\342\200\231anno anno prossimo anno scorso tra "
      "2 anni 2 anni fa" },
    { "const L='it-IT'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); for(const s of ['full','long','mediu"
      "m','short'])console.log(s,df({dateStyle:s}),'|',df({timeStyle:s}),'|',df({dateStyle:s,timeStyle:'short'}));",
      "full luned\303\254 5 gennaio 2026 | 15:04:05 Tempo coordinato universale | luned\303\254 5 gennaio 2026 "
      "alle ore 15:04|long 5 gennaio 2026 | 15:04:05 UTC | 5 gennaio 2026 alle ore 15:04|medium 5 gen 2026 | 15:04:05 "
      "| 5 gen 2026, 15:04|short 05/01/26 | 15:04 | 05/01/26, 15:04" },
    { "const L='it-IT'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(JSON.stringify([df({}),d"
      "f({month:'long'}),df({month:'short'}),df({weekday:'long'}),df({weekday:'short'}),df({year:'numeric',month:'long'"
      "}),df({month:'long',day:'numeric'}),df({month:'short',day:'numeric'}),df({year:'numeric',month:'short',day:'nume"
      "ric'}),df({weekday:'long',year:'numeric',month:'long',day:'numeric'}),df({weekday:'short',month:'short',day:'num"
      "eric'}),df({hour:'numeric'}),df({hour:'2-digit',minute:'2-digit'}),df({hour:'numeric',minute:'2-digit',hour12:tr"
      "ue}),df({year:'numeric',month:'2-digit',day:'2-digit'}),df({month:'numeric',day:'numeric'}),df({year:'numeric',m"
      "onth:'numeric'}),d.toLocaleString(L,{timeZone:'UTC'}),d.toLocaleDateString(L,{timeZone:'UTC'}),d.toLocaleTimeStr"
      "ing(L,{timeZone:'UTC'})]));",
      "[\"05/01/2026\",\"gennaio\",\"gen\",\"luned\303\254\",\"lun\",\"gennaio 2026\",\"5 gennaio\",\"5 gen\",\"5 "
      "gen 2026\",\"luned\303\254 5 gennaio 2026\",\"lun 5 gen\",\"15\",\"15:04\",\"3:04 PM\",\"05/01/2026\",\"05/01\","
      "\"01/2026\",\"05/01/2026, 15:04:05\",\"05/01/2026\",\"15:04:05\"]" },
    { "const L='it-IT'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(JSON.stringify([...Array"
      "(12).keys()].map(m=>new Intl.DateTimeFormat(L,{month:'long',timeZone:'UTC'}).format(Date.UTC(2026,m,1))+'/'+new "
      "Intl.DateTimeFormat(L,{month:'short',timeZone:'UTC'}).format(Date.UTC(2026,m,1)))));",
      "[\"gennaio/gen\",\"febbraio/feb\",\"marzo/mar\",\"aprile/apr\",\"maggio/mag\",\"giugno/giu\",\"luglio/lug\",\"ag"
      "osto/ago\",\"settembre/set\",\"ottobre/ott\",\"novembre/nov\",\"dicembre/dic\"]" },
    { "const L='it-IT'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(JSON.stringify([...Array"
      "(7).keys()].map(k=>new Intl.DateTimeFormat(L,{weekday:'long',timeZone:'UTC'}).format(Date.UTC(2026,0,4+k))+'/'+n"
      "ew Intl.DateTimeFormat(L,{weekday:'short',timeZone:'UTC'}).format(Date.UTC(2026,0,4+k)))));",
      "[\"domenica/dom\",\"luned\303\254/lun\",\"marted\303\254/mar\",\"mercoled\303\254/mer\",\"gioved\303\254/gio\",\""
      "venerd\303\254/ven\",\"sabato/sab\"]" },
    { "const L='it-IT'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(['a','b','A','\303\240',"
      "'z'].sort(new Intl.Collator(L).compare).join());",
      "a,A,\303\240,b,z" },
    { "const L='it-IT'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); for(const tz of ['Europe/Rome','Amer"
      "ica/New_York','UTC','Asia/Tokyo']) for (const n of ['short','long','shortOffset','longOffset']) console.log(tz,n"
      ",new Intl.DateTimeFormat(L,{timeZone:tz,timeZoneName:n}).format(d), '|', new Intl.DateTimeFormat(L,{timeZone:tz,"
      "timeZoneName:n}).format(Date.UTC(2026,6,5)));",
      "Europe/Rome short 05/01/2026, CET | 05/07/2026, CEST|Europe/Rome long 05/01/2026, Ora standard dell\342\200\231E"
      "uropa centrale | 05/07/2026, Ora legale dell\342\200\231Europa centrale|Europe/Rome shortOffset 05/01/2026, "
      "GMT+1 | 05/07/2026, GMT+2|Europe/Rome longOffset 05/01/2026, GMT+01:00 | 05/07/2026, GMT+02:00|America/New_York "
      "short 05/01/2026, GMT-5 | 04/07/2026, GMT-4|America/New_York long 05/01/2026, Ora standard orientale USA "
      "| 04/07/2026, Ora legale orientale USA|America/New_York shortOffset 05/01/2026, GMT-5 | 04/07/2026, GMT-4|Americ"
      "a/New_York longOffset 05/01/2026, GMT-05:00 | 04/07/2026, GMT-04:00|UTC short 05/01/2026, UTC | 05/07/2026, "
      "UTC|UTC long 05/01/2026, Tempo coordinato universale | 05/07/2026, Tempo coordinato universale|UTC shortOffset "
      "05/01/2026, GMT+0 | 05/07/2026, GMT+0|UTC longOffset 05/01/2026, GMT+00:00 | 05/07/2026, GMT+00:00|Asia/Tokyo "
      "short 06/01/2026, GMT+9 | 05/07/2026, GMT+9|Asia/Tokyo long 06/01/2026, Ora standard del Giappone | 05/07/2026, "
      "Ora standard del Giappone|Asia/Tokyo shortOffset 06/01/2026, GMT+9 | 05/07/2026, GMT+9|Asia/Tokyo longOffset "
      "06/01/2026, GMT+09:00 | 05/07/2026, GMT+09:00" },
    { "const L='it-IT'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(new Intl.NumberFormat(L)"
      ".resolvedOptions().locale, new Intl.DateTimeFormat('it').resolvedOptions().locale);",
      "it-IT it" },
    { 0, 0 }
};

static const acase_t k_it_more[] = {
    { "console.log(JSON.stringify(new Intl.NumberFormat('it-IT', { style: 'currency', currency: 'EUR' }).formatToParts("
      "-1234.5)), (1234567.25).toLocaleString('it-IT'), (0.5).toLocaleString('it-IT', { style: 'percent', minimumFracti"
      "onDigits: 1 }))",
      "[{\"type\":\"minusSign\",\"value\":\"-\"},{\"type\":\"integer\",\"value\":\"1234\"},{\"type\":\"decimal\",\"valu"
      "e\":\",\"},{\"type\":\"fraction\",\"value\":\"50\"},{\"type\":\"literal\",\"value\":\"\302\240\"},{\"type\":\"cu"
      "rrency\",\"value\":\"\342\202\254\"}] 1.234.567,25 50,0%" },
    { "console.log(new Intl.NumberFormat('it-IT', { signDisplay: 'always' }).format(5), new Intl.NumberFormat('it-IT', "
      "{ notation: 'compact' }).format(-2500000), new Intl.NumberFormat('it-IT', { maximumSignificantDigits: 2 "
      "}).format(98765), new Intl.NumberFormat('it-IT', { minimumIntegerDigits: 3 }).format(7), new Intl.NumberFormat('"
      "it-IT', { useGrouping: true }).format(1234))",
      "+5 -2,5\302\240Mln 99.000 007 1.234" },
    { "console.log(JSON.stringify(new Intl.DateTimeFormat('it-IT', { timeZone: 'UTC', dateStyle: 'full', timeStyle: "
      "'short' }).formatToParts(Date.UTC(2026, 7, 15, 9, 5))), JSON.stringify(new Intl.DateTimeFormat('it-IT', "
      "{ timeZone: 'Europe/Rome' }).resolvedOptions()))",
      "[{\"type\":\"weekday\",\"value\":\"sabato\"},{\"type\":\"literal\",\"value\":\" \"},{\"type\":\"day\",\"value\":"
      "\"15\"},{\"type\":\"literal\",\"value\":\" \"},{\"type\":\"month\",\"value\":\"agosto\"},{\"type\":\"literal\",\""
      "value\":\" \"},{\"type\":\"year\",\"value\":\"2026\"},{\"type\":\"literal\",\"value\":\" alle ore \"},{\"type\":"
      "\"hour\",\"value\":\"09\"},{\"type\":\"literal\",\"value\":\":\"},{\"type\":\"minute\",\"value\":\"05\"}] "
      "{\"locale\":\"it-IT\",\"calendar\":\"gregory\",\"numberingSystem\":\"latn\",\"timeZone\":\"Europe/Rome\",\"year\""
      ":\"numeric\",\"month\":\"2-digit\",\"day\":\"2-digit\"}" },
    { "const zs = ['Europe/Rome', 'Europe/London', 'Europe/Paris', 'Europe/Berlin', 'America/New_York', 'America/Los_An"
      "geles', 'America/Chicago', 'Asia/Tokyo', 'Asia/Kolkata', 'Indian/Mauritius', 'Australia/Sydney', 'Pacific/Auckla"
      "nd', 'Africa/Douala', 'America/Sao_Paulo', 'UTC', '+05:30', 'Etc/GMT+3']; for (const z of zs) console.log(z, "
      "new Intl.DateTimeFormat('it-IT', { timeZone: z, timeStyle: 'full' }).format(Date.UTC(2026, 0, 15, 12)), "
      "'|', new Intl.DateTimeFormat('it-IT', { timeZone: z, timeStyle: 'long', dateStyle: 'short' }).format(Date.UTC(20"
      "26, 6, 15, 12)))",
      "Europe/Rome 13:00:00 Ora standard dell\342\200\231Europa centrale | 15/07/26, 14:00:00 CEST|Europe/London "
      "12:00:00 Ora del meridiano di Greenwich | 15/07/26, 13:00:00 GMT+1|Europe/Paris 13:00:00 Ora standard dell\342\200"
      "\231Europa centrale | 15/07/26, 14:00:00 CEST|Europe/Berlin 13:00:00 Ora standard dell\342\200\231Europa "
      "centrale | 15/07/26, 14:00:00 CEST|America/New_York 07:00:00 Ora standard orientale USA | 15/07/26, 08:00:00 "
      "GMT-4|America/Los_Angeles 04:00:00 Ora standard del Pacifico USA | 15/07/26, 05:00:00 GMT-7|America/Chicago "
      "06:00:00 Ora standard centrale USA | 15/07/26, 07:00:00 GMT-5|Asia/Tokyo 21:00:00 Ora standard del Giappone "
      "| 15/07/26, 21:00:00 GMT+9|Asia/Kolkata 17:30:00 Ora standard dell\342\200\231India | 15/07/26, 17:30:00 "
      "GMT+5:30|Indian/Mauritius 16:00:00 Ora standard delle Mauritius | 15/07/26, 16:00:00 GMT+4|Australia/Sydney "
      "23:00:00 Ora legale dell\342\200\231Australia orientale | 15/07/26, 22:00:00 GMT+10|Pacific/Auckland 01:00:00 "
      "Ora legale della Nuova Zelanda | 16/07/26, 00:00:00 GMT+12|Africa/Douala 13:00:00 Ora dell\342\200\231Africa "
      "occidentale | 15/07/26, 13:00:00 GMT+1|America/Sao_Paulo 09:00:00 Ora standard di Brasilia | 15/07/26, 09:00:00 "
      "GMT-3|UTC 12:00:00 Tempo coordinato universale | 15/07/26, 12:00:00 UTC|+05:30 17:30:00 GMT+05:30 | 15/07/26, "
      "17:30:00 GMT+5:30|Etc/GMT+3 09:00:00 GMT-03:00 | 15/07/26, 09:00:00 GMT-3" },
    { "const rt = new Intl.RelativeTimeFormat('it-IT'); console.log(JSON.stringify(rt.formatToParts(-3, 'day')), "
      "rt.format(1.5, 'hour'), rt.format(-1000, 'year'), new Intl.RelativeTimeFormat('it', { numeric: 'auto' }).format("
      "-2, 'day'))",
      "[{\"type\":\"integer\",\"value\":\"3\",\"unit\":\"day\"},{\"type\":\"literal\",\"value\":\" giorni fa\"}] "
      "tra 1,5 ore 1000 anni fa l\342\200\231altro ieri" },
    { "console.log(new Intl.ListFormat('it-IT').format(['uno']), new Intl.ListFormat('it-IT', { type: 'disjunction' "
      "}).format(['uno', 'due', 'tre', 'quattro']), JSON.stringify(new Intl.ListFormat('it-IT').formatToParts(['x', "
      "'y'])))",
      "uno uno, due, tre o quattro [{\"type\":\"element\",\"value\":\"x\"},{\"type\":\"literal\",\"value\":\" e "
      "\"},{\"type\":\"element\",\"value\":\"y\"}]" },
    { "console.log(['zucca', '\303\210ra', 'era', 'albero', 'Albero'].sort((a, b) => a.localeCompare(b, 'it-IT')).join("
      "), new Intl.Collator('it-IT', { sensitivity: 'base' }).compare('a', '\303\200'))",
      "albero,Albero,era,\303\210ra,zucca 0" },
    { "const d = new Date(Date.UTC(2026, 11, 25, 23, 30)); console.log(d.toLocaleDateString('it-IT', { timeZone: "
      "'UTC', weekday: 'long', day: 'numeric', month: 'long' }), d.toLocaleTimeString('it-IT', { timeZone: 'Europe/Rome"
      "' }), d.toLocaleString('it-IT', { timeZone: 'America/New_York' }), d.toLocaleDateString('it-IT', { timeZone: "
      "'Asia/Tokyo' }))",
      "venerd\303\254 25 dicembre 00:30:00 25/12/2026, 18:30:00 26/12/2026" },
    { "const pr = new Intl.PluralRules('it-IT'); console.log([3e6, 2000000, 1000001, 0.0, 1, 21].map(x => pr.select(x))"
      ".join(), JSON.stringify(new Intl.PluralRules('it-IT', { type: 'ordinal' }).resolvedOptions().pluralCategories), "
      "Intl.NumberFormat.supportedLocalesOf(['it-IT', 'it']).join())",
      "many,many,other,other,one,other [\"many\",\"other\"] it-IT,it" },
    { 0, 0 }
};

static const acase_t k_it_widths[] = {
    { "for (const l of ['en-US','en-GB','fr-FR','de-DE','es-ES','it-IT']) { const f=o=>new Intl.DateTimeFormat(l,{timeZ"
      "one:'UTC',...o}).format(Date.UTC(2026,0,5)); console.log(JSON.stringify([f({}),f({year:'numeric',month:'numeric'"
      "}),f({month:'numeric',day:'numeric'}),f({month:'numeric'}),f({day:'numeric'}),f({year:'numeric',month:'2-digit'}"
      ")]))}",
      "[\"1/5/2026\",\"1/2026\",\"1/5\",\"1\",\"5\",\"01/2026\"]|[\"05/01/2026\",\"01/2026\",\"05/01\",\"1\",\"5\",\"01"
      "/2026\"]|[\"05/01/2026\",\"01/2026\",\"05/01\",\"1\",\"5\",\"01/2026\"]|[\"5.1.2026\",\"1/2026\",\"5.1.\",\"1\","
      "\"5\",\"01/2026\"]|[\"5/1/2026\",\"1/2026\",\"5/1\",\"1\",\"5\",\"1/2026\"]|[\"05/01/2026\",\"01/2026\",\"05/01\""
      ",\"1\",\"5\",\"01/2026\"]" },
    { "for (const l of ['en-US','en-GB','fr-FR','de-DE','es-ES','it-IT']) { const r=o=>{const x=new Intl.DateTimeFormat"
      "(l,o).resolvedOptions();return [x.year,x.month,x.day].join('/')}; console.log(l, r({}), r({month:'numeric'}), "
      "r({day:'numeric'}), r({year:'numeric',month:'2-digit'}), r({month:'2-digit',day:'numeric'}), r({year:'numeric',m"
      "onth:'numeric',day:'2-digit'}),r({weekday:'short',month:'numeric',day:'numeric'}),r({day:'2-digit'}),r({year:'nu"
      "meric',month:'numeric'}))}",
      "en-US numeric/numeric/numeric /numeric/ //numeric numeric/2-digit/ /2-digit/numeric numeric/numeric/2-digit "
      "/numeric/numeric //2-digit numeric/numeric/|en-GB numeric/2-digit/2-digit /numeric/ //numeric numeric/2-digit/ "
      "/2-digit/numeric numeric/numeric/2-digit /2-digit/2-digit //2-digit numeric/2-digit/|fr-FR numeric/2-digit/2-dig"
      "it /numeric/ //numeric numeric/2-digit/ /2-digit/2-digit numeric/numeric/2-digit /2-digit/2-digit //2-digit "
      "numeric/2-digit/|de-DE numeric/numeric/numeric /numeric/ //numeric numeric/2-digit/ /2-digit/2-digit numeric/num"
      "eric/2-digit /numeric/numeric //2-digit numeric/numeric/|es-ES numeric/numeric/numeric /numeric/ //numeric "
      "numeric/numeric/ /numeric/numeric numeric/numeric/2-digit /numeric/numeric //2-digit numeric/numeric/|it-IT "
      "numeric/2-digit/2-digit /numeric/ //numeric numeric/2-digit/ /2-digit/2-digit numeric/2-digit/2-digit /2-digit/2"
      "-digit //2-digit numeric/2-digit/" },
    { "for (const l of ['en-US','en-GB','fr-FR','de-DE','es-ES','it-IT']) { const f=o=>new Intl.DateTimeFormat(l,{timeZ"
      "one:'UTC',...o}).format(Date.UTC(2026,0,5)); console.log(l, JSON.stringify([f({month:'2-digit',day:'numeric'}),f"
      "({month:'numeric',day:'2-digit'}),f({month:'2-digit',day:'2-digit'}),f({year:'numeric',month:'numeric',day:'2-di"
      "git'}),f({year:'numeric',month:'2-digit',day:'numeric'}),f({year:'numeric',month:'2-digit',day:'2-digit'}),f({ye"
      "ar:'2-digit',month:'numeric',day:'numeric'})]))}",
      "en-US [\"01/5\",\"1/05\",\"01/05\",\"1/05/2026\",\"01/5/2026\",\"01/05/2026\",\"1/5/26\"]|en-GB [\"5/01\",\"05/1"
      "\",\"05/01\",\"05/1/2026\",\"5/01/2026\",\"05/01/2026\",\"05/01/26\"]|fr-FR [\"05/01\",\"05/01\",\"05/01\",\"05/"
      "1/2026\",\"5/01/2026\",\"05/01/2026\",\"05/01/26\"]|de-DE [\"05.01.\",\"05.1.\",\"05.01.\",\"05.1.2026\",\"5.01."
      "2026\",\"05.01.2026\",\"5.1.26\"]|es-ES [\"5/1\",\"5/1\",\"5/1\",\"05/1/2026\",\"5/01/2026\",\"05/01/2026\",\"5/"
      "1/26\"]|it-IT [\"05/01\",\"05/01\",\"05/01\",\"05/01/2026\",\"05/01/2026\",\"05/01/2026\",\"05/01/26\"]" },
    { "const C=['numeric','2-digit']; for (const l of ['en-US','en-GB','fr-FR','de-DE','es-ES','it-IT']) { const "
      "out=[]; for (const y of [undefined,...C]) for (const m of C) for (const d of C) { const o={timeZone:'UTC',month:"
      "m,day:d}; if (y) o.year=y; const f=new Intl.DateTimeFormat(l,o); const r=f.resolvedOptions(); out.push(f.format("
      "Date.UTC(2026,0,5))+'='+r.month+','+r.day); } console.log(l, out.join(' ')) }",
      "en-US 1/5=numeric,numeric 1/05=numeric,2-digit 01/5=2-digit,numeric 01/05=2-digit,2-digit 1/5/2026=numeric,numer"
      "ic 1/05/2026=numeric,2-digit 01/5/2026=2-digit,numeric 01/05/2026=2-digit,2-digit 1/5/26=numeric,numeric "
      "1/05/26=numeric,2-digit 01/5/26=2-digit,numeric 01/05/26=2-digit,2-digit|en-GB 05/01=2-digit,2-digit 05/1=numeri"
      "c,2-digit 5/01=2-digit,numeric 05/01=2-digit,2-digit 05/01/2026=2-digit,2-digit 05/1/2026=numeric,2-digit "
      "5/01/2026=2-digit,numeric 05/01/2026=2-digit,2-digit 05/01/26=2-digit,2-digit 05/1/26=numeric,2-digit 5/01/26=2-"
      "digit,numeric 05/01/26=2-digit,2-digit|fr-FR 05/01=2-digit,2-digit 05/01=2-digit,2-digit 05/01=2-digit,2-digit "
      "05/01=2-digit,2-digit 05/01/2026=2-digit,2-digit 05/1/2026=numeric,2-digit 5/01/2026=2-digit,numeric 05/01/2026="
      "2-digit,2-digit 05/01/26=2-digit,2-digit 05/1/26=numeric,2-digit 5/01/26=2-digit,numeric 05/01/26=2-digit,2-digi"
      "t|de-DE 5.1.=numeric,numeric 05.1.=numeric,2-digit 05.01.=2-digit,2-digit 05.01.=2-digit,2-digit 5.1.2026=numeri"
      "c,numeric 05.1.2026=numeric,2-digit 5.01.2026=2-digit,numeric 05.01.2026=2-digit,2-digit 5.1.26=numeric,numeric "
      "05.1.26=numeric,2-digit 5.01.26=2-digit,numeric 05.01.26=2-digit,2-digit|es-ES 5/1=numeric,numeric 5/1=numeric,n"
      "umeric 5/1=numeric,numeric 5/1=numeric,numeric 5/1/2026=numeric,numeric 05/1/2026=numeric,2-digit 5/01/2026=2-di"
      "git,numeric 05/01/2026=2-digit,2-digit 5/1/26=numeric,numeric 05/1/26=numeric,2-digit 5/01/26=2-digit,numeric "
      "05/01/26=2-digit,2-digit|it-IT 05/01=2-digit,2-digit 05/01=2-digit,2-digit 05/01=2-digit,2-digit 05/01=2-digit,2"
      "-digit 05/01/2026=2-digit,2-digit 05/01/2026=2-digit,2-digit 05/01/2026=2-digit,2-digit 05/01/2026=2-digit,2-dig"
      "it 05/01/26=2-digit,2-digit 05/1/26=numeric,2-digit 5/01/26=2-digit,numeric 05/01/26=2-digit,2-digit" },
    { "for (const l of ['en-US','de-DE','es-ES','it-IT','fr-FR']) console.log(l, new Intl.NumberFormat(l, { useGrouping"
      ": true }).format(1234), new Intl.NumberFormat(l, { useGrouping: true }).resolvedOptions().useGrouping, new "
      "Intl.NumberFormat(l, { useGrouping: 'min2' }).format(1234), new Intl.NumberFormat(l).format(1234))",
      "en-US 1,234 always 1234 1,234|de-DE 1.234 always 1234 1.234|es-ES 1.234 always 1234 1234|it-IT 1.234 always "
      "1234 1234|fr-FR 1\342\200\257234 always 1234 1\342\200\257234" },
    { 0, 0 }
};

static const acase_t k_it_zones[] = {
    { "const a = Date.UTC(2026, 0, 15, 12), b = Date.UTC(2026, 6, 15, 12); for (const z of ['UTC', 'Africa/Abidjan', "
      "'Africa/Accra', 'Africa/Dakar', 'Africa/Algiers', 'Africa/Lagos', 'Africa/Douala', 'Africa/Kinshasa', 'Africa/Tu"
      "nis', 'Africa/Johannesburg', 'Africa/Maputo', 'Africa/Nairobi', 'Africa/Addis_Ababa', 'America/New_York', "
      "'America/Chicago', 'America/Denver', 'America/Los_Angeles', 'America/Anchorage', 'America/Phoenix', 'America/Tor"
      "onto']) console.log(z, new Intl.DateTimeFormat('it-IT', { timeZone: z, timeZoneName: 'short' }).format(a), "
      "new Intl.DateTimeFormat('it-IT', { timeZone: z, timeZoneName: 'short' }).format(b), '|', new Intl.DateTimeFormat"
      "('it-IT', { timeZone: z, timeZoneName: 'long' }).format(a), '|', new Intl.DateTimeFormat('it-IT', { timeZone: "
      "z, timeZoneName: 'long' }).format(b))",
      "UTC 15/01/2026, UTC 15/07/2026, UTC | 15/01/2026, Tempo coordinato universale | 15/07/2026, Tempo coordinato "
      "universale|Africa/Abidjan 15/01/2026, GMT+0 15/07/2026, GMT+0 | 15/01/2026, Ora del meridiano di Greenwich "
      "| 15/07/2026, Ora del meridiano di Greenwich|Africa/Accra 15/01/2026, GMT+0 15/07/2026, GMT+0 | 15/01/2026, "
      "Ora del meridiano di Greenwich | 15/07/2026, Ora del meridiano di Greenwich|Africa/Dakar 15/01/2026, GMT+0 "
      "15/07/2026, GMT+0 | 15/01/2026, Ora del meridiano di Greenwich | 15/07/2026, Ora del meridiano di Greenwich|Afri"
      "ca/Algiers 15/01/2026, CET 15/07/2026, CET | 15/01/2026, Ora standard dell\342\200\231Europa centrale | "
      "15/07/2026, Ora standard dell\342\200\231Europa centrale|Africa/Lagos 15/01/2026, GMT+1 15/07/2026, GMT+1 "
      "| 15/01/2026, Ora dell\342\200\231Africa occidentale | 15/07/2026, Ora dell\342\200\231Africa occidentale|Africa"
      "/Douala 15/01/2026, GMT+1 15/07/2026, GMT+1 | 15/01/2026, Ora dell\342\200\231Africa occidentale | 15/07/2026, "
      "Ora dell\342\200\231Africa occidentale|Africa/Kinshasa 15/01/2026, GMT+1 15/07/2026, GMT+1 | 15/01/2026, "
      "Ora dell\342\200\231Africa occidentale | 15/07/2026, Ora dell\342\200\231Africa occidentale|Africa/Tunis "
      "15/01/2026, CET 15/07/2026, CET | 15/01/2026, Ora standard dell\342\200\231Europa centrale | 15/07/2026, "
      "Ora standard dell\342\200\231Europa centrale|Africa/Johannesburg 15/01/2026, GMT+2 15/07/2026, GMT+2 | 15/01/202"
      "6, Ora dell\342\200\231Africa meridionale | 15/07/2026, Ora dell\342\200\231Africa meridionale|Africa/Maputo "
      "15/01/2026, GMT+2 15/07/2026, GMT+2 | 15/01/2026, Ora dell\342\200\231Africa centrale | 15/07/2026, Ora "
      "dell\342\200\231Africa centrale|Africa/Nairobi 15/01/2026, GMT+3 15/07/2026, GMT+3 | 15/01/2026, Ora dell\342\200"
      "\231Africa orientale | 15/07/2026, Ora dell\342\200\231Africa orientale|Africa/Addis_Ababa 15/01/2026, GMT+3 "
      "15/07/2026, GMT+3 | 15/01/2026, Ora dell\342\200\231Africa orientale | 15/07/2026, Ora dell\342\200\231Africa "
      "orientale|America/New_York 15/01/2026, GMT-5 15/07/2026, GMT-4 | 15/01/2026, Ora standard orientale USA "
      "| 15/07/2026, Ora legale orientale USA|America/Chicago 15/01/2026, GMT-6 15/07/2026, GMT-5 | 15/01/2026, "
      "Ora standard centrale USA | 15/07/2026, Ora legale centrale USA|America/Denver 15/01/2026, GMT-7 15/07/2026, "
      "GMT-6 | 15/01/2026, Ora standard Montagne Rocciose USA | 15/07/2026, Ora legale Montagne Rocciose USA|America/Lo"
      "s_Angeles 15/01/2026, GMT-8 15/07/2026, GMT-7 | 15/01/2026, Ora standard del Pacifico USA | 15/07/2026, "
      "Ora legale del Pacifico USA|America/Anchorage 15/01/2026, GMT-9 15/07/2026, GMT-8 | 15/01/2026, Ora standard "
      "dell\342\200\231Alaska | 15/07/2026, Ora legale dell\342\200\231Alaska|America/Phoenix 15/01/2026, GMT-7 "
      "15/07/2026, GMT-7 | 15/01/2026, Ora standard Montagne Rocciose USA | 15/07/2026, Ora standard Montagne Rocciose "
      "USA|America/Toronto 15/01/2026, GMT-5 15/07/2026, GMT-4 | 15/01/2026, Ora standard orientale USA | 15/07/2026, "
      "Ora legale orientale USA" },
    { "const a = Date.UTC(2026, 0, 15, 12), b = Date.UTC(2026, 6, 15, 12); for (const z of ['America/Vancouver', "
      "'America/Halifax', 'America/Mexico_City', 'America/Bogota', 'America/Lima', 'America/Sao_Paulo', 'America/Argent"
      "ina/Buenos_Aires', 'America/Caracas', 'Pacific/Honolulu', 'Asia/Dubai', 'Asia/Kolkata', 'Asia/Kathmandu', "
      "'Asia/Dhaka', 'Asia/Bangkok', 'Asia/Jakarta', 'Asia/Ho_Chi_Minh', 'Asia/Shanghai', 'Asia/Hong_Kong', 'Asia/Singa"
      "pore', 'Asia/Manila']) console.log(z, new Intl.DateTimeFormat('it-IT', { timeZone: z, timeZoneName: 'short' "
      "}).format(a), new Intl.DateTimeFormat('it-IT', { timeZone: z, timeZoneName: 'short' }).format(b), '|', new "
      "Intl.DateTimeFormat('it-IT', { timeZone: z, timeZoneName: 'long' }).format(a), '|', new Intl.DateTimeFormat('it-"
      "IT', { timeZone: z, timeZoneName: 'long' }).format(b))",
      "America/Vancouver 15/01/2026, GMT-8 15/07/2026, GMT-7 | 15/01/2026, Ora standard del Pacifico USA | 15/07/2026, "
      "Ora legale del Pacifico USA|America/Halifax 15/01/2026, GMT-4 15/07/2026, GMT-3 | 15/01/2026, Ora standard "
      "dell\342\200\231Atlantico | 15/07/2026, Ora legale dell\342\200\231Atlantico|America/Mexico_City 15/01/2026, "
      "GMT-6 15/07/2026, GMT-6 | 15/01/2026, Ora standard centrale USA | 15/07/2026, Ora standard centrale USA|America/"
      "Bogota 15/01/2026, GMT-5 15/07/2026, GMT-5 | 15/01/2026, Ora standard della Colombia | 15/07/2026, Ora standard "
      "della Colombia|America/Lima 15/01/2026, GMT-5 15/07/2026, GMT-5 | 15/01/2026, Ora standard del Per\303\271 "
      "| 15/07/2026, Ora standard del Per\303\271|America/Sao_Paulo 15/01/2026, GMT-3 15/07/2026, GMT-3 | 15/01/2026, "
      "Ora standard di Brasilia | 15/07/2026, Ora standard di Brasilia|America/Argentina/Buenos_Aires 15/01/2026, "
      "GMT-3 15/07/2026, GMT-3 | 15/01/2026, Ora standard dell\342\200\231Argentina | 15/07/2026, Ora standard "
      "dell\342\200\231Argentina|America/Caracas 15/01/2026, GMT-4 15/07/2026, GMT-4 | 15/01/2026, Ora del Venezuela "
      "| 15/07/2026, Ora del Venezuela|Pacific/Honolulu 15/01/2026, GMT-10 15/07/2026, GMT-10 | 15/01/2026, Ora "
      "standard delle Isole Hawaii-Aleutine | 15/07/2026, Ora standard delle Isole Hawaii-Aleutine|Asia/Dubai 15/01/202"
      "6, GMT+4 15/07/2026, GMT+4 | 15/01/2026, Ora del Golfo | 15/07/2026, Ora del Golfo|Asia/Kolkata 15/01/2026, "
      "GMT+5:30 15/07/2026, GMT+5:30 | 15/01/2026, Ora standard dell\342\200\231India | 15/07/2026, Ora standard "
      "dell\342\200\231India|Asia/Kathmandu 15/01/2026, GMT+5:45 15/07/2026, GMT+5:45 | 15/01/2026, Ora del Nepal "
      "| 15/07/2026, Ora del Nepal|Asia/Dhaka 15/01/2026, GMT+6 15/07/2026, GMT+6 | 15/01/2026, Ora standard del "
      "Bangladesh | 15/07/2026, Ora standard del Bangladesh|Asia/Bangkok 15/01/2026, GMT+7 15/07/2026, GMT+7 | "
      "15/01/2026, Ora dell\342\200\231Indocina | 15/07/2026, Ora dell\342\200\231Indocina|Asia/Jakarta 15/01/2026, "
      "GMT+7 15/07/2026, GMT+7 | 15/01/2026, Ora dell\342\200\231Indonesia occidentale | 15/07/2026, Ora dell\342\200\231"
      "Indonesia occidentale|Asia/Ho_Chi_Minh 15/01/2026, GMT+7 15/07/2026, GMT+7 | 15/01/2026, Ora dell\342\200\231Ind"
      "ocina | 15/07/2026, Ora dell\342\200\231Indocina|Asia/Shanghai 15/01/2026, GMT+8 15/07/2026, GMT+8 | 15/01/2026,"
      " Ora standard della Cina | 15/07/2026, Ora standard della Cina|Asia/Hong_Kong 15/01/2026, GMT+8 15/07/2026, "
      "GMT+8 | 15/01/2026, Ora standard di Hong Kong | 15/07/2026, Ora standard di Hong Kong|Asia/Singapore 15/01/2026,"
      " GMT+8 15/07/2026, GMT+8 | 15/01/2026, Ora di Singapore | 15/07/2026, Ora di Singapore|Asia/Manila 15/01/2026, "
      "GMT+8 15/07/2026, GMT+8 | 15/01/2026, Ora standard delle Filippine | 15/07/2026, Ora standard delle Filippine" },
    { "const a = Date.UTC(2026, 0, 15, 12), b = Date.UTC(2026, 6, 15, 12); for (const z of ['Asia/Taipei', 'Asia/Kuala_"
      "Lumpur', 'Asia/Seoul', 'Asia/Tokyo', 'Asia/Karachi', 'Asia/Tehran', 'Asia/Riyadh', 'Europe/London', 'Europe/Dubl"
      "in', 'Europe/Lisbon', 'Europe/Paris', 'Europe/Berlin', 'Europe/Madrid', 'Europe/Rome', 'Europe/Amsterdam', "
      "'Europe/Brussels', 'Europe/Vienna', 'Europe/Zurich', 'Europe/Stockholm', 'Europe/Oslo']) console.log(z, "
      "new Intl.DateTimeFormat('it-IT', { timeZone: z, timeZoneName: 'short' }).format(a), new Intl.DateTimeFormat('it-"
      "IT', { timeZone: z, timeZoneName: 'short' }).format(b), '|', new Intl.DateTimeFormat('it-IT', { timeZone: "
      "z, timeZoneName: 'long' }).format(a), '|', new Intl.DateTimeFormat('it-IT', { timeZone: z, timeZoneName: "
      "'long' }).format(b))",
      "Asia/Taipei 15/01/2026, GMT+8 15/07/2026, GMT+8 | 15/01/2026, Ora standard di Taipei | 15/07/2026, Ora standard "
      "di Taipei|Asia/Kuala_Lumpur 15/01/2026, GMT+8 15/07/2026, GMT+8 | 15/01/2026, Ora della Malesia | 15/07/2026, "
      "Ora della Malesia|Asia/Seoul 15/01/2026, GMT+9 15/07/2026, GMT+9 | 15/01/2026, Ora standard coreana | 15/07/2026"
      ", Ora standard coreana|Asia/Tokyo 15/01/2026, GMT+9 15/07/2026, GMT+9 | 15/01/2026, Ora standard del Giappone "
      "| 15/07/2026, Ora standard del Giappone|Asia/Karachi 15/01/2026, GMT+5 15/07/2026, GMT+5 | 15/01/2026, Ora "
      "standard del Pakistan | 15/07/2026, Ora standard del Pakistan|Asia/Tehran 15/01/2026, GMT+3:30 15/07/2026, "
      "GMT+3:30 | 15/01/2026, Ora standard dell\342\200\231Iran | 15/07/2026, Ora standard dell\342\200\231Iran|Asia/Ri"
      "yadh 15/01/2026, GMT+3 15/07/2026, GMT+3 | 15/01/2026, Ora standard araba | 15/07/2026, Ora standard araba|Europ"
      "e/London 15/01/2026, GMT+0 15/07/2026, GMT+1 | 15/01/2026, Ora del meridiano di Greenwich | 15/07/2026, "
      "Ora legale del Regno Unito|Europe/Dublin 15/01/2026, GMT+0 15/07/2026, GMT+1 | 15/01/2026, Ora del meridiano "
      "di Greenwich | 15/07/2026, Ora legale dell\342\200\231Irlanda|Europe/Lisbon 15/01/2026, WET 15/07/2026, "
      "WEST | 15/01/2026, Ora standard dell\342\200\231Europa occidentale | 15/07/2026, Ora legale dell\342\200\231Euro"
      "pa occidentale|Europe/Paris 15/01/2026, CET 15/07/2026, CEST | 15/01/2026, Ora standard dell\342\200\231Europa "
      "centrale | 15/07/2026, Ora legale dell\342\200\231Europa centrale|Europe/Berlin 15/01/2026, CET 15/07/2026, "
      "CEST | 15/01/2026, Ora standard dell\342\200\231Europa centrale | 15/07/2026, Ora legale dell\342\200\231Europa "
      "centrale|Europe/Madrid 15/01/2026, CET 15/07/2026, CEST | 15/01/2026, Ora standard dell\342\200\231Europa "
      "centrale | 15/07/2026, Ora legale dell\342\200\231Europa centrale|Europe/Rome 15/01/2026, CET 15/07/2026, "
      "CEST | 15/01/2026, Ora standard dell\342\200\231Europa centrale | 15/07/2026, Ora legale dell\342\200\231Europa "
      "centrale|Europe/Amsterdam 15/01/2026, CET 15/07/2026, CEST | 15/01/2026, Ora standard dell\342\200\231Europa "
      "centrale | 15/07/2026, Ora legale dell\342\200\231Europa centrale|Europe/Brussels 15/01/2026, CET 15/07/2026, "
      "CEST | 15/01/2026, Ora standard dell\342\200\231Europa centrale | 15/07/2026, Ora legale dell\342\200\231Europa "
      "centrale|Europe/Vienna 15/01/2026, CET 15/07/2026, CEST | 15/01/2026, Ora standard dell\342\200\231Europa "
      "centrale | 15/07/2026, Ora legale dell\342\200\231Europa centrale|Europe/Zurich 15/01/2026, CET 15/07/2026, "
      "CEST | 15/01/2026, Ora standard dell\342\200\231Europa centrale | 15/07/2026, Ora legale dell\342\200\231Europa "
      "centrale|Europe/Stockholm 15/01/2026, CET 15/07/2026, CEST | 15/01/2026, Ora standard dell\342\200\231Europa "
      "centrale | 15/07/2026, Ora legale dell\342\200\231Europa centrale|Europe/Oslo 15/01/2026, CET 15/07/2026, "
      "CEST | 15/01/2026, Ora standard dell\342\200\231Europa centrale | 15/07/2026, Ora legale dell\342\200\231Europa "
      "centrale" },
    { "const a = Date.UTC(2026, 0, 15, 12), b = Date.UTC(2026, 6, 15, 12); for (const z of ['Europe/Copenhagen', "
      "'Europe/Warsaw', 'Europe/Prague', 'Europe/Budapest', 'Europe/Athens', 'Europe/Helsinki', 'Europe/Kyiv', "
      "'Europe/Bucharest', 'Europe/Istanbul', 'Europe/Moscow', 'Australia/Sydney', 'Australia/Melbourne', 'Australia/Br"
      "isbane', 'Australia/Adelaide', 'Australia/Perth', 'Australia/Darwin', 'Pacific/Auckland', 'Indian/Mauritius', "
      "'Indian/Reunion', 'Indian/Maldives']) console.log(z, new Intl.DateTimeFormat('it-IT', { timeZone: z, timeZoneNam"
      "e: 'short' }).format(a), new Intl.DateTimeFormat('it-IT', { timeZone: z, timeZoneName: 'short' }).format(b), "
      "'|', new Intl.DateTimeFormat('it-IT', { timeZone: z, timeZoneName: 'long' }).format(a), '|', new Intl.DateTimeFo"
      "rmat('it-IT', { timeZone: z, timeZoneName: 'long' }).format(b))",
      "Europe/Copenhagen 15/01/2026, CET 15/07/2026, CEST | 15/01/2026, Ora standard dell\342\200\231Europa centrale "
      "| 15/07/2026, Ora legale dell\342\200\231Europa centrale|Europe/Warsaw 15/01/2026, CET 15/07/2026, CEST "
      "| 15/01/2026, Ora standard dell\342\200\231Europa centrale | 15/07/2026, Ora legale dell\342\200\231Europa "
      "centrale|Europe/Prague 15/01/2026, CET 15/07/2026, CEST | 15/01/2026, Ora standard dell\342\200\231Europa "
      "centrale | 15/07/2026, Ora legale dell\342\200\231Europa centrale|Europe/Budapest 15/01/2026, CET 15/07/2026, "
      "CEST | 15/01/2026, Ora standard dell\342\200\231Europa centrale | 15/07/2026, Ora legale dell\342\200\231Europa "
      "centrale|Europe/Athens 15/01/2026, EET 15/07/2026, EEST | 15/01/2026, Ora standard dell\342\200\231Europa "
      "orientale | 15/07/2026, Ora legale dell\342\200\231Europa orientale|Europe/Helsinki 15/01/2026, EET 15/07/2026, "
      "EEST | 15/01/2026, Ora standard dell\342\200\231Europa orientale | 15/07/2026, Ora legale dell\342\200\231Europa"
      " orientale|Europe/Kyiv 15/01/2026, EET 15/07/2026, EEST | 15/01/2026, Ora standard dell\342\200\231Europa "
      "orientale | 15/07/2026, Ora legale dell\342\200\231Europa orientale|Europe/Bucharest 15/01/2026, EET 15/07/2026,"
      " EEST | 15/01/2026, Ora standard dell\342\200\231Europa orientale | 15/07/2026, Ora legale dell\342\200\231Europ"
      "a orientale|Europe/Istanbul 15/01/2026, GMT+3 15/07/2026, GMT+3 | 15/01/2026, GMT+03:00 | 15/07/2026, GMT+03:00|"
      "Europe/Moscow 15/01/2026, GMT+3 15/07/2026, GMT+3 | 15/01/2026, Ora standard di Mosca | 15/07/2026, Ora "
      "standard di Mosca|Australia/Sydney 15/01/2026, GMT+11 15/07/2026, GMT+10 | 15/01/2026, Ora legale dell\342\200\231"
      "Australia orientale | 15/07/2026, Ora standard dell\342\200\231Australia orientale|Australia/Melbourne 15/01/202"
      "6, GMT+11 15/07/2026, GMT+10 | 15/01/2026, Ora legale dell\342\200\231Australia orientale | 15/07/2026, "
      "Ora standard dell\342\200\231Australia orientale|Australia/Brisbane 15/01/2026, GMT+10 15/07/2026, GMT+10 "
      "| 15/01/2026, Ora standard dell\342\200\231Australia orientale | 15/07/2026, Ora standard dell\342\200\231Austra"
      "lia orientale|Australia/Adelaide 15/01/2026, GMT+10:30 15/07/2026, GMT+9:30 | 15/01/2026, Ora legale dell\342\200"
      "\231Australia centrale | 15/07/2026, Ora standard dell\342\200\231Australia centrale|Australia/Perth 15/01/2026,"
      " GMT+8 15/07/2026, GMT+8 | 15/01/2026, Ora standard dell\342\200\231Australia occidentale | 15/07/2026, "
      "Ora standard dell\342\200\231Australia occidentale|Australia/Darwin 15/01/2026, GMT+9:30 15/07/2026, GMT+9:30 "
      "| 15/01/2026, Ora standard dell\342\200\231Australia centrale | 15/07/2026, Ora standard dell\342\200\231Austral"
      "ia centrale|Pacific/Auckland 16/01/2026, GMT+13 16/07/2026, GMT+12 | 16/01/2026, Ora legale della Nuova "
      "Zelanda | 16/07/2026, Ora standard della Nuova Zelanda|Indian/Mauritius 15/01/2026, GMT+4 15/07/2026, GMT+4 "
      "| 15/01/2026, Ora standard delle Mauritius | 15/07/2026, Ora standard delle Mauritius|Indian/Reunion 15/01/2026,"
      " GMT+4 15/07/2026, GMT+4 | 15/01/2026, Ora di Riunione | 15/07/2026, Ora di Riunione|Indian/Maldives 15/01/2026,"
      " GMT+5 15/07/2026, GMT+5 | 15/01/2026, Ora delle Maldive | 15/07/2026, Ora delle Maldive" },
    { "const a = Date.UTC(2026, 0, 15, 12), b = Date.UTC(2026, 6, 15, 12); for (const z of ['Atlantic/Reykjavik', "
      "'Atlantic/Azores']) console.log(z, new Intl.DateTimeFormat('it-IT', { timeZone: z, timeZoneName: 'short' "
      "}).format(a), new Intl.DateTimeFormat('it-IT', { timeZone: z, timeZoneName: 'short' }).format(b), '|', new "
      "Intl.DateTimeFormat('it-IT', { timeZone: z, timeZoneName: 'long' }).format(a), '|', new Intl.DateTimeFormat('it-"
      "IT', { timeZone: z, timeZoneName: 'long' }).format(b))",
      "Atlantic/Reykjavik 15/01/2026, GMT+0 15/07/2026, GMT+0 | 15/01/2026, Ora del meridiano di Greenwich | 15/07/2026"
      ", Ora del meridiano di Greenwich|Atlantic/Azores 15/01/2026, GMT-1 15/07/2026, GMT+0 | 15/01/2026, Ora standard "
      "delle Azzorre | 15/07/2026, Ora legale delle Azzorre" },
    { 0, 0 }
};


static void test_it_base(void) { run_cases(k_it_base); }
static void test_it_more(void) { run_cases(k_it_more); }
static void test_numeric_widths(void) { run_cases(k_it_widths); }
static void test_it_zones(void) { run_cases(k_it_zones); }

/* it-IT resolves to itself; a region the data is not for keeps the
 * language only (the guest has no it-CH data; node says it-CH) */
static void test_it_resolution(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("it-IT it it", run("console.log(new Intl.NumberFormat('it-IT').resolvedOptions().locale, "
        "new Intl.DateTimeFormat('it').resolvedOptions().locale, new Intl.Collator('it-CH').resolvedOptions().locale)"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_it_base);
    RUN_TEST(test_it_more);
    RUN_TEST(test_numeric_widths);
    RUN_TEST(test_it_zones);
    RUN_TEST(test_it_resolution);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
