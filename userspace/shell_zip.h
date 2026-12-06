/* shell_zip.h - Lot 153: the shell commands zip and unzip over the kernel
 * VFS (fsops): PKZIP archives (APPNOTE 6.3) with the DEFLATE codec of
 * wf_deflate.c (method 8) or stored members (method 0) when deflate does
 * not shrink them. The console shell, the desktop terminal and the file
 * explorer's [Zip] action on a .zip run the same functions.
 *
 *   zip [-r] [-v] ARCHIVE.zip PATH...   create (directories are walked,
 *                                       depth <= 6; -r is implied)
 *   unzip -l ARCHIVE.zip                list ("dir/" or "name size")
 *   unzip -t ARCHIVE.zip                test every member (CRC-32)
 *   unzip [-v] ARCHIVE.zip [-d DIR]     extract (into DIR, default the cwd)
 *
 * Entry names are relative ("dir/a.txt"), as tar stores them. Extraction
 * checks every member first (name relative without "..", no existing
 * file, supported method, CRC-32), so a bad archive writes nothing;
 * existing directories are reused. Encrypted members, ZIP64 and methods
 * other than 0 and 8 are refused with their reason. Times are written as
 * 1980-01-01 00:00 (the VFS keeps none) and modes as 0644 / 0755.
 *
 * Bounds (labeled): the archive and every member are at most
 * FSOPS_FILE_MAX (64 KiB, the VFS file limit), SHZIP_MAX_ENTRIES
 * entries. */
#ifndef SHELL_ZIP_H
#define SHELL_ZIP_H
#include "fsops.h"
#include "shell_gzip.h"

#define SHZIP_MAX_ENTRIES 64
#define SHZIP_DEPTH 6
#define SHZIP_ZIP 0
#define SHZIP_UNZIP 1

/* Runs zip (SHZIP_ZIP) or unzip (SHZIP_UNZIP) with the words after the
 * command name. Returns 0 on success, 1 on an error (one line to err). */
int shzip_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
              shz_out_fn out, shz_out_fn err);
#endif
