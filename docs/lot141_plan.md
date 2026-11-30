# Lot 141 plan (CSS-wide keywords on word-spacing and text-indent)

Base: origin/main f04f431 (tree 356e56b, PR 299). Proofs in
/workspace/run/lot141/proof_base.txt. All numbers measured.

## Retained

CSS-wide keywords (inherit, initial, unset, revert, revert-layer) on
word-spacing and text-indent.

These properties are inherited: unset is inherit. The UA sheet does
not set them. revert on a node whose inherited value is already
initial equals initial (normal / 0). When the parent authored a
value, revert (no UA declaration) follows inherit.

The increment uses bits 8 and 9 of the existing second uint32 mask
(WE_WIDE2_WORD, WE_WIDE2_INDENT). WE_WIDE2_ALL and inherited2 include
them. No third mask, no we_node_t field.

we_inspect prints compact ws and ti tokens after ls and before
pos / font100 so test_l117_root_inspect
(" font100 1350 lh100 2025\n") still holds.

## Ruled out

- Other unmapped samples (overflow, vertical-align, text-transform,
  clear, pointer-events) stay off the map.
- Per-side groups: same simplification as lots 135 to 140.
- @media still evaluated once per parse. No product caller restyles
  one parsed document at a new media size.
- table-in-table: a table in a cell lays out; a direct child of a
  table is refused; a table under tbody is silent 0x0.

## Tests

- Host: test_lot141_engine.c. On f04f431 the new tests have
  failures. They PASS after the change. pointer-events:initial is
  still refused (control).
- QEMU: /web/lot141.html, make qemu-lot141, CI job
  lot141-engine-css-wide-space (92 jobs).
- test_lot138_engine.c, test_lot139_engine.c and
  test_lot140_engine.c controls were converted: the off-map probe
  is now pointer-events:initial (word-spacing is on the map).
  Review points. No assertion weakened.
- fs/initrd.c is not touched. INITRD_FILE_MAX stays 168.

## Review points

- Every file outside userspace/webeng.c.
- Bits 8 and 9 of the second mask, WE_WIDE2_ALL and inherited2.
- we_inspect ws and ti tokens (before font100).
- Converted test_l138_controls, test_l139_controls and
  test_l140_controls off-map probes (word-spacing to
  pointer-events).
