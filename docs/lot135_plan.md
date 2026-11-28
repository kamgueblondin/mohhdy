# Lot 135: CSS-wide keywords on color and margin

Base: origin/main c99b439 (PR 293, Lot 134). One engine: userspace/webeng.c
only (webeng.h unchanged). Kernel, rights and ABI unchanged. we_node_t is
4692 bytes and we_doc_t 876296 bytes (both measured, both unchanged), under
the 1 MiB bound. US-031 partial, phase3_complete=false.

## Scope and choice

Candidates probed on c99b439 (640 x 480, 8 px glyphs, 10 px lines) before
choosing; the raw probes are kept outside the repository (proof_base.txt):

- (f) `revert` and `revert-layer` on color and margin: wrong on c99b439
  (below). Taken, together with inherit, initial and unset on the same
  properties (one field map).
- (e) `@media` is evaluated once, by the first we_style after we_parse (a
  later we_set_media + we_style keeps the first answer: 300, 640, 100 give
  50, 50, 50; expected 50, 100, 20). we_parse clears media_w (300 before
  parse, 0 after). No product caller sets the media size twice on one
  parsed document (wf_jslayout, web-perf, the GUI flattening, the engine's
  own second passes). Latent. Not taken. (The GUI's zoom reflow lays the
  page out again without flattening @media again: GUI code, another lot.)
- (t) HTML stray content in a table (form, div, text): still refused
  ("table child refused" / "table cell refused"), the boxes are 0x0 or
  missing. A CSS display:table already wraps a stray div (lot 133). The
  right HTML behaviour is foster parenting, which this engine does not do;
  wrapping HTML strays would contradict HTML and weaken
  test_l133_foster_content_stays_refused. Not taken.

Probed on c99b439 (expected values from CSS Cascade 4 / 5):

1. `#f{color:red} #f{color:revert-layer}` and `#g{color:red} #g{color:revert}`
   on a div: #ff0000 (expected #000000, the user-agent / inherited colour).
2. `#j{color:red} #j{color:initial}`: #ff0000 (expected #000000).
3. `#w{color:blue} #a{color:red} #a{color:inherit}` and the same with
   unset: #ff0000 (expected #0000ff).
4. `a#r{color:red} a#r{color:revert}`: #ff0000 (expected #0645ad, the
   user-agent link colour). `a#s{color:initial}`: #ff0000 (expected black).
5. `#h{margin-left:30px} #h{margin-left:revert}` and revert-layer: 30
   (expected 0). `p#t{margin:0} p#t{margin:revert}`: 0 0 0 0 (expected the
   user-agent 8 0 8 0). The shorthand `margin:initial` already became 0,
   because box4 treats an unknown token as 0 px (an accident, not a
   keyword).
6. `@layer a{#e{color:red}} @layer b{#e{color:green;color:revert-layer}}`:
   #00ff00 (expected #ff0000). The same for margin-left 20 then 40:
   40 (expected 20).
7. `@supports (color: revert)` already holds (no diagnostic). Not a defect.

UA measured with no author style: p margin 8 0 8 0, a color #0645ad, div
margin 0 and color #000000.

## How it works

- wide_keyword (Lot 129) and the Lot 134 snapshots gain two groups: color
  (the color field) and margin (the four sides, margin_auto, and the
  margin bits of spacing_pct / spacing_value). The properties are color,
  margin, margin-top, margin-right, margin-bottom, margin-left,
  margin-block and margin-inline (margin-block-start and the other logical
  longhands are mapped first).
- inherit copies the group from the parent. initial stores the CSS initial
  values (color #000000, margin 0, no auto). unset is inherit for color
  and initial for margin. revert copies ua_snap for these two groups only
  (the other 26 properties still take the initial values: the user-agent
  sheet does not set them).
- ua_snap is taken in style_node after ua_defaults, forms_ua and hints_ua
  (dl, mark, figure, ... live there) and before presentational hints.
  `color:revert` on <a> is #0645ad; on a font with a color hint it is
  black (the hint is author origin for revert, Cascade 5 6.5).
  `color:revert-layer` on that font keeps the hint. `margin:revert` on
  a p or a dl is 8 0 8 0; on an img with hspace it drops the hint.
- revert-layer uses the Lot 134 layer_snap slots, now including these
  fields (WE_WIDE_ALL covers them). The style attribute and important
  rules keep the Lot 134 rules (imp_groups / revert_keep).
- Cost: one extra we_node_t of static data (ua_snap). we_node_t and
  we_doc_t are unchanged. webeng.o (-m32 -O2, size): text +428, data +64,
  bss +4704 (measured against c99b439).
- Perf (host, 3 runs of 2000): lot61 186-198 us per we_style on the base
  and 188-196 us with this lot; the lot135 page 107-114 us on the base
  and 105-135 us with this lot (a noisy host).

## Tests

- Host: tests/unit/userspace/test_lot135_engine.c (13 tests): color
  inherit, unset, initial and case; color revert on a div and on <a>,
  initial on <a>; layers and an important revert-layer with an unlayered
  rule between its levels; the style attribute (normal, important, on
  <a>); margin longhands, shorthand revert on p (UA, not 0), initial on
  p, inherit from a parent; margin layers and important revert; the style
  attribute; font color and img hspace hints, dl hints_ua; logical margin
  and margin-left:auto; a color revert that leaves width alone; restyle;
  nine layers; inherit of a margin percentage, initial of margin keeping
  a padding percentage and clearing margin-left:auto. Most compare
  against the same page without the declarations the keyword cancels:
  box, color, margin, painted items, page height, no diagnostic. 13 of
  13 fail on c99b439 (25 failed assertions).
- No host test converted (none asserted that these keywords are refused
  or kept the earlier author value on color or margin).
- Differential fuzz (outside the repository, tools in the run directory):
  random cascade layers, normal and important declarations, each a colour
  or a margin-left or a CSS-wide keyword; a reference cascade picks the
  value and the oracle page has it as one plain rule. Color on a div, color
  on an <a>, margin-left on a div, margin-left on a <p>: 24000 cases
  (4 modes x 6 seeds 11-16 x 1000), 0 mismatches; on c99b439 67, 76, 57
  and 103 of 200 differ (one seed per mode).
- QEMU: /web/lot135.html, `make qemu-lot135` (tests/scripts/test_qemu_lot135.py),
  CI job lot135-engine-color-margin: layered color and margin-left,
  revert on <a>, initial, inherit, p margin:revert, an important
  revert-layer, the style attribute, font color revert and revert-layer,
  margin-left:unset. NEVER lists the c99b439 values; web-console reports
  no diagnostic.

## Not covered (honest)

- CSS-wide keywords on the properties outside color, margin and the 26
  (padding, borders, background, font, ...): unchanged.
- `revert` on the 26 layout properties stays the initial value (Lot 129).
- revert-layer through var() and in @keyframes (no animations).
- `@media` evaluated once per parse (above), HTML foster parenting, and
  the earlier lots' list.
