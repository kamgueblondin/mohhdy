/* userspace/shell_cron.h - Lot 158: POSIX 5-field cron expression parser,
 * Gregorian next-run calculator, and RFC 3986 URL parser/query utility.
 * Freestanding C, zero heap, no libc. */
#ifndef SHELL_CRON_H
#define SHELL_CRON_H

#include <stdint.h>

typedef void (*shcr_out_fn)(const char *s);

typedef struct {
    uint8_t min[60];   /* 0..59 */
    uint8_t hour[24];  /* 0..23 */
    uint8_t dom[32];   /* 1..31 */
    uint8_t mon[13];   /* 1..12 */
    uint8_t dow[7];    /* 0..6 (0 = Sun) */
    int     dom_wild;
    int     dow_wild;
} shcron_t;

typedef struct {
    int year;
    int month; /* 1..12 */
    int day;   /* 1..31 */
    int hour;  /* 0..23 */
    int min;   /* 0..59 */
} shcron_tm_t;

int shcron_parse(const char *expr, shcron_t *out);
int shcron_matches(const shcron_t *c, const shcron_tm_t *t);
int shcron_next(const shcron_t *c, const shcron_tm_t *from, shcron_tm_t *out);
int shcron_day_of_week(int year, int month, int day);

/* Shell CLI: cronexpr <valid|match|next|explain> EXPR [YYYY-MM-DD HH:MM] [COUNT] */
int shcron_cli(char args[][128], int argc, shcr_out_fn out, shcr_out_fn err);

/* Shell CLI: urlparse <parse|encode|decode|query> STR [KEY] */
int shurl_cli(char args[][128], int argc, shcr_out_fn out, shcr_out_fn err);

#endif /* SHELL_CRON_H */
