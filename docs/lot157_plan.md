# Lot 157 plan

Base: origin/main cc01637 (merge of PR 315, Lot 156 up to dfda240).
Branch: cursor/lot157-big-bundle. Status: sections 1 to 6, 8, 9 and 11
done; section 7 (live Google) partial. US-031 partial,
phase3_complete=false.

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

## 8. ed, patch, pr and csplit - done

userspace/shell_edit.c (test_lot157_edit.c, 46 checks; 37 differential
cases equal to GNU ed 1.21, patch 2.7, coreutils pr and csplit on the
host, the ed script given on a pipe as in the shell):

- ed [-s] [FILE]: the script comes from the stage before it
  (printf '2d\nw\nq\n' | ed FILE). Addresses N . $ +N -N /RE/ ?RE? 'x
  , ; A,B; commands a i c d p n l = j m t s (g, N, p, & and \1..\9)
  g/RE/CMD v/RE/CMD k u r w W e f q Q. An error prints "?" and the
  status is 1; a script that ends on a changed buffer without q prints
  "?" and exits with 2, as GNU ed reading a pipe. (GNU ed reading a
  regular file stops at the first error; the shell always gives a pipe.)
- patch [-p N] [-R] [-s] [--dry-run] [-i PATCH] [FILE]: unified diffs,
  several files and hunks, offsets ("Hunk #1 succeeded at 4 (offset 2
  lines)."), "\ No newline at end of file", new and removed files,
  NAME.orig when a hunk moved or failed, NAME.rej with GNU's header. No
  fuzz and no reversed-patch question (GNU asks it interactively).
- pr [-t] [-n] [-d] [-h HDR] [-l N] [-o N] [-w N] [-COLS] [-D FMT]
  [FILE]: GNU pages (5 line header with the RTC date, padded body, 5
  line trailer), line numbers, balanced columns with tab padding. -D is
  accepted and the date always has the "%Y-%m-%d %H:%M" form.
- csplit [-f PFX] [-n N] [-s] [-k] [-z] FILE N|/RE/[+-OFF]|%RE%[+-OFF]
  [{N}|{*}]: GNU sizes, the rest written then removed on "match not
  found" or "line number out of range" (kept with -k).

QEMU (1x): printf | ed FILE, pr -t -n, csplit -f, printf | patch FILE.

## 9. Browser: search forms, results, links, back - done (local), live findings

- User-Agent (wf_http.h WF_HTTP_USER_AGENT): "Mozilla/5.0 (Mohhdy OS;
  i686) MohhdyWeb/157" instead of "Mohhdy-fetch/1.0". Measured live on
  2026-12-12: lite.duckduckgo.com answered "Mohhdy-fetch/1.0" (and a
  plain Firefox string from the same address) with its 202 "anomaly"
  page ("bots use DuckDuckGo too", a duck captcha), and this name with
  the 200 result page.
- web-links lists the links of the open page in paint order (link N
  TEXT -> HREF, webeng we_link_nth: only links that we_link_at finds
  again at the given point) and web-follow N clicks link N through the
  GUI click path (web_event click X Y), so the console and the window
  follow a link the same way.
- web-back and web-forward walk the browser history (the < and >
  buttons) when a page is open; before, the console reached only the
  fetch history and answered "web-back none".
- Local engine in scripts/lot67_web_server.py (/lot157/search.html with
  a GET and a POST form, /lot157/results, /lot157/r/N). make qemu-lot157
  runs, at 1x and again at 2x: web-open, web-forms, web-input, web-submit
  (GET), web-read of the results, web-links, web-follow of result 2,
  web-read of the page, web-back to the results, the POST form, and the
  server log of the three requests. No Internet in CI.
- Live (manual, tests/scripts/lot157_live_search.py, LOT157_LIVE=1,
  2026-12-12, QEMU user-mode networking):
  - lite.duckduckgo.com: page, typed query "mohhdy os", POST submit, 10
    real results; web-links lists the 6 links of the first section
    (the other 4 are in section 2, web-section next); web-follow 1 opened
    the real Instagram result (redirected to its login page, 200);
    web-back printed "osui web form result kept" and showed the POST
    answer again with its 6 links, without sending the form twice.
  - en.wikipedia.org/wiki/Special:Search: forms found (field 0
    name=search), web-input 0 Mauritius, web-submit 0 fetched
    https://en.wikipedia.org/wiki/Mauritius (200, the exact title opens
    the article as the real form does) from the page's own wiki.
  - The web-read after the Wikipedia search printed the article text
    (a first reading of the log missed it under the driver lines); a
    URL with "?" typed at the prompt went to the assistant in AI mode,
    fixed below.
  - Google: section 7 (enablejs wall).
- Root causes fixed after the first live run:
  - "links in tables, no history after a POST": the reduced DuckDuckGo
    answer (its table rows become paragraphs) was ONE section, because
    wf_section_index counted each form placeholder as one node while the
    region select alone writes some sixty engine nodes; the section went
    over WE_MAX_NODES (160), we_parse returned -3, nothing was laid out,
    so no links and no history entry. wf_section_index_ex now weighs
    each placeholder by the nodes of its control HTML (shell_fetch.c
    uses it). web_submit says "osui web form render error rc=N" if a
    render still fails.
  - POST answers in history: web_submit and the form2 path push through
    web_hist_push. A POST answer (fetch status "method POST") is kept by
    the shell (shell_page_restore_post: the reduced page up to 32 KiB, its
    sections, forms and blocks, one entry) and the GUI remembers its
    history slot; web-back and web-forward ask the page op restore_post
    for it instead of a GET of the POST address (a search engine answers
    that with its home page), so the window, web-read, web-forms and the
    sections are that answer again. A GET answer is fetched again like
    any page (the first version kept GET answers in the window only and
    web-read then read the followed page).
  - A URL with a query typed at the prompt: is_question sent any line
    holding "?" to the assistant in AI mode. shell_is_question
    (shell_util.c): a known command first is never a question, and a "?"
    counts only at the end of a word, not inside a word or in a word
    holding "://"; the opening words count as whole words.
  - Wikipedia search form: wf_wiki_search_url builds
    SCHEME://HOST[:PORT]/w/index.php?search=Q&title=Special%3ASearch for
    the host of the page's own form; the fixed fr.wikipedia.org API path
    is only the fallback when the address cannot be built.
- Tests: test_lot157_section.c (74 checks: the DuckDuckGo Lite shape in
  table rows, every section parses, 10 links, the old count still fails,
  wf_wiki_search_url and routes). make qemu-lot157 at 1x and 2x: the
  local POST answer has the same shape (30-option select, 10 results in
  table rows, a Next Page form of hidden fields); web-links, web-follow,
  web-back ("form result kept", links again), web-forward, and the
  server log proves the POST was sent once.

## 11. Full argv for spawned Ring 3 ELF programs - done

- kernel/exec_args.c: exec_args_copy reads the caller's NULL-terminated
  argv (at most 16 strings, 255 bytes each, 1024 bytes in all; over the
  bounds SYS_EXEC / SYS_SPAWN return OS_EXEC_ARGS_TOO_BIG and the child
  never runs); exec_args_pack lays the strings at the top of the child's
  user stack, the pointer array (argv[argc] = 0) below on a 4-byte
  boundary and ESP 16-byte aligned below it (pushes never reach the
  block; the old single string at top - 512 could be overwritten by the
  stack).
- The child starts with ECX = argc, EDX = argv, ESI = "ARGV" magic and
  EBX = argv[1] (else argv[0]) as before. userspace/start.s calls
  main(argc, argv) with them when ESI holds the magic, and keeps the old
  two-slot argv otherwise (the boot shell, workers).
- The shell passes command and arguments on the one shared path,
  pipelines included; an initrd program takes POSIX quoting ('two
  words' is one argument; an open quote keeps the old words). The spawn
  builtin passes its words too (shell_spawn_argv, same bounds; too long
  words are refused before the kernel).
- Tests: tests/unit/kernel/test_lot157_argv.c (132 checks: layout read
  back as the child sees it, alignment, bounds, empty strings, too small
  block); test_lot157_shellq.c (53 checks: questions, URLs, spawn
  argv bounds); test_osui_gui.c test_lot157_post_answer_history (POST
  kept, GET fetched, dropped answer falls back). make qemu-lot157 runs
  argecho (test initrd only) with argecho one 'two words' three,
  argecho alpha beta | tac | nl, spawn argecho red green blue and
  argecho alone, and web-open of a URL with a query at the prompt.

## 12. qemu-lot157 time

- The 1x boot (shell steps, prompt URL, browser at 1x) and the 2x boot
  (browser at 2x) now run at the same time: the 2x boot is a child
  process of the test with its own serial log, monitor and QMP sockets
  and overlay disk, against the same local web server; each boot uses
  its own POST query so the server log checks stay exact. No step was
  removed or shortened.

## 10. Not done yet in Lot 157

- Live Google search (section 7, enablejs wall).
- Streaming pipes between spawned stages (each stage still gets the
  whole previous output, 16 KiB).
- Reader gap found by the test_lot157_section sweep: a results table of
  17 or more link rows beside a small form is dropped by the reader as
  navigation (link density), so the page shows no results; tables are
  swept up to 10 rows (the live DuckDuckGo Lite page has 10).

## First gap for Lot 158

Stream pipelines: today each stage runs to its end and hands the whole
output (16 KiB) to the next. Lot 158 should run the stages of a
pipeline that are spawned programs at the same time with a bounded
kernel pipe between them (blocking reads and writes, end of file when
the writer exits), so yes | head and long outputs work without the
16 KiB cut. The reader's link-density rule should keep a long table of
result links (section 10).
