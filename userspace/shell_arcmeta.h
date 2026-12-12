/* shell_arcmeta.h - Lot 154: archive metadata shared by gzip, tar and
 * zip (shell_gzip.c, shell_tar.c, shell_zip.c).
 *
 * The kernel VFS keeps no owners, modes or times, so archives the guest
 * writes carry the time of the clock set here (the shell sets the CMOS
 * RTC, SYS_RTC_UTC; host tests set a fixed one; no clock: 0, the Lot
 * 153 bytes) and fixed modes (0644 files, 0755 directories). Archives
 * read from elsewhere keep what they say: listings show their modes,
 * owners, times and link targets. Times are UTC seconds since 1970. */
#ifndef SHELL_ARCMETA_H
#define SHELL_ARCMETA_H

typedef long (*sham_clock_fn)(void);

/* the clock of new archives (0: none, times stay 0 / 1980-01-01) */
void sham_set_clock(sham_clock_fn fn);
/* the clock's time, 0 without a clock or when it fails */
long sham_now(void);

/* days from 1970-01-01 of a civil date (proleptic Gregorian) */
long sham_days(int y, int m, int d);
/* seconds since 1970 of a civil UTC time (1970 to 2037: a 32-bit long);
 * -1 when a field is out of range */
long sham_epoch(int y, int mo, int d, int h, int mi, int s);
/* "YYYYMMDDHHMMSS" (SYS_RTC_UTC) to seconds; 0 when malformed */
long sham_epoch_utc14(const char *utc);
/* the civil fields of t: v[0] year, v[1] month, v[2] day, v[3] hour,
 * v[4] minute, v[5] second (t < 0 is taken as 0) */
void sham_civil(long t, int v[6]);
/* "YYYY-MM-DD HH:MM" (16 characters and a NUL) */
void sham_fmt_time(long t, char out[17]);

/* the ls -l mode string of a tar type ('0' file, '5' dir, '2' symlink,
 * '1' hard link, '3' char, '4' block, '6' fifo) and permission bits */
void sham_mode_str(char type, unsigned mode, char out[11]);
/* the tar type of a unix st_mode (S_IFMT bits), '0' for a plain file */
char sham_type_of_mode(unsigned st_mode);

/* MS-DOS date and time fields (zip): from 1980 to 2107, 2-second steps.
 * Times before 1980 give 1980-01-01 00:00. */
unsigned sham_dos_date(long t);
unsigned sham_dos_time(long t);
/* seconds of DOS date and time fields; -1 when they are invalid */
long sham_from_dos(unsigned date, unsigned time);

#endif
