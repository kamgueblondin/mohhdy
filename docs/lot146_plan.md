# Lot 146 plan

CSS-wide keywords on the physical padding and margin
longhands (one bit per side, WE_WIDE2 bits 17 to 24), and
on user-select, text-overflow and hyphens (bits 25 to 27).
user-select and hyphens are inherited (unset is inherit)
and inherit-at-start copies the parent. text-overflow and
the per-side padding/margin longhands are not inherited
(unset is initial). No new we_node_t field. The initrd
cap stays 192.

## Measured holes on the base (399b58f)

padding-left:inherit under padding 10 20 30 40 copied all
four sides, because padding-top, padding-right,
padding-bottom and padding-left shared WE_WIDE_PADDING
with the shorthand. The same shared bit made
padding-left:initial reset every side to 0. margin-left
had the same hole on WE_WIDE_MARGIN.

user-select:none then user-select:initial kept 1 and
raised "user-select refused". inherit-at-start under
none left the child at 0. text-overflow:ellipsis then
text-overflow:initial kept 1 and raised
"text-overflow refused". hyphens:none then
hyphens:initial kept 1 and raised "hyphens refused";
inherit-at-start for hyphens already copied the parent.

## Not covered

padding-block, padding-inline, margin-block and
margin-inline stay on the shared first-mask group.
Per-side border is tangled (width, style, color and all
four edges share WE_WIDE_BORDER); border-left:initial
still resets every side. @media is still evaluated once
per parse (restyle after we_set_media keeps the first
box). table-in-table is not a small increment (table in
td lays out; a direct table child is refused; a table
under tbody is a silent 0x0).

## Converted tests (review point)

Every user-select:none then user-select:initial probe in
test_lot138_engine.c through test_lot145_engine.c moves
to word-break:break-all then word-break:initial, still
asserting the previous value (break_all 1) and the
diagnostic "word break refused". Every
text-overflow:ellipsis then text-overflow:initial probe
in test_lot143_engine.c through test_lot145_engine.c
moves to tab-size:16 then tab-size:initial, still
asserting tab_px 128 and "tab size refused". Assertions
are not weakened.

## Proof

Host tests in test_lot146_engine.c fail on the base
webeng and pass on HEAD. One QEMU page
initrd_content/web/lot146.html, one contract
tests/scripts/test_qemu_lot146.py, one CI job
lot146-engine-css-wide-perside (97 jobs). make qemu-lot146.
The checker must print OK on a fresh archive of HEAD and
again after make all (both under cap 192, 8 spare kept).
