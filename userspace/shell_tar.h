/* shell_tar.h - Lot 153: the shell command tar over the kernel VFS
 * (fsops), POSIX ustar archives, optionally gzip-compressed with the
 * DEFLATE codec of wf_deflate.c (the one gzip and CompressionStream
 * use). The console shell, the desktop terminal and the file explorer's
 * [Zip] action on a directory run the same functions.
 *
 *   tar -cf ARCHIVE PATH...   create (directories are walked, depth <= 6)
 *   tar -czf ARCHIVE PATH...  create a gzip-compressed archive
 *   tar -tf ARCHIVE           list ("dir/" or "name size")
 *   tar -xf ARCHIVE [-C DIR]  extract (into DIR, default the cwd);
 *                             --directory=DIR / --directory DIR as in GNU tar
 *   -v                        with -c or -x: one line per entry
 *
 * A compressed archive is recognized by its bytes (1f 8b), so -z is only
 * needed to create one; an ARCHIVE ending in .tgz or .tar.gz also
 * compresses. Archive names in entries are relative ("dir/a.txt"): on
 * extraction an absolute name or one with a ".." part is refused before
 * anything is written, and an existing file is never overwritten
 * (existing directories are reused). Entry types other than files and
 * directories (links, devices) are listed as skipped; pax and GNU long
 * name headers are skipped too, so their entries keep the 100-byte
 * ustar name (plus the 155-byte prefix).
 *
 * Bounds (labeled): the archive file and every member are at most
 * FSOPS_FILE_MAX (64 KiB, the VFS file limit); the uncompressed tar
 * image at most SHT_TAR_MAX (192 KiB, static); SHT_MAX_ENTRIES entries.
 * No owners, modes or times are kept: every file is written 0644 with
 * mtime 0 and owner root (the VFS has none of them). */
#ifndef SHELL_TAR_H
#define SHELL_TAR_H
#include "fsops.h"
#include "shell_gzip.h"

#define SHT_TAR_MAX (192 * 1024)
#define SHT_MAX_ENTRIES 64
#define SHT_DEPTH 6

/* Runs tar with the words after the command name. out gets normal lines,
 * err one error line (no newline). Returns 0 on success, 1 on an error. */
int sht_run(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shz_out_fn out, shz_out_fn err);

/* Host-testable pieces. sht_octal parses a NUL/space-terminated octal
 * field (-1 when malformed); sht_checksum sums a 512-byte header with
 * the checksum field read as spaces; sht_safe_name tells whether an
 * entry name may be extracted (relative, no "..", no empty part). */
long sht_octal(const uint8_t *f, int n);
long sht_num(const uint8_t *f, int n);      /* Lot 154: octal or GNU base-256 */
unsigned sht_checksum(const uint8_t *h);
int sht_safe_name(const char *name);
int sht_name_fits(const char *name);         /* Lot 154: parts under OS_NAME_MAX */
int sht_fits_vfs(const char *name);         /* Lot 154: every part under OS_NAME_MAX */
/* Lot 154: shell glob (* ? [set], \\ escapes) over a whole member
 * name, and the --exclude test of the current tar run */
int sht_glob(const char *pattern, const char *name);
int sht_excluded(const char *name);

#endif
