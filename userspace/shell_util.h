/* shell_util.h - pure helpers of the guest shell, also built on the host
 * for unit tests (no syscalls, no libc). */
#ifndef SHELL_UTIL_H
#define SHELL_UTIL_H

#include <stdint.h>

#define SHELL_ARG_MAX_LEN 128

/* Bits of the *truncated output of shell_parse_line. */
#define SHELL_PARSE_WORDS_DROPPED 1  /* more words than max_args */
#define SHELL_PARSE_WORD_CUT      2  /* a word longer than 127 characters */
#define SHELL_PARSE_COMMAND_CUT   4  /* command name longer than cmd_max - 1 */

/* Splits input into a command and up to max_args arguments (double quotes
 * group words). Never writes past cmd_max or SHELL_ARG_MAX_LEN. Returns 1
 * when a command was found, 0 otherwise. *truncated reports what was lost
 * (0 when nothing was). */
int shell_parse_line(const char *input, char *command, int cmd_max,
                     char args[][SHELL_ARG_MAX_LEN], int max_args,
                     int *arg_count, int *truncated);

/* Lot 156: POSIX shell quoting for the text tools (awk, sed, printf...):
 * a blank inside quotes is kept; 'single quotes' keep every character as
 * is; "double quotes" keep blanks and take \" \\ \$ \` as escapes;
 * outside quotes a backslash makes the next character literal; quotes
 * may join pieces into one word (a'b c'd is one word "ab cd"); "" makes
 * an empty word. An unterminated quote sets SHELL_PARSE_OPEN_QUOTE and
 * keeps what was read. The command name is the first word, quotes
 * applied. Same bounds as shell_parse_line. */
#define SHELL_PARSE_OPEN_QUOTE    8
int shell_parse_line_posix(const char *input, char *command, int cmd_max,
                           char args[][SHELL_ARG_MAX_LEN], int max_args,
                           int *arg_count, int *truncated);
/* 1 when the command takes its arguments with POSIX quoting */
int shell_posix_quoting(const char *command);

/* Latency of a whole local generation from PIT ticks (hz ticks per second)
 * and the number of generated tokens. per_token_ms is 0 when tokens is 0. */
void shell_ai_latency(uint32_t ticks, uint32_t hz, uint32_t tokens,
                      uint32_t *total_ms, uint32_t *per_token_ms);

/* Lot 157: 1 when a typed line is a question for the assistant (AI
 * mode). A line whose first word is a known command (first_is_command)
 * never is: "web-open https://h/p?q=1" is a command. Otherwise a '?'
 * counts only at the end of a word (a question mark), not inside a word
 * ("a?b", a URL query) nor in a word holding "://"; the opening words
 * comment, pourquoi, qu'est-ce, explain, what, how and why count as whole
 * words ("however" is not "how"). */
int shell_is_question(const char *in, int first_is_command);

/* Lot 157: the argv of a spawned program from the shell words: out[0] is
 * prog, out[1..n] the args, out[n+1] = 0. At most max_out - 1 entries and
 * the kernel bounds (16 strings, 255 bytes each, 1024 in all, see
 * kernel/exec_args.h). Returns argc, or -1 when the words do not fit
 * (the kernel would refuse them). */
int shell_spawn_argv(const char *prog, char args[][SHELL_ARG_MAX_LEN], int n, char **out, int max_out);

#endif
