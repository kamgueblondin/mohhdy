# Lot 138 plan (CSS-wide keywords on outline, opacity and text-decoration)

Base: origin/main 30067be (tree aa82479f, PR 296). Proofs in
/workspace/run/lot138/proof_base.txt. All numbers measured.

## Retained

CSS-wide keywords (inherit, initial, unset, revert, revert-layer) on
outline (and outline-style, outline-width, outline-color,
outline-offset), opacity, and text-decoration (and
text-decoration-line, text-decoration-style, text-decoration-color,
text-decoration-thickness).

The uint32 wide map is full (bits 0..31, WE_WIDE_ALL is 0xffffffffu).
A second uint32 mask holds the three new groups (WE_WIDE2_OPACITY,
WE_WIDE2_OUTLINE, WE_WIDE2_DECO). No we_node_t field is added, no
padding, no layout change. we_node_t stays 4692, we_doc_t stays
876296. we_inspect prints opacity (100 - transparency), outline
style/width and deco lines before font100, so the QEMU contract can read
them (these properties do not change the layout box).

None of the three properties is inherited, so unset is the CSS
initial. revert of text-decoration on <u>/<ins>/<s>/<strike>/<del>
takes ua_snap (ua_defaults sets deco_line before the snapshot).

## Ruled out

- Per-side groups: same simplification as lots 135 and 137.
  padding-left:inherit from pad 10 20 30 40 copies all four sides
  (child pad 10 20 30 40, box 40 10 580x50). padding:10px then
  padding-left:initial clears all sides. The same pattern holds for
  margin.
- (e) @media still evaluated once per parse. first 300 and then 640
  and then 100 stay box 50x10; a reparse at 640 is 100x10. No product
  caller restyles one parsed document at a new media size
  (wf_jslayout once; shell web-perf re-parses; we_render sets media
  only when media_w is 0; osui_gui flattens @media itself).
- table-in-table: a table in a cell lays out (ndiag 0); a table as a
  direct child of a table is refused (ndiag 1, 0x0); a table under
  tbody is silent 0x0. Lot 136 does not foster a table.

font-size, line-height, letter-spacing, position and z-index stay off
the map (measured holes, not padded into this lot).

## Tests

- Host: test_lot138_engine.c, 14 tests. On 30067be all 14 have
  failures (25 failed assertions). 14/14 PASS after the change.
  font-size:initial is still refused (control).
- QEMU: /web/lot138.html, make qemu-lot138, CI job
  lot138-engine-css-wide-visual (89 jobs).
- No converted tests. No assertion weakened. fs/initrd.c is not
  touched. INITRD_FILE_MAX stays 168.

## Review points

- Every file outside userspace/webeng.c.
- The second uint32 mask (wide_groups2, wide_copy's g2, ua_snap,
  layer_snap, imp_groups2).
- we_inspect tokens for opacity, outline and deco.
