# Lot 145 plan

CSS-wide keywords on vertical-align, pointer-events,
overflow-x and overflow-y (WE_WIDE2 bits 13 to 16), and
the initrd table margin (kernel review point).

## Kernel review point: INITRD_FILE_MAX 168 to 192

On a fresh git archive of the base (5b763ad) the checker
prints OK initrd entries 132 of 168 (99 files, 5 dirs, 28
TEST_ONLY). After make all in a clean copy of the same
commit it prints FAIL initrd has 161 entries, table holds
168 (keep 8 spare): 124 files, 9 dirs, 28 TEST_ONLY. The
production CI job "QEMU production + persistence across
reboot" runs make all before test-all, so it sees the
after-make-all count. That job is red on main for this
reason (not infra).

INITRD_FILE_MAX is only used in fs/initrd.c (the two
tables, the parser loop, listdir_page) and in
tests/scripts/check_initrd_capacity.py, which reads the
define. No unit test hard-asserts 168.

Table entry sizes (gcc -m32): initrd_file_t 268,
os_dirent_t 72, pair 340. Two tables: 168 * 340 = 57120
bytes. initrd.o on the base after make all: text 8475,
data 0, bss 57152. Raising the cap to 192 costs
24 * 340 = 8160 bytes of static BSS (192 * 340 = 65280).
200 would cost 10880. 192 keeps a round margin: after
make all, base is 161, HEAD with lot145.html is measured
after the change (expected 162), 192 - 162 = 30 spare,
so 22 more +1 pages before the 8-spare floor at 184.

The raise touches only the define in fs/initrd.c. Prove
it: check_initrd_capacity.py after make all on HEAD must
print OK, a fresh archive of HEAD must print OK, and
mutating the cap back to 168 must make the after-make-all
check FAIL.

## Engine increment

Bits 13 to 16 of the existing second wide mask, no third
mask, no we_node_t field, ua2 stays WE_WIDE2_ALL.

- vertical-align, not inherited (unset is initial). Engine
  initial is top (0), matching style_node. CSS names
  baseline as the official initial; a keyword initial must
  agree with an undeclared node, so this engine keeps top.
  wide_copy also copies vshift_own (sub, super, length).
  The UA sheet does not set valign.

- pointer-events, inherited (unset is inherit). style_node
  copies pointer_events from the parent at start (the
  inherit-at-start hole on the base). Revert equals initial
  when the inherited value is already auto, and follows
  inherit when the parent authored none. The UA sheet does
  not set it.

- overflow-x and overflow-y as two bits, not inherited, so
  overflow-x:inherit copies only the x axis. The UA sheet
  sets overflow on iframe only. overflow-x:initial on an
  iframe clears only x; overflow-x:revert restores the UA
  x axis. That case is host-only (US-039 strips iframe
  before the engine). The QEMU page uses divs only.

we_inspect prints va and pe after tt and before font100.
ov, oa and os already describe overflow-x/y.

## Converted tests (review point, never weakened)

pointer-events:none then pointer-events:initial in
test_lot138_engine.c through test_lot144_engine.c becomes
user-select:none then user-select:initial (authored value
1 kept, "user-select refused" present).

overflow-x:hidden then overflow-x:initial in
test_lot143_engine.c and test_lot144_engine.c becomes
text-overflow:ellipsis then text-overflow:initial
(authored value 1 kept, "text-overflow refused" present).

display:initial remains inline (lot 137). The lot 117
inspect oracle still matches " font100 1350 lh100 2025\n".

## Out of scope (remeasured, still latent)

Per-side padding and margin groups still copy or reset
all four sides. @media is still evaluated once per parse.
A table in a td lays out; a table as a direct child of a
table is refused; a table under tbody is silent 0x0.
user-select stays off the map (new off-map probe).
