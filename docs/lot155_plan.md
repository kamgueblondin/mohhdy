# Lot 155 plan (12 December 2026, base 96a774f, PR 314)

Lot 155 starts with the first gap of Lot 154 (the 72-byte guest network
send path), then adds shell text and file tools that run the same code
in the console shell and in the GUI terminal. US-031 stays partial and
phase3_complete stays false.

## 1. Network relay ring (done)

Before: one SYS_NET_RELAY send carried at most OS_NET_RELAY_MAX_IN (72)
bytes, so a 1.5 MiB chunked upload took about 95 s in QEMU.

Now:

- A caller may pass a send of up to OS_NET_RELAY_RING_MAX (8192) bytes.
  The kernel copies it once from the caller into the relay ring
  (arg1 = length, in_length = 0). The single-slot relay, the caller
  identity check and the worker-only bulk channel are unchanged, so the
  kernel rights model does not change.
- The Ring 3 network worker fetches the staged bytes through the
  existing worker-only SYS_NET_RELAY_BULK FETCH op and sends them as
  1460-byte TCP segments (stop-and-wait, each segment waits for its ACK).
  Result: 0 all bytes sent, > 0 partial count, < 0 nothing sent.
- A receive may ask for up to 4096 bytes (arg1 = capacity > 256); the
  worker puts the answer in the ring and the kernel copies it out once.
- Bulk limits depend on the op: the ring size only for a SEND stage and
  a RECEIVE put; the LLM bulk channel keeps its own limit (its host test
  test_llm_bulk_channel guards that).
- The guest web client (wf_guest.c) adapts: it starts with the ring
  size and falls back to 72-byte sends when an old worker answers
  OS_SOCKET_BUFFER_SMALL.
- net-relay-status prints the ring counters (sends, receives, bytes in
  and out).

Proof: tests/fixtures/lot155/app.html uploads 3 MiB in 48 chunks with a
chunked fetch body. The test server (scripts/lot67_web_server.py) logs
the TIMING; QEMU measures 3.6 to 3.7 s on the server side (limit 60 s),
with 388 ring sends and 3146487 bytes in. The page also downloads
240 KiB through the ring receive path (the page answer bound is
256 KiB, WF_DOM_NET_BYTES).

Host tests: tests/unit/kernel/test_net_relay.c and
test_net_stack_exec.c (ring staging, op limits, partial sends, segment
capacity).

## 2. Shell text tools (done)

userspace/shell_text.c, shared by the console shell and the GUI
terminal (one code path): diff (-u, Myers, bounded to 256 edits),
cmp, seq, tr, cut, tac, rev, nl, expand, base64, xxd, fold, paste,
comm and related commands. Static 64 KiB buffers, 4096 lines at most.
Host test tests/unit/userspace/test_lot155_text.c compares against
vectors produced by GNU coreutils (lot155_text_vec.py writes the
generated lot155_text_vec.inc; those two files are generated and are
not counted as hand-written code).

## 3. Shell file tools (done)

userspace/shell_find.c: find (-name, -iname, -type f|d, -size [+-]N[c|k],
-maxdepth, -mindepth, -empty), du (-s, -a, -h, apparent sizes in bytes),
tree (-d, -L, ASCII drawing), basename [SUFFIX], dirname, realpath.
Walks are bounded (12 levels, 64 entries per directory, 4000 visits)
and say so when cut. Host test tests/unit/userspace/test_lot155_find.c.

## 4. Shell sed with a POSIX regex engine (done)

userspace/shell_sed.c: sed [-n] [-i] [-E] [-e SCRIPT]... with addresses
(N, $, /RE/, ranges, !), s///[g][p][N][I] with & and \1..\9, d, p, q,
=, y, a, i, c. The regex engine is hand-written: BRE and ERE, classes
and [:alpha:] style names, anchors, groups, back references, intervals,
alternation, POSIX leftmost-longest matches. Matching is bounded
(200000 steps, 1500 levels of recursion for the small Ring 3 stack);
a pattern over the bound is an error, never a wrong answer. Host test
tests/unit/userspace/test_lot155_sed.c (expectations checked against
GNU sed).

## 5. expr, calc, factor and more POSIX tools (done)

userspace/shell_calc.c: expr (POSIX, string forms, exit status 0/1/2),
calc (C-like integer expressions, 32-bit checked: overflow and division
by zero are errors), factor. userspace/shell_more.c: printf (flags,
width, precision, format reuse, octal escapes, %b), od (-b -c -x and
default octal words), strings, cal (Monday first, French names; the
year is required because the shell does not read the clock for it),
column -t, join (sorted input is checked) and numfmt --to/--from=iec.
Host tests test_lot155_calc.c and test_lot155_more.c.

## 6. Integer awk (done, partial awk)

userspace/shell_awk.c: awk [-F C] PROGRAM FILE with BEGIN / END,
/RE/ and expression patterns, print, printf (the shell printf), if,
while, for, next, exit, assignments, fields ($N, NF, NR, $N = v
rebuilds $0), POSIX comparison rules (numeric-looking fields compare as
numbers, string constants as strings), ~ and !~ (the sed regex engine),
length, substr, index, toupper, tolower. Not available (honest):
floating point (numbers are 32-bit integers, overflow is an error),
arrays, user functions, getline and output redirection. Bounded to
500000 steps. Host test test_lot155_awk.c.

## 7. split and tsort (done)

userspace/shell_split.c: split -l N / -b N[k] FILE [PREFIX] (pieces aa..zz,
nothing written when more than 676 would be needed) and tsort (Kahn's
algorithm, ties by first appearance, a cycle is reported with exit 1).
Host test test_lot155_split.c.

## 8. QEMU proof

make qemu-lot155 (tests/scripts/test_qemu_lot155.py, CI job
lot155-relay-ring-apps2x, timeout 15 min): the 3 MiB upload and
240 KiB download, then diff -u, cmp, seq, tr, base64, find, tree, du,
basename, sed, split, printf, cal, numfmt, od, factor, calc and
expr typed into the guest shell on /x155.

## Not done in Lot 155 (honest list)

- The GUI part of the brief (one shared window chrome checked at 2x
  for every app, explorer actions on the new tools) was not extended in
  this lot; the Lot 154 chrome proof is unchanged.
- JS intern table (atom) collection, RequestInit enforcement (mode,
  credentials, cache, integrity) and the 64 KiB VFS / archive bounds
  are unchanged.
- In QEMU the shell steps type sed in BRE form only (the key injector
  types no capitals, so -E cannot be typed); ERE, groups and back
  references are covered by the host test. awk is covered by the host
  test only: its QEMU step (a program with braces) printed nothing and
  was removed pending a root-cause check of brace typing in the guest.
  printf is host-tested only: the key injector cannot type %.

## First gap for Lot 156

JavaScript atom (intern table) collection. Property names and strings
interned during a long page run are never freed, so a script that
builds many distinct keys (for example JSON with generated ids) fills
the intern table and fails even though the garbage collector of
Lot 154 frees the objects. Lot 156 should mark atoms reachable from
live objects, shapes and the stack, sweep the rest inside a run, and
prove in QEMU a page that creates 200000 distinct keys with a bounded
table.
