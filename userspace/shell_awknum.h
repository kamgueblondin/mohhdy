/* shell_awknum.h - Lot 156: numbers of the shell awk in binary64 (the
 * software float of wf_jsnum.c, so no FPU state is needed in Ring 3):
 * the exact decimal expansion of a double, the C printf conversions
 * (d i o u x X c s e E f F g G with flags, width, precision and *), the
 * awk "looks numeric" test and the number-to-string rule of POSIX awk
 * (an integral value prints as an integer, anything else through
 * CONVFMT / OFMT, %.6g by default).
 *
 * Rounding is the one of C: the exact binary value is rounded to the
 * asked digits, ties to even (0.125 with %.2f is 0.12). Bounds: a
 * precision above 60 is taken as 60, a width above 200 as 200. */
#ifndef SHELL_AWKNUM_H
#define SHELL_AWKNUM_H
#include "wf_jsnum.h"

#define AKN_PREC_MAX 60
#define AKN_WIDTH_MAX 200
#define AKN_DIGITS_MAX 1100     /* digits of the longest exact expansion (subnormals) */

/* Exact decimal digits of |v| (no leading or trailing zeros) into dig;
 * |v| = 0.d1 d2 ... dn x 10^point. Returns n (0 for zero, -1 for inf or
 * NaN). dig needs AKN_DIGITS_MAX + 2 bytes. */
int akn_decimal(jf64 v, char *dig, int *point);

/* One printf argument: its number (the numeric value of a string for
 * a string) and its string (the CONVFMT text of a number). */
typedef struct { int isnum; jf64 num; const char *str; } akn_arg_t;

/* printf of awk. Returns the length written (out NUL terminated), or -1
 * with *msg set (bad conversion, output over cap). Missing arguments are
 * empty strings and 0, as in mawk and gawk without --lint. */
int akn_printf(const char *fmt, const akn_arg_t *args, int na, char *out, int cap, const char **msg);

/* One number through a single-conversion format such as "%.6g". */
int akn_format_num(const char *fmt, jf64 v, char *out, int cap);

/* awk number-to-string: integral values in [-2^63, 2^64] as integers (the mawk range), the
 * others through fmt (CONVFMT or OFMT). */
void akn_num_to_str(jf64 v, const char *fmt, char *out, int cap);

/* The leading number of s (blanks, sign, digits, '.', digits, an
 * exponent only when digits follow it); 0 when there is none. *used:
 * bytes read, blanks included (0 when no number). */
jf64 akn_parse_prefix(const char *s, int *used);

/* POSIX "looks numeric": blanks, a number, blanks and nothing else.
 * 1 and *v set, or 0. */
int akn_looks_num(const char *s, jf64 *v);

#endif
