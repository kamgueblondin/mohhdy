# Lot 136: HTML foster parenting of table strays

Base: origin/main 10a6295 (PR 294, Lot 135). One engine: userspace/webeng.c
only (webeng.h unchanged). Kernel, rights and ABI unchanged. we_node_t is
4692 bytes and we_doc_t 876296 bytes (both measured, both unchanged), under
the 1 MiB bound. US-031 partial, phase3_complete=false.

## Scope and choice

Candidates probed on 10a6295 (640 x 480, 8 px glyphs, 10 px lines) before
choosing; the raw probes are kept outside the repository (proof_base.txt):

- (t) Taken. HTML stray content in a table (form, div, text, span,
  section) is refused on 10a6295 as 0x0 boxes ("table child refused" for
  a direct child of the table; "table cell refused" for a child of a
  row). A stray under tbody can be silent (ndiag 0, box 0x0). A form
  around a row hides the table (height 0, the cell is 0x0). A CSS
  display:table already wraps a stray (lot 133). The HTML specification
  foster-parents that content into the parent of the nearest table,
  immediately before the table. This lot does that on the box tree.

- (k) Ruled out. CSS-wide keywords on properties still uncovered after
  lots 129, 134 and 135. Measured on 10a6295: padding:inherit from a
  parent of 10 becomes 0; padding:0 then revert on ul is 0, not the UA
  16; padding-left longhands keep 10 and report "padding refused";
  border:4px then any keyword keeps 4; background-color keywords are
  ignored (stay #ff0000); font-weight and text-align inherit drop to 0;
  display:initial on a span stays block and reports "display refused";
  float, visibility and white-space initial are refused and the earlier
  value is kept. Controls already working: a color:revert is #0645ad,
  p margin:revert is the UA margin, width:revert is auto (640). A
  coherent fix is another field map, not this hole.

- (e) Ruled out, still latent. @media is evaluated once. No product
  caller sets the media size twice on one parsed document (wf_jslayout,
  web-perf, we_layout_viewport, the GUI flattening). Unchanged.

Probed on 10a6295 (full documents, body margin 8):

1. `<table id=t>x<tr><td id=a>a</td></tr></table>`: text "x" 0x0, a
   8 18 624x10, "table child refused" 1.
2. `<table id=t><div id=x>d</div><tr><td id=a>a</td></tr></table>`: #x
   0x0, a 8 18 624x10, "table child refused" 1.
3. The same with the div under tbody: #x 0x0, tbody 0x0, a 8 18 624x10,
   ndiag 0 (collect_table_rows only reports a direct child of the
   table).
4. `<table id=t><tr><span id=x>s</span><td id=a>a</td></tr></table>`: #x
   0x0, a 8 18 624x10, "table cell refused" 1.
5. A div with display:table-cell as a child of the table: 0x0, "table
   child refused" 1, no anonymous row (anon_stray is 0 for an HTML
   table).
6. `<table id=t><form id=f><tr><td id=a>a</td></tr></form></table>`: #f,
   the row and #a are all 0x0, table height 0, "table child refused" 1.
7. Two stray divs (hello and tail) around a row: both 0x0, two "table
   child refused", the cell stays 8 34 624x10.
8. Whitespace-only text between structure tags is not a node
   (pretty-printed table/tr/td has nnodes 7, ndiag 0).
9. A table in a display:table div is already wrapped (lot 133): ndiag 0,
   one anonymous cell and one anonymous row. Not this hole.
10. A table directly in a table: the inner table is 0x0, the outer
    height is 0, "table child refused" 1. An HTML parser closes the
    outer table and the inner one becomes a sibling after it, which is
    a different rule. This lot leaves that refusal in place.

## How it works

- After box_children and anon_table_parts, html_foster walks the box
  tree. splice_contents takes this path when html_foster_needed is
  true, even if there is no display:contents and no CSS wrap, so the
  lists are saved and unsplice restores the DOM.
- A fosterable node is a source node that is not a table part (tbody,
  thead, tfoot, tr, td, th, caption, col, colgroup) and not a table,
  and is not whitespace-only text. The owner is the nearest ancestor
  with the tag table.
- Table-part descendants of a stray are lifted first (unlinked and
  inserted as siblings of the stray, after it) so a form around a row
  keeps the row in the table; the (often empty) form is then moved
  before the table.
- Remaining whitespace-only text under a table, section or row is
  dropped from the box tree. Each fosterable under a table is unlinked
  and inserted immediately before that table, in document order (the
  first just before the table, the later ones after the last moved
  node).
- Restyle is idempotent: unsplice restores the DOM, we_style runs the
  move again, spliced is 0 after a clean document (no leftover node).
- A table directly in a table is not fosterable (tag table). CSS
  display:table wrapping is unchanged. A td or th with its display
  changed is still wrapped (html_part), not fostered (fosterable is
  tag-based).
- Cost: no extra we_node_t of static data. we_node_t and we_doc_t are
  unchanged. webeng.o (-m32 -O2, size): text +3764, data +0, bss +0
  (measured against 10a6295: text 575194 to 578958, data 4652, bss
  908156).
- fs/initrd.c: INITRD_FILE_MAX 160 -> 168. The packed initrd has 153
  entries (measured at test-all on this lot); the gate keeps 8 spare.
- Perf (host, 3 runs of 2000): lot61 173.9-182.7 us per we_style on the
  base and 180.9-185.6 us with this lot; the lot136 page 20.5-21.1 us
  on the base and 21.4-34.7 us with this lot (a noisy host).

## Tests

- Host: tests/unit/userspace/test_lot136_engine.c (12 tests): text,
  div, section, span, form (the row stays in the table, the form sits
  before it), a mix of two strays before and after a row plus a
  trailing div, two tables, a table in a table still refused, CSS
  display:table wrap unchanged, a clean table (spliced 0, no extra
  node), restyle three times, and a box-tree invariant (for every
  node, last is the last child on the first/next walk, and parent
  is consistent). 8 of 12 fail on 10a6295 (8 failed assertions); the
  nested table, the CSS wrap, the clean table and the invariant
  already held. The invariant kills last-pointer mutants
  (A136-w6656b, w6656c, w6663a) that leave last stale.
- Converted (review points, never weakened):
  - test_l133_foster_content_is_parented (was
    test_l133_foster_content_stays_refused): text "x" paints at 48 1,
    the table at 0 10 640x10, after at text_y 21; the div, the section
    div and the div-with-cell are 0 0 640x10 before the table; the
    span paints at 48 1; the form keeps #a at 0 0 640x10 and sits
    before the table. No diagnostic, no anonymous wrap, box_before.
    The table-in-table refusal and the CSS wrap stay. 13 of 13 pass.
  - test_l132_only_what_came_through_contents: a plain table stray,
    the same with a contents element elsewhere, and a span in a plain
    row. #x 0 0 640x10 and the bordered table 0 10 640x14 (plain);
    #x 0 10 640x10 and the table 0 20 640x14 (elsewhere); "stray"
    paints at x 8, the table 0 10 640x14 (row). No diagnostic, no
    anonymous wrap, box_before. 14 of 14 pass.
- QEMU: /web/lot136.html, `make qemu-lot136`
  (tests/scripts/test_qemu_lot136.py), CI job
  lot136-engine-foster-parent. Four cases (div, text, form around a
  row, a span with display:block): #d136 0 10 640x10, table #u136 at
  0 20; text "y" at 8 30, table #v136 at 0 40; form #g136 0 50 640x0,
  table #f136 and cell #h136 0 50 640x10; #n136 0 70 640x10, table
  #r136 at 0 80. page height 90, ndiag 0, spliced 1. NEVER lists the
  10a6295 boxes (0x0, missing row, page 60, four diagnostics). The
  lot135 and lot133 QEMU pages stay (lot132 and lot133 are unchanged
  in the page cmp: 58 existing pages identical, lot136 DIFF 25).

## Not covered (honest)

- A table directly in a table (the parser would close the outer
  table; this lot keeps the existing refusal).
- Foster parenting into a foster parent that is itself a table (the
  HTML insertion mode when the table's parent is another table). The
  simple move is to the parent of the nearest table.
- CSS-wide keywords on the properties outside color, margin and the
  26 (see (k) above).
- `@media` evaluated once per parse (see (e) above), and the earlier
  lots' list.
