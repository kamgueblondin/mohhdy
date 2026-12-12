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
- Honest limit: the guest's network hook follows the redirect itself.
  So with 'error' or 'manual' the target is still fetched, and the
  answer is then refused or filtered.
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

## 5. QEMU proof

make qemu-lot156 (tests/scripts/test_qemu_lot156.py, CI job
lot156-atoms-chrome2x, timeout 15 min) runs the 200000-key page, the
integrity and redirect checks of the same page, and then the 2x chrome
of every window type.

## Not done in Lot 156 (honest list)

- awk is still integer-only, with no getline, no output redirections
  and no array parameters. Its QEMU step (braces) has not been root-caused, so the
  arrays and functions are tested on the host only.
- The 64 KiB VFS file and archive bounds are unchanged.
- RequestInit mode, credentials, cache, referrer and keepalive are not
  applied (see section 2).
- The atoms of a realm's built-in names are pinned for the realm's life.
  This is a fixed cost of about 1000 slots.

## First gap for Lot 157

The guest network hook follows redirects itself, so redirect 'manual'
and 'error' are enforced only on the answer. Lot 157 should pass the
redirect mode to the page request hook (wf_jsreq_t) so that the hook
stops at the first 3xx. Then 'manual' and 'error' would never fetch the
target, and the server log in QEMU should prove it.
