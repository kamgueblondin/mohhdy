# Lot 149 plan

CSS-wide keywords on text-align-last, text-justify,
list-style-position, white-space-collapse, text-wrap
(and text-wrap-mode), and line-clamp (and
-webkit-line-clamp). Bits live in WE_WIDE3. No we_node_t
field is added. line-clamp is not inherited: unset equals
initial even under an authored parent, and inherited3 is
no longer WE_WIDE3_ALL. The other names in this lot are
inherited: unset is inherit, revert follows inherit when
the parent authored a value (the UA does not set them).

The undeclared root default of list-style-type is disc,
matching the CSS initial (it was none). Markers still
paint only for an li; a plain div does not grow a marker.

font-variant:small-caps already paints as uppercase (same
glyph width as a capital letter) and emits
"small-caps painted uppercase". That diagnostic would
break web-console diag 0, so paint stays host-proven and
off the QEMU page (lot 73 still requires the diagnostic).

A table child of tbody or of a table is still 0x0 with
"table child refused". A small anonymous wrap without a
general foster-parenting rewrite was not added. A table
inside a td already lays out.

text-shadow and caption-side stay off the map.

US-031 stays partial. phase3_complete stays false.

Page: /web/lot149.html (divs only, no iframe). Contract:
text-align-last:initial stores al 0, inherit copies the
parent, text-justify:initial stores tj 0, revert under an
authored parent stores tj 1, list-style-position:initial
stores lp 0, unset copies the parent, line-clamp:initial
stores lc 0, unset of line-clamp under an authored parent
stores lc 0 (not inherited), text-wrap:initial stores tw 0,
inherit copies the parent, and html/body store lst 1.
