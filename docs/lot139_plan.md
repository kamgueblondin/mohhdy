# Lot 139 plan (CSS-wide keywords on typography)

Base: origin/main 5939124 (tree bda2355a, PR 297). Proofs in
/workspace/run/lot139/proof_base.txt. All numbers measured.

## Retained

CSS-wide keywords (inherit, initial, unset, revert, revert-layer) on
font-size, line-height and letter-spacing.

These properties are inherited: unset is inherit. revert of font-size
on h1 / small / big takes ua_snap (ua_defaults sets the UA size
before the snapshot). line-height and letter-spacing are not set by
the UA sheet; their revert equals initial (normal).

The increment uses bits 3..5 of the existing second uint32 mask
(WE_WIDE2_FONT_SIZE, WE_WIDE2_LINE_HEIGHT, WE_WIDE2_LETTER).
WE_WIDE2_ALL includes them. No third mask, no we_node_t field, no
padding, no layout change. we_node_t stays 4692, we_doc_t stays
876296. we_inspect already prints font100 and lh100. A compact ls
token is printed before font100 so the QEMU contract can read
letter-spacing without breaking test_l117_root_inspect
(" font100 1350 lh100 2025\n").

## Ruled out

- Per-side groups: same simplification as lots 135, 137 and 138.
  padding-left:inherit from pad 10 20 30 40 copies all four sides
  (child pad 10 20 30 40, box 40 10 580x50).
- (e) @media still evaluated once per parse. first 300 and then 640
  and then 100 stay box 50x10; a reparse at 640 is 100x10. No product
  caller restyles one parsed document at a new media size.
- table-in-table: a table in a cell lays out (ndiag 0); a table as a
  direct child of a table is refused (ndiag 1, 0x0); a table under
  tbody is silent 0x0. Lot 136 does not foster a table.

word-spacing, text-indent, position and z-index stay off the map
(measured holes, not padded into this lot).

## Tests

- Host: test_lot139_engine.c. On 5939124 the new tests have failures.
  They PASS after the change. position:initial is still refused
  (control).
- QEMU: /web/lot139.html, make qemu-lot139, CI job
  lot139-engine-css-wide-type (90 jobs).
- test_lot138_engine.c control was converted: the off-map probe is
  now position:initial (font-size is on the map). Review point.
- No assertion weakened. fs/initrd.c is not touched.
  INITRD_FILE_MAX stays 168.

## Review points

- Every file outside userspace/webeng.c.
- Bits 3..5 of the second mask and the update of WE_WIDE2_ALL /
  inherited2 / ua2.
- we_inspect ls token (before font100).
- Converted test_l138_controls off-map probe (font-size to position).
