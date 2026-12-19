/* userspace/shell_json.h - Lot 158: freestanding RFC 8259 JSON parser,
 * serializer, and jq-style query/filter engine for the Mohhdy shell.
 * Zero heap, bounded DOM, works on files and /dev/stdin in pipelines. */
#ifndef SHELL_JSON_H
#define SHELL_JSON_H

#include <stdint.h>
#include "fsops.h"

#define SHJSON_MAX_NODES   1024
#define SHJSON_STR_POOL    16384
#define SHJSON_MAX_DEPTH   32
#define SHJSON_MAX_RESULTS 256
#define SHJSON_OUT_MAX     16384

typedef enum {
    SHJSON_NULL = 0,
    SHJSON_BOOL,
    SHJSON_NUM,
    SHJSON_STR,
    SHJSON_ARRAY,
    SHJSON_OBJECT
} shjson_type_t;

typedef struct {
    shjson_type_t type;
    int           bool_val;
    int32_t       str_off;
    int32_t       str_len;
    int32_t       key_off;
    int32_t       key_len;
    int32_t       first_child;
    int32_t       last_child;
    int32_t       next_sibling;
    int32_t       count;
    int64_t       int_val;
    int           is_int;
    double        dbl_val;
} shjson_node_t;

typedef struct {
    shjson_node_t nodes[SHJSON_MAX_NODES];
    int32_t       nnodes;
    char          pool[SHJSON_STR_POOL];
    int32_t       pool_used;
    int32_t       root;
    int           err_pos;
    char          err_msg[96];
} shjson_doc_t;

typedef struct {
    int raw;       /* -r: print strings without quotes */
    int compact;   /* -c: single-line compact JSON */
    int sort_keys; /* -S: sort object keys alphabetically */
    int exit_stat; /* -e: exit 1 if last output is false or null */
    int null_in;   /* -n: use null as input */
    int slurp;     /* -s: wrap multiple JSON inputs in an array */
    int use_tab;   /* --tab: indent with tab instead of 2 spaces */
} shjson_opts_t;

typedef void (*shjson_out_fn)(const char *s);

/* Parse one JSON document from src[0..len). Returns root node index (>= 0)
 * or -1 on error (details in doc->err_pos and doc->err_msg). */
int shjson_parse(shjson_doc_t *doc, const char *src, int len);

/* Format node idx into out[0..cap-1]. Returns bytes written or -1 on overflow. */
int shjson_format(const shjson_doc_t *doc, int idx, const shjson_opts_t *opts,
                  char *out, int cap);

/* Evaluate a jq filter expression against node root_idx, placing result node
 * indices into results[0..max_results-1]. Returns result count (>= 0) or -1. */
int shjson_eval(shjson_doc_t *doc, int root_idx, const char *expr,
                int *results, int max_results);

/* Shell entry point: jq [OPTIONS] FILTER [FILE...]
 * Returns 0 on success, 1 (-e false/null), 2 (usage), 3 (parse/eval error). */
int shjson_cli(const fsops_io_t *io, const char *cwd,
               char args[][128], int argc,
               const char *stdin_buf, int stdin_len,
               shjson_out_fn out, shjson_out_fn err);

#endif /* SHELL_JSON_H */
