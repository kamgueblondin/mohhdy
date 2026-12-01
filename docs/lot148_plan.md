# Lot 148 plan

CSS-wide keywords on word-break, tab-size, list-style-type,
font-variant (and font-variant-caps), and overflow-wrap.
word-wrap is already an alias of overflow-wrap. WE_WIDE and
WE_WIDE2 are full, so the bits live in a third computed mask
(WE_WIDE3). No we_node_t field is added (same as Lot 138 for
WE_WIDE2). These properties are inherited: unset is inherit,
revert takes ua_snap (list-style-type restores the UA value
on ul and ol; the others follow inherit when the parent
authored a value).

Off-map probes in test_lot138..147 move to text-shadow and
caption-side (same assertion strength).

A table child of tbody or thead now reports "table child
refused" like a direct table child. The inner table still
lays out at 0x0 (nested tables are not foster-parented).

US-031 stays partial. phase3_complete stays false.

Page: /web/lot148.html (divs and one ul, no iframe). Contract:
word-break:initial and overflow-wrap:initial / word-wrap:initial
leave a 40px box at height 10 (the base kept height 20),
tab-size:initial stores 64, list-style-type:revert on a ul
stores disc, and revert under an authored parent stores the
parent value. font-variant is proven on the host only: the
small-caps paint diagnostic would break web-console diag 0.
