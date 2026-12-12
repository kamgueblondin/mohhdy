/* shell_split.h - Lot 155: split and tsort for the shell (console and
 * desktop terminal share this code).
 *
 *   split [-l N | -b N[k]] FILE [PREFIX]   pieces PREFIXaa, PREFIXab, ...
 *                                          (default -l 1000, prefix x);
 *                                          at most 676 pieces (aa..zz)
 *   tsort FILE                             topological order of the
 *                                          "a b" pairs (a before b);
 *                                          a cycle is reported (exit 1)
 *
 * Bounds: input FSOPS_FILE_MAX (64 KiB); tsort SHSP_NODES_MAX names of
 * at most 63 bytes and SHSP_EDGES_MAX pairs. */
#ifndef SHELL_SPLIT_H
#define SHELL_SPLIT_H
#include "fsops.h"

#define SHSP_SPLIT 0
#define SHSP_TSORT 1
#define SHSP_COUNT 2
#define SHSP_NODES_MAX 256
#define SHSP_EDGES_MAX 1024
#define SHSP_PIECES_MAX 676

typedef void (*shsp_out_fn)(const char *s);

int shsp_lookup(const char *name);
int shsp_run(const fsops_io_t *io, const char *cwd, int prog, char args[][128], int argc,
             shsp_out_fn out, shsp_out_fn err);

/* Topological sort of whitespace-separated pairs in text. Writes names,
 * one per line, to out (cap bytes). Returns 0, 1 when a cycle was found
 * (the remaining names are still printed, as tsort does), -1 on a bound
 * or an odd number of names (*msg set). */
int shsp_tsort(const char *text, int n, char *out, int cap, const char **msg);

#endif
