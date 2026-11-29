# Lot 140 plan (CSS-wide keywords on position and z-index)

Base: origin/main 66a4974 (tree 2b9ef408, PR 298). Proofs in
/workspace/run/lot140/proof_base.txt. All numbers measured.

## Retained

CSS-wide keywords (inherit, initial, unset, revert, revert-layer) on
position and z-index.

These properties are not inherited: unset is initial. The UA sheet
does not set them, so revert equals initial (static / auto).

The increment uses bits 6 and 7 of the existing second uint32 mask
(WE_WIDE2_POSITION, WE_WIDE2_ZINDEX). WE_WIDE2_ALL includes them.
inherited2 does not. No third mask, no we_node_t field.

we_inspect prints compact pos (0 static, 1 relative, 2 absolute,
3 fixed, 4 sticky), z and zs tokens after ls and before font100
so test_l117_root_inspect (" font100 1350 lh100 2025\n") still
holds.

## Ruled out

- word-spacing and text-indent stay off the map (real inherited
  holes, measured on 66a4974, left for later).
- Per-side groups: same simplification as lots 135, 137, 138 and
  139. padding-left:inherit from pad 10 20 30 40 copies all four
  sides (child pad 10 20 30 40, box 40 10 580x50).
- @media still evaluated once per parse. first 300 and then 640
  and then 100 stay box 50x10; a reparse at 640 is 100x10. No
  product caller restyles one parsed document at a new media size.
- table-in-table: a table in a cell lays out (ndiag 0); a table as
  a direct child of a table is refused (ndiag 1, 0x0); a table
  under tbody is silent 0x0. Lot 136 does not foster a table.

## Tests

- Host: test_lot140_engine.c. On 66a4974 the new tests have
  failures. They PASS after the change. word-spacing:initial is
  still refused (control).
- QEMU: /web/lot140.html, make qemu-lot140, CI job
  lot140-engine-css-wide-pos (91 jobs).
- test_lot138_engine.c and test_lot139_engine.c controls were
  converted: the off-map probe is now word-spacing:initial
  (position is on the map). Review points. No assertion weakened.
- fs/initrd.c is not touched. INITRD_FILE_MAX stays 168.

## Review points

- Every file outside userspace/webeng.c.
- Bits 6 and 7 of the second mask and the update of WE_WIDE2_ALL.
- we_inspect pos, z and zs tokens (before font100).
- Converted test_l138_controls and test_l139_controls off-map
  probes (position to word-spacing).
