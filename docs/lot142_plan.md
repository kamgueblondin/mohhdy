# Lot 142 plan (CSS-wide keywords on clear)

Base: origin/main 7eccba8 (tree 9871a5b, PR 300). Proofs in
/workspace/run/lot142/proof_base.txt. All numbers measured.

## Retained

CSS-wide keywords (inherit, initial, unset, revert, revert-layer) on
clear.

clear is not inherited: unset is initial. The UA sheet does not
set it, so revert equals initial (none / 0). inherit still copies
the parent's computed value.

The increment uses bit 10 of the existing second uint32 mask
(WE_WIDE2_CLEAR). WE_WIDE2_ALL includes it. inherited2 does not.
No third mask, no we_node_t field.

A left float 80x40 then clear:left then initial must match the
same page with no clear (box 80 0 560x10, page_h 40). On the base
the keyword is refused and the block stays 0 40 640x10, page_h 50.

we_inspect prints a compact cl token after zs and before font100
so test_l117_root_inspect
(" font100 1350 lh100 2025\n") still holds.

## Ruled out

- overflow, vertical-align, text-transform and pointer-events
  stay off the map (measured keyword holes, no clearer layout
  hole than clear). pointer-events remains the off-map probe.
- Per-side groups: same simplification as lots 135 to 141.
- @media still evaluated once per parse. No product caller restyles
  one parsed document at a new media size.
- table-in-table: a table in a cell lays out; a direct child of a
  table is refused; a table under tbody is silent 0x0.

## Tests

- Host: test_lot142_engine.c. On 7eccba8 the new tests have
  failures. They PASS after the change. pointer-events:initial is
  still refused (control).
- QEMU: /web/lot142.html, make qemu-lot142, CI job
  lot142-engine-css-wide-clear (93 jobs).
- No converted tests. The off-map probe in lots 138 to 141 stays
  pointer-events:initial.
