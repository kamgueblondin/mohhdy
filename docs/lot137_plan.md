# Lot 137 plan

Base: origin/main 869032e829acbead4549462b913a73c015ebeaf6
(tree 531b0d8ab6d9cc2f364c5b3fc7416da91337c693, PR 295). Proofs:
/workspace/run/lot137/proof_base.txt (kprobe, media, table on this
base). All numbers measured.

## Scope

(k) RETAINED. The CSS-wide keywords (inherit, initial, unset, revert,
revert-layer) still failed on padding, border, background-color,
font-weight, text-align, display, float, visibility and white-space
(the Lot 129/134/135 map stopped at flex/grid packing, width/height,
box-sizing, color and margin).

Measured on 869032e: padding:inherit from a parent with padding 10 is
0; ul/ol/menu padding:revert after padding:0 is 0, not the UA 16 / 40
/ 16; padding-left longhands keep 10 and report "padding refused".
border:4px then a keyword keeps 4; border-width reports "border edge
refused". background-color inherit from a red parent is no background;
mark revert after #00ff00 stays green, not the UA yellow. font-weight
and text-align inherit from a bold/centered parent become 0.
display:initial on a span stays block ("display refused"); on a div,
display:flex then initial stays flex (should be inline) and revert
stays flex (should be block). float:left then initial stays floated.
visibility:hidden then initial stays hidden. white-space:pre then
initial stays pre; pre {white-space:normal;white-space:revert} stays
normal. Controls that already work: a{color:revert} is #0645ad,
p{margin:revert} is the UA margin, width:revert is auto (640).

The fix is the same field map: nine new groups, ua_snap also covers
them, unset is inherit for font-weight, text-align, visibility and
white-space. display:initial is always the CSS initial value (inline).

(e) RULED OUT, still latent. @media is evaluated once: first
we_set_media 300 + we_style is width 50; then 640 stays 50 (should be
100); then 100 stays 50 (should be 20). A fresh parse at 640 is 100.
No product caller styles one document at two media sizes.

table-in-table RULED OUT. A table in a cell already lays out (ndiag 0,
640x10). A table as a direct child of a table is refused (ndiag 1,
0x0, outer height 0): a different parser-close rule, and lot 136 does
not foster a table. A table under tbody is silent (ndiag 0, 0x0).

## Changes

- userspace/webeng.c only for the engine: wide_groups, wide_initial,
  wide_copy, wide_keyword, ua_snap, WE_WIDE_ALL. No we_node_t field
  added. we_node_t 4692 and we_doc_t 876296, both unchanged, under
  1 MiB. webeng.h unchanged.
- webeng.o (-m32 -ffreestanding -fno-pie -O2, size): text 564306 ->
  565138 (+832), data 76 (0), bss 908156 (0).
- Host tests: tests/unit/userspace/test_lot137_engine.c, 17 tests.
  The first 12 are unchanged; 5 were added to kill host mutants that
  survived the first 12 (unset inherit, group isolation, padding
  percent, align_logical, copy bounds). On 869032e, 15 of 17 tests
  have failures (25 failed assertions); test_l137_controls and
  test_l137_group_isolation already held. 17/17 PASS on this lot. No
  assertion was weakened; no converted test was required.
- QEMU page /web/lot137.html, make qemu-lot137, CI job
  lot137-engine-css-wide-rest (88 jobs, no plain name with ': ').
- No INITRD_FILE_MAX change: the packed initrd has 154 entries of
  168 (measured at test-all on 0d9ca0a; one page added, fs/initrd.c
  untouched).
- Kernel, rights and ABI unchanged. US-031 still partial,
  phase3_complete=false.

## Host tests

test_l137_padding_keywords, _layers, _attribute, _border_keywords,
_background, _font_weight, _text_align, _display, _float_vis_ws,
_layers_and_attribute, _restyle, _unset_inherits, _group_isolation,
_padding_percent, _align_logical, _copy_bounds, _controls. The oracle
of most of the first 12 is the same page without the declarations the
keyword cancels. The five added tests cover unset inherit from a
non-initial parent, a color keyword that must not copy other groups,
padding percentages, text-align-last / start, and out-of-bounds copies
that would smear border or gap. No existing assertion was weakened;
no converted test was required.

## Not covered

- @media evaluated once per parse (see (e)).
- table-in-table as a direct child of a table (parser close).
- Per-side groups: like margin in lot 135, each shorthand and its
  longhands share one group (padding-left:inherit copies all sides).
- background-image layers beyond has_bg / bg / the simple image
  counters already cleared by background:initial.
- CSS-wide keywords on other properties still off the map (outline,
  opacity, text-decoration, ...).
