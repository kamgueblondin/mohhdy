# Lot 156 plan (12 December 2026, base 29074b0, PR 315)

Lot 156 starts with the first gap of Lot 155: JavaScript atom (intern
table) collection. It then enforces two RequestInit fields in fetch()
(integrity and redirect) and runs every window type through the shared
chrome at 2x with minimize and dock restore. US-031 stays partial and
phase3_complete stays false.

## 1. Atom collection (done)

Before: the intern table (8192 slots, at most 7168 atoms) kept every
property name forever. A script that made many distinct keys stopped
with "RangeError: too many distinct property names" even when the
objects holding the keys were dead.

Now (userspace/wf_jsatom.c, hooks in wf_jsrt.c, wf_jsgc.c, wf_jslib.c):

- The table and a pin bitmap (one bit per slot) are leaf blocks: their
  slots keep no atom alive.
- After marking and before the sweep, js_atom_settle drops every atom
  whose block was not marked. An atom is marked when something live
  holds it: a property array, a scope, a syntax tree node, the private
  stack or a coroutine stack, the host roots, the realm structure.
- Pinned atoms are kept: every atom present when the realm first runs a
  script (the built-in names that C code keeps in vm->s_* and in the DOM
  key tables, which the collector does not scan as roots).
- Removing entries breaks linear probe chains, so the survivors are
  re-inserted in place, starting after an empty slot. The pin bit moves
  with its entry.
- When an insertion finds the table full inside a run, a collection
  runs inside the run (js_gc_run) and the insertion looks again. Only
  live atoms over the bound still fail, as before.
- js_intern_str now interns a copy of a computed string instead of
  turning that string into an atom in place. Otherwise every live string
  ever used as a key (a Map key, an array element) stayed a live atom.
- js_atom_stats / js_atom_config (wf_js.h). "web-js status" prints
  "atoms N peak P of 7168 swept S".

Host test: tests/unit/userspace/test_lot156_atoms.c. It runs ten
scenarios twice: once with the default triggers, and once with a
collection every 61 allocations and freed blocks poisoned. The
expected lines were checked with node v24. The other tests cover:

- the 200000-key proof;
- the Lot 155 behaviour failing (atom_keep);
- live keys over the bound failing honestly;
- pinned built-in names;
- an idle collection;
- the table invariants (every atom found again by a lookup, the count
  matches, one slot in eight empty).

QEMU: /lot156/app.html makes 200000 distinct keys in eight timer
callbacks. The table stays bounded (measured: now 801, peak 7168 of 7168,
206015 atoms dropped, 33 s).

## 2. RequestInit integrity and redirect (done)

- integrity: userspace/wf_jssri.c implements the W3C Subresource
  Integrity match:
  - tokens alg-base64[?options] with sha256, sha384 or sha512;
  - only the strongest algorithm present counts;
  - unknown or malformed tokens are ignored;
  - no usable token means the body passes;
  - standard or URL-safe base64, padding optional.
  A mismatch rejects fetch with TypeError and logs
  "warn: fetch: integrity mismatch (alg)". Host test:
  test_lot156_sri.c, with digests made by Python hashlib.
- redirect: 'error' rejects a redirected answer with TypeError.
  'manual' gives an opaque-redirect response (type opaqueredirect,
  status 0, null body, the request URL). 'follow' now sets
  Response.redirected to true, where it was always false before.
- The redirect mode reaches the network hook (section 6): 'manual' and
  'error' stop at the first 3xx and never fetch the target.
- Still simulated: mode, credentials, cache, referrer and keepalive are
  kept and shown but not applied. fetch is same-origin only and sends
  no cookie.

## 3. Shared chrome at 2x for every window type (done)

make qemu-lot156 runs test_qemu_lot88_chrome.run at scale 8, with the
dock centres, on all four window types: chat, status pane, file
explorer and full-screen browser. For each one it checks the enlarged
title and buttons, maximize, restore, resize inside the screen,
minimize, restore from the dock and close, all at the same chrome scale
(q=8). Until Lot 155 only the chat, editor and explorer were checked at
2x.

## 4. awk associative arrays and user functions (done)

userspace/shell_awk.c (one code path for the console shell and the GUI
terminal) gains arrays:

- a[k] and a[i, j] (the subscripts are joined by SUBSEP, \034);
- (k) in a, and (i, j) in a;
- for (k in a), over the keys present when the loop starts;
- delete a[k] and delete a;
- split(s, a [, sep]), where sep is one character or blanks by default.

It also gains user functions: function NAME(p1, p2) { ... } and
return [expr]. A function may be defined before or after its use, and
recursion works. Parameters are scalar locals, and extra parameters are
the usual awk locals. The bounds are 16 functions, 8 parameters and a
call depth of 32 (going deeper is an error). An array passed as an
argument is not supported (an honest parse error).

Elements are created on reference, as in POSIX awk. All arrays share
one bounded pool of 256 elements, and a key holds at most 47 bytes.
When the pool is full, the program fails with "tableaux pleins (borne
de 256 elements)"; it never gives a wrong answer. Deleted elements are
reused. Host test test_lot156_awk.c: 18 programs checked against mawk
1.3.4, 12 function programs checked against mawk, and the bound and
syntax errors.

## 6. Redirect mode in the page request hook (done)

wf_jsreq_t gains a redirect field (WF_JSREQ_FOLLOW, MANUAL, ERROR) that
fetch() fills from its Request (wf_jsnet.c; XMLHttpRequest and the other
callers keep FOLLOW). The guest hook (shell_fetch.c) asks wf_guest to
stop at the first 3xx (wf_guest_set_redirect_stop), and wf_fetch_ex then
answers the 3xx itself with max_redirects WF_FETCH_REDIRECT_STOP: the
Location is logged, no hop is made. Host test test_lot156_redir.c (13
cases: every 3xx status, two-hop chains, a loop, POST, a Request
object, no leak to the next fetch) keeps a log of the URLs its server
was asked for. In QEMU the page fetches /lot156/r302e ('error') and
/lot156/r302m ('manual'), whose targets nothing else asks for; the
server log shows each redirect asked once and its target never.

## 7. Key injection and shell quoting (done)

Root cause of "awk, printf and sed -E do not run in QEMU": two faults.
The QEMU key injector of the harness (test_qemu_lot67_web.type_line)
sent every character lower-case and had no names for most symbols; it
now sends shift-letter for capitals and the US QWERTY names of ( ) [ ]
{ } , ' " < > + ! \ * % $ # @ ^ | ~ ; and the backtick (the guest
keyboard already handled shift), and checks the exact echoed character.
And the shell line parser (shell_parse_line) drops blanks inside double
quotes and knows no single quotes, so awk '{ print $2 }' lost its
shape. The historical parser is kept as is (its tests encode it); the
text tools (awk, sed, printf, tr, cut, column, join, numfmt, expr, calc,
grep, find, split, paste, seq, od) now take POSIX quoting through
shell_parse_line_posix: single quotes literal, double quotes keeping
blanks with the four sh escapes, backslash outside quotes, joined
pieces, empty words, and an unterminated quote is an error. Host test
test_lot156_quote.c: 24 lines whose word lists were produced by bash
itself, plus bounds and errors. Same code path for console and GUI
terminal (the shell dispatch).

## 8. awk built-ins, getline and output files (done)

- sub, gsub (& and \&, empty matches as mawk, dynamic regexes, a field
  or a variable as target), match with RSTART and RLENGTH, sprintf,
  int, and %c of a number in printf and sprintf.
- getline, getline var, getline < file, getline var < file (NR and
  NF updated as POSIX says; one file of 8 KiB read at a time).
- print and printf > file (truncated at its first use) and >> file;
  "/dev/stdout" and "-" go to the output. At most 4 files of 4096
  bytes per run, kept in memory and written at the end of the run
  through the shell file operations; a read-only target is reported.
- Host tests in test_lot156_awk.c: 30 built-in programs and 18 file
  programs (run through shawk_run on the in-memory VFS) with outputs
  and file contents from mawk 1.3.4, plus bounds and errors.
- QEMU (step_shell of test_qemu_lot156.py): awk with braces and quotes,
  gsub, match and sprintf, print > file then getline < file, printf
  with % and a quoted blank, sed -E with capitals and groups, and an
  open quote, all typed key by key.

## 9. awk binary64 numbers, math built-ins, array parameters

awk numbers are IEEE binary64 values computed by the soft-float code of
wf_jsnum.c (Ring 3 has no FPU use): + - * / % ^ ** and the assignment
forms, fractions and exponents in the source, and strings converted by
the longest numeric prefix. Numbers print with OFMT and convert with
CONVFMT (both %.6g); integral values in [-2^63, 2^64] print exactly, as
mawk does. New built-ins: sin, cos, atan2, exp, log, sqrt, rand, srand
(a bounded LCG). printf and sprintf go through shell_awknum.c, an exact
formatter (bigint decimal expansion, round half to even on the exact
value) for d i o u x X c s e E f F g G with the flags - + space # 0,
width, precision and *, bounded to precision 60 and width 200.
test_lot156_awknum.c compares it with glibc snprintf on fixed vectors
and 20000 random doubles. The divisions use one divl instruction, so
the guest needs no libgcc helper.

Arrays can be passed to user functions by reference (a parameter used
as an array, or given to split, is an array parameter), local arrays
are freed at return, and length(array) counts elements. The shell
printf gains %f %e %g %E %G %F and the # flag through the same
formatter (an argument that is not wholly numeric is an error).
Host tests: k_float, k_arrparams in test_lot156_awk.c (mawk outputs),
test_printf_floats in test_lot155_more.c (Python % outputs). QEMU types
an awk average with printf %.3f %g and a shell printf %.2f %e.

## 10. awk close(), cmd | getline, system(); checksum and tab tools

close(name) writes an output file at once (a later > starts it again,
as in mawk) and frees its slot, or forgets the getline file so it is
read again. cmd | getline [var] and system(cmd) run one shell command
line through handle_line, the one shell code path of console and GUI
terminal (shell_awk_cmd in shell.c), with the shell's printed text
captured in a bounded buffer (8 KiB; commands under 120 bytes, a longer
one is refused, never cut). close(cmd) returns its exit status. These
commands stay out of the history, window commands (/...) and awk inside
awk are refused, and output of programs they spawn goes to the console.
As in mawk, cmd | getline does not count in NR; unlike mawk, the
command is the whole concatenation on the left of the |.

New module shell_sum.c: md5sum, sha1sum, sha512sum, sha384sum (on the
SHA-512 code of the TLS stack), b2sum (BLAKE2b-512, RFC 7693), cksum (POSIX CRC), expand and unexpand
(-t, -i, -a; the GNU unexpand algorithm), base32 (-d, -w).
test_lot156_sum.c checks digests against Python hashlib (MD5, SHA-1, BLAKE2b) and GNU cksum,
expand/unexpand on 400 random lines and base32 at three widths against
GNU coreutils. QEMU types awk cmd | getline and system(), md5sum,
sha1sum, base32 and cksum of a file awk wrote.

## 11. Shell pipelines, tee, awk print | cmd, bc

cmd1 | cmd2 | ... (8 stages) is cut at the unquoted | signs
(shell_pipe.c, the quoting rules of the POSIX parser; || is not a
pipeline, and a line is a pipeline only when every stage starts with a
known command, so calc 5|3 keeps its meaning). Each stage runs through
handle_line, the one shell code path of console and GUI terminal; all
stages but the last are captured in a 16 KiB buffer that the next stage
reads as /dev/stdin (sys_readfile and sys_stat serve that path). A
filter that names no input file gets /dev/stdin appended (a table of
filters with the positional words before their file and the options
that take a value; tr counts its sets). The exit status is the last
stage's. tee [-a] FILE... copies its input to up to 4 files. awk
print | cmd keeps the text in a slot (4 KiB) and gives it to cmd as its
standard input at close(cmd) or at the end of the run.

bc (shell_bc.c) is a bounded arbitrary-precision calculator with the
POSIX bc number rules: 200 digits, scale 0 to 100, truncation, the
result scales of + - * / % ^ and sqrt, one-letter variables, relations,
blocks, if / else, while, for, break, continue, print with escapes,
define with auto, return and recursion (24 calls deep, arguments on a
static stack), comments, arrays (a[i], pool of 128 elements) and
ibase / obase from 2 to 16 (bc digit and fraction rules). test_lot156_bc.c checks 360 random cases
against an exact Python model of those rules (fractions) plus fixed
cases; test_lot156_pipe.c checks the cutting (bash word lists), the
input rule and tee. QEMU types awk | tr | tee | tac, awk print | tac
with close, cat | md5sum, printf | bc and printf | bc -l.

bc -l (or cmd | bc -l) starts at scale 20 and adds the math library:
s(x) sine, c(x) cosine, a(x) arctangent, l(x) natural log, e(x)
exponential and j(n,x) Bessel function of integer order. The code is
written for this shell (not a copy of GNU libmath.b): each function
works at a wider scale (guard digits plus what the argument reduction or
the result size costs), then truncates to the scale. pi comes from
Machin's formula; s reduces by 2 pi; c is s(x + pi/2); a halves its
argument with x / (1 + sqrt(1 + x^2)); e halves, sums the series and
squares back, and e(-x) is 1 / e(x) (0 when far below 10^-scale); l
takes square roots down to 2 and sums 2 atanh((x-1)/(x+1)), l(1/x) is
-l(x), and l(x <= 0) is 1 - 10^scale as in GNU bc. A define of the same
name replaces a library function. Bounds: the working scale stays at
most 170 and a result must fit in 200 digits, else "argument trop
grand (bibliotheque -l)" (e(x) up to about x = 180 at scale 20).

GNU bc 1.07.1 is now on the build box as the oracle. All 404 earlier
random and fixed bc rows were run through it, which found five
differences, now fixed: lines are cut at 68 characters plus the
backslash (not 69); quit stops bc as it is read, so the statements
before it on the same line do not run; x++ and ++x as statements print
their value; a single-digit constant keeps its value whatever ibase is
(ibase = 2; 7 is 7); a define after ; on the same line was used in two
test rows, which GNU rejects, so those rows now put define on its own
line. test_lot156_bc.c adds 240 generated bc -l rows checked against
GNU bc -l at scale 10 to 50 (all equal), 12 fixed GNU cases, and 40
rows at scale 1 to 5 checked against the truncated double value,
because GNU bc -l itself drops digits at those scales (c(-49) at scale
1 gives .4 where the value is .30).

## 12. paste, fold, nl, uniq and tac as coreutils; the coverage job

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

## 5. QEMU proof

make qemu-lot156 (tests/scripts/test_qemu_lot156.py, CI job
lot156-atoms-chrome2x, timeout 15 min) runs the 200000-key page, the
integrity and redirect checks of the same page (with the server log
proof of section 6), the shell step of section 8, and then the 2x chrome
of every window type. LOT156_ONLY=shell, atoms or gui runs one step.

## Not done in Lot 156 (honest list)

- awk has no printf %a. Spawned guest programs (not shell built-ins)
  inside a pipeline, cmd | getline or system() print to the console,
  not into the stage buffer, and get no standard input.
- The historical cat, wc, grep, sort, head and tail keep their small
  bounds (1 KiB or 32 lines of 128 bytes) and output forms, also in
  pipelines. bc has arrays (128 elements, index 0 to 2047) and ibase / obase 2 to 16 (fractions in base 10 input only), and the -l library (s c a l e j, bounded working scale). rand is a small LCG, not mawk's
  generator, so rand sequences differ from mawk.
- The 64 KiB VFS file and archive bounds are unchanged.
- RequestInit mode, credentials, cache, referrer and keepalive are not
  applied (see section 2).
- The atoms of a realm's built-in names are pinned for the realm's life.
  This is a fixed cost of about 1000 slots.

## First gap for Lot 157

Pipelines, cmd | getline and system() capture only the shell built-ins:
a spawned guest program (an ELF of the initrd) prints to the console
and reads no standard input, so it cannot sit in a pipeline. Lot 157
should give spawned programs the stage input and route their output
(the kernel output capture of Lot 46) into the stage buffer, on the one
shell code path, with host tests and QEMU proof; then raise the bounds
of the historical cat, wc, grep, sort, head and tail.
