/* Lot 157: shell scripting on the one shell code path (console and GUI
 * terminal): command lists (a ; b, a && b, a || b), parameter expansion
 * ($NAME, ${NAME}, ${NAME:-w}, ${NAME-w}, ${NAME:=w}, ${NAME:+w},
 * ${NAME:?w}, ${#NAME}, $?, $$, $#) and assignments (NAME=value ...).
 * Quotes follow sh: nothing expands inside '...', "..." expands, \$ is
 * a literal $. Pure functions over injected variable callbacks, no heap,
 * so the logic is host testable. */
#ifndef SHELL_SCRIPT_H
#define SHELL_SCRIPT_H

#define SHS_LINE_MAX 512
#define SHS_ITEMS_MAX 16
#define SHS_NAME_MAX 32
#define SHS_VALUE_MAX 128

#define SHS_OP_END 0      /* last item */
#define SHS_OP_SEQ 1      /* ; */
#define SHS_OP_AND 2      /* && */
#define SHS_OP_OR 3       /* || */

#define SHS_E_EMPTY (-1)  /* an empty item: "a && ", "; b", "a ;; b" */
#define SHS_E_MANY (-2)
#define SHS_E_LONG (-3)
#define SHS_E_QUOTE (-4)
#define SHS_E_UNSET (-5)  /* ${NAME:?word} with NAME unset or empty */
#define SHS_E_BAD (-6)    /* a malformed ${...} */

/* the variable store of the caller: get returns 0 when unset */
typedef struct {
    const char *(*get)(void *ctx, const char *name);
    int (*set)(void *ctx, const char *name, const char *value);
    void *ctx;
    int last_rc;          /* $? */
    int pid;              /* $$ */
    int argc;             /* $# */
} shs_env_t;

/* 1 when the line holds an unquoted ; && or || */
int shs_has_list(const char *line);
/* cuts the line into items (blanks trimmed) and the operator after each;
 * a trailing ; is allowed. 0 and *n, or a SHS_E_ code */
int shs_split_list(const char *line, char items[][SHS_LINE_MAX], int *ops, int max, int *n);
/* 1 when the next item runs, given the status of the item before it and
 * the operator between them (sh: a && b runs b when a gave 0) */
int shs_should_run(int op_before, int prev_rc);
/* 1 when the line holds an expansion ($ outside single quotes followed by
 * a name, {, ?, $ or #) */
int shs_has_expansion(const char *line);
/* expands the line into out (quotes kept, so the parser after it still
 * sees them; a value is quoted when it holds blanks or quote marks and
 * stands outside double quotes). 0, or a SHS_E_ code with a message in
 * err */
int shs_expand(const char *line, char *out, int max, const shs_env_t *env, char *err, int errmax);
/* 1 when every word of the line is NAME=value (quotes allowed in value);
 * names and values (quotes removed) then go to the arrays, *n of them */
int shs_assignments(const char *line, char names[][SHS_NAME_MAX], char values[][SHS_VALUE_MAX], int max, int *n);
/* 1 when s is a valid shell name ([A-Za-z_][A-Za-z0-9_]*) */
int shs_valid_name(const char *s);
const char *shs_strerror(int e);
#endif
