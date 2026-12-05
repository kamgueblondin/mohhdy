/* Lot 151 (US-031): time zones in Intl.DateTimeFormat and
 * Date.prototype.toLocale*String (wf_jstz.c, wf_jsintl.c), on the host.
 * The tables compare the console lines joined with '|' with what node
 * v24 (ICU 77) prints for the same source: the short, long, shortOffset
 * and longOffset names in the five locales for zones with and without
 * daylight time (both hemispheres, half and quarter hour offsets, fixed
 * offsets and Etc/GMT zones), timeStyle long and full, the canonical
 * names of resolvedOptions() (ICU keeps the old names: Asia/Calcutta),
 * the invalid zones, the daylight time transitions to the minute for
 * the United States, the European Union, Australia and New Zealand and
 * a sampled offset string over 2010..2037, formatToParts with a
 * timeZoneName part, and the hour padding of the 24-hour clock.
 *
 * Kept difference, pinned in the C tests below: zones outside its table
 * are a RangeError like an unknown zone. (Lot 151 also pinned today's
 * rule for every year; Lot 152 keeps the rule history and the test now
 * pins node's offsets.) */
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

static const acase_t k_tz_zones[] = {
    { "const d = new Date(Date.UTC(2026, 0, 15, 15, 4, 5)), s = new Date(Date.UTC(2026, 6, 15, 15, 4, 5)); for "
      "(const tz of ['America/New_York', 'Europe/Paris', 'Indian/Mauritius', 'Asia/Kolkata']) for (const l of ['en-US',"
      " 'en-GB', 'fr-FR', 'de-DE', 'es-ES']) console.log(tz, l, new Intl.DateTimeFormat(l, { timeZone: tz, timeZoneName"
      ": 'short' }).format(d), '|', new Intl.DateTimeFormat(l, { timeZone: tz, hour: 'numeric', minute: '2-digit', "
      "timeZoneName: 'short' }).format(s), '|', new Intl.DateTimeFormat(l, { timeZone: tz, dateStyle: 'full', timeStyle"
      ": 'long' }).format(s), '|', new Intl.DateTimeFormat(l, { timeZone: tz, timeStyle: 'full' }).format(d))",
      "America/New_York en-US 1/15/2026, EST | 11:04 AM EDT | Wednesday, July 15, 2026 at 11:04:05 AM EDT | 10:04:05 "
      "AM Eastern Standard Time|America/New_York en-GB 15/01/2026, GMT-5 | 11:04 GMT-4 | Wednesday, 15 July 2026 "
      "at 11:04:05 GMT-4 | 10:04:05 Eastern Standard Time|America/New_York fr-FR 15/01/2026 UTC\342\210\2225 | "
      "11:04 UTC\342\210\2224 | mercredi 15 juillet 2026 \303\240 11:04:05 UTC\342\210\2224 | 10:04:05 heure normale "
      "de l\342\200\231Est nord-am\303\251ricain|America/New_York de-DE 15.1.2026, GMT-5 | 11:04 GMT-4 | Mittwoch, "
      "15. Juli 2026 um 11:04:05 GMT-4 | 10:04:05 Nordamerikanische Ostk\303\274sten-Normalzeit|America/New_York "
      "es-ES 15/1/2026, GMT-5 | 11:04 GMT-4 | mi\303\251rcoles, 15 de julio de 2026, 11:04:05 GMT-4 | 10:04:05 "
      "(hora est\303\241ndar oriental)|Europe/Paris en-US 1/15/2026, GMT+1 | 5:04 PM GMT+2 | Wednesday, July 15, "
      "2026 at 5:04:05 PM GMT+2 | 4:04:05 PM Central European Standard Time|Europe/Paris en-GB 15/01/2026, CET "
      "| 17:04 CEST | Wednesday, 15 July 2026 at 17:04:05 CEST | 16:04:05 Central European Standard Time|Europe/Paris "
      "fr-FR 15/01/2026 UTC+1 | 17:04 UTC+2 | mercredi 15 juillet 2026 \303\240 17:04:05 UTC+2 | 16:04:05 heure "
      "normale d\342\200\231Europe centrale|Europe/Paris de-DE 15.1.2026, MEZ | 17:04 MESZ | Mittwoch, 15. Juli "
      "2026 um 17:04:05 MESZ | 16:04:05 Mitteleurop\303\244ische Normalzeit|Europe/Paris es-ES 15/1/2026, CET | "
      "17:04 CEST | mi\303\251rcoles, 15 de julio de 2026, 17:04:05 CEST | 16:04:05 (hora est\303\241ndar de Europa "
      "central)|Indian/Mauritius en-US 1/15/2026, GMT+4 | 7:04 PM GMT+4 | Wednesday, July 15, 2026 at 7:04:05 PM "
      "GMT+4 | 7:04:05 PM Mauritius Standard Time|Indian/Mauritius en-GB 15/01/2026, GMT+4 | 19:04 GMT+4 | Wednesday, "
      "15 July 2026 at 19:04:05 GMT+4 | 19:04:05 Mauritius Standard Time|Indian/Mauritius fr-FR 15/01/2026 UTC+4 "
      "| 19:04 UTC+4 | mercredi 15 juillet 2026 \303\240 19:04:05 UTC+4 | 19:04:05 heure normale de Maurice|Indian/Maur"
      "itius de-DE 15.1.2026, GMT+4 | 19:04 GMT+4 | Mittwoch, 15. Juli 2026 um 19:04:05 GMT+4 | 19:04:05 Mauritius-Norm"
      "alzeit|Indian/Mauritius es-ES 15/1/2026, GMT+4 | 19:04 GMT+4 | mi\303\251rcoles, 15 de julio de 2026, 19:04:05 "
      "GMT+4 | 19:04:05 (hora est\303\241ndar de Mauricio)|Asia/Kolkata en-US 1/15/2026, GMT+5:30 | 8:34 PM GMT+5:30 "
      "| Wednesday, July 15, 2026 at 8:34:05 PM GMT+5:30 | 8:34:05 PM India Standard Time|Asia/Kolkata en-GB 15/01/2026"
      ", GMT+5:30 | 20:34 GMT+5:30 | Wednesday, 15 July 2026 at 20:34:05 GMT+5:30 | 20:34:05 India Standard Time|Asia/K"
      "olkata fr-FR 15/01/2026 UTC+5:30 | 20:34 UTC+5:30 | mercredi 15 juillet 2026 \303\240 20:34:05 UTC+5:30 "
      "| 20:34:05 heure de l\342\200\231Inde|Asia/Kolkata de-DE 15.1.2026, GMT+5:30 | 20:34 GMT+5:30 | Mittwoch, "
      "15. Juli 2026 um 20:34:05 GMT+5:30 | 20:34:05 Indische Normalzeit|Asia/Kolkata es-ES 15/1/2026, GMT+5:30 "
      "| 20:34 GMT+5:30 | mi\303\251rcoles, 15 de julio de 2026, 20:34:05 GMT+5:30 | 20:34:05 (hora est\303\241ndar "
      "de la India)" },
    { "const d = new Date(Date.UTC(2026, 0, 15, 15, 4, 5)), s = new Date(Date.UTC(2026, 6, 15, 15, 4, 5)); for "
      "(const tz of ['Australia/Sydney', 'Europe/London', 'UTC', '+04:00', 'Etc/GMT-4', 'America/Los_Angeles']) "
      "for (const l of ['en-US', 'en-GB', 'fr-FR', 'de-DE', 'es-ES']) console.log(tz, l, new Intl.DateTimeFormat(l, "
      "{ timeZone: tz, timeZoneName: 'long' }).format(d), '|', new Intl.DateTimeFormat(l, { timeZone: tz, dateStyle: "
      "'medium', timeStyle: 'full' }).format(s), '|', new Intl.DateTimeFormat(l, { timeZone: tz, timeZoneName: "
      "'shortOffset' }).format(d), '|', new Intl.DateTimeFormat(l, { timeZone: tz, timeZoneName: 'longOffset' }).format"
      "(s))",
      "Australia/Sydney en-US 1/16/2026, Australian Eastern Daylight Time | Jul 16, 2026, 1:04:05 AM Australian "
      "Eastern Standard Time | 1/16/2026, GMT+11 | 7/16/2026, GMT+10:00|Australia/Sydney en-GB 16/01/2026, Australian "
      "Eastern Daylight Time | 16 Jul 2026, 01:04:05 Australian Eastern Standard Time | 16/01/2026, GMT+11 | 16/07/2026"
      ", GMT+10:00|Australia/Sydney fr-FR 16/01/2026 heure d\342\200\231\303\251t\303\251 de l\342\200\231Est de "
      "l\342\200\231Australie | 16 juil. 2026, 01:04:05 heure normale de l\342\200\231Est de l\342\200\231Australie "
      "| 16/01/2026 UTC+11 | 16/07/2026 UTC+10:00|Australia/Sydney de-DE 16.1.2026, Ostaustralische Sommerzeit "
      "| 16.07.2026, 01:04:05 Ostaustralische Normalzeit | 16.1.2026, GMT+11 | 16.7.2026, GMT+10:00|Australia/Sydney "
      "es-ES 16/1/2026, hora de verano de Australia oriental | 16 jul 2026, 1:04:05 (hora est\303\241ndar de Australia "
      "oriental) | 16/1/2026, GMT+11 | 16/7/2026, GMT+10:00|Europe/London en-US 1/15/2026, Greenwich Mean Time "
      "| Jul 15, 2026, 4:04:05 PM British Summer Time | 1/15/2026, GMT+0 | 7/15/2026, GMT+01:00|Europe/London en-GB "
      "15/01/2026, Greenwich Mean Time | 15 Jul 2026, 16:04:05 British Summer Time | 15/01/2026, GMT+0 | 15/07/2026, "
      "GMT+01:00|Europe/London fr-FR 15/01/2026 heure moyenne de Greenwich | 15 juil. 2026, 16:04:05 heure d\342\200\231"
      "\303\251t\303\251 britannique | 15/01/2026 UTC+0 | 15/07/2026 UTC+01:00|Europe/London de-DE 15.1.2026, Mittlere "
      "Greenwich-Zeit | 15.07.2026, 16:04:05 Britische Sommerzeit | 15.1.2026, GMT+0 | 15.7.2026, GMT+01:00|Europe/Lond"
      "on es-ES 15/1/2026, hora del meridiano de Greenwich | 15 jul 2026, 16:04:05 (hora de verano brit\303\241nica) "
      "| 15/1/2026, GMT+0 | 15/7/2026, GMT+01:00|UTC en-US 1/15/2026, Coordinated Universal Time | Jul 15, 2026, "
      "3:04:05 PM Coordinated Universal Time | 1/15/2026, GMT+0 | 7/15/2026, GMT+00:00|UTC en-GB 15/01/2026, Coordinate"
      "d Universal Time | 15 Jul 2026, 15:04:05 Coordinated Universal Time | 15/01/2026, GMT+0 | 15/07/2026, GMT+00:00|"
      "UTC fr-FR 15/01/2026 temps universel coordonn\303\251 | 15 juil. 2026, 15:04:05 temps universel coordonn\303\251"
      " | 15/01/2026 UTC+0 | 15/07/2026 UTC+00:00|UTC de-DE 15.1.2026, Koordinierte Weltzeit | 15.07.2026, 15:04:05 "
      "Koordinierte Weltzeit | 15.1.2026, GMT+0 | 15.7.2026, GMT+00:00|UTC es-ES 15/1/2026, tiempo universal coordinado"
      " | 15 jul 2026, 15:04:05 (tiempo universal coordinado) | 15/1/2026, GMT+0 | 15/7/2026, GMT+00:00|+04:00 "
      "en-US 1/15/2026, GMT+04:00 | Jul 15, 2026, 7:04:05 PM GMT+04:00 | 1/15/2026, GMT+4 | 7/15/2026, GMT+04:00|+04:00"
      " en-GB 15/01/2026, GMT+04:00 | 15 Jul 2026, 19:04:05 GMT+04:00 | 15/01/2026, GMT+4 | 15/07/2026, GMT+04:00|+04:0"
      "0 fr-FR 15/01/2026 UTC+04:00 | 15 juil. 2026, 19:04:05 UTC+04:00 | 15/01/2026 UTC+4 | 15/07/2026 UTC+04:00|+04:0"
      "0 de-DE 15.1.2026, GMT+04:00 | 15.07.2026, 19:04:05 GMT+04:00 | 15.1.2026, GMT+4 | 15.7.2026, GMT+04:00|+04:00 "
      "es-ES 15/1/2026, GMT+04:00 | 15 jul 2026, 19:04:05 (GMT+04:00) | 15/1/2026, GMT+4 | 15/7/2026, GMT+04:00|Etc/GMT"
      "-4 en-US 1/15/2026, GMT+04:00 | Jul 15, 2026, 7:04:05 PM GMT+04:00 | 1/15/2026, GMT+4 | 7/15/2026, GMT+04:00|Etc"
      "/GMT-4 en-GB 15/01/2026, GMT+04:00 | 15 Jul 2026, 19:04:05 GMT+04:00 | 15/01/2026, GMT+4 | 15/07/2026, GMT+04:00"
      "|Etc/GMT-4 fr-FR 15/01/2026 UTC+04:00 | 15 juil. 2026, 19:04:05 UTC+04:00 | 15/01/2026 UTC+4 | 15/07/2026 "
      "UTC+04:00|Etc/GMT-4 de-DE 15.1.2026, GMT+04:00 | 15.07.2026, 19:04:05 GMT+04:00 | 15.1.2026, GMT+4 | 15.7.2026, "
      "GMT+04:00|Etc/GMT-4 es-ES 15/1/2026, GMT+04:00 | 15 jul 2026, 19:04:05 (GMT+04:00) | 15/1/2026, GMT+4 | "
      "15/7/2026, GMT+04:00|America/Los_Angeles en-US 1/15/2026, Pacific Standard Time | Jul 15, 2026, 8:04:05 "
      "AM Pacific Daylight Time | 1/15/2026, GMT-8 | 7/15/2026, GMT-07:00|America/Los_Angeles en-GB 15/01/2026, "
      "Pacific Standard Time | 15 Jul 2026, 08:04:05 Pacific Daylight Time | 15/01/2026, GMT-8 | 15/07/2026, GMT-07:00|"
      "America/Los_Angeles fr-FR 15/01/2026 heure normale du Pacifique nord-am\303\251ricain | 15 juil. 2026, 08:04:05 "
      "heure d\342\200\231\303\251t\303\251 du Pacifique nord-am\303\251ricain | 15/01/2026 UTC\342\210\2228 | "
      "15/07/2026 UTC\342\210\22207:00|America/Los_Angeles de-DE 15.1.2026, Nordamerikanische Westk\303\274sten-Normalz"
      "eit | 15.07.2026, 08:04:05 Nordamerikanische Westk\303\274sten-Sommerzeit | 15.1.2026, GMT-8 | 15.7.2026, "
      "GMT-07:00|America/Los_Angeles es-ES 15/1/2026, hora est\303\241ndar del Pac\303\255fico | 15 jul 2026, 8:04:05 "
      "(hora de verano del Pac\303\255fico) | 15/1/2026, GMT-8 | 15/7/2026, GMT-07:00" },
    { "const d = new Date(Date.UTC(2026, 0, 15, 15, 4, 5)), s = new Date(Date.UTC(2026, 6, 15, 15, 4, 5)); for "
      "(const tz of ['Asia/Tokyo', 'America/Sao_Paulo', 'Asia/Kathmandu', 'Pacific/Auckland', 'Europe/Dublin', "
      "'Europe/Lisbon', 'Europe/Athens', 'America/Chicago', 'America/Denver', 'America/Anchorage', 'Pacific/Honolulu', "
      "'America/Halifax', 'Africa/Douala', 'Asia/Tehran', 'Australia/Adelaide']) for (const l of ['en-US', 'en-GB', "
      "'fr-FR', 'de-DE', 'es-ES']) console.log(tz, l, new Intl.DateTimeFormat(l, { timeZone: tz, timeStyle: 'long' "
      "}).format(d), '|', new Intl.DateTimeFormat(l, { timeZone: tz, timeStyle: 'full' }).format(s))",
      "Asia/Tokyo en-US 12:04:05 AM GMT+9 | 12:04:05 AM Japan Standard Time|Asia/Tokyo en-GB 00:04:05 GMT+9 | 00:04:05 "
      "Japan Standard Time|Asia/Tokyo fr-FR 00:04:05 UTC+9 | 00:04:05 heure normale du Japon|Asia/Tokyo de-DE 00:04:05 "
      "GMT+9 | 00:04:05 Japanische Normalzeit|Asia/Tokyo es-ES 0:04:05 GMT+9 | 0:04:05 (hora est\303\241ndar de "
      "Jap\303\263n)|America/Sao_Paulo en-US 12:04:05 PM GMT-3 | 12:04:05 PM Brasilia Standard Time|America/Sao_Paulo "
      "en-GB 12:04:05 GMT-3 | 12:04:05 Brasilia Standard Time|America/Sao_Paulo fr-FR 12:04:05 UTC\342\210\2223 "
      "| 12:04:05 heure normale de Brasilia|America/Sao_Paulo de-DE 12:04:05 GMT-3 | 12:04:05 Bras\303\255lia-Normalzei"
      "t|America/Sao_Paulo es-ES 12:04:05 GMT-3 | 12:04:05 (hora est\303\241ndar de Brasilia)|Asia/Kathmandu en-US "
      "8:49:05 PM GMT+5:45 | 8:49:05 PM Nepal Time|Asia/Kathmandu en-GB 20:49:05 GMT+5:45 | 20:49:05 Nepal Time|Asia/Ka"
      "thmandu fr-FR 20:49:05 UTC+5:45 | 20:49:05 heure du N\303\251pal|Asia/Kathmandu de-DE 20:49:05 GMT+5:45 "
      "| 20:49:05 Nepalesische Zeit|Asia/Kathmandu es-ES 20:49:05 GMT+5:45 | 20:49:05 (hora de Nepal)|Pacific/Auckland "
      "en-US 4:04:05 AM GMT+13 | 3:04:05 AM New Zealand Standard Time|Pacific/Auckland en-GB 04:04:05 GMT+13 | "
      "03:04:05 New Zealand Standard Time|Pacific/Auckland fr-FR 04:04:05 UTC+13 | 03:04:05 heure normale de la "
      "Nouvelle-Z\303\251lande|Pacific/Auckland de-DE 04:04:05 GMT+13 | 03:04:05 Neuseeland-Normalzeit|Pacific/Auckland"
      " es-ES 4:04:05 GMT+13 | 3:04:05 (hora est\303\241ndar de Nueva Zelanda)|Europe/Dublin en-US 3:04:05 PM GMT "
      "| 4:04:05 PM Irish Standard Time|Europe/Dublin en-GB 15:04:05 GMT | 16:04:05 Irish Standard Time|Europe/Dublin "
      "fr-FR 15:04:05 UTC+0 | 16:04:05 heure d\342\200\231\303\251t\303\251 irlandaise|Europe/Dublin de-DE 15:04:05 "
      "GMT+0 | 16:04:05 Irische Sommerzeit|Europe/Dublin es-ES 15:04:05 GMT | 16:04:05 (hora de verano de Irlanda)|Euro"
      "pe/Lisbon en-US 3:04:05 PM GMT+0 | 4:04:05 PM Western European Summer Time|Europe/Lisbon en-GB 15:04:05 "
      "WET | 16:04:05 Western European Summer Time|Europe/Lisbon fr-FR 15:04:05 UTC+0 | 16:04:05 heure d\342\200\231\303"
      "\251t\303\251 d\342\200\231Europe de l\342\200\231Ouest|Europe/Lisbon de-DE 15:04:05 WEZ | 16:04:05 Westeurop\303"
      "\244ische Sommerzeit|Europe/Lisbon es-ES 15:04:05 WET | 16:04:05 (hora de verano de Europa occidental)|Europe/At"
      "hens en-US 5:04:05 PM GMT+2 | 6:04:05 PM Eastern European Summer Time|Europe/Athens en-GB 17:04:05 EET | "
      "18:04:05 Eastern European Summer Time|Europe/Athens fr-FR 17:04:05 UTC+2 | 18:04:05 heure d\342\200\231\303\251t"
      "\303\251 d\342\200\231Europe de l\342\200\231Est|Europe/Athens de-DE 17:04:05 OEZ | 18:04:05 Osteurop\303\244isc"
      "he Sommerzeit|Europe/Athens es-ES 17:04:05 EET | 18:04:05 (hora de verano de Europa oriental)|America/Chicago "
      "en-US 9:04:05 AM CST | 10:04:05 AM Central Daylight Time|America/Chicago en-GB 09:04:05 GMT-6 | 10:04:05 "
      "Central Daylight Time|America/Chicago fr-FR 09:04:05 UTC\342\210\2226 | 10:04:05 heure d\342\200\231\303\251t\303"
      "\251 du centre nord-am\303\251ricain|America/Chicago de-DE 09:04:05 GMT-6 | 10:04:05 Nordamerikanische Zentral-S"
      "ommerzeit|America/Chicago es-ES 9:04:05 GMT-6 | 10:04:05 (hora de verano central)|America/Denver en-US 8:04:05 "
      "AM MST | 9:04:05 AM Mountain Daylight Time|America/Denver en-GB 08:04:05 GMT-7 | 09:04:05 Mountain Daylight "
      "Time|America/Denver fr-FR 08:04:05 UTC\342\210\2227 | 09:04:05 heure d\342\200\231\303\251t\303\251 des "
      "Rocheuses|America/Denver de-DE 08:04:05 GMT-7 | 09:04:05 Rocky-Mountains-Sommerzeit|America/Denver es-ES "
      "8:04:05 GMT-7 | 9:04:05 (hora de verano de las Monta\303\261as Rocosas)|America/Anchorage en-US 6:04:05 "
      "AM AKST | 7:04:05 AM Alaska Daylight Time|America/Anchorage en-GB 06:04:05 GMT-9 | 07:04:05 Alaska Daylight "
      "Time|America/Anchorage fr-FR 06:04:05 UTC\342\210\2229 | 07:04:05 heure d\342\200\231\303\251t\303\251 de "
      "l\342\200\231Alaska|America/Anchorage de-DE 06:04:05 GMT-9 | 07:04:05 Alaska-Sommerzeit|America/Anchorage "
      "es-ES 6:04:05 GMT-9 | 7:04:05 (hora de verano de Alaska)|Pacific/Honolulu en-US 5:04:05 AM HST | 5:04:05 "
      "AM Hawaii-Aleutian Standard Time|Pacific/Honolulu en-GB 05:04:05 GMT-10 | 05:04:05 Hawaii-Aleutian Standard "
      "Time|Pacific/Honolulu fr-FR 05:04:05 UTC\342\210\22210 | 05:04:05 heure normale d\342\200\231Hawa\303\257 "
      "- Al\303\251outiennes|Pacific/Honolulu de-DE 05:04:05 GMT-10 | 05:04:05 Hawaii-Aleuten-Normalzeit|Pacific/Honolu"
      "lu es-ES 5:04:05 GMT-10 | 5:04:05 (hora est\303\241ndar de Haw\303\241i-Aleutianas)|America/Halifax en-US "
      "11:04:05 AM AST | 12:04:05 PM Atlantic Daylight Time|America/Halifax en-GB 11:04:05 GMT-4 | 12:04:05 Atlantic "
      "Daylight Time|America/Halifax fr-FR 11:04:05 UTC\342\210\2224 | 12:04:05 heure d\342\200\231\303\251t\303\251 "
      "de l\342\200\231Atlantique|America/Halifax de-DE 11:04:05 GMT-4 | 12:04:05 Atlantik-Sommerzeit|America/Halifax "
      "es-ES 11:04:05 GMT-4 | 12:04:05 (hora de verano del Atl\303\241ntico)|Africa/Douala en-US 4:04:05 PM GMT+1 "
      "| 4:04:05 PM West Africa Time|Africa/Douala en-GB 16:04:05 GMT+1 | 16:04:05 West Africa Time|Africa/Douala "
      "fr-FR 16:04:05 UTC+1 | 16:04:05 heure d\342\200\231Afrique de l\342\200\231Ouest|Africa/Douala de-DE 16:04:05 "
      "GMT+1 | 16:04:05 Westafrikanische Zeit|Africa/Douala es-ES 16:04:05 GMT+1 | 16:04:05 (hora de \303\201frica "
      "occidental)|Asia/Tehran en-US 6:34:05 PM GMT+3:30 | 6:34:05 PM Iran Standard Time|Asia/Tehran en-GB 18:34:05 "
      "GMT+3:30 | 18:34:05 Iran Standard Time|Asia/Tehran fr-FR 18:34:05 UTC+3:30 | 18:34:05 heure normale d\342\200\231"
      "Iran|Asia/Tehran de-DE 18:34:05 GMT+3:30 | 18:34:05 Iranische Normalzeit|Asia/Tehran es-ES 18:34:05 GMT+3:30 "
      "| 18:34:05 (hora est\303\241ndar de Ir\303\241n)|Australia/Adelaide en-US 1:34:05 AM GMT+10:30 | 12:34:05 "
      "AM Australian Central Standard Time|Australia/Adelaide en-GB 01:34:05 GMT+10:30 | 00:34:05 Australian Central "
      "Standard Time|Australia/Adelaide fr-FR 01:34:05 UTC+10:30 | 00:34:05 heure normale du centre de l\342\200\231Aus"
      "tralie|Australia/Adelaide de-DE 01:34:05 GMT+10:30 | 00:34:05 Zentralaustralische Normalzeit|Australia/Adelaide "
      "es-ES 1:34:05 GMT+10:30 | 0:34:05 (hora est\303\241ndar de Australia central)" },
    { 0, 0 }
};

static const acase_t k_tz_canon[] = {
    { "for (const z of ['utc', 'Etc/UTC', 'GMT', 'Etc/GMT', 'Etc/GMT+0', 'UCT', 'Zulu', 'Asia/Calcutta', 'asia/kolkata'"
      ", 'America/Buenos_Aires', 'Europe/Kiev', 'europe/kyiv', '+04', '+0400', '-03:30', '+04:00', '-00:00', 'Etc/GMT-1"
      "4', 'Etc/GMT+12', 'etc/gmt-4', 'US/Eastern', 'Indian/Mauritius', 'INDIAN/MAURITIUS', 'America/Montreal', "
      "'GB', 'Asia/Saigon']) console.log(z, new Intl.DateTimeFormat('en', { timeZone: z }).resolvedOptions().timeZone)",
      "utc UTC|Etc/UTC UTC|GMT UTC|Etc/GMT UTC|Etc/GMT+0 UTC|UCT UTC|Zulu UTC|Asia/Calcutta Asia/Calcutta|asia/kolkata "
      "Asia/Calcutta|America/Buenos_Aires America/Buenos_Aires|Europe/Kiev Europe/Kiev|europe/kyiv Europe/Kiev|+04 "
      "+04:00|+0400 +04:00|-03:30 -03:30|+04:00 +04:00|-00:00 +00:00|Etc/GMT-14 Etc/GMT-14|Etc/GMT+12 Etc/GMT+12|etc/gm"
      "t-4 Etc/GMT-4|US/Eastern America/New_York|Indian/Mauritius Indian/Mauritius|INDIAN/MAURITIUS Indian/Mauritius|Am"
      "erica/Montreal America/Toronto|GB Europe/London|Asia/Saigon Asia/Saigon" },
    { "for (const z of ['Etc/GMT+13', 'Etc/GMT-15', 'Mars/Olympus', '+24:00', '+04:60', '04:00', '', 'Etc/GMT+05', "
      "'UTC+4']) { try { new Intl.DateTimeFormat('en', { timeZone: z }); console.log('ok', z) } catch (e) { console.log"
      "(e.name, e.message) } }",
      "RangeError Invalid time zone specified: Etc/GMT+13|RangeError Invalid time zone specified: Etc/GMT-15|RangeError"
      " Invalid time zone specified: Mars/Olympus|RangeError Invalid time zone specified: +24:00|RangeError Invalid "
      "time zone specified: +04:60|RangeError Invalid time zone specified: 04:00|RangeError Invalid time zone specified"
      ": |RangeError Invalid time zone specified: Etc/GMT+05|RangeError Invalid time zone specified: UTC+4" },
    { "console.log(JSON.stringify(new Intl.DateTimeFormat('en-US', { timeZone: 'Asia/Kolkata', timeZoneName: 'short' "
      "}).resolvedOptions())); console.log(JSON.stringify(new Intl.DateTimeFormat('fr-FR', { timeZone: 'Europe/Paris', "
      "hour: 'numeric', timeZoneName: 'longOffset' }).resolvedOptions())); console.log(new Intl.DateTimeFormat().resolv"
      "edOptions().timeZone)",
      "{\"locale\":\"en-US\",\"calendar\":\"gregory\",\"numberingSystem\":\"latn\",\"timeZone\":\"Asia/Calcutta\",\"yea"
      "r\":\"numeric\",\"month\":\"numeric\",\"day\":\"numeric\",\"timeZoneName\":\"short\"}|{\"locale\":\"fr-FR\",\"ca"
      "lendar\":\"gregory\",\"numberingSystem\":\"latn\",\"timeZone\":\"Europe/Paris\",\"hourCycle\":\"h23\",\"hour12\""
      ":false,\"hour\":\"2-digit\",\"timeZoneName\":\"longOffset\"}|UTC" },
    { "try { new Intl.DateTimeFormat('en', { timeZoneName: 'foo' }) } catch (e) { console.log(e.name, e.message) "
      "} try { new Intl.DateTimeFormat('en', { timeZoneName: 'short', dateStyle: 'short' }) } catch (e) { console.log(e"
      ".name) }",
      "RangeError Value foo out of range for Intl.DateTimeFormat options property timeZoneName|TypeError" },
    { 0, 0 }
};

static const acase_t k_tz_dst[] = {
    { "const f = new Intl.DateTimeFormat('en-US', { timeZone: 'America/New_York', hour: 'numeric', minute: '2-digit', "
      "timeZoneName: 'short' }); for (const t of [Date.UTC(2026, 2, 8, 6, 59), Date.UTC(2026, 2, 8, 7, 0), Date.UTC(202"
      "6, 10, 1, 5, 59), Date.UTC(2026, 10, 1, 6, 0), Date.UTC(2007, 2, 11, 7), Date.UTC(2037, 10, 1, 6)]) console.log("
      "f.format(t))",
      "1:59 AM EST|3:00 AM EDT|1:59 AM EDT|1:00 AM EST|3:00 AM EDT|1:00 AM EST" },
    { "const f = new Intl.DateTimeFormat('en-GB', { timeZone: 'Europe/Paris', dateStyle: 'short', timeStyle: 'long' "
      "}); for (const t of [Date.UTC(2026, 2, 29, 0, 59), Date.UTC(2026, 2, 29, 1, 0), Date.UTC(2026, 9, 25, 0, "
      "59), Date.UTC(2026, 9, 25, 1, 0), Date.UTC(2030, 2, 31, 1), Date.UTC(2015, 9, 25, 0, 30)]) console.log(f.format("
      "t))",
      "29/03/2026, 01:59:00 CET|29/03/2026, 03:00:00 CEST|25/10/2026, 02:59:00 CEST|25/10/2026, 02:00:00 CET|31/03/2030"
      ", 03:00:00 CEST|25/10/2015, 02:30:00 CEST" },
    { "const f = new Intl.DateTimeFormat('en-GB', { timeZone: 'Australia/Sydney', dateStyle: 'short', timeStyle: "
      "'long' }); for (const t of [Date.UTC(2026, 3, 4, 15, 59), Date.UTC(2026, 3, 4, 16, 0), Date.UTC(2026, 9, "
      "3, 15, 59), Date.UTC(2026, 9, 3, 16, 0)]) console.log(f.format(t)); const n = new Intl.DateTimeFormat('en-GB', "
      "{ timeZone: 'Pacific/Auckland', dateStyle: 'short', timeStyle: 'long' }); for (const t of [Date.UTC(2026, "
      "3, 4, 13, 59), Date.UTC(2026, 3, 4, 14, 0), Date.UTC(2026, 8, 26, 13, 59), Date.UTC(2026, 8, 26, 14, 0)]) "
      "console.log(n.format(t))",
      "05/04/2026, 02:59:00 GMT+11|05/04/2026, 02:00:00 GMT+10|04/10/2026, 01:59:00 GMT+10|04/10/2026, 03:00:00 "
      "GMT+11|05/04/2026, 02:59:00 GMT+13|05/04/2026, 02:00:00 GMT+12|27/09/2026, 01:59:00 GMT+12|27/09/2026, 03:00:00 "
      "GMT+13" },
    { "const zs = ['America/New_York', 'America/Los_Angeles', 'Europe/London', 'Europe/Berlin']; const out = []; "
      "for (const z of zs) { const f = new Intl.DateTimeFormat('en-US', { timeZone: z, timeZoneName: 'longOffset' "
      "}); let s = ''; for (let y = 2010; y < 2037; y += 3) for (let m = 0; m < 12; m++) s += f.format(Date.UTC(y, "
      "m, 1 + (y % 7) * 3, (y * m) % 24)).slice(-6, -3); out.push(z + ' ' + s.length + ' ' + s.slice(0, 40)); let "
      "h = 0; for (let i = 0; i < s.length; i++) h = (h * 31 + s.charCodeAt(i)) | 0; out.push(h) } console.log(out.join"
      "('|'))",
      "America/New_York 324 -05-05-05-04-04-04-04-04-04-04-04-05-05-|-2061470819|America/Los_Angeles 324 -08-08-08-07-0"
      "7-07-07-07-07-07-07-08-08-|-469225379|Europe/London 324 +00+00+00+01+01+01+01+01+01+01+00+00+00+|1199112169|Euro"
      "pe/Berlin 324 +01+01+01+02+02+02+02+02+02+02+01+01+01+|1729860649" },
    { "const zs = ['Australia/Melbourne', 'Pacific/Auckland', 'America/Halifax', 'Australia/Adelaide']; const out "
      "= []; for (const z of zs) { const f = new Intl.DateTimeFormat('en-US', { timeZone: z, timeZoneName: 'longOffset'"
      " }); let s = ''; for (let y = 2010; y < 2037; y += 3) for (let m = 0; m < 12; m++) s += f.format(Date.UTC(y, "
      "m, 1 + (y % 7) * 3, (y * m) % 24)).slice(-6, -3); out.push(z + ' ' + s.length + ' ' + s.slice(0, 40)); let "
      "h = 0; for (let i = 0; i < s.length; i++) h = (h * 31 + s.charCodeAt(i)) | 0; out.push(h) } console.log(out.join"
      "('|'))",
      "Australia/Melbourne 324 +11+11+11+10+10+10+10+10+10+11+11+11+11+|719866976|Pacific/Auckland 324 +13+13+13+12+12+"
      "12+12+12+12+13+13+13+13+|-1490021406|America/Halifax 324 -04-04-04-03-03-03-03-03-03-03-03-04-04-|-7902850|Austr"
      "alia/Adelaide 324 +10+10+10+09+09+09+09+09+09+10+10+10+10+|-1532832192" },
    { 0, 0 }
};

static const acase_t k_tz_parts[] = {
    { "console.log(JSON.stringify(new Intl.DateTimeFormat('en-US', { timeZone: 'America/New_York', timeZoneName: "
      "'short' }).formatToParts(Date.UTC(2026, 0, 15)))); console.log(JSON.stringify(new Intl.DateTimeFormat('fr-FR', "
      "{ timeZone: 'Asia/Kolkata', timeStyle: 'long' }).formatToParts(Date.UTC(2026, 0, 15))))",
      "[{\"type\":\"month\",\"value\":\"1\"},{\"type\":\"literal\",\"value\":\"/\"},{\"type\":\"day\",\"value\":\"14\"}"
      ",{\"type\":\"literal\",\"value\":\"/\"},{\"type\":\"year\",\"value\":\"2026\"},{\"type\":\"literal\",\"value\":\""
      ", \"},{\"type\":\"timeZoneName\",\"value\":\"EST\"}]|[{\"type\":\"hour\",\"value\":\"05\"},{\"type\":\"literal\""
      ",\"value\":\":\"},{\"type\":\"minute\",\"value\":\"30\"},{\"type\":\"literal\",\"value\":\":\"},{\"type\":\"seco"
      "nd\",\"value\":\"00\"},{\"type\":\"literal\",\"value\":\" \"},{\"type\":\"timeZoneName\",\"value\":\"UTC+5:30\"}"
      "]" },
    { "console.log(JSON.stringify(new Intl.DateTimeFormat('es-ES', { timeZone: 'Europe/Madrid', timeStyle: 'full' "
      "}).formatToParts(Date.UTC(2026, 6, 15, 8))))",
      "[{\"type\":\"hour\",\"value\":\"10\"},{\"type\":\"literal\",\"value\":\":\"},{\"type\":\"minute\",\"value\":\"00"
      "\"},{\"type\":\"literal\",\"value\":\":\"},{\"type\":\"second\",\"value\":\"00\"},{\"type\":\"literal\",\"value\""
      ":\" (\"},{\"type\":\"timeZoneName\",\"value\":\"hora de verano de Europa central\"},{\"type\":\"literal\",\"valu"
      "e\":\")\"}]" },
    { 0, 0 }
};

static const acase_t k_tz_locale[] = {
    { "const d = new Date(Date.UTC(2026, 0, 15, 15, 4, 5)); console.log(d.toLocaleTimeString('de-DE', { timeZone: "
      "'America/Los_Angeles', timeZoneName: 'short' }), d.toLocaleTimeString('de-DE', { timeZone: 'UTC' }), d.toLocaleS"
      "tring('de-DE', { timeZone: 'UTC', timeZoneName: 'short' })); console.log(d.toLocaleString('en-US', { timeZone: "
      "'Asia/Tokyo' }), '|', d.toLocaleDateString('fr-FR', { timeZone: 'Pacific/Auckland' }), '|', d.toLocaleString('en"
      "-GB', { timeZone: 'Indian/Mauritius' }), '|', d.toLocaleTimeString('en-US', { timeZone: 'America/Chicago', "
      "timeZoneName: 'short' }))",
      "7:04:05 GMT-8 15:04:05 15.1.2026, 15:04:05 UTC|1/16/2026, 12:04:05 AM | 16/01/2026 | 15/01/2026, 19:04:05 "
      "| 9:04:05 AM CST" },
    { "const d = new Date(Date.UTC(2026, 11, 31, 22, 30)); for (const z of ['UTC', 'Indian/Mauritius', 'America/Honolul"
      "u', 'Pacific/Honolulu', 'Asia/Dhaka']) { try { console.log(z, d.toLocaleDateString('de-DE', { timeZone: "
      "z, weekday: 'long', year: 'numeric', month: 'long', day: 'numeric' })) } catch (e) { console.log(z, e.name) "
      "} }",
      "UTC Donnerstag, 31. Dezember 2026|Indian/Mauritius Freitag, 1. Januar 2027|America/Honolulu RangeError|Pacific/H"
      "onolulu Donnerstag, 31. Dezember 2026|Asia/Dhaka Freitag, 1. Januar 2027" },
    { "console.log(new Intl.DateTimeFormat('en-US', { timeZone: 'Asia/Kolkata', hour: 'numeric', minute: 'numeric', "
      "hour12: false }).format(Date.UTC(2026, 0, 1, 20, 0)), new Intl.DateTimeFormat('en-US', { timeZone: '-09:30', "
      "year: 'numeric', month: 'short', day: 'numeric' }).format(Date.UTC(2026, 0, 1, 5)))",
      "01:30 Dec 31, 2025" },
    { 0, 0 }
};

static const acase_t k_tz_more[] = {
    { "const d = Date.UTC(2026, 0, 15, 7, 4, 5); const out = []; for (const o of [{hour:'numeric',minute:'numeric'},{ho"
      "ur:'numeric',minute:'numeric',second:'numeric'},{hour:'numeric'},{hour:'2-digit',minute:'2-digit'}]) out.push(ne"
      "w Intl.DateTimeFormat('en-US',{...o,timeZoneName:'short'}).format(d)+' / '+new Intl.DateTimeFormat('en-US',{...o"
      ",timeZoneName:'long'}).format(d) + ' / ' + new Intl.DateTimeFormat('en-US',{...o,timeZoneName:'shortOffset', "
      "timeZone:'Asia/Tokyo'}).format(d)); console.log(out.join(' | '))",
      "7:04 AM UTC / 7:04 AM Coordinated Universal Time / 4:04 PM GMT+9 | 7:04:05 AM UTC / 7:04:05 AM Coordinated "
      "Universal Time / 4:04:05 PM GMT+9 | 7 AM UTC / 7 AM Coordinated Universal Time / 4 PM GMT+9 | 07:04 AM UTC "
      "/ 07:04 AM Coordinated Universal Time / 04:04 PM GMT+9" },
    { "const t = Date.UTC(2026, 0, 1, 1, 30, 5); const out = []; for (const h12 of [undefined, true, false]) for "
      "(const o of [{hour:'numeric'}, {hour:'numeric', minute:'numeric'}, {hour:'numeric', minute:'numeric', second:'nu"
      "meric'}, {hour:'2-digit', minute:'numeric'}]) { const f = new Intl.DateTimeFormat('en-US', {...o, hour12: "
      "h12}); out.push(f.format(t) + ' ' + f.resolvedOptions().hour) } console.log(out.join(', '))",
      "1 AM numeric, 1:30 AM numeric, 1:30:05 AM numeric, 01:30 AM 2-digit, 1 AM numeric, 1:30 AM numeric, 1:30:05 "
      "AM numeric, 01:30 AM 2-digit, 01 2-digit, 01:30 2-digit, 01:30:05 2-digit, 01:30 2-digit" },
    { "const d = Date.UTC(2026, 0, 15, 7, 4, 5); const out = []; for (const o of [{hour:'numeric',minute:'numeric'},{ho"
      "ur:'numeric',minute:'numeric',second:'numeric'},{hour:'numeric'},{hour:'2-digit',minute:'2-digit'}]) out.push(ne"
      "w Intl.DateTimeFormat('en-GB',{...o,timeZoneName:'short'}).format(d)+' / '+new Intl.DateTimeFormat('en-GB',{...o"
      ",timeZoneName:'long'}).format(d) + ' / ' + new Intl.DateTimeFormat('en-GB',{...o,timeZoneName:'shortOffset', "
      "timeZone:'Asia/Tokyo'}).format(d)); console.log(out.join(' | '))",
      "07:04 UTC / 07:04 Coordinated Universal Time / 16:04 GMT+9 | 7:04:05 UTC / 7:04:05 Coordinated Universal "
      "Time / 16:04:05 GMT+9 | 07 UTC / 07 Coordinated Universal Time / 16 GMT+9 | 07:04 UTC / 07:04 Coordinated "
      "Universal Time / 16:04 GMT+9" },
    { "const t = Date.UTC(2026, 0, 1, 1, 30, 5); const out = []; for (const h12 of [undefined, true, false]) for "
      "(const o of [{hour:'numeric'}, {hour:'numeric', minute:'numeric'}, {hour:'numeric', minute:'numeric', second:'nu"
      "meric'}, {hour:'2-digit', minute:'numeric'}]) { const f = new Intl.DateTimeFormat('en-GB', {...o, hour12: "
      "h12}); out.push(f.format(t) + ' ' + f.resolvedOptions().hour) } console.log(out.join(', '))",
      "01 2-digit, 01:30 2-digit, 01:30:05 2-digit, 01:30 2-digit, 1 am numeric, 1:30 am numeric, 1:30:05 am numeric, "
      "01:30 am 2-digit, 01 2-digit, 01:30 2-digit, 01:30:05 2-digit, 01:30 2-digit" },
    { "const d = Date.UTC(2026, 0, 15, 7, 4, 5); const out = []; for (const o of [{hour:'numeric',minute:'numeric'},{ho"
      "ur:'numeric',minute:'numeric',second:'numeric'},{hour:'numeric'},{hour:'2-digit',minute:'2-digit'}]) out.push(ne"
      "w Intl.DateTimeFormat('fr-FR',{...o,timeZoneName:'short'}).format(d)+' / '+new Intl.DateTimeFormat('fr-FR',{...o"
      ",timeZoneName:'long'}).format(d) + ' / ' + new Intl.DateTimeFormat('fr-FR',{...o,timeZoneName:'shortOffset', "
      "timeZone:'Asia/Tokyo'}).format(d)); console.log(out.join(' | '))",
      "07:04 UTC / 07:04 temps universel coordonn\303\251 / 16:04 UTC+9 | 7:04:05 UTC / 7:04:05 temps universel "
      "coordonn\303\251 / 16:04:05 UTC+9 | 07 h UTC / 07 h temps universel coordonn\303\251 / 16 h UTC+9 | 07:04 "
      "UTC / 07:04 temps universel coordonn\303\251 / 16:04 UTC+9" },
    { "const t = Date.UTC(2026, 0, 1, 1, 30, 5); const out = []; for (const h12 of [undefined, true, false]) for "
      "(const o of [{hour:'numeric'}, {hour:'numeric', minute:'numeric'}, {hour:'numeric', minute:'numeric', second:'nu"
      "meric'}, {hour:'2-digit', minute:'numeric'}]) { const f = new Intl.DateTimeFormat('fr-FR', {...o, hour12: "
      "h12}); out.push(f.format(t) + ' ' + f.resolvedOptions().hour) } console.log(out.join(', '))",
      "01 h 2-digit, 01:30 2-digit, 01:30:05 2-digit, 01:30 2-digit, 1 AM numeric, 1:30 AM numeric, 1:30:05 AM "
      "numeric, 01:30 AM 2-digit, 01 h 2-digit, 01:30 2-digit, 01:30:05 2-digit, 01:30 2-digit" },
    { "const d = Date.UTC(2026, 0, 15, 7, 4, 5); const out = []; for (const o of [{hour:'numeric',minute:'numeric'},{ho"
      "ur:'numeric',minute:'numeric',second:'numeric'},{hour:'numeric'},{hour:'2-digit',minute:'2-digit'}]) out.push(ne"
      "w Intl.DateTimeFormat('de-DE',{...o,timeZoneName:'short'}).format(d)+' / '+new Intl.DateTimeFormat('de-DE',{...o"
      ",timeZoneName:'long'}).format(d) + ' / ' + new Intl.DateTimeFormat('de-DE',{...o,timeZoneName:'shortOffset', "
      "timeZone:'Asia/Tokyo'}).format(d)); console.log(out.join(' | '))",
      "07:04 UTC / 07:04 Koordinierte Weltzeit / 16:04 GMT+9 | 7:04:05 UTC / 7:04:05 Koordinierte Weltzeit / 16:04:05 "
      "GMT+9 | 07 Uhr UTC / 07 Uhr Koordinierte Weltzeit / 16 Uhr GMT+9 | 07:04 UTC / 07:04 Koordinierte Weltzeit "
      "/ 16:04 GMT+9" },
    { "const t = Date.UTC(2026, 0, 1, 1, 30, 5); const out = []; for (const h12 of [undefined, true, false]) for "
      "(const o of [{hour:'numeric'}, {hour:'numeric', minute:'numeric'}, {hour:'numeric', minute:'numeric', second:'nu"
      "meric'}, {hour:'2-digit', minute:'numeric'}]) { const f = new Intl.DateTimeFormat('de-DE', {...o, hour12: "
      "h12}); out.push(f.format(t) + ' ' + f.resolvedOptions().hour) } console.log(out.join(', '))",
      "01 Uhr 2-digit, 01:30 2-digit, 01:30:05 2-digit, 01:30 2-digit, 1 AM numeric, 1:30 AM numeric, 1:30:05 AM "
      "numeric, 01:30 AM 2-digit, 01 Uhr 2-digit, 01:30 2-digit, 01:30:05 2-digit, 01:30 2-digit" },
    { "const d = Date.UTC(2026, 0, 15, 7, 4, 5); const out = []; for (const o of [{hour:'numeric',minute:'numeric'},{ho"
      "ur:'numeric',minute:'numeric',second:'numeric'},{hour:'numeric'},{hour:'2-digit',minute:'2-digit'}]) out.push(ne"
      "w Intl.DateTimeFormat('es-ES',{...o,timeZoneName:'short'}).format(d)+' / '+new Intl.DateTimeFormat('es-ES',{...o"
      ",timeZoneName:'long'}).format(d) + ' / ' + new Intl.DateTimeFormat('es-ES',{...o,timeZoneName:'shortOffset', "
      "timeZone:'Asia/Tokyo'}).format(d)); console.log(out.join(' | '))",
      "7:04 UTC / 7:04 tiempo universal coordinado / 16:04 GMT+9 | 7:04:05 UTC / 7:04:05 (tiempo universal coordinado) "
      "/ 16:04:05 GMT+9 | 7 UTC / 7 tiempo universal coordinado / 16 GMT+9 | 07:04 UTC / 07:04 tiempo universal "
      "coordinado / 16:04 GMT+9" },
    { "const t = Date.UTC(2026, 0, 1, 1, 30, 5); const out = []; for (const h12 of [undefined, true, false]) for "
      "(const o of [{hour:'numeric'}, {hour:'numeric', minute:'numeric'}, {hour:'numeric', minute:'numeric', second:'nu"
      "meric'}, {hour:'2-digit', minute:'numeric'}]) { const f = new Intl.DateTimeFormat('es-ES', {...o, hour12: "
      "h12}); out.push(f.format(t) + ' ' + f.resolvedOptions().hour) } console.log(out.join(', '))",
      "1 numeric, 1:30 numeric, 1:30:05 numeric, 01:30 2-digit, 1 a. m. numeric, 1:30 a. m. numeric, 1:30:05 a. "
      "m. numeric, 01:30 a. m. 2-digit, 1 numeric, 1:30 numeric, 1:30:05 numeric, 01:30 2-digit" },
    { 0, 0 }
};

static void test_against_node(void) {
    run_cases(k_tz_zones);
    run_cases(k_tz_canon);
    run_cases(k_tz_dst);
    run_cases(k_tz_parts);
    run_cases(k_tz_locale);
    run_cases(k_tz_more);
}

/* Lot 151 pinned today's rule for every year here (GMT-6, GMT-4); Lot 152
 * keeps the rule history, so the guest now prints what node prints:
 * GMT-5 for Mexico City in July 2020 (daylight time ended there in 2022)
 * and for New York on 2005-03-20 (the 2007 rule moved the start) */
static void test_current_rule_for_every_year(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("6/30/2020, GMT-5 3/20/2005, GMT-5",
        run("const f = z => new Intl.DateTimeFormat('en-US', { timeZone: z, timeZoneName: 'shortOffset' });"
            " console.log(f('America/Mexico_City').format(Date.UTC(2020, 6, 1)), f('America/New_York').format(Date.UTC(2005, 2, 20, 12)))"));
}

/* a zone outside the table is refused, as an unknown one */
static void test_unknown_zone(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("RangeError Invalid time zone specified: Asia/Novosibirsk",
        run("try { new Intl.DateTimeFormat('en', { timeZone: 'Asia/Novosibirsk' }) } catch (e) { console.log(e.name, e.message) }"));
    /* Lot 151 refused shortGeneric here; Lot 152 has the generic names
     * (test_lot152_tz.c), so an unknown timeZoneName value is the
     * RangeError now, and shortGeneric prints what node prints */
    fresh();
    TEST_ASSERT_EQUAL_STRING("RangeError|1/1/1970, GMT+0",
        run("try { new Intl.DateTimeFormat('en', { timeZoneName: 'generic' }) } catch (e) { console.log(e.name) }"
            " console.log(new Intl.DateTimeFormat('en', { timeZoneName: 'shortGeneric' }).format(0))"));
}

/* the offset is taken at the instant formatted, also far from now */
static void test_far_dates(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("1/1/70, 4:00:00 AM|12/31/9999, 11:00:00 PM|Invalid Date|7/1/9999, 8:00:00 AM EDT",
        run("const f = new Intl.DateTimeFormat('en-US', { timeZone: 'Indian/Mauritius', dateStyle: 'short', timeStyle: 'medium' });"
            " console.log(f.format(0).replace(/\\u202f/g, ' ')); console.log(new Date(Date.UTC(9999, 11, 31, 19)).toLocaleString('en-US', { timeZone: 'Asia/Dubai' }));"
            " console.log(new Date(NaN).toLocaleString('en-US', { timeZone: 'Asia/Dubai' }));"
            " console.log(new Date(Date.UTC(9999, 6, 1, 12)).toLocaleString('en-US', { timeZone: 'America/New_York', timeZoneName: 'short' }).replace(/\u202f/g, ' '))"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_against_node);
    RUN_TEST(test_current_rule_for_every_year);
    RUN_TEST(test_unknown_zone);
    RUN_TEST(test_far_dates);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
