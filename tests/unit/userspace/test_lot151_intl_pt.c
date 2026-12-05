/* Lot 151 (US-031): the pt-BR locale of the Intl subset (wf_jsintl.c),
 * on the host. The tables compare the console lines joined with '|'
 * with what node v24 (ICU 77) prints for the same source, TZ=UTC:
 * NumberFormat (the currency before the number with a no-break space,
 * R$ for BRL in every locale that has the symbol, compact mil / mi / bi
 * / tri and milhao / milhoes), PluralRules (one for an integer part 0
 * or 1, many for a multiple of a million; no ordinal categories but
 * other), ListFormat (e / ou), RelativeTimeFormat (em / ha, ontem,
 * amanha, anteontem), DateTimeFormat (the four styles, " de " between
 * day, month and year, " as " before the time, the component sets,
 * formatToParts, resolvedOptions), the numeric date widths in seven
 * locales, and the zone names of the table zones in Portuguese. */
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

static const acase_t k_pt_base[] = {
    { "const L='pt-BR'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(JSON.stringify([nf({},12"
      "34567.891),nf({},1234.5),nf({},12345.5),nf({},-0.5),nf({style:'percent'},0.256),nf({style:'currency',currency:'E"
      "UR'},1234.5),nf({style:'currency',currency:'USD'},1234.5),nf({style:'currency',currency:'GBP'},1234.5),nf({style"
      ":'currency',currency:'JPY'},1234.5),nf({style:'currency',currency:'USD',currencyDisplay:'code'},1234.5),nf({styl"
      "e:'currency',currency:'USD',currencyDisplay:'narrowSymbol'},1234.5),nf({notation:'scientific'},12345),nf({notati"
      "on:'engineering'},12345)]));",
      "[\"1.234.567,891\",\"1.234,5\",\"12.345,5\",\"-0,5\",\"26%\",\"\342\202\254\302\2401.234,50\",\"US$\302\2401.234"
      ",50\",\"\302\243\302\2401.234,50\",\"JP\302\245\302\2401.235\",\"USD\302\2401.234,50\",\"$\302\2401.234,50\",\"1"
      ",235E4\",\"12,345E3\"]" },
    { "const L='pt-BR'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); const cs=[];for(const x of [1234,123"
      "45,123456,1234567,12345678,123456789,1234567890,12345678901,123456789012,1234567890123,12345678901234,1234567890"
      "12345])cs.push(nf({notation:'compact'},x)+' / '+nf({notation:'compact',compactDisplay:'long'},x));console.log(JS"
      "ON.stringify(cs));",
      "[\"1,2\302\240mil / 1,2 mil\",\"12\302\240mil / 12 mil\",\"123\302\240mil / 123 mil\",\"1,2\302\240mi / "
      "1,2 milh\303\243o\",\"12\302\240mi / 12 milh\303\265es\",\"123\302\240mi / 123 milh\303\265es\",\"1,2\302\240bi "
      "/ 1,2 bilh\303\243o\",\"12\302\240bi / 12 bilh\303\265es\",\"123\302\240bi / 123 bilh\303\265es\",\"1,2\302\240t"
      "ri / 1,2 trilh\303\243o\",\"12\302\240tri / 12 trilh\303\265es\",\"123\302\240tri / 123 trilh\303\265es\"]" },
    { "const L='pt-BR'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(JSON.stringify([1000,100"
      "0000,2000000,1e9,2e9,1e12,2e12].map(x=>nf({notation:'compact',compactDisplay:'long'},x))));",
      "[\"1 mil\",\"1 milh\303\243o\",\"2 milh\303\265es\",\"1 bilh\303\243o\",\"2 bilh\303\265es\",\"1 trilh\303\243o\""
      ",\"2 trilh\303\265es\"]" },
    { "const L='pt-BR'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); const pr=new Intl.PluralRules(L),po="
      "new Intl.PluralRules(L,{type:'ordinal'});console.log([0,1,2,5,8,11,1e6,1.5,'1.0'].map(x=>pr.select(x)).join(),[0"
      ",1,2,3,8,11,80,800,1e6].map(x=>po.select(x)).join(), pr.resolvedOptions().pluralCategories.join(), po.resolvedOp"
      "tions().pluralCategories.join());",
      "one,one,other,other,other,other,many,one,one other,other,other,other,other,other,other,other,other one,many,othe"
      "r other" },
    { "const L='pt-BR'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); for(const t of ['conjunction','disju"
      "nction','unit'])console.log(t,new Intl.ListFormat(L,{type:t}).format(['a','b','c']),new Intl.ListFormat(L,{type:"
      "t}).format(['a','b']));",
      "conjunction a, b e c a e b|disjunction a, b ou c a ou b|unit a, b e c a e b" },
    { "const L='pt-BR'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); const rt=new Intl.RelativeTimeFormat"
      "(L),ra=new Intl.RelativeTimeFormat(L,{numeric:'auto'}); for(const u of ['second','minute','hour','day','week','m"
      "onth','quarter','year'])console.log(u,rt.format(1,u),rt.format(3,u),rt.format(-1,u),rt.format(-3,u),'|',ra.forma"
      "t(0,u),ra.format(1,u),ra.format(-1,u),ra.format(2,u),ra.format(-2,u));",
      "second em 1 segundo em 3 segundos h\303\241 1 segundo h\303\241 3 segundos | agora em 1 segundo h\303\241 "
      "1 segundo em 2 segundos h\303\241 2 segundos|minute em 1 minuto em 3 minutos h\303\241 1 minuto h\303\241 "
      "3 minutos | este minuto em 1 minuto h\303\241 1 minuto em 2 minutos h\303\241 2 minutos|hour em 1 hora em "
      "3 horas h\303\241 1 hora h\303\241 3 horas | esta hora em 1 hora h\303\241 1 hora em 2 horas h\303\241 2 "
      "horas|day em 1 dia em 3 dias h\303\241 1 dia h\303\241 3 dias | hoje amanh\303\243 ontem depois de amanh\303\243"
      " anteontem|week em 1 semana em 3 semanas h\303\241 1 semana h\303\241 3 semanas | esta semana pr\303\263xima "
      "semana semana passada em 2 semanas h\303\241 2 semanas|month em 1 m\303\252s em 3 meses h\303\241 1 m\303\252s "
      "h\303\241 3 meses | este m\303\252s pr\303\263ximo m\303\252s m\303\252s passado em 2 meses h\303\241 2 "
      "meses|quarter em 1 trimestre em 3 trimestres h\303\241 1 trimestre h\303\241 3 trimestres | este trimestre "
      "pr\303\263ximo trimestre \303\272ltimo trimestre em 2 trimestres h\303\241 2 trimestres|year em 1 ano em "
      "3 anos h\303\241 1 ano h\303\241 3 anos | este ano pr\303\263ximo ano ano passado em 2 anos h\303\241 2 "
      "anos" },
    { "const L='pt-BR'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); for(const s of ['full','long','mediu"
      "m','short'])console.log(s,df({dateStyle:s}),'|',df({timeStyle:s}),'|',df({dateStyle:s,timeStyle:'short'}));",
      "full segunda-feira, 5 de janeiro de 2026 | 15:04:05 Hor\303\241rio Universal Coordenado | segunda-feira, "
      "5 de janeiro de 2026 \303\240s 15:04|long 5 de janeiro de 2026 | 15:04:05 UTC | 5 de janeiro de 2026 \303\240s "
      "15:04|medium 5 de jan. de 2026 | 15:04:05 | 5 de jan. de 2026, 15:04|short 05/01/2026 | 15:04 | 05/01/2026, "
      "15:04" },
    { "const L='pt-BR'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(JSON.stringify([df({}),d"
      "f({month:'long'}),df({month:'short'}),df({weekday:'long'}),df({weekday:'short'}),df({year:'numeric',month:'long'"
      "}),df({month:'long',day:'numeric'}),df({month:'short',day:'numeric'}),df({year:'numeric',month:'short',day:'nume"
      "ric'}),df({weekday:'long',year:'numeric',month:'long',day:'numeric'}),df({weekday:'short',month:'short',day:'num"
      "eric'}),df({hour:'numeric'}),df({hour:'2-digit',minute:'2-digit'}),df({hour:'numeric',minute:'2-digit',hour12:tr"
      "ue}),df({year:'numeric',month:'2-digit',day:'2-digit'}),df({month:'numeric',day:'numeric'}),df({year:'numeric',m"
      "onth:'numeric'}),d.toLocaleString(L,{timeZone:'UTC'}),d.toLocaleDateString(L,{timeZone:'UTC'}),d.toLocaleTimeStr"
      "ing(L,{timeZone:'UTC'})]));",
      "[\"05/01/2026\",\"janeiro\",\"jan.\",\"segunda-feira\",\"seg.\",\"janeiro de 2026\",\"5 de janeiro\",\"5 "
      "de jan.\",\"5 de jan. de 2026\",\"segunda-feira, 5 de janeiro de 2026\",\"seg., 5 de jan.\",\"15\",\"15:04\",\"3"
      ":04 PM\",\"05/01/2026\",\"05/01\",\"01/2026\",\"05/01/2026, 15:04:05\",\"05/01/2026\",\"15:04:05\"]" },
    { "const L='pt-BR'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(JSON.stringify([...Array"
      "(12).keys()].map(m=>new Intl.DateTimeFormat(L,{month:'long',timeZone:'UTC'}).format(Date.UTC(2026,m,1))+'/'+new "
      "Intl.DateTimeFormat(L,{month:'short',timeZone:'UTC'}).format(Date.UTC(2026,m,1)))));",
      "[\"janeiro/jan.\",\"fevereiro/fev.\",\"mar\303\247o/mar.\",\"abril/abr.\",\"maio/mai.\",\"junho/jun.\",\"julho/j"
      "ul.\",\"agosto/ago.\",\"setembro/set.\",\"outubro/out.\",\"novembro/nov.\",\"dezembro/dez.\"]" },
    { "const L='pt-BR'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(JSON.stringify([...Array"
      "(7).keys()].map(k=>new Intl.DateTimeFormat(L,{weekday:'long',timeZone:'UTC'}).format(Date.UTC(2026,0,4+k))+'/'+n"
      "ew Intl.DateTimeFormat(L,{weekday:'short',timeZone:'UTC'}).format(Date.UTC(2026,0,4+k)))));",
      "[\"domingo/dom.\",\"segunda-feira/seg.\",\"ter\303\247a-feira/ter.\",\"quarta-feira/qua.\",\"quinta-feira/qui.\""
      ",\"sexta-feira/sex.\",\"s\303\241bado/s\303\241b.\"]" },
    { "const L='pt-BR'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(['a','b','A','\303\240',"
      "'z'].sort(new Intl.Collator(L).compare).join());",
      "a,A,\303\240,b,z" },
    { "const L='pt-BR'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); for(const tz of ['America/Sao_Paulo'"
      ",'America/New_York','UTC','Asia/Tokyo']) for (const n of ['short','long','shortOffset','longOffset']) console.lo"
      "g(tz,n,new Intl.DateTimeFormat(L,{timeZone:tz,timeZoneName:n}).format(d), '|', new Intl.DateTimeFormat(L,{timeZo"
      "ne:tz,timeZoneName:n}).format(Date.UTC(2026,6,5)));",
      "America/Sao_Paulo short 05/01/2026, BRT | 04/07/2026, BRT|America/Sao_Paulo long 05/01/2026, Hor\303\241rio "
      "Padr\303\243o de Bras\303\255lia | 04/07/2026, Hor\303\241rio Padr\303\243o de Bras\303\255lia|America/Sao_Paulo"
      " shortOffset 05/01/2026, GMT-3 | 04/07/2026, GMT-3|America/Sao_Paulo longOffset 05/01/2026, GMT-03:00 | "
      "04/07/2026, GMT-03:00|America/New_York short 05/01/2026, GMT-5 | 04/07/2026, GMT-4|America/New_York long "
      "05/01/2026, Hor\303\241rio Padr\303\243o do Leste | 04/07/2026, Hor\303\241rio de Ver\303\243o do Leste|America/"
      "New_York shortOffset 05/01/2026, GMT-5 | 04/07/2026, GMT-4|America/New_York longOffset 05/01/2026, GMT-05:00 "
      "| 04/07/2026, GMT-04:00|UTC short 05/01/2026, UTC | 05/07/2026, UTC|UTC long 05/01/2026, Hor\303\241rio "
      "Universal Coordenado | 05/07/2026, Hor\303\241rio Universal Coordenado|UTC shortOffset 05/01/2026, GMT+0 "
      "| 05/07/2026, GMT+0|UTC longOffset 05/01/2026, GMT+00:00 | 05/07/2026, GMT+00:00|Asia/Tokyo short 06/01/2026, "
      "GMT+9 | 05/07/2026, GMT+9|Asia/Tokyo long 06/01/2026, Hor\303\241rio Padr\303\243o do Jap\303\243o | 05/07/2026,"
      " Hor\303\241rio Padr\303\243o do Jap\303\243o|Asia/Tokyo shortOffset 06/01/2026, GMT+9 | 05/07/2026, GMT+9|Asia/"
      "Tokyo longOffset 06/01/2026, GMT+09:00 | 05/07/2026, GMT+09:00" },
    { "const L='pt-BR'; const nf=(o,x)=>new Intl.NumberFormat(L,o).format(x); const d=new Date(Date.UTC(2026,0,5,15,4,5"
      ")); const df=o=>new Intl.DateTimeFormat(L,{timeZone:'UTC',...o}).format(d); console.log(new Intl.NumberFormat(L)"
      ".resolvedOptions().locale, new Intl.DateTimeFormat('pt').resolvedOptions().locale);",
      "pt-BR pt" },
    { 0, 0 }
};

static const acase_t k_pt_more[] = {
    { "console.log(JSON.stringify(new Intl.NumberFormat('pt-BR', { style: 'currency', currency: 'EUR' }).formatToParts("
      "-1234.5)), (1234567.25).toLocaleString('pt-BR'), (0.5).toLocaleString('pt-BR', { style: 'percent', minimumFracti"
      "onDigits: 1 }))",
      "[{\"type\":\"minusSign\",\"value\":\"-\"},{\"type\":\"currency\",\"value\":\"\342\202\254\"},{\"type\":\"literal"
      "\",\"value\":\"\302\240\"},{\"type\":\"integer\",\"value\":\"1\"},{\"type\":\"group\",\"value\":\".\"},{\"type\""
      ":\"integer\",\"value\":\"234\"},{\"type\":\"decimal\",\"value\":\",\"},{\"type\":\"fraction\",\"value\":\"50\"}]"
      " 1.234.567,25 50,0%" },
    { "console.log(new Intl.NumberFormat('pt-BR', { signDisplay: 'always' }).format(5), new Intl.NumberFormat('pt-BR', "
      "{ notation: 'compact' }).format(-2500000), new Intl.NumberFormat('pt-BR', { maximumSignificantDigits: 2 "
      "}).format(98765), new Intl.NumberFormat('pt-BR', { minimumIntegerDigits: 3 }).format(7), new Intl.NumberFormat('"
      "pt-BR', { useGrouping: true }).format(1234))",
      "+5 -2,5\302\240mi 99.000 007 1.234" },
    { "console.log(JSON.stringify(new Intl.DateTimeFormat('pt-BR', { timeZone: 'UTC', dateStyle: 'full', timeStyle: "
      "'short' }).formatToParts(Date.UTC(2026, 7, 15, 9, 5))), JSON.stringify(new Intl.DateTimeFormat('pt-BR', "
      "{ timeZone: 'America/Sao_Paulo' }).resolvedOptions()))",
      "[{\"type\":\"weekday\",\"value\":\"s\303\241bado\"},{\"type\":\"literal\",\"value\":\", \"},{\"type\":\"day\",\""
      "value\":\"15\"},{\"type\":\"literal\",\"value\":\" de \"},{\"type\":\"month\",\"value\":\"agosto\"},{\"type\":\""
      "literal\",\"value\":\" de \"},{\"type\":\"year\",\"value\":\"2026\"},{\"type\":\"literal\",\"value\":\" "
      "\303\240s \"},{\"type\":\"hour\",\"value\":\"09\"},{\"type\":\"literal\",\"value\":\":\"},{\"type\":\"minute\",\""
      "value\":\"05\"}] {\"locale\":\"pt-BR\",\"calendar\":\"gregory\",\"numberingSystem\":\"latn\",\"timeZone\":\"Amer"
      "ica/Sao_Paulo\",\"year\":\"numeric\",\"month\":\"2-digit\",\"day\":\"2-digit\"}" },
    { "const zs = ['America/Sao_Paulo', 'Europe/London', 'Europe/Paris', 'Europe/Berlin', 'America/New_York', 'America/"
      "Los_Angeles', 'America/Chicago', 'Asia/Tokyo', 'Asia/Kolkata', 'Indian/Mauritius', 'Australia/Sydney', 'Pacific/"
      "Auckland', 'Africa/Douala', 'America/Sao_Paulo', 'UTC', '+05:30', 'Etc/GMT+3']; for (const z of zs) console.log("
      "z, new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeStyle: 'full' }).format(Date.UTC(2026, 0, 15, 12)), "
      "'|', new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeStyle: 'long', dateStyle: 'short' }).format(Date.UTC(20"
      "26, 6, 15, 12)))",
      "America/Sao_Paulo 09:00:00 Hor\303\241rio Padr\303\243o de Bras\303\255lia | 15/07/2026, 09:00:00 BRT|Europe/Lon"
      "don 12:00:00 Hor\303\241rio do Meridiano de Greenwich | 15/07/2026, 13:00:00 GMT+1|Europe/Paris 13:00:00 "
      "Hor\303\241rio Padr\303\243o da Europa Central | 15/07/2026, 14:00:00 GMT+2|Europe/Berlin 13:00:00 Hor\303\241ri"
      "o Padr\303\243o da Europa Central | 15/07/2026, 14:00:00 GMT+2|America/New_York 07:00:00 Hor\303\241rio "
      "Padr\303\243o do Leste | 15/07/2026, 08:00:00 GMT-4|America/Los_Angeles 04:00:00 Hor\303\241rio Padr\303\243o "
      "do Pac\303\255fico | 15/07/2026, 05:00:00 GMT-7|America/Chicago 06:00:00 Hor\303\241rio Padr\303\243o Central "
      "| 15/07/2026, 07:00:00 GMT-5|Asia/Tokyo 21:00:00 Hor\303\241rio Padr\303\243o do Jap\303\243o | 15/07/2026, "
      "21:00:00 GMT+9|Asia/Kolkata 17:30:00 Hor\303\241rio Padr\303\243o da \303\215ndia | 15/07/2026, 17:30:00 "
      "GMT+5:30|Indian/Mauritius 16:00:00 Hor\303\241rio Padr\303\243o de Maur\303\255cio | 15/07/2026, 16:00:00 "
      "GMT+4|Australia/Sydney 23:00:00 Hor\303\241rio de Ver\303\243o da Austr\303\241lia Oriental | 15/07/2026, "
      "22:00:00 GMT+10|Pacific/Auckland 01:00:00 Hor\303\241rio de Ver\303\243o da Nova Zel\303\242ndia | 16/07/2026, "
      "00:00:00 GMT+12|Africa/Douala 13:00:00 Hor\303\241rio da \303\201frica Ocidental | 15/07/2026, 13:00:00 "
      "GMT+1|America/Sao_Paulo 09:00:00 Hor\303\241rio Padr\303\243o de Bras\303\255lia | 15/07/2026, 09:00:00 "
      "BRT|UTC 12:00:00 Hor\303\241rio Universal Coordenado | 15/07/2026, 12:00:00 UTC|+05:30 17:30:00 GMT+05:30 "
      "| 15/07/2026, 17:30:00 GMT+5:30|Etc/GMT+3 09:00:00 GMT-03:00 | 15/07/2026, 09:00:00 GMT-3" },
    { "const rt = new Intl.RelativeTimeFormat('pt-BR'); console.log(JSON.stringify(rt.formatToParts(-3, 'day')), "
      "rt.format(1.5, 'hour'), rt.format(-1000, 'year'), new Intl.RelativeTimeFormat('pt', { numeric: 'auto' }).format("
      "-2, 'day'))",
      "[{\"type\":\"literal\",\"value\":\"h\303\241 \"},{\"type\":\"integer\",\"value\":\"3\",\"unit\":\"day\"},{\"type"
      "\":\"literal\",\"value\":\" dias\"}] em 1,5 hora h\303\241 1.000 anos anteontem" },
    { "console.log(new Intl.ListFormat('pt-BR').format(['uno']), new Intl.ListFormat('pt-BR', { type: 'disjunction' "
      "}).format(['uno', 'due', 'tre', 'quattro']), JSON.stringify(new Intl.ListFormat('pt-BR').formatToParts(['x', "
      "'y'])))",
      "uno uno, due, tre ou quattro [{\"type\":\"element\",\"value\":\"x\"},{\"type\":\"literal\",\"value\":\" "
      "e \"},{\"type\":\"element\",\"value\":\"y\"}]" },
    { "console.log(['zucca', '\303\210ra', 'era', 'albero', 'Albero'].sort((a, b) => a.localeCompare(b, 'pt-BR')).join("
      "), new Intl.Collator('pt-BR', { sensitivity: 'base' }).compare('a', '\303\200'))",
      "albero,Albero,era,\303\210ra,zucca 0" },
    { "const d = new Date(Date.UTC(2026, 11, 25, 23, 30)); console.log(d.toLocaleDateString('pt-BR', { timeZone: "
      "'UTC', weekday: 'long', day: 'numeric', month: 'long' }), d.toLocaleTimeString('pt-BR', { timeZone: 'America/Sao"
      "_Paulo' }), d.toLocaleString('pt-BR', { timeZone: 'America/New_York' }), d.toLocaleDateString('pt-BR', { "
      "timeZone: 'Asia/Tokyo' }))",
      "sexta-feira, 25 de dezembro 20:30:00 25/12/2026, 18:30:00 26/12/2026" },
    { "const pr = new Intl.PluralRules('pt-BR'); console.log([3e6, 2000000, 1000001, 0.0, 1, 21].map(x => pr.select(x))"
      ".join(), JSON.stringify(new Intl.PluralRules('pt-BR', { type: 'ordinal' }).resolvedOptions().pluralCategories), "
      "Intl.NumberFormat.supportedLocalesOf(['pt-BR', 'pt']).join())",
      "many,many,other,one,one,other [\"other\"] pt-BR,pt" },
    { 0, 0 }
};

static const acase_t k_pt_widths[] = {
    { "const C=['numeric','2-digit']; for (const l of ['en-US','en-GB','fr-FR','de-DE','es-ES','it-IT','pt-BR']) "
      "{ const out=[]; for (const y of [undefined,...C]) for (const m of C) for (const d of C) { const o={timeZone:'UTC"
      "',month:m,day:d}; if (y) o.year=y; const f=new Intl.DateTimeFormat(l,o); const r=f.resolvedOptions(); out.push(f"
      ".format(Date.UTC(2026,0,5))+'='+r.month+','+r.day); } console.log(l, out.join(' ')) }",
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
      "it 05/01/26=2-digit,2-digit 05/1/26=numeric,2-digit 5/01/26=2-digit,numeric 05/01/26=2-digit,2-digit|pt-BR "
      "05/01=2-digit,2-digit 05/1=numeric,2-digit 5/01=2-digit,numeric 05/01=2-digit,2-digit 05/01/2026=2-digit,2-digit"
      " 05/1/2026=numeric,2-digit 5/01/2026=2-digit,numeric 05/01/2026=2-digit,2-digit 05/01/26=2-digit,2-digit "
      "05/1/26=numeric,2-digit 5/01/26=2-digit,numeric 05/01/26=2-digit,2-digit" },
    { 0, 0 }
};

static const acase_t k_pt_zones[] = {
    { "const a = Date.UTC(2026, 0, 15, 12), b = Date.UTC(2026, 6, 15, 12); for (const z of ['UTC', 'Africa/Abidjan', "
      "'Africa/Accra', 'Africa/Dakar', 'Africa/Algiers', 'Africa/Lagos', 'Africa/Douala', 'Africa/Kinshasa', 'Africa/Tu"
      "nis', 'Africa/Johannesburg', 'Africa/Maputo', 'Africa/Nairobi', 'Africa/Addis_Ababa', 'America/New_York', "
      "'America/Chicago', 'America/Denver', 'America/Los_Angeles', 'America/Anchorage', 'America/Phoenix', 'America/Tor"
      "onto']) console.log(z, new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneName: 'short' }).format(a), "
      "new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneName: 'short' }).format(b), '|', new Intl.DateTimeFormat"
      "('pt-BR', { timeZone: z, timeZoneName: 'long' }).format(a), '|', new Intl.DateTimeFormat('pt-BR', { timeZone: "
      "z, timeZoneName: 'long' }).format(b))",
      "UTC 15/01/2026, UTC 15/07/2026, UTC | 15/01/2026, Hor\303\241rio Universal Coordenado | 15/07/2026, Hor\303\241r"
      "io Universal Coordenado|Africa/Abidjan 15/01/2026, GMT+0 15/07/2026, GMT+0 | 15/01/2026, Hor\303\241rio "
      "do Meridiano de Greenwich | 15/07/2026, Hor\303\241rio do Meridiano de Greenwich|Africa/Accra 15/01/2026, "
      "GMT+0 15/07/2026, GMT+0 | 15/01/2026, Hor\303\241rio do Meridiano de Greenwich | 15/07/2026, Hor\303\241rio "
      "do Meridiano de Greenwich|Africa/Dakar 15/01/2026, GMT+0 15/07/2026, GMT+0 | 15/01/2026, Hor\303\241rio "
      "do Meridiano de Greenwich | 15/07/2026, Hor\303\241rio do Meridiano de Greenwich|Africa/Algiers 15/01/2026, "
      "GMT+1 15/07/2026, GMT+1 | 15/01/2026, Hor\303\241rio Padr\303\243o da Europa Central | 15/07/2026, Hor\303\241ri"
      "o Padr\303\243o da Europa Central|Africa/Lagos 15/01/2026, GMT+1 15/07/2026, GMT+1 | 15/01/2026, Hor\303\241rio "
      "da \303\201frica Ocidental | 15/07/2026, Hor\303\241rio da \303\201frica Ocidental|Africa/Douala 15/01/2026, "
      "GMT+1 15/07/2026, GMT+1 | 15/01/2026, Hor\303\241rio da \303\201frica Ocidental | 15/07/2026, Hor\303\241rio "
      "da \303\201frica Ocidental|Africa/Kinshasa 15/01/2026, GMT+1 15/07/2026, GMT+1 | 15/01/2026, Hor\303\241rio "
      "da \303\201frica Ocidental | 15/07/2026, Hor\303\241rio da \303\201frica Ocidental|Africa/Tunis 15/01/2026, "
      "GMT+1 15/07/2026, GMT+1 | 15/01/2026, Hor\303\241rio Padr\303\243o da Europa Central | 15/07/2026, Hor\303\241ri"
      "o Padr\303\243o da Europa Central|Africa/Johannesburg 15/01/2026, GMT+2 15/07/2026, GMT+2 | 15/01/2026, "
      "Hor\303\241rio da \303\201frica do Sul | 15/07/2026, Hor\303\241rio da \303\201frica do Sul|Africa/Maputo "
      "15/01/2026, GMT+2 15/07/2026, GMT+2 | 15/01/2026, Hor\303\241rio da \303\201frica Central | 15/07/2026, "
      "Hor\303\241rio da \303\201frica Central|Africa/Nairobi 15/01/2026, GMT+3 15/07/2026, GMT+3 | 15/01/2026, "
      "Hor\303\241rio da \303\201frica Oriental | 15/07/2026, Hor\303\241rio da \303\201frica Oriental|Africa/Addis_Aba"
      "ba 15/01/2026, GMT+3 15/07/2026, GMT+3 | 15/01/2026, Hor\303\241rio da \303\201frica Oriental | 15/07/2026, "
      "Hor\303\241rio da \303\201frica Oriental|America/New_York 15/01/2026, GMT-5 15/07/2026, GMT-4 | 15/01/2026, "
      "Hor\303\241rio Padr\303\243o do Leste | 15/07/2026, Hor\303\241rio de Ver\303\243o do Leste|America/Chicago "
      "15/01/2026, GMT-6 15/07/2026, GMT-5 | 15/01/2026, Hor\303\241rio Padr\303\243o Central | 15/07/2026, Hor\303\241"
      "rio de Ver\303\243o Central|America/Denver 15/01/2026, GMT-7 15/07/2026, GMT-6 | 15/01/2026, Hor\303\241rio "
      "Padr\303\243o das Montanhas | 15/07/2026, Hor\303\241rio de Ver\303\243o das Montanhas|America/Los_Angeles "
      "15/01/2026, GMT-8 15/07/2026, GMT-7 | 15/01/2026, Hor\303\241rio Padr\303\243o do Pac\303\255fico | 15/07/2026, "
      "Hor\303\241rio de Ver\303\243o do Pac\303\255fico|America/Anchorage 15/01/2026, GMT-9 15/07/2026, GMT-8 "
      "| 15/01/2026, Hor\303\241rio Padr\303\243o do Alasca | 15/07/2026, Hor\303\241rio de Ver\303\243o do Alasca|Amer"
      "ica/Phoenix 15/01/2026, GMT-7 15/07/2026, GMT-7 | 15/01/2026, Hor\303\241rio Padr\303\243o das Montanhas "
      "| 15/07/2026, Hor\303\241rio Padr\303\243o das Montanhas|America/Toronto 15/01/2026, GMT-5 15/07/2026, GMT-4 "
      "| 15/01/2026, Hor\303\241rio Padr\303\243o do Leste | 15/07/2026, Hor\303\241rio de Ver\303\243o do Leste" },
    { "const a = Date.UTC(2026, 0, 15, 12), b = Date.UTC(2026, 6, 15, 12); for (const z of ['America/Vancouver', "
      "'America/Halifax', 'America/Mexico_City', 'America/Bogota', 'America/Lima', 'America/Sao_Paulo', 'America/Argent"
      "ina/Buenos_Aires', 'America/Caracas', 'Pacific/Honolulu', 'Asia/Dubai', 'Asia/Kolkata', 'Asia/Kathmandu', "
      "'Asia/Dhaka', 'Asia/Bangkok', 'Asia/Jakarta', 'Asia/Ho_Chi_Minh', 'Asia/Shanghai', 'Asia/Hong_Kong', 'Asia/Singa"
      "pore', 'Asia/Manila']) console.log(z, new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneName: 'short' "
      "}).format(a), new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneName: 'short' }).format(b), '|', new "
      "Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneName: 'long' }).format(a), '|', new Intl.DateTimeFormat('pt-"
      "BR', { timeZone: z, timeZoneName: 'long' }).format(b))",
      "America/Vancouver 15/01/2026, GMT-8 15/07/2026, GMT-7 | 15/01/2026, Hor\303\241rio Padr\303\243o do Pac\303\255f"
      "ico | 15/07/2026, Hor\303\241rio de Ver\303\243o do Pac\303\255fico|America/Halifax 15/01/2026, GMT-4 15/07/2026"
      ", GMT-3 | 15/01/2026, Hor\303\241rio Padr\303\243o do Atl\303\242ntico | 15/07/2026, Hor\303\241rio de Ver\303\243"
      "o do Atl\303\242ntico|America/Mexico_City 15/01/2026, GMT-6 15/07/2026, GMT-6 | 15/01/2026, Hor\303\241rio "
      "Padr\303\243o Central | 15/07/2026, Hor\303\241rio Padr\303\243o Central|America/Bogota 15/01/2026, GMT-5 "
      "15/07/2026, GMT-5 | 15/01/2026, Hor\303\241rio Padr\303\243o da Col\303\264mbia | 15/07/2026, Hor\303\241rio "
      "Padr\303\243o da Col\303\264mbia|America/Lima 15/01/2026, GMT-5 15/07/2026, GMT-5 | 15/01/2026, Hor\303\241rio "
      "Padr\303\243o do Peru | 15/07/2026, Hor\303\241rio Padr\303\243o do Peru|America/Sao_Paulo 15/01/2026, BRT "
      "15/07/2026, BRT | 15/01/2026, Hor\303\241rio Padr\303\243o de Bras\303\255lia | 15/07/2026, Hor\303\241rio "
      "Padr\303\243o de Bras\303\255lia|America/Argentina/Buenos_Aires 15/01/2026, GMT-3 15/07/2026, GMT-3 | 15/01/2026"
      ", Hor\303\241rio Padr\303\243o da Argentina | 15/07/2026, Hor\303\241rio Padr\303\243o da Argentina|America/Cara"
      "cas 15/01/2026, GMT-4 15/07/2026, GMT-4 | 15/01/2026, Hor\303\241rio da Venezuela | 15/07/2026, Hor\303\241rio "
      "da Venezuela|Pacific/Honolulu 15/01/2026, GMT-10 15/07/2026, GMT-10 | 15/01/2026, Hor\303\241rio Padr\303\243o "
      "do Hava\303\255 e Ilhas Aleutas | 15/07/2026, Hor\303\241rio Padr\303\243o do Hava\303\255 e Ilhas Aleutas|Asia/"
      "Dubai 15/01/2026, GMT+4 15/07/2026, GMT+4 | 15/01/2026, Hor\303\241rio do Golfo | 15/07/2026, Hor\303\241rio "
      "do Golfo|Asia/Kolkata 15/01/2026, GMT+5:30 15/07/2026, GMT+5:30 | 15/01/2026, Hor\303\241rio Padr\303\243o "
      "da \303\215ndia | 15/07/2026, Hor\303\241rio Padr\303\243o da \303\215ndia|Asia/Kathmandu 15/01/2026, GMT+5:45 "
      "15/07/2026, GMT+5:45 | 15/01/2026, Hor\303\241rio do Nepal | 15/07/2026, Hor\303\241rio do Nepal|Asia/Dhaka "
      "15/01/2026, GMT+6 15/07/2026, GMT+6 | 15/01/2026, Hor\303\241rio Padr\303\243o de Bangladesh | 15/07/2026, "
      "Hor\303\241rio Padr\303\243o de Bangladesh|Asia/Bangkok 15/01/2026, GMT+7 15/07/2026, GMT+7 | 15/01/2026, "
      "Hor\303\241rio da Indochina | 15/07/2026, Hor\303\241rio da Indochina|Asia/Jakarta 15/01/2026, GMT+7 15/07/2026,"
      " GMT+7 | 15/01/2026, Hor\303\241rio da Indon\303\251sia Ocidental | 15/07/2026, Hor\303\241rio da Indon\303\251s"
      "ia Ocidental|Asia/Ho_Chi_Minh 15/01/2026, GMT+7 15/07/2026, GMT+7 | 15/01/2026, Hor\303\241rio da Indochina "
      "| 15/07/2026, Hor\303\241rio da Indochina|Asia/Shanghai 15/01/2026, GMT+8 15/07/2026, GMT+8 | 15/01/2026, "
      "Hor\303\241rio Padr\303\243o da China | 15/07/2026, Hor\303\241rio Padr\303\243o da China|Asia/Hong_Kong "
      "15/01/2026, GMT+8 15/07/2026, GMT+8 | 15/01/2026, Hor\303\241rio Padr\303\243o de Hong Kong | 15/07/2026, "
      "Hor\303\241rio Padr\303\243o de Hong Kong|Asia/Singapore 15/01/2026, GMT+8 15/07/2026, GMT+8 | 15/01/2026, "
      "Hor\303\241rio Padr\303\243o de Singapura | 15/07/2026, Hor\303\241rio Padr\303\243o de Singapura|Asia/Manila "
      "15/01/2026, GMT+8 15/07/2026, GMT+8 | 15/01/2026, Hor\303\241rio Padr\303\243o das Filipinas | 15/07/2026, "
      "Hor\303\241rio Padr\303\243o das Filipinas" },
    { "const a = Date.UTC(2026, 0, 15, 12), b = Date.UTC(2026, 6, 15, 12); for (const z of ['Asia/Taipei', 'Asia/Kuala_"
      "Lumpur', 'Asia/Seoul', 'Asia/Tokyo', 'Asia/Karachi', 'Asia/Tehran', 'Asia/Riyadh', 'Europe/London', 'Europe/Dubl"
      "in', 'Europe/Lisbon', 'Europe/Paris', 'Europe/Berlin', 'Europe/Madrid', 'America/Sao_Paulo', 'Europe/Amsterdam',"
      " 'Europe/Brussels', 'Europe/Vienna', 'Europe/Zurich', 'Europe/Stockholm', 'Europe/Oslo']) console.log(z, "
      "new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneName: 'short' }).format(a), new Intl.DateTimeFormat('pt-"
      "BR', { timeZone: z, timeZoneName: 'short' }).format(b), '|', new Intl.DateTimeFormat('pt-BR', { timeZone: "
      "z, timeZoneName: 'long' }).format(a), '|', new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneName: "
      "'long' }).format(b))",
      "Asia/Taipei 15/01/2026, GMT+8 15/07/2026, GMT+8 | 15/01/2026, Hor\303\241rio Padr\303\243o de Taipei | 15/07/202"
      "6, Hor\303\241rio Padr\303\243o de Taipei|Asia/Kuala_Lumpur 15/01/2026, GMT+8 15/07/2026, GMT+8 | 15/01/2026, "
      "Hor\303\241rio da Mal\303\241sia | 15/07/2026, Hor\303\241rio da Mal\303\241sia|Asia/Seoul 15/01/2026, GMT+9 "
      "15/07/2026, GMT+9 | 15/01/2026, Hor\303\241rio Padr\303\243o da Coreia | 15/07/2026, Hor\303\241rio Padr\303\243"
      "o da Coreia|Asia/Tokyo 15/01/2026, GMT+9 15/07/2026, GMT+9 | 15/01/2026, Hor\303\241rio Padr\303\243o do "
      "Jap\303\243o | 15/07/2026, Hor\303\241rio Padr\303\243o do Jap\303\243o|Asia/Karachi 15/01/2026, GMT+5 15/07/202"
      "6, GMT+5 | 15/01/2026, Hor\303\241rio Padr\303\243o do Paquist\303\243o | 15/07/2026, Hor\303\241rio Padr\303\243"
      "o do Paquist\303\243o|Asia/Tehran 15/01/2026, GMT+3:30 15/07/2026, GMT+3:30 | 15/01/2026, Hor\303\241rio "
      "Padr\303\243o do Ir\303\243 | 15/07/2026, Hor\303\241rio Padr\303\243o do Ir\303\243|Asia/Riyadh 15/01/2026, "
      "GMT+3 15/07/2026, GMT+3 | 15/01/2026, Hor\303\241rio Padr\303\243o da Ar\303\241bia | 15/07/2026, Hor\303\241rio"
      " Padr\303\243o da Ar\303\241bia|Europe/London 15/01/2026, GMT+0 15/07/2026, GMT+1 | 15/01/2026, Hor\303\241rio "
      "do Meridiano de Greenwich | 15/07/2026, Hor\303\241rio de Ver\303\243o Brit\303\242nico|Europe/Dublin 15/01/2026"
      ", GMT+0 15/07/2026, GMT+1 | 15/01/2026, Hor\303\241rio do Meridiano de Greenwich | 15/07/2026, Hor\303\241rio "
      "Padr\303\243o Irland\303\252s|Europe/Lisbon 15/01/2026, GMT+0 15/07/2026, GMT+1 | 15/01/2026, Hor\303\241rio "
      "Padr\303\243o da Europa Ocidental | 15/07/2026, Hor\303\241rio de Ver\303\243o da Europa Ocidental|Europe/Paris "
      "15/01/2026, GMT+1 15/07/2026, GMT+2 | 15/01/2026, Hor\303\241rio Padr\303\243o da Europa Central | 15/07/2026, "
      "Hor\303\241rio de Ver\303\243o da Europa Central|Europe/Berlin 15/01/2026, GMT+1 15/07/2026, GMT+2 | 15/01/2026,"
      " Hor\303\241rio Padr\303\243o da Europa Central | 15/07/2026, Hor\303\241rio de Ver\303\243o da Europa Central|E"
      "urope/Madrid 15/01/2026, GMT+1 15/07/2026, GMT+2 | 15/01/2026, Hor\303\241rio Padr\303\243o da Europa Central "
      "| 15/07/2026, Hor\303\241rio de Ver\303\243o da Europa Central|America/Sao_Paulo 15/01/2026, BRT 15/07/2026, "
      "BRT | 15/01/2026, Hor\303\241rio Padr\303\243o de Bras\303\255lia | 15/07/2026, Hor\303\241rio Padr\303\243o "
      "de Bras\303\255lia|Europe/Amsterdam 15/01/2026, GMT+1 15/07/2026, GMT+2 | 15/01/2026, Hor\303\241rio Padr\303\243"
      "o da Europa Central | 15/07/2026, Hor\303\241rio de Ver\303\243o da Europa Central|Europe/Brussels 15/01/2026, "
      "GMT+1 15/07/2026, GMT+2 | 15/01/2026, Hor\303\241rio Padr\303\243o da Europa Central | 15/07/2026, Hor\303\241ri"
      "o de Ver\303\243o da Europa Central|Europe/Vienna 15/01/2026, GMT+1 15/07/2026, GMT+2 | 15/01/2026, Hor\303\241r"
      "io Padr\303\243o da Europa Central | 15/07/2026, Hor\303\241rio de Ver\303\243o da Europa Central|Europe/Zurich "
      "15/01/2026, GMT+1 15/07/2026, GMT+2 | 15/01/2026, Hor\303\241rio Padr\303\243o da Europa Central | 15/07/2026, "
      "Hor\303\241rio de Ver\303\243o da Europa Central|Europe/Stockholm 15/01/2026, GMT+1 15/07/2026, GMT+2 | "
      "15/01/2026, Hor\303\241rio Padr\303\243o da Europa Central | 15/07/2026, Hor\303\241rio de Ver\303\243o "
      "da Europa Central|Europe/Oslo 15/01/2026, GMT+1 15/07/2026, GMT+2 | 15/01/2026, Hor\303\241rio Padr\303\243o "
      "da Europa Central | 15/07/2026, Hor\303\241rio de Ver\303\243o da Europa Central" },
    { "const a = Date.UTC(2026, 0, 15, 12), b = Date.UTC(2026, 6, 15, 12); for (const z of ['Europe/Copenhagen', "
      "'Europe/Warsaw', 'Europe/Prague', 'Europe/Budapest', 'Europe/Athens', 'Europe/Helsinki', 'Europe/Kyiv', "
      "'Europe/Bucharest', 'Europe/Istanbul', 'Europe/Moscow', 'Australia/Sydney', 'Australia/Melbourne', 'Australia/Br"
      "isbane', 'Australia/Adelaide', 'Australia/Perth', 'Australia/Darwin', 'Pacific/Auckland', 'Indian/Mauritius', "
      "'Indian/Reunion', 'Indian/Maldives']) console.log(z, new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneNam"
      "e: 'short' }).format(a), new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneName: 'short' }).format(b), "
      "'|', new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneName: 'long' }).format(a), '|', new Intl.DateTimeFo"
      "rmat('pt-BR', { timeZone: z, timeZoneName: 'long' }).format(b))",
      "Europe/Copenhagen 15/01/2026, GMT+1 15/07/2026, GMT+2 | 15/01/2026, Hor\303\241rio Padr\303\243o da Europa "
      "Central | 15/07/2026, Hor\303\241rio de Ver\303\243o da Europa Central|Europe/Warsaw 15/01/2026, GMT+1 15/07/202"
      "6, GMT+2 | 15/01/2026, Hor\303\241rio Padr\303\243o da Europa Central | 15/07/2026, Hor\303\241rio de Ver\303\243"
      "o da Europa Central|Europe/Prague 15/01/2026, GMT+1 15/07/2026, GMT+2 | 15/01/2026, Hor\303\241rio Padr\303\243o"
      " da Europa Central | 15/07/2026, Hor\303\241rio de Ver\303\243o da Europa Central|Europe/Budapest 15/01/2026, "
      "GMT+1 15/07/2026, GMT+2 | 15/01/2026, Hor\303\241rio Padr\303\243o da Europa Central | 15/07/2026, Hor\303\241ri"
      "o de Ver\303\243o da Europa Central|Europe/Athens 15/01/2026, GMT+2 15/07/2026, GMT+3 | 15/01/2026, Hor\303\241r"
      "io Padr\303\243o da Europa Oriental | 15/07/2026, Hor\303\241rio de Ver\303\243o da Europa Oriental|Europe/Helsi"
      "nki 15/01/2026, GMT+2 15/07/2026, GMT+3 | 15/01/2026, Hor\303\241rio Padr\303\243o da Europa Oriental | "
      "15/07/2026, Hor\303\241rio de Ver\303\243o da Europa Oriental|Europe/Kyiv 15/01/2026, GMT+2 15/07/2026, "
      "GMT+3 | 15/01/2026, Hor\303\241rio Padr\303\243o da Europa Oriental | 15/07/2026, Hor\303\241rio de Ver\303\243o"
      " da Europa Oriental|Europe/Bucharest 15/01/2026, GMT+2 15/07/2026, GMT+3 | 15/01/2026, Hor\303\241rio Padr\303\243"
      "o da Europa Oriental | 15/07/2026, Hor\303\241rio de Ver\303\243o da Europa Oriental|Europe/Istanbul 15/01/2026,"
      " GMT+3 15/07/2026, GMT+3 | 15/01/2026, Hor\303\241rio Padr\303\243o da Turquia | 15/07/2026, Hor\303\241rio "
      "Padr\303\243o da Turquia|Europe/Moscow 15/01/2026, GMT+3 15/07/2026, GMT+3 | 15/01/2026, Hor\303\241rio "
      "Padr\303\243o de Moscou | 15/07/2026, Hor\303\241rio Padr\303\243o de Moscou|Australia/Sydney 15/01/2026, "
      "GMT+11 15/07/2026, GMT+10 | 15/01/2026, Hor\303\241rio de Ver\303\243o da Austr\303\241lia Oriental | 15/07/2026"
      ", Hor\303\241rio Padr\303\243o da Austr\303\241lia Oriental|Australia/Melbourne 15/01/2026, GMT+11 15/07/2026, "
      "GMT+10 | 15/01/2026, Hor\303\241rio de Ver\303\243o da Austr\303\241lia Oriental | 15/07/2026, Hor\303\241rio "
      "Padr\303\243o da Austr\303\241lia Oriental|Australia/Brisbane 15/01/2026, GMT+10 15/07/2026, GMT+10 | 15/01/2026"
      ", Hor\303\241rio Padr\303\243o da Austr\303\241lia Oriental | 15/07/2026, Hor\303\241rio Padr\303\243o da "
      "Austr\303\241lia Oriental|Australia/Adelaide 15/01/2026, GMT+10:30 15/07/2026, GMT+9:30 | 15/01/2026, Hor\303\241"
      "rio de Ver\303\243o da Austr\303\241lia Central | 15/07/2026, Hor\303\241rio Padr\303\243o da Austr\303\241lia "
      "Central|Australia/Perth 15/01/2026, GMT+8 15/07/2026, GMT+8 | 15/01/2026, Hor\303\241rio Padr\303\243o da "
      "Austr\303\241lia Ocidental | 15/07/2026, Hor\303\241rio Padr\303\243o da Austr\303\241lia Ocidental|Australia/Da"
      "rwin 15/01/2026, GMT+9:30 15/07/2026, GMT+9:30 | 15/01/2026, Hor\303\241rio Padr\303\243o da Austr\303\241lia "
      "Central | 15/07/2026, Hor\303\241rio Padr\303\243o da Austr\303\241lia Central|Pacific/Auckland 16/01/2026, "
      "GMT+13 16/07/2026, GMT+12 | 16/01/2026, Hor\303\241rio de Ver\303\243o da Nova Zel\303\242ndia | 16/07/2026, "
      "Hor\303\241rio Padr\303\243o da Nova Zel\303\242ndia|Indian/Mauritius 15/01/2026, GMT+4 15/07/2026, GMT+4 "
      "| 15/01/2026, Hor\303\241rio Padr\303\243o de Maur\303\255cio | 15/07/2026, Hor\303\241rio Padr\303\243o "
      "de Maur\303\255cio|Indian/Reunion 15/01/2026, GMT+4 15/07/2026, GMT+4 | 15/01/2026, Hor\303\241rio de Reuni\303\243"
      "o | 15/07/2026, Hor\303\241rio de Reuni\303\243o|Indian/Maldives 15/01/2026, GMT+5 15/07/2026, GMT+5 | 15/01/202"
      "6, Hor\303\241rio das Ilhas Maldivas | 15/07/2026, Hor\303\241rio das Ilhas Maldivas" },
    { "const a = Date.UTC(2026, 0, 15, 12), b = Date.UTC(2026, 6, 15, 12); for (const z of ['Atlantic/Reykjavik', "
      "'Atlantic/Azores']) console.log(z, new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneName: 'short' "
      "}).format(a), new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneName: 'short' }).format(b), '|', new "
      "Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneName: 'long' }).format(a), '|', new Intl.DateTimeFormat('pt-"
      "BR', { timeZone: z, timeZoneName: 'long' }).format(b))",
      "Atlantic/Reykjavik 15/01/2026, GMT+0 15/07/2026, GMT+0 | 15/01/2026, Hor\303\241rio do Meridiano de Greenwich "
      "| 15/07/2026, Hor\303\241rio do Meridiano de Greenwich|Atlantic/Azores 15/01/2026, GMT-1 15/07/2026, GMT+0 "
      "| 15/01/2026, Hor\303\241rio Padr\303\243o dos A\303\247ores | 15/07/2026, Hor\303\241rio de Ver\303\243o "
      "dos A\303\247ores" },
    { 0, 0 }
};

static const acase_t k_pt_brl[] = {
    { "const L = 'pt-BR', nf = (o, x) => new Intl.NumberFormat(L, o).format(x); console.log(JSON.stringify([nf({ "
      "style: 'currency', currency: 'BRL' }, -1234.5), nf({ style: 'currency', currency: 'USD', currencyDisplay: "
      "'code' }, 5), nf({ style: 'currency', currency: 'BRL', signDisplay: 'always' }, 5), nf({ style: 'currency', "
      "currency: 'GBP', currencyDisplay: 'narrowSymbol' }, 5), nf({ style: 'currency', currency: 'JPY' }, 5)]), "
      "JSON.stringify(new Intl.NumberFormat(L, { style: 'currency', currency: 'BRL' }).formatToParts(-1234.5)))",
      "[\"-R$\302\2401.234,50\",\"USD\302\2405,00\",\"+R$\302\2405,00\",\"\302\243\302\2405,00\",\"JP\302\245\302\2405\""
      "] [{\"type\":\"minusSign\",\"value\":\"-\"},{\"type\":\"currency\",\"value\":\"R$\"},{\"type\":\"literal\",\"val"
      "ue\":\"\302\240\"},{\"type\":\"integer\",\"value\":\"1\"},{\"type\":\"group\",\"value\":\".\"},{\"type\":\"integ"
      "er\",\"value\":\"234\"},{\"type\":\"decimal\",\"value\":\",\"},{\"type\":\"fraction\",\"value\":\"50\"}]" },
    { "for (const l of ['en-US', 'en-GB', 'fr-FR', 'de-DE', 'es-ES', 'it-IT', 'pt-BR']) console.log(l, new Intl.NumberF"
      "ormat(l, { style: 'currency', currency: 'BRL' }).format(5), new Intl.NumberFormat(l, { style: 'currency', "
      "currency: 'BRL', currencyDisplay: 'narrowSymbol' }).format(5))",
      "en-US R$5.00 R$5.00|en-GB R$5.00 R$5.00|fr-FR 5,00\302\240R$ 5,00\302\240R$|de-DE 5,00\302\240R$ 5,00\302\240R$|"
      "es-ES 5,00\302\240BRL 5,00\302\240R$|it-IT 5,00\302\240BRL 5,00\302\240R$|pt-BR R$\302\2405,00 R$\302\2405,00" },
    { "console.log([0, 0.5, 1, 1.5, 2, 1e6, 2.5].map(x => new Intl.PluralRules('pt-BR').select(x)).join(), new "
      "Intl.PluralRules('pt-BR', { type: 'ordinal' }).resolvedOptions().pluralCategories.join(), new Intl.PluralRules('"
      "pt').resolvedOptions().pluralCategories.join(), new Intl.RelativeTimeFormat('pt-BR').format(0.5, 'day'), "
      "new Intl.RelativeTimeFormat('pt-BR').format(-1.5, 'month'))",
      "one,one,one,one,other,many,other other one,many,other em 0,5 dia h\303\241 1,5 m\303\252s" },
    { 0, 0 }
};


static void test_pt_base(void) { run_cases(k_pt_base); }
static void test_pt_more(void) { run_cases(k_pt_more); }
static void test_pt_widths(void) { run_cases(k_pt_widths); }
static void test_pt_zones(void) { run_cases(k_pt_zones); }
static void test_pt_brl(void) { run_cases(k_pt_brl); }

/* pt-BR resolves to itself; pt-PT and pt keep the language only (the
 * guest has the Brazilian data only; node has pt-PT data of its own) */
static void test_pt_resolution(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("pt-BR pt pt", run("console.log(new Intl.NumberFormat('pt-BR').resolvedOptions().locale, "
        "new Intl.DateTimeFormat('pt').resolvedOptions().locale, new Intl.Collator('pt-PT').resolvedOptions().locale)"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_pt_base);
    RUN_TEST(test_pt_more);
    RUN_TEST(test_pt_widths);
    RUN_TEST(test_pt_zones);
    RUN_TEST(test_pt_brl);
    RUN_TEST(test_pt_resolution);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
