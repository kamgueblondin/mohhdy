/* userspace/shell_pipeutil.h - Lot 158: pipeline & config utilities on the
 * shared shell path: envsubst, colrm, sponge, semver, ini.
 * Freestanding C, no heap, no libc. */
#ifndef SHELL_PIPEUTIL_H
#define SHELL_PIPEUTIL_H

#include <stdint.h>
#include "fsops.h"

typedef void (*shpu_out_fn)(const char *s);
typedef const char *(*shpu_env_fn)(void *ctx, const char *name);

int shpu_envsubst(shpu_env_fn env_get, void *env_ctx,
                  char args[][128], int argc,
                  const char *in, int in_len,
                  shpu_out_fn out, shpu_out_fn err);

int shpu_colrm(char args[][128], int argc,
               const char *in, int in_len,
               shpu_out_fn out, shpu_out_fn err);

int shpu_sponge(const fsops_io_t *io, const char *cwd,
                char args[][128], int argc,
                const char *in, int in_len,
                shpu_out_fn out, shpu_out_fn err);

int shpu_semver(char args[][128], int argc,
                const char *in, int in_len,
                shpu_out_fn out, shpu_out_fn err);

int shpu_ini(const fsops_io_t *io, const char *cwd,
             char args[][128], int argc,
             const char *in, int in_len,
             shpu_out_fn out, shpu_out_fn err);

#endif /* SHELL_PIPEUTIL_H */
