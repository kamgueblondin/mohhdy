/* shell_calc.h - Lot 155: integer arithmetic tools of the shell, same code
 * for the console shell and the desktop terminal.
 *
 *   expr ARGS...   POSIX expr: | & = != < <= > >= + - * / % and the
 *                  string forms length, substr, index, match and S : RE
 *                  (RE limited to a literal prefix with . and .* and an
 *                  optional \( \) group). Exit 0 when the result is
 *                  neither empty nor 0, 1 when it is, 2 on error.
 *   calc EXPR      C-like integer expression: + - * / % ** << >> & | ^ ~
 *                  ! comparisons && || ?: and parentheses, decimal, 0x hex
 *                  and 0b binary literals. 32-bit signed, overflow and
 *                  division by zero are errors, never wrapped.
 *   factor N...    prime factors of positive 32-bit integers.
 *
 * Bounds: SHCL_DEPTH_MAX nested parentheses / operators. */
#ifndef SHELL_CALC_H
#define SHELL_CALC_H

#define SHCL_EXPR 0
#define SHCL_CALC 1
#define SHCL_FACTOR 2
#define SHCL_COUNT 3
#define SHCL_DEPTH_MAX 64

typedef void (*shcl_out_fn)(const char *s);

int shcl_lookup(const char *name);
int shcl_run(int prog, char args[][128], int argc, shcl_out_fn out, shcl_out_fn err);

/* Evaluate a calc expression. 0 = ok (*value set), else an error and
 * *msg points to a static French message. */
int shcl_eval(const char *text, long *value, const char **msg);

#endif
