/* out_capture.h - Lot 46: bounded capture of the output of the programs a
 * desktop window launches (spawn, exec), for the GUI tool windows.
 *
 * The shell task opens a capture (owner), runs the command line, then reads
 * what its children printed and closes the capture. While a capture is
 * open, a task created by the owner (or by a task already in the capture)
 * joins it: its SYS_PUTC / SYS_PUTS bytes go to this buffer (and the serial
 * line) instead of the VGA console. One capture at a time, a static buffer
 * of OS_OUTCAP_MAX bytes and OS_OUTCAP_PIDS tracked tasks; bytes past the
 * bound are counted, never written. Only the owner may read or close it, and
 * it only ever sees its own descendants: the kernel rights are unchanged.
 * Pure state (no task table access) so that it is host testable. */
#ifndef OUT_CAPTURE_H
#define OUT_CAPTURE_H
#include <stdint.h>
#include "../include/os_syscalls.h"

void out_cap_reset(void);
/* 0, OS_OUTCAP_BUSY when another owner holds the capture, OS_OUTCAP_BAD */
int out_cap_begin(int32_t owner);
/* closes the capture of owner; returns the bytes dropped (>= 0) or < 0 */
int out_cap_end(int32_t owner);
/* the current owner, 0 when no capture is open */
int32_t out_cap_owner(void);
/* a task was created by parent: it joins the capture when parent is the
 * owner or already tracked. Returns 1 when it joined, 0 otherwise (a full
 * pid table counts the child in out_cap_untracked). */
int out_cap_child(int32_t parent, int32_t child);
/* 1 when pid's output is captured */
int out_cap_tracked(int32_t pid);
/* one output byte of pid: 1 when captured (kept or counted as dropped),
 * 0 when pid is not in the capture (the caller prints it as before) */
int out_cap_put(int32_t pid, char c);
/* copies up to max - 1 captured bytes (oldest first, NUL added) and removes
 * them from the buffer; returns the count or < 0 when caller is not the owner */
int out_cap_read(int32_t caller, char *dst, int max);
uint32_t out_cap_dropped(void);
uint32_t out_cap_untracked(void);
uint32_t out_cap_total(void);     /* bytes captured since begin (kept + dropped) */
/* tracked pid number k (0 .. count-1), for the "still alive" count */
int out_cap_pid_count(void);
int32_t out_cap_pid_at(int k);
/* removes pid from the capture (a daemon that registered a service);
 * 1 when it was tracked */
int out_cap_forget(int32_t pid);
/* pid is gone: releases the capture when it is the owner (1), forgets a
 * tracked pid (2), else 0 */
int out_cap_task_gone(int32_t pid);
/* Lot 157: begin with the output passed to the console (pass = 1) */
int out_cap_begin_mode(int32_t owner, int pass);
int out_cap_passthrough(void);
/* the owner sets the standard input of its captured tasks (cut at
 * OS_OUTCAP_IN_MAX); returns the bytes kept or OS_OUTCAP_BAD. src = 0
 * with n = 0 removes the piped input (the keyboard again). */
int out_cap_set_input(int32_t owner, const char *src, int n);
/* 1 when pid is captured and has a piped standard input */
int out_cap_has_input(int32_t pid);
/* up to max bytes of the input: count, 0 at the end, OS_STDIN_TTY when
 * pid has no piped input */
int out_cap_in_read(int32_t pid, char *dst, int max);
/* one line without its newline (cut at max - 1, the rest of a long line
 * comes next): length, OS_STDIN_EOF at the end, OS_STDIN_TTY */
int out_cap_in_line(int32_t pid, char *dst, int max);
uint32_t out_cap_in_left(void);
#endif
