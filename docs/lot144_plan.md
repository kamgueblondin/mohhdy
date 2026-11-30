# Lot 144 plan (CSS-wide keywords on text-transform)

Base: 0a70ff8 (tree b17bf3f, PR 302). Proofs in
/workspace/run/lot144/proof_base.txt. All numbers measured.

## Retained

CSS-wide keywords (inherit, initial, unset, revert, revert-layer)
on text-transform.

text-transform is inherited: unset is inherit. The UA sheet
does not set it. revert on a node whose inherited value is
already initial equals initial. When the parent authored a
value, revert (no UA declaration) follows inherit. inherit
copies the parent's computed value. inherit-at-start already
worked (style_node copies text_transform from the parent).

The increment uses bit 12 of the existing second uint32 mask
(WE_WIDE2_TEXT_TRANSFORM). WE_WIDE2_ALL includes it.
inherited2 includes it. No third mask, no we_node_t field.

we_inspect prints a compact tt token after os and before
font100 so test_l117_root_inspect
(" font100 1350 lh100 2025\n") still holds.

## Ruled out

- overflow-x and overflow-y stay off the map (per-axis flags
  already apply, but the five keywords are refused). Mapping
  them needs two new bits so overflow-x:inherit does not
  copy the y axis, and would convert the overflow-x:initial
  control in test_lot143_engine.c.
- vertical-align stays off the map (keyword hole, no layout
  change).
- pointer-events stays off the map and remains the off-map
  probe (inherit-at-start is missing; mapping it would
  convert tests 138 to 143).
- Per-side groups: same simplification as lots 135 to 143.
- @media still evaluated once per parse. No product caller
  restyles one parsed document at a new media size.
- table-in-table: a table in a cell lays out; a direct child
  of a table is refused; a table under tbody is silent 0x0.

## Tests

- Host: test_lot144_engine.c. On 0a70ff8 the new tests have
  failures. They PASS after the change. pointer-events:initial
  and overflow-x:initial are still refused (controls).
- QEMU: /web/lot144.html, make qemu-lot144, CI job
  lot144-engine-css-wide-text-transform (95 jobs). The page
  uses divs only (no iframe).
- No converted tests. The off-map probe in lots 138 to 143
  stays pointer-events:initial. overflow-x:initial stays
  refused in the lot 143 control.
