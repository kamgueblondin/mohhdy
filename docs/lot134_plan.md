# Lot 134: revert-layer on the layout properties

Base: origin/main 3d8829d (PR 292, Lot 133). One engine: userspace/webeng.c
only (webeng.h unchanged). Kernel, rights and ABI unchanged. we_node_t is
4692 bytes and we_doc_t 876296 bytes (both measured, both unchanged), under
the 1 MiB bound. US-031 partial, phase3_complete=false.

## Scope and choice

Candidates probed on 3d8829d (640 x 480, 8 px glyphs, 10 px lines) before
choosing; the raw probes are kept outside the repository (proof_base.txt):

- (d) `revert-layer`: wrong on 3d8829d (below). Taken.
- (e) `@media` is evaluated once, by the first we_style after we_parse (a
  later we_set_media + we_style keeps the first answer: 300, 640, 300 give
  50, 50, 50). No product caller sets the media size twice on one parsed
  document: wf_jslayout parses, sets the media size and styles on each call;
  web-perf parses again on each run at 640 (the default media width); the
  GUI flattens @media itself before we_style; the engine's own second passes
  (container queries, viewport units) do not change the media size. Latent.
  Not taken. (The GUI's zoom reflow lays the page out again without
  flattening @media again: that is GUI code, not the engine's evaluation, and
  is left for another lot.)
- (f) `revert` and `revert-layer` on properties outside Lot 129's 26 (color,
  margin) are ignored: wrong on 3d8829d, but a CSS-wide keyword there needs a
  field map and a user agent state for each such property (margins come from
  the user agent sheet). Not taken.

Probed on 3d8829d (expected values from CSS Cascade 5 7.3.5):

1. `#a{width:80px} #a{width:revert-layer}`: 80x10 (expected 640: no
   earlier layer, the user agent value). Same in one layer
   (`@layer l{#d{width:80px;width:revert-layer}}`).
2. `@layer a{#e{width:80px}} @layer b{#e{width:90px;width:revert-layer}}`:
   90 (expected 80, layer a). `max-width` likewise: 60 (expected 120).
3. Flex, gap and alignment: "flex refused", "flex-grow refused", "gap
   refused", "alignment refused", "width constraint refused", and the earlier
   value of the same layer stays (a 30px gap instead of the 10px of the
   earlier layer, justify-content end instead of center).
4. `#k{width:80px !important} #k{width:revert-layer !important}`: 80
   (expected 640). An important revert-layer in layer b with a 300px
   unlayered rule between its two levels: 200 (expected layer a's 100).
5. `style="width:50px;width:revert-layer"` with `#r{width:80px}`: 50
   (expected 80). `@supports (flex-grow: revert-layer)`: false (expected
   true).
6. Already right on 3d8829d, only because the dropped declaration left the
   right value: an unlayered revert-layer over a single layer, a layered
   important rule over an unlayered important revert-layer, the attribute
   alone; kept as test rows.

## How it works

- The keyword is applied by wide_keyword (Lot 129), for the same 26
  properties (flex and its longhands, order, flex-flow, flex-direction,
  flex-wrap, the justify and align properties and place shorthands, gap,
  row-gap, column-gap, width, height and their min and max, box-sizing).
  The other properties are unchanged (the keyword stays refused or ignored).
- cascade_rules applies the rules of an element layer by layer (Lot 74). For
  the normal declarations it now saves, at the start of each layer, the
  fields of those 26 properties (layer_snap, one slot per layer key, the
  unlayered rules last; the important pass goes through the same matched
  rules, so each of its layers has a slot), and the end of the normal rules
  has its own slot.
  A normal revert-layer copies its property's fields from the start of its
  own layer. An important one copies them from the start of the normal
  declarations of the same layer, which drops everything between its normal
  and important levels (Cascade 5 7.3.5).
- Style attribute: a normal revert-layer goes back to the end of the
  rules (it does not revert the author layers). An important one reverts
  both levels of the attribute but keeps the author important rules: the
  property groups that an author important declaration set during the
  important pass (imp_groups) come from the state just before the
  attribute's important declarations, the others from the end of the normal
  rules.
- Before the first layer the state is the user agent's and the
  presentational hints' (their own origin for revert-layer, Cascade 5 6.5):
  `<table width=200>` keeps 200.
- Outside the cascade (@supports) only the acceptance of the keyword
  counts: `@supports (flex-grow: revert-layer)` holds.
- Cost: the saves only happen when the declaration pool of the document
  contains the word revert-layer (we_style checks once). The initrd pages
  have none: lot61 takes 182-187 us per we_style on the host with the base
  and 185-188 us with this lot (3 runs of 2000, a noisy host); the probe
  page full of revert-layer goes from 72-98 to 99-109 us. The saves are
  static: 20 we_node_t (93840 bytes; the webeng.o bss grows by 93888
  bytes and its data by 4, measured with size, -m32 -O2).

## Tests

- Host: tests/unit/userspace/test_lot134_engine.c (12 tests): unlayered,
  same layer, two blocks of one layer, an earlier layer by the order
  statement, a layer with no rule in between, nested layers, max-width,
  box-sizing; flex, flex-grow, flex-shrink, flex-basis, order,
  flex-direction, flex-wrap, flex-flow; gap, row-gap, column-gap,
  justify-content, align-items, align-self, place-items, place-content,
  place-self, justify-self;
  important (unlayered, layered with an unlayered rule between its levels,
  the first layer, a layer whose rule has only important declarations,
  before and after other layers, nine layers, layered important winning);
  the style attribute (normal, important with and without author important
  rules, the attribute alone at the end of the pool); the width hint of a
  table; not inherit; each element from its own state; a ::before box;
  @supports; restyle and a page without the keyword afterwards; ASCII case.
  Most compare against the same page without the declarations revert-layer
  cancels: box of each id, painted items, page height, no diagnostic. 12
  of 12 fail on 3d8829d.
- Two host tests converted (review point), both asserted that revert-layer
  is refused: test_l121_flex_refused had "revert-layer" in its list of
  refused flex values (earlier values kept, one "flex refused"); it leaves
  the list and a new block asserts the rolled back values (grow, shrink and
  basis unset, basis_set 0) and no diagnostic. test_l129_root_refused
  expected `flex:2 3 4px;...;flex:revert-layer;order:revert-layer` in a
  style attribute to keep grow 2 with one "flex refused" and one "order
  refused"; it now asserts grow and shrink -1, basis unset, order from the
  later order:Inherit (5), and no "flex refused" or "order refused".
- Differential fuzz (outside the repository, tools in the run directory):
  random layer order statements over 1 to 10 layers, rules for the element
  and for a sibling in random layers, a style attribute, each declaration a
  length or revert-layer, normal or important; a reference cascade written
  from Cascade 5 picks the value and the oracle page has it as one plain
  rule. Width of a div, width of a table with a width hint, column-gap of a
  flex container: box of every id, every painted item, page height, no
  diagnostic: 72000 cases (3 modes x 6 seeds x 4000), 0 mismatches; on
  3d8829d 412, 366 and 1594 of 2000 differ (one seed per mode).
- QEMU: /web/lot134.html, `make qemu-lot134` (tests/scripts/test_qemu_lot134.py),
  CI job lot134-engine-revert-layer: two layers and unlayered rules on width,
  flex, gap and justify-content, an important layered revert-layer, the
  style attribute (normal and important), @supports, a table width hint.
  NEVER lists the 3d8829d values; web-console reports no diagnostic.
- No existing page changes (every initrd web page renders byte-identical
  through the host pipeline, base vs this lot).

## Not covered (honest)

- revert-layer, revert, inherit, initial and unset on the properties outside
  the 26 (color, margins, padding, borders, insets, grid templates, ...):
  unchanged.
- `revert` stays the initial value (Lot 129): it does not keep the
  presentational hints (Cascade 5 6.5 puts them in the author origin for
  revert), and no user agent value is involved for these 26 properties.
- revert-layer through var() and in @keyframes (no animations).
- `@media` evaluated once per parse (above), and the earlier lots' list.
