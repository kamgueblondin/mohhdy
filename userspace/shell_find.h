/* shell_find.h - Lot 155: tree walking tools of the shell over the kernel
 * VFS (fsops). Same code for the console shell and the desktop terminal.
 *
 *   find [PATH] [-name GLOB] [-iname GLOB] [-type f|d] [-size [+-]N[k]]
 *        [-maxdepth N] [-mindepth N] [-empty]
 *   du [-s] [-a] [-h] [PATH]      apparent sizes in bytes (like du -b)
 *   tree [-d] [-L N] [PATH]       ASCII tree, "N dossiers, M fichiers"
 *   basename PATH [SUFFIX] / dirname PATH / realpath PATH
 *
 * Bounds: SHFD_DEPTH_MAX levels, SHFD_DIR_MAX entries read per directory
 * (a larger directory is reported as cut, never silently), and
 * SHFD_VISIT_MAX entries per command. Entries come in the fsops_list order
 * (directories first, then files, each by name), so the output does not
 * depend on the backend's order. */
#ifndef SHELL_FIND_H
#define SHELL_FIND_H
#include "fsops.h"

#define SHFD_FIND 0
#define SHFD_DU 1
#define SHFD_TREE 2
#define SHFD_BASENAME 3
#define SHFD_DIRNAME 4
#define SHFD_REALPATH 5
#define SHFD_COUNT 6

#define SHFD_DEPTH_MAX 12
#define SHFD_DIR_MAX 64
#define SHFD_VISIT_MAX 4000

typedef void (*shfd_out_fn)(const char *s);

int shfd_lookup(const char *name);
int shfd_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             shfd_out_fn out, shfd_out_fn err);

/* Shell glob: * ? [abc] [a-z] [!x] and backslash escapes. 1 = match. */
int shfd_glob(const char *pat, const char *name, int icase);
/* "1536" -> "1.5K" (one decimal under 10, units K M G, 1024 based,
 * rounded up as du -h does). */
void shfd_human(unsigned long bytes, char *out);

#endif
