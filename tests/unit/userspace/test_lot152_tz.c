/* Lot 152 (US-031): the time zone rule history and the generic names of
 * Intl.DateTimeFormat (wf_jstz.c, wf_jstz_data.h, wf_jsintl.c), on the
 * host.
 *
 * The tables compare the console lines joined with '|' with what node
 * v24 (ICU 77) prints for the same source (TZ=UTC): dates in zones whose
 * rule changed (the United States in 1974, 1975, 1987 and 2007, Brazil
 * until 2019, Mexico until 2022, Iran until 2022, Moscow 2011-2014,
 * Caracas 2007-2016, Mauritius 1982-83 and 2008-09, the European
 * countries before 1996, Australia, New Zealand, Asia), the names that
 * changed with the metazone (Kyiv, Lisbon), shortGeneric and longGeneric
 * in the seven locales (the standard name away from daylight time, the
 * generic name near it, the location form, the partial location form
 * "CET (Algiers)" while Paris is on summer time, the offset form for
 * fixed zones), and the date and time component sets joined as ICU
 * joins them (Lot 151 printed the whole numeric date for any such set).
 *
 * The C tests check the guest's offset against every offset change node
 * reports for the 82 table zones from 1970 to 2037 (lot152_tz_vectors.h,
 * generated from node), one minute before and at each change and in the
 * middle of each span, and pin the kept differences. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsi.h"
#include "wf_jstz.h"
#include "lot152_tz_vectors.h"

#define ARENA (3u * 1024u * 1024u)
static unsigned char g_mem[ARENA];
static js_vm_t g_vm;
static char g_out[8192];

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

static const acase_t k_tz_hist[] = {
    { "const f = (z, t) => new Intl.DateTimeFormat('en-US', { timeZone: z, dateStyle: 'medium', timeStyle: 'long' "
      "}).format(t).replace(/\\u202f/g, ' '); for (const z of ['America/New_York', 'America/Chicago', 'America/Los_Ange"
      "les', 'America/Denver']) console.log(f(z, Date.UTC(2006, 3, 1, 12)) + ' / ' + f(z, Date.UTC(2006, 9, 30, "
      "12)))",
      "Apr 1, 2006, 7:00:00 AM EST / Oct 30, 2006, 7:00:00 AM EST|Apr 1, 2006, 6:00:00 AM CST / Oct 30, 2006, 6:00:00 "
      "AM CST|Apr 1, 2006, 4:00:00 AM PST / Oct 30, 2006, 4:00:00 AM PST|Apr 1, 2006, 5:00:00 AM MST / Oct 30, "
      "2006, 5:00:00 AM MST" },
    { "const f = (z, t) => new Intl.DateTimeFormat('en-US', { timeZone: z, timeZoneName: 'shortOffset', hour: 'numeric'"
      ", minute: '2-digit' }).format(t).replace(/\\u202f/g, ' '); for (const z of ['America/Sao_Paulo', 'America/Mexico"
      "_City', 'Asia/Tehran', 'Europe/Moscow', 'America/Caracas', 'Indian/Mauritius']) console.log([2008, 2012, "
      "2016, 2020].map(y => f(z, Date.UTC(y, 0, 15, 12)) + ' ' + f(z, Date.UTC(y, 6, 15, 12))).join(', '))",
      "10:00 AM GMT-2 9:00 AM GMT-3, 10:00 AM GMT-2 9:00 AM GMT-3, 10:00 AM GMT-2 9:00 AM GMT-3, 9:00 AM GMT-3 "
      "9:00 AM GMT-3|6:00 AM GMT-6 7:00 AM GMT-5, 6:00 AM GMT-6 7:00 AM GMT-5, 6:00 AM GMT-6 7:00 AM GMT-5, 6:00 "
      "AM GMT-6 7:00 AM GMT-5|3:30 PM GMT+3:30 4:30 PM GMT+4:30, 3:30 PM GMT+3:30 4:30 PM GMT+4:30, 3:30 PM GMT+3:30 "
      "4:30 PM GMT+4:30, 3:30 PM GMT+3:30 4:30 PM GMT+4:30|3:00 PM GMT+3 4:00 PM GMT+4, 4:00 PM GMT+4 4:00 PM GMT+4, "
      "3:00 PM GMT+3 3:00 PM GMT+3, 3:00 PM GMT+3 3:00 PM GMT+3|7:30 AM GMT-4:30 7:30 AM GMT-4:30, 7:30 AM GMT-4:30 "
      "7:30 AM GMT-4:30, 7:30 AM GMT-4:30 8:00 AM GMT-4, 8:00 AM GMT-4 8:00 AM GMT-4|4:00 PM GMT+4 4:00 PM GMT+4, "
      "4:00 PM GMT+4 4:00 PM GMT+4, 4:00 PM GMT+4 4:00 PM GMT+4, 4:00 PM GMT+4 4:00 PM GMT+4" },
    { "for (const y0 of [1970, 2004]) { const out = []; for (let y = y0; y < y0 + 34; y += 3) out.push(new Intl.DateTim"
      "eFormat('en-GB', { timeZone: 'Europe/London', timeZoneName: 'short', month: 'short', day: 'numeric' }).format(Da"
      "te.UTC(y, 2, 28, 12)) + '/' + new Intl.DateTimeFormat('en-GB', { timeZone: 'Europe/London', timeZoneName: "
      "'short', month: 'short', day: 'numeric' }).format(Date.UTC(y, 9, 27, 12))); console.log(out.join(' ')) }",
      "28 Mar, GMT+1/27 Oct, GMT+1 28 Mar, BST/27 Oct, BST 28 Mar, BST/27 Oct, GMT 28 Mar, BST/27 Oct, BST 28 Mar, "
      "BST/27 Oct, GMT 28 Mar, GMT/27 Oct, GMT 28 Mar, BST/27 Oct, GMT 28 Mar, GMT/27 Oct, GMT 28 Mar, BST/27 Oct, "
      "GMT 28 Mar, GMT/27 Oct, GMT 28 Mar, BST/27 Oct, BST 28 Mar, GMT/27 Oct, GMT|28 Mar, BST/27 Oct, BST 28 Mar, "
      "BST/27 Oct, BST 28 Mar, BST/27 Oct, BST 28 Mar, GMT/27 Oct, GMT 28 Mar, BST/27 Oct, BST 28 Mar, GMT/27 Oct, "
      "GMT 28 Mar, BST/27 Oct, BST 28 Mar, GMT/27 Oct, GMT 28 Mar, BST/27 Oct, BST 28 Mar, GMT/27 Oct, GMT 28 Mar, "
      "BST/27 Oct, BST 28 Mar, GMT/27 Oct, GMT" },
    { "const z = 'Indian/Mauritius'; const f = t => new Intl.DateTimeFormat('fr-FR', { timeZone: z, timeZoneName: "
      "'long', year: 'numeric', month: 'numeric', day: 'numeric', hour: 'numeric', minute: 'numeric' }).format(t).repla"
      "ce(/\\u202f/g, ' '); console.log([Date.UTC(1982, 9, 9, 21, 59), Date.UTC(1982, 9, 9, 22), Date.UTC(1983, "
      "2, 20, 20, 59), Date.UTC(1983, 2, 20, 21), Date.UTC(2008, 9, 25, 21, 59), Date.UTC(2008, 9, 25, 22), Date.UTC(20"
      "09, 2, 28, 21, 59), Date.UTC(2009, 2, 28, 22)].map(f).join(' | '))",
      "10/10/1982 02:59 heure d\342\200\231\303\251t\303\251 de Maurice | 10/10/1982 03:00 heure d\342\200\231\303\251t"
      "\303\251 de Maurice | 21/03/1983 00:59 heure normale de Maurice | 21/03/1983 01:00 heure normale de Maurice "
      "| 26/10/2008 01:59 heure normale de Maurice | 26/10/2008 03:00 heure d\342\200\231\303\251t\303\251 de Maurice "
      "| 29/03/2009 01:59 heure normale de Maurice | 29/03/2009 02:00 heure normale de Maurice" },
    { "const f = (z, t) => new Date(t).toLocaleString('de-DE', { timeZone: z, timeZoneName: 'short' }); for (const "
      "z of ['Europe/Berlin', 'Europe/Paris', 'Europe/Madrid', 'Europe/Rome', 'Europe/Istanbul', 'Europe/Kyiv', "
      "'Europe/Lisbon']) console.log([1975, 1980, 1990, 2000, 2015].map(y => f(z, Date.UTC(y, 6, 1, 12))).join(', "
      "'))",
      "1.7.1975, 13:00:00 MEZ, 1.7.1980, 14:00:00 MESZ, 1.7.1990, 14:00:00 MESZ, 1.7.2000, 14:00:00 MESZ, 1.7.2015, "
      "14:00:00 MESZ|1.7.1975, 13:00:00 MEZ, 1.7.1980, 14:00:00 MESZ, 1.7.1990, 14:00:00 MESZ, 1.7.2000, 14:00:00 "
      "MESZ, 1.7.2015, 14:00:00 MESZ|1.7.1975, 14:00:00 MESZ, 1.7.1980, 14:00:00 MESZ, 1.7.1990, 14:00:00 MESZ, "
      "1.7.2000, 14:00:00 MESZ, 1.7.2015, 14:00:00 MESZ|1.7.1975, 14:00:00 MESZ, 1.7.1980, 14:00:00 MESZ, 1.7.1990, "
      "14:00:00 MESZ, 1.7.2000, 14:00:00 MESZ, 1.7.2015, 14:00:00 MESZ|1.7.1975, 15:00:00 OESZ, 1.7.1980, 15:00:00 "
      "GMT+3, 1.7.1990, 15:00:00 OESZ, 1.7.2000, 15:00:00 OESZ, 1.7.2015, 15:00:00 OESZ|1.7.1975, 15:00:00 GMT+3, "
      "1.7.1980, 15:00:00 GMT+3, 1.7.1990, 15:00:00 OESZ, 1.7.2000, 15:00:00 OESZ, 1.7.2015, 15:00:00 OESZ|1.7.1975, "
      "13:00:00 MEZ, 1.7.1980, 13:00:00 WESZ, 1.7.1990, 13:00:00 WESZ, 1.7.2000, 13:00:00 WESZ, 1.7.2015, 13:00:00 "
      "WESZ" },
    { "const f = (z, t) => new Intl.DateTimeFormat('en-US', { timeZone: z, timeZoneName: 'longOffset', year: 'numeric',"
      " month: 'numeric', day: 'numeric', hour: 'numeric' }).format(t).replace(/\\u202f/g, ' '); for (const z of "
      "['Australia/Sydney', 'Australia/Adelaide', 'Pacific/Auckland', 'America/Argentina/Buenos_Aires', 'Asia/Dhaka', "
      "'Asia/Karachi', 'Asia/Seoul', 'Asia/Shanghai']) console.log([1987, 1992, 2000, 2008, 2009].map(y => f(z, "
      "Date.UTC(y, 0, 10, 6)) + ' ' + f(z, Date.UTC(y, 6, 10, 6))).join(', '))",
      "1/10/1987, 5 PM GMT+11:00 7/10/1987, 4 PM GMT+10:00, 1/10/1992, 5 PM GMT+11:00 7/10/1992, 4 PM GMT+10:00, "
      "1/10/2000, 5 PM GMT+11:00 7/10/2000, 4 PM GMT+10:00, 1/10/2008, 5 PM GMT+11:00 7/10/2008, 4 PM GMT+10:00, "
      "1/10/2009, 5 PM GMT+11:00 7/10/2009, 4 PM GMT+10:00|1/10/1987, 4 PM GMT+10:30 7/10/1987, 3 PM GMT+09:30, "
      "1/10/1992, 4 PM GMT+10:30 7/10/1992, 3 PM GMT+09:30, 1/10/2000, 4 PM GMT+10:30 7/10/2000, 3 PM GMT+09:30, "
      "1/10/2008, 4 PM GMT+10:30 7/10/2008, 3 PM GMT+09:30, 1/10/2009, 4 PM GMT+10:30 7/10/2009, 3 PM GMT+09:30|1/10/19"
      "87, 7 PM GMT+13:00 7/10/1987, 6 PM GMT+12:00, 1/10/1992, 7 PM GMT+13:00 7/10/1992, 6 PM GMT+12:00, 1/10/2000, "
      "7 PM GMT+13:00 7/10/2000, 6 PM GMT+12:00, 1/10/2008, 7 PM GMT+13:00 7/10/2008, 6 PM GMT+12:00, 1/10/2009, "
      "7 PM GMT+13:00 7/10/2009, 6 PM GMT+12:00|1/10/1987, 3 AM GMT-03:00 7/10/1987, 3 AM GMT-03:00, 1/10/1992, "
      "4 AM GMT-02:00 7/10/1992, 3 AM GMT-03:00, 1/10/2000, 3 AM GMT-03:00 7/10/2000, 3 AM GMT-03:00, 1/10/2008, "
      "4 AM GMT-02:00 7/10/2008, 3 AM GMT-03:00, 1/10/2009, 4 AM GMT-02:00 7/10/2009, 3 AM GMT-03:00|1/10/1987, "
      "12 PM GMT+06:00 7/10/1987, 12 PM GMT+06:00, 1/10/1992, 12 PM GMT+06:00 7/10/1992, 12 PM GMT+06:00, 1/10/2000, "
      "12 PM GMT+06:00 7/10/2000, 12 PM GMT+06:00, 1/10/2008, 12 PM GMT+06:00 7/10/2008, 12 PM GMT+06:00, 1/10/2009, "
      "12 PM GMT+06:00 7/10/2009, 1 PM GMT+07:00|1/10/1987, 11 AM GMT+05:00 7/10/1987, 11 AM GMT+05:00, 1/10/1992, "
      "11 AM GMT+05:00 7/10/1992, 11 AM GMT+05:00, 1/10/2000, 11 AM GMT+05:00 7/10/2000, 11 AM GMT+05:00, 1/10/2008, "
      "11 AM GMT+05:00 7/10/2008, 12 PM GMT+06:00, 1/10/2009, 11 AM GMT+05:00 7/10/2009, 12 PM GMT+06:00|1/10/1987, "
      "3 PM GMT+09:00 7/10/1987, 4 PM GMT+10:00, 1/10/1992, 3 PM GMT+09:00 7/10/1992, 3 PM GMT+09:00, 1/10/2000, "
      "3 PM GMT+09:00 7/10/2000, 3 PM GMT+09:00, 1/10/2008, 3 PM GMT+09:00 7/10/2008, 3 PM GMT+09:00, 1/10/2009, "
      "3 PM GMT+09:00 7/10/2009, 3 PM GMT+09:00|1/10/1987, 2 PM GMT+08:00 7/10/1987, 3 PM GMT+09:00, 1/10/1992, "
      "2 PM GMT+08:00 7/10/1992, 2 PM GMT+08:00, 1/10/2000, 2 PM GMT+08:00 7/10/2000, 2 PM GMT+08:00, 1/10/2008, "
      "2 PM GMT+08:00 7/10/2008, 2 PM GMT+08:00, 1/10/2009, 2 PM GMT+08:00 7/10/2009, 2 PM GMT+08:00" },
    { "const ny = new Intl.DateTimeFormat('en-US', { timeZone: 'America/New_York', hour: 'numeric', minute: 'numeric', "
      "timeZoneName: 'short' }); const t0 = Date.UTC(1974, 0, 6, 6, 59); console.log([t0, t0 + 60000, Date.UTC(1975, "
      "1, 23, 6, 59), Date.UTC(1975, 1, 23, 7), Date.UTC(1987, 3, 5, 6, 59), Date.UTC(1987, 3, 5, 7), Date.UTC(1986, "
      "3, 27, 6, 59), Date.UTC(1986, 3, 27, 7)].map(t => ny.format(t).replace(/\\u202f/g, ' ')).join(' | '))",
      "1:59 AM EST | 3:00 AM EDT | 1:59 AM EST | 3:00 AM EDT | 1:59 AM EST | 3:00 AM EDT | 1:59 AM EST | 3:00 AM EDT" },
    { "const f = (z, t) => new Intl.DateTimeFormat('es-ES', { timeZone: z, timeStyle: 'full' }).format(t); for "
      "(const z of ['America/Sao_Paulo', 'America/Mexico_City', 'Europe/Moscow']) console.log(f(z, Date.UTC(2010, "
      "0, 15, 12)) + ' / ' + f(z, Date.UTC(2012, 6, 15, 12)) + ' / ' + f(z, Date.UTC(2024, 6, 15, 12)))",
      "10:00:00 (hora de verano de Brasilia) / 9:00:00 (hora est\303\241ndar de Brasilia) / 9:00:00 (hora est\303\241nd"
      "ar de Brasilia)|6:00:00 (hora est\303\241ndar central) / 7:00:00 (hora de verano central) / 6:00:00 (hora "
      "est\303\241ndar central)|15:00:00 (hora est\303\241ndar de Mosc\303\272) / 16:00:00 (hora est\303\241ndar "
      "de Mosc\303\272) / 15:00:00 (hora est\303\241ndar de Mosc\303\272)" },
    { "const f = (z, t) => new Intl.DateTimeFormat('pt-BR', { timeZone: z, timeZoneName: 'long', hour: 'numeric' "
      "}).format(t); for (const z of ['America/Sao_Paulo', 'America/Mexico_City']) console.log([2000, 2018, 2019, "
      "2021].map(y => f(z, Date.UTC(y, 0, 15, 12))).join(', '))",
      "10 Hor\303\241rio de Ver\303\243o de Bras\303\255lia, 10 Hor\303\241rio de Ver\303\243o de Bras\303\255lia, "
      "10 Hor\303\241rio de Ver\303\243o de Bras\303\255lia, 09 Hor\303\241rio Padr\303\243o de Bras\303\255lia|06 "
      "Hor\303\241rio Padr\303\243o Central, 06 Hor\303\241rio Padr\303\243o Central, 06 Hor\303\241rio Padr\303\243o "
      "Central, 06 Hor\303\241rio Padr\303\243o Central" },
    { "const p = new Intl.DateTimeFormat('it-IT', { timeZone: 'Europe/Rome', timeZoneName: 'short', hour: 'numeric', "
      "minute: 'numeric' }).formatToParts(Date.UTC(1979, 6, 1, 12)); console.log(p.map(x => x.type + '=' + x.value).joi"
      "n(','))",
      "hour=14,literal=:,minute=00,literal= ,timeZoneName=CEST" },
    { "const f = (z, t) => new Date(t).toLocaleTimeString('en-US', { timeZone: z }).replace(/\\u202f/g, ' '); console.l"
      "og(['Asia/Tokyo', 'Asia/Hong_Kong', 'Asia/Taipei', 'Asia/Manila', 'Asia/Singapore', 'Asia/Kuala_Lumpur', "
      "'Asia/Ho_Chi_Minh', 'Asia/Jakarta', 'Asia/Kathmandu', 'Asia/Kolkata'].map(z => f(z, Date.UTC(1975, 6, 1, "
      "12)) + '/' + f(z, Date.UTC(1985, 6, 1, 12))).join(', '))",
      "9:00:00 PM/9:00:00 PM, 9:00:00 PM/8:00:00 PM, 9:00:00 PM/8:00:00 PM, 8:00:00 PM/8:00:00 PM, 7:30:00 PM/8:00:00 "
      "PM, 7:30:00 PM/8:00:00 PM, 7:00:00 PM/7:00:00 PM, 7:00:00 PM/7:00:00 PM, 5:30:00 PM/5:30:00 PM, 5:30:00 "
      "PM/5:30:00 PM" },
    { "const f = (z, t) => new Date(t).toLocaleTimeString('en-US', { timeZone: z, timeZoneName: 'short' }).replace(/\\u"
      "202f/g, ' '); console.log(['Africa/Tunis', 'Africa/Algiers', 'Africa/Lagos', 'Africa/Nairobi', 'Africa/Johannesb"
      "urg', 'Africa/Maputo', 'Africa/Accra'].map(z => f(z, Date.UTC(1978, 6, 1, 12)) + '/' + f(z, Date.UTC(2008, "
      "6, 1, 12))).join(', '))",
      "2:00:00 PM GMT+2/2:00:00 PM GMT+2, 2:00:00 PM GMT+2/1:00:00 PM GMT+1, 1:00:00 PM GMT+1/1:00:00 PM GMT+1, "
      "3:00:00 PM GMT+3/3:00:00 PM GMT+3, 2:00:00 PM GMT+2/2:00:00 PM GMT+2, 2:00:00 PM GMT+2/2:00:00 PM GMT+2, "
      "12:00:00 PM GMT/12:00:00 PM GMT" },
    { 0, 0 }
};

static const acase_t k_tz_generic[] = {
    { "const z = ['America/New_York', 'Europe/Paris', 'Indian/Mauritius', 'Asia/Kolkata', 'UTC', 'America/Sao_Paulo', "
      "'Asia/Tokyo', 'Australia/Sydney', 'Pacific/Auckland', 'Africa/Abidjan']; for (const l of ['en-US', 'en-GB', "
      "'fr-FR', 'de-DE']) for (const h of [z.slice(0, 5), z.slice(5)]) console.log(l, h.map(x => new Intl.DateTimeForma"
      "t(l, { timeZone: x, timeZoneName: 'shortGeneric' }).format(Date.UTC(2026, 6, 1)) + ' ~ ' + new Intl.DateTimeForm"
      "at(l, { timeZone: x, timeZoneName: 'longGeneric' }).format(Date.UTC(2026, 6, 1))).join(' | '))",
      "en-US 6/30/2026, ET ~ 6/30/2026, Eastern Time | 7/1/2026, France Time ~ 7/1/2026, Central European Time "
      "| 7/1/2026, Mauritius Time ~ 7/1/2026, Mauritius Standard Time | 7/1/2026, India Time ~ 7/1/2026, India "
      "Standard Time | 7/1/2026, GMT+0 ~ 7/1/2026, GMT+00:00|en-US 6/30/2026, S\303\243o Paulo Time ~ 6/30/2026, "
      "Brasilia Standard Time | 7/1/2026, Japan Time ~ 7/1/2026, Japan Standard Time | 7/1/2026, Sydney Time ~ "
      "7/1/2026, Australian Eastern Time | 7/1/2026, New Zealand Time ~ 7/1/2026, New Zealand Time | 7/1/2026, "
      "GMT ~ 7/1/2026, Greenwich Mean Time|en-GB 30/06/2026, New York Time ~ 30/06/2026, Eastern Time | 01/07/2026, "
      "CET ~ 01/07/2026, Central European Time | 01/07/2026, Mauritius Time ~ 01/07/2026, Mauritius Standard Time "
      "| 01/07/2026, India Time ~ 01/07/2026, India Standard Time | 01/07/2026, GMT+0 ~ 01/07/2026, GMT+00:00|en-GB "
      "30/06/2026, S\303\243o Paulo Time ~ 30/06/2026, Brasilia Standard Time | 01/07/2026, Japan Time ~ 01/07/2026, "
      "Japan Standard Time | 01/07/2026, Sydney Time ~ 01/07/2026, Australian Eastern Time | 01/07/2026, New Zealand "
      "Time ~ 01/07/2026, New Zealand Time | 01/07/2026, GMT ~ 01/07/2026, Greenwich Mean Time|fr-FR 30/06/2026 "
      "heure : New York ~ 30/06/2026 heure de l\342\200\231Est nord-am\303\251ricain | 01/07/2026 heure : France "
      "~ 01/07/2026 heure d\342\200\231Europe centrale | 01/07/2026 heure : Maurice ~ 01/07/2026 heure normale "
      "de Maurice | 01/07/2026 heure : Inde ~ 01/07/2026 heure de l\342\200\231Inde | 01/07/2026 UTC+0 ~ 01/07/2026 "
      "UTC+00:00|fr-FR 30/06/2026 heure : S\303\243o Paulo ~ 30/06/2026 heure normale de Brasilia | 01/07/2026 "
      "heure : Japon ~ 01/07/2026 heure normale du Japon | 01/07/2026 heure : Sydney ~ 01/07/2026 heure de l\342\200\231"
      "Est de l\342\200\231Australie | 01/07/2026 heure : Nouvelle-Z\303\251lande ~ 01/07/2026 heure de la Nouvelle-Z\303"
      "\251lande | 01/07/2026 heure : C\303\264te d\342\200\231Ivoire ~ 01/07/2026 heure moyenne de Greenwich|de-DE "
      "30.6.2026, New York (Ortszeit) ~ 30.6.2026, Nordamerikanische Ostk\303\274stenzeit | 1.7.2026, MEZ ~ 1.7.2026, "
      "Mitteleurop\303\244ische Zeit | 1.7.2026, Mauritius (Ortszeit) ~ 1.7.2026, Mauritius-Normalzeit | 1.7.2026, "
      "Indien (Ortszeit) ~ 1.7.2026, Indische Normalzeit | 1.7.2026, GMT+0 ~ 1.7.2026, GMT+00:00|de-DE 30.6.2026, "
      "S\303\243o Paulo (Ortszeit) ~ 30.6.2026, Bras\303\255lia-Normalzeit | 1.7.2026, Japan (Ortszeit) ~ 1.7.2026, "
      "Japanische Normalzeit | 1.7.2026, Sydney (Ortszeit) ~ 1.7.2026, Ostaustralische Zeit | 1.7.2026, Neuseeland "
      "(Ortszeit) ~ 1.7.2026, Neuseeland-Zeit | 1.7.2026, C\303\264te d\342\200\231Ivoire (Ortszeit) ~ 1.7.2026, "
      "Mittlere Greenwich-Zeit" },
    { "const z = ['America/New_York', 'Europe/Paris', 'Indian/Mauritius', 'Asia/Kolkata', 'UTC', 'America/Sao_Paulo', "
      "'Asia/Tokyo', 'Australia/Sydney', 'Pacific/Auckland', 'Africa/Abidjan']; for (const l of ['es-ES', 'it-IT', "
      "'pt-BR']) for (const h of [z.slice(0, 5), z.slice(5)]) console.log(l, h.map(x => new Intl.DateTimeFormat(l, "
      "{ timeZone: x, timeZoneName: 'shortGeneric' }).format(Date.UTC(2026, 0, 1)) + ' ~ ' + new Intl.DateTimeFormat(l,"
      " { timeZone: x, timeZoneName: 'longGeneric' }).format(Date.UTC(2026, 0, 1))).join(' | '))",
      "es-ES 31/12/2025, hora de Nueva York ~ 31/12/2025, hora oriental | 1/1/2026, CET ~ 1/1/2026, hora de Europa "
      "central | 1/1/2026, hora de Mauricio ~ 1/1/2026, hora est\303\241ndar de Mauricio | 1/1/2026, hora de India "
      "~ 1/1/2026, hora est\303\241ndar de la India | 1/1/2026, GMT+0 ~ 1/1/2026, GMT+00:00|es-ES 31/12/2025, hora "
      "de S\303\243o Paulo ~ 31/12/2025, hora est\303\241ndar de Brasilia | 1/1/2026, hora de Jap\303\263n ~ 1/1/2026, "
      "hora est\303\241ndar de Jap\303\263n | 1/1/2026, hora de S\303\255dney ~ 1/1/2026, hora de Australia oriental "
      "| 1/1/2026, hora de Nueva Zelanda ~ 1/1/2026, hora de Nueva Zelanda | 1/1/2026, GMT ~ 1/1/2026, hora del "
      "meridiano de Greenwich|it-IT 31/12/2025, Ora New York ~ 31/12/2025, Ora orientale USA | 01/01/2026, CET "
      "~ 01/01/2026, Ora dell\342\200\231Europa centrale | 01/01/2026, Ora Mauritius ~ 01/01/2026, Ora standard "
      "delle Mauritius | 01/01/2026, Ora India ~ 01/01/2026, Ora standard dell\342\200\231India | 01/01/2026, GMT+0 "
      "~ 01/01/2026, GMT+00:00|it-IT 31/12/2025, Ora San Paolo ~ 31/12/2025, Ora standard di Brasilia | 01/01/2026, "
      "Ora Giappone ~ 01/01/2026, Ora standard del Giappone | 01/01/2026, Ora Sydney ~ 01/01/2026, Ora dell\342\200\231"
      "Australia orientale | 01/01/2026, Ora Nuova Zelanda ~ 01/01/2026, Ora della Nuova Zelanda | 01/01/2026, "
      "Ora Costa d\342\200\231Avorio ~ 01/01/2026, Ora del meridiano di Greenwich|pt-BR 31/12/2025, Hor\303\241rio "
      "Nova York ~ 31/12/2025, Hor\303\241rio do Leste | 01/01/2026, Hor\303\241rio Fran\303\247a ~ 01/01/2026, "
      "Hor\303\241rio da Europa Central | 01/01/2026, Hor\303\241rio Maur\303\255cio ~ 01/01/2026, Hor\303\241rio "
      "Padr\303\243o de Maur\303\255cio | 01/01/2026, Hor\303\241rio \303\215ndia ~ 01/01/2026, Hor\303\241rio "
      "Padr\303\243o da \303\215ndia | 01/01/2026, GMT+0 ~ 01/01/2026, GMT+00:00|pt-BR 31/12/2025, BRT ~ 31/12/2025, "
      "Hor\303\241rio Padr\303\243o de Bras\303\255lia | 01/01/2026, Hor\303\241rio Jap\303\243o ~ 01/01/2026, "
      "Hor\303\241rio Padr\303\243o do Jap\303\243o | 01/01/2026, Hor\303\241rio Sydney ~ 01/01/2026, Hor\303\241rio "
      "da Austr\303\241lia Oriental | 01/01/2026, Hor\303\241rio Nova Zel\303\242ndia ~ 01/01/2026, Hor\303\241rio "
      "da Nova Zel\303\242ndia | 01/01/2026, Hor\303\241rio Costa do Marfim ~ 01/01/2026, Hor\303\241rio do Meridiano "
      "de Greenwich" },
    { "const f = (z, t, k) => new Intl.DateTimeFormat('en-US', { timeZone: z, timeZoneName: k }).formatToParts(t).find("
      "p => p.type === 'timeZoneName').value; for (const z of ['America/Sao_Paulo', 'Indian/Mauritius', 'Europe/Moscow'"
      ", 'America/Mexico_City', 'Asia/Tehran']) console.log([2008, 2009, 2012, 2018, 2023].map(y => f(z, Date.UTC(y, "
      "6, 1), 'longGeneric')).join(', '))",
      "Brasilia Time, Brasilia Time, Brasilia Time, Brasilia Time, Brasilia Standard Time|Mauritius Time, Mauritius "
      "Time, Mauritius Standard Time, Mauritius Standard Time, Mauritius Standard Time|Moscow Time, Moscow Time, "
      "Moscow Standard Time, Moscow Standard Time, Moscow Standard Time|Central Time, Central Time, Central Time, "
      "Central Time, Central Standard Time|Iran Time, Iran Time, Iran Time, Iran Time, Iran Standard Time" },
    { "const f = (l, t) => new Intl.DateTimeFormat(l, { timeZone: 'Africa/Algiers', timeZoneName: 'shortGeneric' "
      "}).format(t); for (const l of ['en-GB', 'de-DE', 'es-ES', 'it-IT', 'en-US', 'fr-FR']) console.log(f(l, Date.UTC("
      "2026, 0, 15)) + ' / ' + f(l, Date.UTC(2026, 6, 15)))",
      "15/01/2026, CET / 15/07/2026, CET (Algiers)|15.1.2026, MEZ / 15.7.2026, MEZ (Algier)|15/1/2026, CET / 15/7/2026,"
      " CET (Argel)|15/01/2026, CET / 15/07/2026, CET (Algeri)|1/15/2026, Algeria Time / 7/15/2026, Algeria Time|15/01/"
      "2026 heure : Alg\303\251rie / 15/07/2026 heure : Alg\303\251rie" },
    { "const d = new Intl.DateTimeFormat('en-US', { timeZone: 'America/Los_Angeles', timeZoneName: 'longGeneric', "
      "hour: 'numeric' }); console.log(d.format(Date.UTC(2026, 0, 1, 20)).replace(/\\u202f/g, ' '), JSON.stringify(d.re"
      "solvedOptions().timeZoneName), d.formatToParts(0).map(p => p.type).join(','))",
      "12 PM Pacific Time \"longGeneric\" hour,literal,dayPeriod,literal,timeZoneName" },
    { "const f = k => ['+04:00', '-03:30', 'Etc/GMT+5', 'Etc/GMT-14'].map(z => new Intl.DateTimeFormat('fr-FR', "
      "{ timeZone: z, timeZoneName: k }).format(0)).join(', '); console.log(f('shortGeneric') + ' | ' + f('longGeneric'"
      "))",
      "01/01/1970 UTC+4, 31/12/1969 UTC\342\210\2223:30, 31/12/1969 UTC\342\210\2225, 01/01/1970 UTC+14 | 01/01/1970 "
      "UTC+04:00, 31/12/1969 UTC\342\210\22203:30, 31/12/1969 UTC\342\210\22205:00, 01/01/1970 UTC+14:00" },
    { "const f = (z, l) => new Date(Date.UTC(2026, 3, 1, 9)).toLocaleString(l, { timeZone: z, timeZoneName: 'longGeneri"
      "c' }).replace(/\\u202f/g, ' '); for (const z of ['Europe/London', 'Europe/Dublin', 'Europe/Lisbon', 'Atlantic/Re"
      "ykjavik', 'Atlantic/Azores']) console.log(f(z, 'en-GB') + ' / ' + f(z, 'es-ES'))",
      "01/04/2026, 10:00:00 United Kingdom Time / 1/4/2026, 10:00:00 (hora de Reino Unido)|01/04/2026, 10:00:00 "
      "Ireland Time / 1/4/2026, 10:00:00 (hora de Irlanda)|01/04/2026, 10:00:00 Western European Time / 1/4/2026, "
      "10:00:00 (hora de Europa occidental)|01/04/2026, 09:00:00 Greenwich Mean Time / 1/4/2026, 9:00:00 (hora "
      "del meridiano de Greenwich)|01/04/2026, 09:00:00 Azores Time / 1/4/2026, 9:00:00 (hora de las Azores)" },
    { "const f = (z, l, k) => new Date(Date.UTC(2026, 9, 1, 9)).toLocaleTimeString(l, { timeZone: z, timeZoneName: "
      "k }).replace(/\\u202f/g, ' '); for (const z of ['America/Toronto', 'America/Los_Angeles', 'America/Halifax', "
      "'America/Phoenix', 'Pacific/Honolulu', 'America/Anchorage']) console.log(f(z, 'en-US', 'shortGeneric') + "
      "' / ' + f(z, 'fr-FR', 'longGeneric'))",
      "5:00:00 AM ET / 05:00:00 heure de l\342\200\231Est nord-am\303\251ricain|2:00:00 AM PT / 02:00:00 heure "
      "du Pacifique nord-am\303\251ricain|6:00:00 AM AT / 06:00:00 heure de l\342\200\231Atlantique|2:00:00 AM "
      "MST / 02:00:00 heure normale des Rocheuses|11:00:00 PM HST / 23:00:00 heure normale d\342\200\231Hawa\303\257 "
      "- Al\303\251outiennes|1:00:00 AM AKT / 01:00:00 heure de l\342\200\231Alaska" },
    { "const f = (z) => [1990, 2000, 2010].map(y => new Intl.DateTimeFormat('de-DE', { timeZone: z, timeZoneName: "
      "'longGeneric' }).format(Date.UTC(y, 0, 15))).join(', '); for (const z of ['America/New_York', 'Europe/Berlin', "
      "'Asia/Shanghai', 'Australia/Brisbane', 'Australia/Perth']) console.log(f(z))",
      "14.1.1990, Nordamerikanische Ostk\303\274stenzeit, 14.1.2000, Nordamerikanische Ostk\303\274stenzeit, 14.1.2010,"
      " Nordamerikanische Ostk\303\274stenzeit|15.1.1990, Mitteleurop\303\244ische Zeit, 15.1.2000, Mitteleurop\303\244"
      "ische Zeit, 15.1.2010, Mitteleurop\303\244ische Zeit|15.1.1990, Chinesische Zeit, 15.1.2000, Chinesische "
      "Normalzeit, 15.1.2010, Chinesische Normalzeit|15.1.1990, Ostaustralische Zeit, 15.1.2000, Ostaustralische "
      "Normalzeit, 15.1.2010, Ostaustralische Normalzeit|15.1.1990, Westaustralische Normalzeit, 15.1.2000, Westaustral"
      "ische Normalzeit, 15.1.2010, Westaustralische Normalzeit" },
    { 0, 0 }
};

static const acase_t k_tz_join[] = {
    { "const t = Date.UTC(1982, 9, 10, 1, 2, 3); for (const l of ['fr-FR', 'en-US', 'en-GB', 'de-DE', 'es-ES', "
      "'it-IT', 'pt-BR']) console.log(l, [{year:'numeric',month:'numeric',day:'numeric',hour:'numeric',minute:'numeric'"
      "},{month:'numeric',day:'numeric',hour:'numeric'},{year:'numeric',month:'short',day:'numeric',hour:'numeric',minu"
      "te:'numeric'},{year:'numeric',month:'long',day:'numeric',hour:'numeric'},{weekday:'long',hour:'numeric'},{year:'"
      "numeric',month:'2-digit',day:'2-digit',hour:'2-digit',minute:'2-digit',second:'2-digit'}].map(o => new Intl.Date"
      "TimeFormat(l, {...o, timeZone: 'UTC'}).format(t)).join(' | ').replace(/\\u202f/g, ' '))",
      "fr-FR 10/10/1982 01:02 | 10/10 01 h | 10 oct. 1982, 01:02 | 10 octobre 1982 \303\240 01 h | dimanche 01 "
      "h | 10/10/1982 01:02:03|en-US 10/10/1982, 1:02 AM | 10/10, 1 AM | Oct 10, 1982, 1:02 AM | October 10, 1982 "
      "at 1 AM | Sunday 1 AM | 10/10/1982, 01:02:03 AM|en-GB 10/10/1982, 01:02 | 10/10, 01 | 10 Oct 1982, 01:02 "
      "| 10 October 1982 at 01 | Sunday, 01 | 10/10/1982, 01:02:03|de-DE 10.10.1982, 01:02 | 10.10., 01 Uhr | 10. "
      "Okt. 1982, 01:02 | 10. Oktober 1982 um 01 Uhr | Sonntag, 01 Uhr | 10.10.1982, 01:02:03|es-ES 10/10/1982, "
      "1:02 | 10/10, 1 | 10 oct 1982, 1:02 | 10 de octubre de 1982 a las 1 | domingo, 1 | 10/10/1982, 01:02:03|it-IT "
      "10/10/1982, 01:02 | 10/10, 1 | 10 ott 1982, 01:02 | 10 ottobre 1982 alle ore 1 | domenica, 1 | 10/10/1982, "
      "01:02:03|pt-BR 10/10/1982, 01:02 | 10/10, 01 | 10 de out. de 1982, 01:02 | 10 de outubro de 1982 \303\240s "
      "01 | domingo, 01 | 10/10/1982, 01:02:03" },
    { "const t = Date.UTC(1982, 9, 10, 13, 2, 3); for (const l of ['fr-FR', 'en-US', 'en-GB', 'de-DE', 'es-ES', "
      "'it-IT', 'pt-BR']) console.log(l, [{year:'numeric',hour:'numeric'},{month:'long',hour:'numeric'},{month:'short',"
      "day:'numeric',hour:'numeric',minute:'2-digit'},{year:'numeric',month:'short',hour:'numeric'},{day:'numeric',hour"
      ":'numeric'},{weekday:'short',day:'numeric',month:'short',hour:'numeric',minute:'numeric'},{weekday:'long',year:'"
      "numeric',month:'long',day:'numeric',hour:'numeric',minute:'numeric'},{year:'2-digit',month:'2-digit',day:'2-digi"
      "t',hour:'numeric',minute:'numeric',hour12:false},{weekday:'long',hour:'numeric',minute:'numeric'}].map(o "
      "=> new Intl.DateTimeFormat(l, {...o, timeZone: 'UTC'}).format(t)).join(' | ').replace(/\\u202f/g, ' '))",
      "fr-FR 1982 13 h | octobre \303\240 13 h | 10 oct., 13:02 | oct. 1982, 13 h | 10 13 h | dim. 10 oct., 13:02 "
      "| dimanche 10 octobre 1982 \303\240 13:02 | 10/10/82 13:02 | dimanche 13:02|en-US 1982, 1 PM | October at "
      "1 PM | Oct 10, 1:02 PM | Oct 1982, 1 PM | 10, 1 PM | Sun, Oct 10, 1:02 PM | Sunday, October 10, 1982 at "
      "1:02 PM | 10/10/82, 13:02 | Sunday 1:02 PM|en-GB 1982, 13 | October at 13 | 10 Oct, 13:02 | Oct 1982, 13 "
      "| 10, 13 | Sun 10 Oct, 13:02 | Sunday, 10 October 1982 at 13:02 | 10/10/82, 13:02 | Sunday 13:02|de-DE 1982, "
      "13 Uhr | Oktober um 13 Uhr | 10. Okt., 13:02 | Okt. 1982, 13 Uhr | 10, 13 Uhr | So., 10. Okt., 13:02 | Sonntag, "
      "10. Oktober 1982 um 13:02 | 10.10.82, 13:02 | Sonntag, 13:02|es-ES 1982, 13 | octubre a las 13 | 10 oct, "
      "13:02 | oct 1982, 13 | 10, 13 | dom, 10 oct, 13:02 | domingo, 10 de octubre de 1982, 13:02 | 10/10/82, 13:02 "
      "| domingo, 13:02|it-IT 1982, 13 | ottobre alle ore 13 | 10 ott, 13:02 | ott 1982, 13 | 10, 13 | dom 10 ott, "
      "13:02 | domenica 10 ottobre 1982 alle ore 13:02 | 10/10/82, 13:02 | domenica 13:02|pt-BR 1982, 13 | outubro "
      "\303\240s 13 | 10 de out., 13:02 | out. de 1982, 13 | 10, 13 | dom., 10 de out., 13:02 | domingo, 10 de "
      "outubro de 1982 \303\240s 13:02 | 10/10/82, 13:02 | domingo, 13:02" },
    { "for (const l of ['it-IT', 'es-ES', 'pt-BR', 'de-DE', 'fr-FR', 'en-GB']) console.log(l, new Intl.DateTimeFormat(l"
      ", {hour:'numeric',timeZone:'UTC'}).format(3600000), new Intl.DateTimeFormat(l, {day:'numeric',hour:'numeric',tim"
      "eZone:'UTC'}).format(3600000), new Intl.DateTimeFormat(l, {month:'long',day:'numeric',hour:'numeric',minute:'num"
      "eric',timeZone:'UTC'}).format(3600000), new Intl.DateTimeFormat(l, {hour:'numeric'}).resolvedOptions().hour)",
      "it-IT 1 1, 1 1 gennaio alle ore 01:00 numeric|es-ES 1 1, 1 1 de enero a las 1:00 numeric|pt-BR 01 1, 01 "
      "1 de janeiro \303\240s 01:00 2-digit|de-DE 01 Uhr 1, 01 Uhr 1. Januar um 01:00 2-digit|fr-FR 01 h 1 01 h "
      "1 janvier \303\240 01:00 2-digit|en-GB 01 1, 01 1 January at 01:00 2-digit" },
    { "const t = Date.UTC(2026, 0, 1, 5, 6, 7); for (const l of ['fr-FR', 'en-GB', 'de-DE', 'es-ES', 'it-IT', 'pt-BR'])"
      " console.log(l, ['short', 'long', 'shortOffset', 'longOffset', 'shortGeneric', 'longGeneric'].map(k => new "
      "Intl.DateTimeFormat(l, {hour:'numeric',minute:'numeric',second:'numeric',timeZoneName:k,timeZone:'Europe/Paris'}"
      ").format(t)).join(' | '))",
      "fr-FR 6:06:07 UTC+1 | 6:06:07 heure normale d\342\200\231Europe centrale | 06:06:07 UTC+1 | 06:06:07 UTC+01:00 "
      "| 06:06:07 heure : France | 06:06:07 heure d\342\200\231Europe centrale|en-GB 6:06:07 CET | 6:06:07 Central "
      "European Standard Time | 06:06:07 GMT+1 | 06:06:07 GMT+01:00 | 06:06:07 CET | 06:06:07 Central European "
      "Time|de-DE 6:06:07 MEZ | 6:06:07 Mitteleurop\303\244ische Normalzeit | 06:06:07 GMT+1 | 06:06:07 GMT+01:00 "
      "| 06:06:07 MEZ | 06:06:07 Mitteleurop\303\244ische Zeit|es-ES 6:06:07 CET | 6:06:07 (hora est\303\241ndar "
      "de Europa central) | 6:06:07 GMT+1 | 6:06:07 GMT+01:00 | 6:06:07 CET | 6:06:07 (hora de Europa central)|it-IT "
      "6:06:07 CET | 6:06:07 Ora standard dell\342\200\231Europa centrale | 06:06:07 GMT+1 | 06:06:07 GMT+01:00 "
      "| 06:06:07 CET | 06:06:07 Ora dell\342\200\231Europa centrale|pt-BR 6:06:07 GMT+1 | 6:06:07 Hor\303\241rio "
      "Padr\303\243o da Europa Central | 06:06:07 GMT+1 | 06:06:07 GMT+01:00 | 06:06:07 Hor\303\241rio Fran\303\247a "
      "| 06:06:07 Hor\303\241rio da Europa Central" },
    { "const p = new Intl.DateTimeFormat('en-US', { timeZone: 'Asia/Tokyo', year: 'numeric', month: 'short', day: "
      "'numeric', hour: 'numeric', minute: '2-digit', timeZoneName: 'shortGeneric' }).formatToParts(Date.UTC(2026, "
      "4, 5, 3, 4)); console.log(p.map(x => x.type + '=' + x.value).join(',').replace(/\\u202f/g, ' '))",
      "month=May,literal= ,day=5,literal=, ,year=2026,literal=, ,hour=12,literal=:,minute=04,literal= ,dayPeriod=PM,lit"
      "eral= ,timeZoneName=Japan Time" },
    { 0, 0 }
};

static void test_against_node(void) {
    run_cases(k_tz_hist);
    run_cases(k_tz_generic);
    run_cases(k_tz_join);
}

/* a resolved zone; a name the table lacks is counted and checked at the
 * end of each test (unity's asserts return from void functions only) */
static int g_lookup_fail;
static js_tz_t zone(const char *name) {
    js_tz_t z;
    if (!js_tz_lookup(name, (int)strlen(name), &z)) { printf("  no zone %s\n", name); g_lookup_fail++; }
    return z;
}

/* every offset change node reports from 1970 to 2037, for every zone of
 * the table: the offset one minute before, at the change, and in the
 * middle of the span that follows */
static void test_transitions_match_node(void) {
    int i, j, bad = 0, checked = 0;
    for (i = 0; i < TZV_ZONES; i++) {
        const tzz_t *v = &k_tzv[i];
        js_tz_t z = zone(v->zone);
        int prev = v->first;
        int32_t from = 0;
        if (js_tz_offset(&z, 0, 0) != prev) { printf("  %s at 1970: %d want %d\n", v->zone, js_tz_offset(&z, 0, 0), prev); bad++; }
        for (j = 0; j < v->n; j++) {
            int32_t t = v->v[j].at, mid = from + (t - from) / 2;
            int a = js_tz_offset(&z, t - 1, 0), b = js_tz_offset(&z, t, 0), m = js_tz_offset(&z, mid, 0);
            checked += 3;
            if (a != prev || b != v->v[j].off || m != prev) {
                if (bad < 20) printf("  %s change %d at %ld: before %d at %d mid %d, want %d %d\n", v->zone, j, (long)t, a, b, m, prev, v->v[j].off);
                bad++;
            }
            prev = v->v[j].off;
            from = t;
        }
    }
    TEST_ASSERT_EQUAL(0, bad);
    TEST_ASSERT_TRUE(checked > 13000);
    TEST_ASSERT_EQUAL(0, g_lookup_fail);
}

/* the period table: one period for a zone that never changed since
 * 1970, many for Brazil (a new decree almost every year) */
static void test_period_counts(void) {
    js_tz_t a = zone("Asia/Kolkata"), b = zone("America/Sao_Paulo"), c = zone("America/New_York"), d = zone("UTC");
    TEST_ASSERT_EQUAL(1, js_tz_periods(a.zone));
    TEST_ASSERT_EQUAL(1, js_tz_periods(d.zone));
    TEST_ASSERT_TRUE(js_tz_periods(b.zone) > 20);
    TEST_ASSERT_TRUE(js_tz_periods(c.zone) >= 5);
    TEST_ASSERT_EQUAL(0, js_tz_periods(-1));
    TEST_ASSERT_EQUAL(0, js_tz_periods(1000));
    TEST_ASSERT_EQUAL(0, g_lookup_fail);
}

/* minutes since the epoch of a UTC date */
static int32_t mins_of(int y, int mo, int d, int h, int mi) {
    int32_t days, era, yoe, doy, doe;
    int yy = y - (mo <= 2);
    era = (yy >= 0 ? yy : yy - 399) / 400;
    yoe = yy - era * 400;
    doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    days = era * 146097 + doe - 719468;
    return days * 1440 + h * 60 + mi;
}

/* the generic name switch: daylight time at the instant or within 184
 * days each way (ICU's kDstCheckRange) */
static void test_dst_near(void) {
    js_tz_t mu = zone("Indian/Mauritius"), ny = zone("America/New_York"), mo = zone("Europe/Moscow"), fx = zone("+04:00");
    int32_t start = mins_of(2008, 10, 25, 22, 0);          /* Mauritius summer time began */
    int dst;
    TEST_ASSERT_EQUAL(240, js_tz_offset(&mu, start - 1, &dst));
    TEST_ASSERT_EQUAL(0, dst);
    TEST_ASSERT_EQUAL(300, js_tz_offset(&mu, start, &dst));
    TEST_ASSERT_EQUAL(1, dst);
    TEST_ASSERT_EQUAL(1, js_tz_dst_near(&mu, start - 184 * 1440));
    TEST_ASSERT_EQUAL(0, js_tz_dst_near(&mu, start - 184 * 1440 - 1));
    TEST_ASSERT_EQUAL(0, js_tz_dst_near(&mu, mins_of(2026, 7, 1, 0, 0)));
    TEST_ASSERT_EQUAL(1, js_tz_dst_near(&mu, mins_of(2009, 9, 1, 0, 0)));    /* ended 2009-03-28: 157 days */
    TEST_ASSERT_EQUAL(0, js_tz_dst_near(&mu, mins_of(2009, 10, 15, 0, 0)));  /* 201 days */
    TEST_ASSERT_EQUAL(1, js_tz_dst_near(&ny, mins_of(2026, 1, 15, 0, 0)));
    TEST_ASSERT_EQUAL(0, js_tz_dst_near(&mo, mins_of(2012, 7, 1, 0, 0)));     /* permanent +4 */
    TEST_ASSERT_EQUAL(1, js_tz_dst_near(&mo, mins_of(2010, 1, 15, 0, 0)));
    TEST_ASSERT_EQUAL(0, js_tz_dst_near(&fx, mins_of(2026, 7, 1, 0, 0)));
    TEST_ASSERT_EQUAL(0, g_lookup_fail);
}

/* the last period goes on after 2037 (as ICU's final rule), also for a
 * zone whose rule changed many times; the first one before 1970 */
static void test_far_and_old_dates(void) {
    js_tz_t ny = zone("America/New_York"), sp = zone("America/Sao_Paulo"), eu = zone("Europe/Paris"), au = zone("Australia/Sydney");
    int dst;
    TEST_ASSERT_EQUAL(-240, js_tz_offset(&ny, mins_of(2100, 7, 1, 12, 0), &dst));
    TEST_ASSERT_EQUAL(1, dst);
    TEST_ASSERT_EQUAL(-300, js_tz_offset(&ny, mins_of(2100, 11, 7, 6, 0), 0));    /* first Sunday of November 2100 */
    TEST_ASSERT_EQUAL(-240, js_tz_offset(&ny, mins_of(2100, 11, 7, 5, 59), 0));
    TEST_ASSERT_EQUAL(-180, js_tz_offset(&sp, mins_of(2100, 1, 15, 12, 0), 0));
    TEST_ASSERT_EQUAL(120, js_tz_offset(&eu, mins_of(3000, 7, 1, 12, 0), 0));
    TEST_ASSERT_EQUAL(660, js_tz_offset(&au, mins_of(2500, 1, 1, 0, 0), 0));
    TEST_ASSERT_EQUAL(600, js_tz_offset(&au, mins_of(2500, 7, 1, 0, 0), 0));
    /* kept difference: before 1970 the 1970 period applies. node gives
     * +06:30 for Kolkata in 1943 (war time); the guest gives +05:30 */
    {
        js_tz_t k = zone("Asia/Kolkata");
        TEST_ASSERT_EQUAL(330, js_tz_offset(&k, mins_of(1943, 7, 1, 0, 0), 0));
    }
    TEST_ASSERT_EQUAL(0, g_lookup_fail);
}

/* the year boundary: Dhaka's 2009 summer time ended at midnight local
 * time on 2010-01-01 (17:00 UTC on 2009-12-31), a transition of the UTC
 * year 2009 written at 24:00 of December 31 */
static void test_year_boundary(void) {
    js_tz_t dh = zone("Asia/Dhaka");
    TEST_ASSERT_EQUAL(420, js_tz_offset(&dh, mins_of(2009, 12, 31, 16, 59), 0));
    TEST_ASSERT_EQUAL(360, js_tz_offset(&dh, mins_of(2009, 12, 31, 17, 0), 0));
    TEST_ASSERT_EQUAL(360, js_tz_offset(&dh, mins_of(2010, 7, 1, 0, 0), 0));
    TEST_ASSERT_EQUAL(0, g_lookup_fail);
}

/* names that changed with the metazone: the entry valid at the instant */
static void test_names_by_date(void) {
    js_tz_t kv = zone("Europe/Kyiv"), li = zone("Europe/Lisbon");
    char b[96];
    js_tz_name(&kv, TZL_DE, TZN_SHORT, mins_of(1985, 7, 1, 12, 0), b, (int)sizeof(b));
    TEST_ASSERT_EQUAL_STRING("GMT+4", b);   /* Moscow summer time then */
    js_tz_name(&kv, TZL_DE, TZN_SHORT, mins_of(2015, 7, 1, 12, 0), b, (int)sizeof(b));
    TEST_ASSERT_EQUAL_STRING("OESZ", b);
    js_tz_name(&li, TZL_ENGB, TZN_SHORT, mins_of(1975, 7, 1, 12, 0), b, (int)sizeof(b));
    TEST_ASSERT_EQUAL_STRING("CET", b);
    js_tz_name(&li, TZL_ENGB, TZN_SHORT, mins_of(2015, 7, 1, 12, 0), b, (int)sizeof(b));
    TEST_ASSERT_EQUAL_STRING("WEST", b);
    /* a small buffer is cut, never overrun */
    TEST_ASSERT_EQUAL(3, js_tz_name(&li, TZL_ENUS, TZN_LONGGENERIC, mins_of(2015, 7, 1, 12, 0), b, 4));
    TEST_ASSERT_EQUAL(3, (int)strlen(b));
    TEST_ASSERT_EQUAL(0, g_lookup_fail);
}

/* kept difference: ICU 77 has British Columbia on permanent daylight
 * time from 2026-11; the guest's period table ends the yearly cycle
 * there with a standard -07:00 (the offsets match node at every change),
 * and its generic short name in October 2026 is "PDT" where node prints
 * "PT" */
static void test_vancouver_generic(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("2:00:00 AM PDT",
        run("console.log(new Date(Date.UTC(2026, 9, 1, 9)).toLocaleTimeString('en-US', { timeZone: 'America/Vancouver', timeZoneName: 'shortGeneric' }).replace(/\\u202f/g, ' '))"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_against_node);
    RUN_TEST(test_transitions_match_node);
    RUN_TEST(test_period_counts);
    RUN_TEST(test_dst_near);
    RUN_TEST(test_far_and_old_dates);
    RUN_TEST(test_year_boundary);
    RUN_TEST(test_names_by_date);
    RUN_TEST(test_vancouver_generic);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
