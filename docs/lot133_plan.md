# Lot 133: stray children of a plain table, white space before a closing tag

Base: origin/main 45b331d (PR 291, Lot 132). One engine: userspace/webeng.c
only (webeng.h unchanged). Kernel, rights and ABI unchanged. we_node_t is
4692 bytes and we_doc_t 876296 bytes (both measured, both unchanged), under
the 1 MiB bound. US-031 partial, phase3_complete=false.

## Scope and choice

Candidates probed on 45b331d (640 x 480, 8 px glyphs, 10 px lines) before
choosing; the raw probes are kept outside the repository (proof_base.txt):

- (a) a white space only text node just before a closing tag: wrong (below).
  Taken.
- (b) `border=1` cell hints through a div between the table and its thead:
  correct on 45b331d. HTML 15.3.8 maps border with child combinators only
  (`table[border] > thead > tr > td`) and cellpadding to the cells of the
  table, so a div in between takes the cell out of both, which is what
  45b331d gives. Dropped.
- (c) stray children of a plain table: wrong (below). Taken.
- (d) `revert-layer`: wrong on 45b331d (it is refused as a declaration, so an
  unlayered `width: revert-layer` keeps an earlier 80px instead of auto), but
  a fix needs a per-layer roll back of the cascade. Not taken.
- (e) `@media` is evaluated once, in the first we_style (a later
  we_set_media + we_style keeps the first answer: 300 then 640 keeps the
  300 px rule). No caller restyles a parsed document with a new media size
  (we_render sets it first, wf_jslayout parses again, the GUI flattens @media
  itself): latent. Not taken.

Probed on 45b331d:

1. `<div style="display:table;width:300px">` with two `display:table-cell`
   children: the table is 300x0, the cells have no box, two "table child
   refused". Expected one row: 0 0 150x10 and 150 0 150x10.
2. `<table><td>a<td>b</table>` (an HTML parser implies the tr): table 640x0,
   nothing laid out. `<table><caption>c</caption><td>a</table>`: the caption
   disappears too. `<table><tbody><td>a</tbody></table>`: empty, no diagnostic.
3. Text in a `display:table-row`: refused ("table cell refused"), the cell
   after it takes the row. A td with `display:block` in a tr: refused, no box.
4. `<div><span><u>x</u> </span><u>y</u></div>`: y at x=8, touching x
   (expected 16, as `<span><u>x</u></span> <u>y</u>` gives). Same through
   nested inline boxes, an empty `<span> </span>` between two words, and
   before an ::after box (Z at 8, expected 16).

## How it works

Stray children (CSS Tables 3, 9.1.2):

- Lot 132's anon_table_parts wrapped only what came through a contents
  element. Lot 133 wraps every stray run of a table, a section or a row: in a
  table or section, content that is not a row, a section, a caption or a
  column goes into an anonymous cell, then each run of cells into an
  anonymous row; in a row, each run of non-cells goes into an anonymous cell.
- HTML exception: when the parent is an HTML table, tbody, thead, tfoot or
  tr, a DOM child that is not a table element (text, a div, a span, a form)
  stays refused as before: an HTML parser foster parents it out of the table,
  which this parser does not do. A table directly in an HTML table stays
  refused too (an HTML parser closes the first one). A td, th, tr, section,
  caption, col or colgroup is wrapped (a td straight in a table gets the row
  the HTML parser would imply; a td or tr whose display was changed by CSS is
  content). Under a CSS table (any other tag), everything stray is wrapped.
- splice_contents now also runs when the page has no contents element but
  has a stray (a dry walk of anon_table_parts says so without taking a node):
  the lists are rebuilt as they are, then wrapped, so the next we_style drops
  the anonymous boxes after restoring the DOM lists. A page with no stray
  and no contents element is not spliced.
- The anonymous boxes are the Lot 132 ones (pseudo 3: inheritance only, no
  padding, no border). A cell straight in an HTML table keeps the table's
  border and cellpadding hints (its DOM table is three steps up at most).

White space before a closing tag:

- The parser keeps a white space only chunk pending on its parent until the
  next child; at a closing tag it stayed pending and nothing read it. Layout
  now reads it: after the children of an inline box (display inline only:
  an inline-block or a block keeps it inside, where it ends a line), the
  space is pending for the next word, in the line (inline_node) and in the
  intrinsic sizes (intrinsic_inline). An ::after box comes after that chunk:
  gen_box gives it the space as its html_space, and the inline box then adds
  none of its own.

## Tests

- Host: tests/unit/userspace/test_lot133_engine.c (13 tests): display: table
  cells and content, HTML cells with no row (with border and cellpadding
  hints), a caption before them, runs in a section, text and blocks in a CSS
  row, a td and a tr whose display changed, every table element tag in an HTML
  row, the content an HTML parser would foster parent (still refused, no
  anonymous box), a table in a CSS table (wrapped), a page with tables and no
  stray (not spliced, no node taken), restyle passes, the full node table;
  trailing space through nested boxes, an empty box, two chunks, an
  inline-block and a block (kept inside), the ::after and ::before boxes, the
  shrink to fit width, a wrap, inline padding, restyle. Most compare against
  an equivalent page (rows written out, or the space moved after the closing
  tag): box of each id, painted items, page height. 12 of 13
  fail on 45b331d.
- One Lot 132 host test converted (review point): in
  test_l132_valid_children_handed_over, a `display:table-row` div handed to a
  row has a text child; that text is now a stray of a plain row and gets its
  own anonymous cell, so the count of anonymous cells goes from 1 to 2. The
  assertion is made stricter, not weaker: one anonymous cell in the row and
  one in the div, checked by parent; the box comparison is unchanged.
- Differential fuzz (outside the repository, tools in the run directory):
  random display: table and HTML tables with strays (cells, text, blocks,
  rows with strays inside) against the same table with the anonymous boxes
  written out, and random inline trees with white space before closing tags
  against the same tree with the space moved out: box of every id, every
  painted item, page height: 24000 cases (2 modes x 6 seeds x 2000),
  0 mismatches; on 45b331d 262, 270 and 269 of 300 (tables) and 35, 24 and
  30 of 300 (white space) differ for three seeds.
- QEMU: /web/lot133.html, `make qemu-lot133` (tests/scripts/test_qemu_lot133.py),
  CI job lot133-engine-table-strays: a display: table with cells, an HTML
  table with a caption and cells with no tr (border 1, cellpadding 2), cells
  with no tr in a tbody, text in a CSS row, a td with display: block; a 16 px
  box whose words now wrap at the kept space, floats that shrink to x, space,
  y (and x, space, Z, y with ::after), an inline-block that keeps its space.
  NEVER lists the 45b331d values; web-console reports no diagnostic.
- No existing page changes (every initrd web page renders byte-identical
  through the host pipeline, base vs this lot).

## Not covered (honest)

- Foster parenting: text, a div or a form in an HTML table or row stays
  refused (`<table><form><tr>` loses the table); it needs the HTML parser.
- Missing parents (CSS Tables 3 9.1.2 step 3): a table-cell or table-row
  outside any table is still laid out as a block; no anonymous table.
- Row groups by display (`display: table-row-group` is refused); sections
  are known by tag.
- The trailing space of a `display: contents` inline element with no ::after
  is still lost (the element is a leaf before its children).
- No space is put before an inline-block after white space (as before the
  lot, also with white space between the tags).
- `revert-layer` and `@media` evaluated once per parse (above), and the
  earlier lots' list.
