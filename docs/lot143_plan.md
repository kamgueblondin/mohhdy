# Lot 143 plan (CSS-wide keywords on overflow)

Base: d2484c0 (tree 5bb2d09, PR 301). Proofs in
/workspace/run/lot143/proof_base.txt. All numbers measured.

## Retained

CSS-wide keywords (inherit, initial, unset, revert, revert-layer) on
the overflow shorthand.

overflow is not inherited: unset is initial (visible, all flags
0). The UA sheet sets overflow on iframe only (axes 3, hidden 1,
scroll 2), so revert on an iframe restores that UA auto and
revert on a div equals initial. inherit still copies the
parent's computed value.

The increment uses bit 11 of the existing second uint32 mask
(WE_WIDE2_OVERFLOW). WE_WIDE2_ALL includes it. inherited2 does
not. No third mask, no we_node_t field. overflow-x and
overflow-y stay off the map.

we_inspect prints compact ov, oa and os tokens after cl and
before font100 so test_l117_root_inspect
(" font100 1350 lh100 2025\n") still holds.

## Ruled out

- vertical-align, text-transform and pointer-events stay off
  the map (measured keyword holes, no UA-origin split as clear
  as iframe overflow). pointer-events remains the off-map
  probe.
- Per-side groups: same simplification as lots 135 to 142.
- @media still evaluated once per parse. No product caller
  restyles one parsed document at a new media size.
- table-in-table: a table in a cell lays out; a direct child of
  a table is refused; a table under tbody is silent 0x0.

## Tests

- Host: test_lot143_engine.c. On d2484c0 the new tests have
  failures. They PASS after the change. pointer-events:initial
  and overflow-x:initial are still refused (controls).
- QEMU: /web/lot143.html, make qemu-lot143, CI job
  lot143-engine-css-wide-overflow (94 jobs). The
  desktop sanitizer (US-039) strips iframe, so the
  page uses divs. iframe UA revert is proven on the
  host.
- No converted tests. The off-map probe in lots 138 to 142 stays
  pointer-events:initial.
