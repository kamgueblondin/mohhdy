# Lot 157 plan (work in progress)

Base: origin/main cc01637 (merge of PR 315, Lot 156 up to dfda240).
Branch: cursor/lot157-big-bundle. Status: IN PROGRESS. Only the first
gap below and the folded post-merge work of Lot 156 are done; the
target of 8000+ strict hand-written lines is NOT reached yet, so no PR
is opened. US-031 partial, phase3_complete=false.

## 1. Spawned Ring 3 ELF programs in pipelines and awk (first gap of Lot 156) - done

Before Lot 157 a pipeline stage, awk cmd | getline, print | cmd and
system() captured only the shell built-ins: an ELF of the initrd printed
to the console and read the keyboard.

Kernel (kernel/out_capture.c, kernel/syscall/syscall.c,
include/os_syscalls.h): the Lot 46 output capture gains a piped standard
input of OS_OUTCAP_IN_MAX (16 KiB) bytes.

- OS_OUTCAP_INPUT (op 5 of SYS_OUT_CAPTURE): only the owner of the open
  capture sets it; buffer 0 with count 0 removes it (keyboard again).
  The user range is checked; the input is cut at 16 KiB.
- SYS_STDIN_READ (165): a captured descendant reads it by chunks from
  one shared offset (a POSIX open file: a child and its own child go on
  from the same point); 0 at the end; OS_STDIN_TTY (-2) for a task that
  has no piped input (not captured, or no input set), which then reads
  the keyboard as before.
- SYS_GETS from a captured task with a piped input returns one line of
  it (no newline, cut at the buffer size, the rest comes next) and
  OS_STDIN_EOF (-1) at the end, instead of waiting for the keyboard.
- OS_OUTCAP_BEGIN_PASS (op 4): a capture whose output still reaches the
  console, used for the last stage of a pipeline typed at the console.
- The kernel rights model is unchanged: a task only ever reads the
  input of the capture it was created into, and only the owner writes
  it. The input dies with the capture (end, owner gone).

Shell (userspace/shell.c, one code path for console and GUI terminal):
shell_stage_begin / shell_stage_end wrap every captured run
(shell_awk_cmd: pipeline stages, cmd | getline, system(), print | cmd)
and the last stage of a pipeline. The shell opens the kernel capture
when no window run holds it; inside a window run it reuses the open one
after moving what was printed before into the window buffer, then
removes the input again. A pipeline stage may now name a program of the
initrd (shell_prog_exists: as typed or /bin/NAME, SYS_STAT), not only a
known shell command.

Test programs (my_initrd_test.tar only, TEST_ONLY_PROGRAMS):
userspace/pipeupper.c (SYS_STDIN_READ, prints the input in capitals and
"pipeupper N bytes") and userspace/pipecount.c (SYS_GETS lines until
OS_STDIN_EOF, prints "pipecount lines L bytes B longest W first ...").

Host test: tests/unit/kernel/test_lot157_stdin.c (92 checks: owner-only
input, descendants only, shared offset, lines cut and resumed, empty
pipe versus no pipe, unset, the 16 KiB bound, pass-through mode, reader
and owner gone). test_out_capture.c is unchanged and still passes.

QEMU (make qemu-lot157, tests/scripts/test_qemu_lot157.py, CI job
lot157-elf-pipes, one boot at 1x): pipeupper alone says it has no piped
input; printf | pipeupper | tac; printf | pipecount (last stage, lines
through SYS_GETS); cat FILE | pipeupper | pipecount (ELF to ELF, 38 bytes); awk
print | "pipeupper", "printf q | pipeupper" | getline and
system("pipecount") (empty input, end at once).

Limits: the input is the whole previous stage (16 KiB), not a stream;
stages still run one after the other. A program run by spawn (not exec)
keeps running on its own after the stage; its later output goes to the
console. argv still carries one word (the kernel copies argv[1]).

## 2. paste, fold, nl, uniq and tac as coreutils; the coverage job - done

Folded in from the two post-merge commits of Lot 156 (a6aac38, 5e0089a),
which landed after PR 315 was merged; the Lot 156 docs stay as merged.

shell_text.c now follows coreutils for five filters, all usable in
pipelines (the filter table of shell_pipe.c knows their value options):
paste [-s] [-d LIST] FILE... (up to 8 inputs, - or /dev/stdin, several
- share one input so paste - - pairs lines, LIST cycles with \n \t \\
\0, all inputs in one 64 KiB buffer); fold -w N -s -b (a tab runs to
the next multiple of 8, backspace and carriage return move back, -s
breaks after the last blank that fits); nl -b a|t|n -n ln|rn|rz -w -s
-v -i (one logical page); uniq -c -d -u -i -D -f N -s N -w N; tac -b
-s SEP. test_lot156_text.c runs 60 hand-picked commands whose expected
outputs are what coreutils 9 prints for the same files, plus the error
messages, the -d escapes and the 64 KiB bound. The one changed old
assertion is the nl style message, which now lists n. QEMU types
printf | paste -d, - - | tac | nl -n rz -w 3 -s : and uniq -c -f 1 |
fold.

The coverage job (make coverage, 15 min limit) timed out at 15m16s on
this PR: its slowest tests under gcov (test_webeng about 95 s,
test_lot154_zjs, test_lot154_gc, test_lot156_atoms) come late in the
alphabetical discovery order, so the last workers waited on them. The
runner now starts the longest tests of a category first and still
collects and prints the results in discovery order; no test is skipped
and the floor (78) is unchanged. TEST_SLOWEST=N prints the N slowest
tests of each category and the summed time. That showed the real cost:
the userspace tests summed 1855 s of work under gcov, mostly compiling
the same large sources again for each test (webeng.c alone takes about
a minute at -O0 with --coverage). Under make coverage each shared source
is now compiled once per set of flags into build/objcache and linked
(the key holds the flags, the path and the file time and size; tests
clean removes the cache; TEST_OBJ_CACHE=0 turns it off). The userspace
sum fell to 596 s and make coverage with 4 workers from 429 s to 188 s
locally. The measure went from 91.74% to 92.26%: the same tests, now one
.gcda per shared object instead of one per test copy.


The QEMU commands of this work (printf | paste -d, - - | tac | nl and
uniq -c -f 1 | fold) run in make qemu-lot157.

## 3. xargs on the shared shell path - done

userspace/shell_xargs.c (shx_parse, shx_split, shx_run): xargs [-n N]
[-L N] [-I STR] [-d C] [-0] [-t] [-r] [-s N] [-x] [CMD [ARG...]] reads
its items from the standard input (the previous pipeline stage; alone at
the prompt it says the input is missing) and runs every built line back
through handle_line, so built-ins and initrd programs work the same in
the console and the GUI terminal. Items split as xargs does (blanks,
quote marks, backslash), or exactly on -d C (escapes \n \t \\ \0 \xHH)
or NUL (-0); -I runs one line per command with STR replaced in every
initial argument; items with shell characters are quoted again for the
shell. Status 123 when a command failed, 124 when one returned 255 (stop
at once), 1 on a usage error. Bounds: a line of 512 bytes (-s lowers it),
an item of 256 bytes, 512 commands per call. Host test
test_lot157_xargs.c (73 checks; the command lines were compared with GNU
findutils xargs -t on the same input where both apply; -s counts the
bytes of the shell line here, not the exec argument block). QEMU:
printf | xargs -n 1 echo got, printf | xargs -I X echo X | pipeupper (22 bytes: the historical echo prints its own "echo ok" line, unchanged).

## 4. Shell scripting on the shared path - done

userspace/shell_script.c (host test test_lot157_script.c, 115 checks):
$NAME, ${NAME}, ${NAME:-w} ${NAME-w} ${NAME:=w} ${NAME:+w} ${NAME:?w},
${#NAME}, $? $$ $#, NAME=value assignments, && || ; lists (16 items,
512 bytes, nesting depth 4) and the builtins unset, true and false.
Expanded values are quoted for the parser, so a value holding $ is not
expanded twice. A line is split into a list only when every item starts
with a known command, an initrd program or an assignment, so older
commands with a ; in their text keep working. js, ai, ai-request and
agent-run lines are not expanded. QEMU: N=5; M='a b'; printf, false &&
... || printf 'yes %s' $?, unset.

## 5. POSIX tools fmt, shuf, sum, hexdump, basenc, look, truncate, dd, yes - done

userspace/shell_posix.c (test_lot157_posix.c, 107 checks, expectations
from coreutils/util-linux on the host): fmt -w (greedy fill, not the GNU
optimal fill), shuf -n -e -i --seed, sum (BSD and -s SysV), hexdump -C
-n -s -v, basenc --base16/32/32hex/64/64url/base2msbf/base2lsbf -d -w,
look -f, truncate -s [+-]N, dd if= of= bs= count= skip= seek= conv=
status=, yes (whole lines up to 16000 bytes, one pipeline stage).

## 6. POSIX grep, head, tail, sort and wc - done

userspace/shell_lines.c (test_lot157_lines.c, 103 checks, expectations
from GNU with LC_ALL=C): 64 KiB input, 4096 lines for grep and sort,
8 files. grep -E -F -G -i -v -n -c -o -l -q -w -x -h -H -s -e; head and
tail -n -c -N +N -q -v (one byte range, no line table, so yes | head
works); sort -r -n -u -f -b -t -k F[,G] with attached forms and key
letters (-k2,2n), stable merge sort; wc -l -w -c -m with the coreutils
widths. In a pipeline they read the stage before them (no /dev/stdin
added, so wc -l prints no name). The historical form typed at the
prompt keeps its status line (grep hits N, sort ok N FILE, head ok,
tail ok; wc FILE keeps its historical command), which
tests/scripts/ci_qemu_syscalls.py reads. grep -r is unchanged.

## 7. Live https://google.com in QEMU (user-mode net, ne2k_isa) - partial

Measured 2026-12-12 with LOT69_WEB_REAL=1 LOT69_WEB_SHOTS=1
tests/scripts/lot69_web_campaign.py (manual, needs Internet):

- https://google.com/: DNS, TCP, TLS 1.3 (AES128-GCM-SHA256, leaf
  www.google.com, root GTS Root R4, dates checked), one redirect to
  https://www.google.com/, gzip, status 200, title "Google". Done.
- GUI browser: the home page renders (links, logo image, search box,
  both buttons). Done.
- https://www.google.com/search?q=mohhdy (and &gbv=1): status 200,
  title "Google Search", but the body is Google's JavaScript-only
  challenge (httpservice/retry/enablejs). Text browser User-Agents
  (Lynx, w3m, Links, checked with curl from the box) get "Update your
  browser". This is an external wall: no results to render or follow.
  fetch now names it: "fetch wall enablejs" and a "fetch advice" line
  (Lot 87 wf_compat scan, wired in shell_fetch.c).
- Not done: a local fixture search page (form submit, results, link
  follow) in make qemu-lot157 at 1x and 2x, and a unit test of the
  fetch wall line.

## 8. Not done yet in Lot 157

- The target of 8000+ strict hand-written lines.
- The local fixture browser test of section 7, argv for spawned ELF
  programs, more POSIX tools (patch, ed, pr, csplit...), GUI app and
  chrome work at 1x and 2x.

## First gap for Lot 158

Stream pipelines: today each stage runs to its end and hands the whole
output (16 KiB) to the next. Lot 158 should run the stages of a
pipeline that are spawned programs at the same time with a bounded
kernel pipe between them (blocking reads and writes, end of file when
the writer exits), so yes | head and long outputs work without the
16 KiB cut, and give spawned programs a full argv.
