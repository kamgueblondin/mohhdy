# Lot 147 plan

Base be5bdfc (PR 305 merge, tree 0362b19). Measured on that
commit (see /workspace/run/lot147/proof_base.txt).

Retained in one commit, one QEMU page, one contract, one CI job:

1. padding-block and padding-inline CSS-wide keywords, mapped
   onto the existing per-side bits via logical_side
   (horizontal-tb, ltr: block = top+bottom, inline = left+right).
   No new bit.
2. margin-block and margin-inline, same mapping, no new bit.
3. Per-side border longhands (border-top/right/bottom/left,
   the already-parsed -width/-style/-color longhands, and
   border-block / border-inline) on WE_WIDE2 bits 28..31.
   The border shorthand stays on WE_WIDE_BORDER.
4. @media re-evaluation: we_set_media clears css_parsed when
   the effective size changes; we_style re-walks d->css into
   the existing rule table (WE_CSS_MAX 2048, WE_MAX_RULES 64).
   No new we_doc_t field. The QEMU page is a fixed 640-wide
   viewport, so the re-eval path is host mutation-proven.

Not covered (measured): table-in-table edge cases; word-break,
tab-size, list-style-type, font-variant and overflow-wrap stay
off the map (the four free bits were spent on per-side border).
No third mask and no new we_node_t field. Initrd cap stays 192.

Page: /web/lot147.html (divs only). Contract:
tests/scripts/test_qemu_lot147.py. Host tests:
tests/unit/userspace/test_lot147_engine.c. Job:
lot147-engine-css-wide-logical-media (98 jobs).
