/* wf_jstz.h - Lot 151: the time zones of Intl.DateTimeFormat (wf_jstz.c). */
#ifndef WF_JSTZ_H
#define WF_JSTZ_H

#include <stdint.h>

/* a resolved zone: one of the named zones (zone >= 0), or a fixed offset
 * in minutes east of UTC (zone -1; UTC itself is the named zone 0) */
typedef struct { int16_t zone, fixed; char canon[34]; } js_tz_t;

/* the five Intl locales, in the order of wf_jsintl.c */
enum { TZL_ENUS = 0, TZL_ENGB, TZL_FR, TZL_DE, TZL_ES, TZL_IT, TZL_PT };
/* timeZoneName: short, long, shortOffset, longOffset, shortGeneric,
 * longGeneric (Lot 152) */
enum { TZN_NONE = 0, TZN_SHORT, TZN_LONG, TZN_SHORTOFFSET, TZN_LONGOFFSET, TZN_SHORTGENERIC, TZN_LONGGENERIC };

/* resolve a timeZone option value (ASCII case ignored); 1, or 0 when it
 * is not a zone the guest knows */
int js_tz_lookup(const char *s, int n, js_tz_t *z);
/* the offset (minutes east of UTC) at mins, the minutes since the epoch
 * (UTC, rounded down); *dst 1 in daylight time */
int js_tz_offset(const js_tz_t *z, int32_t mins, int *dst);
/* the zone's name of one kind at mins, as UTF-8 into out; its length */
int js_tz_name(const js_tz_t *z, int lang, int kind, int32_t mins, char *out, int cap);

/* Lot 152: the number of rule periods of zone index zone (host tests),
 * and 1 when daylight time is in effect within 184 days of mins (the
 * switch between the standard and the generic name) */
int js_tz_periods(int zone);
int js_tz_dst_near(const js_tz_t *z, int32_t mins);

#endif
