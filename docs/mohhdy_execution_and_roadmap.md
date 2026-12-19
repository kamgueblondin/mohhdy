# Rapport d'Exécution, Validation et Feuille de Route MOHHDY OS

## 1. Contexte et Validation de l'Exécution

Le projet **MOHHDY OS** a été récupéré, compilé et validé sur l'environnement cible.

### Compilation
- `make all` génère l'image binaire du noyau 32-bit Multiboot (`build/mohhdy.bin`), l'archive initrd (`my_initrd.tar`) et le disque overlay d'extension (`build/overlay.img`).

### Lot 158 (19 December 2026, base 301f78c, PR 318)

First gap of Lot 157 closed: streaming kernel pipes (kernel/pipe.c,
SYS_PIPE 166, 16 pipes x 4096-byte ring buffers, cooperative blocking,
EOF and OS_PIPE_BROKEN cleanup) running 2..4 spawned Ring 3 ELF stages
concurrently on the single shared shell path (userspace/shell_stream.c).
Verified live in QEMU (make qemu-lot158): >23 KiB streamed with zero
truncation (pipeseq 5000 | pipeupper | pipecount) and early stop on
broken pipe (pipeyes | pipehead 5). Browser reader link-density fix
(userspace/wf_score.c) keeps multi-row search table links at 1x and 2x.
Shell gains POSIX redirections (>, >>, <, <<<, 2>, 2>&1, &>) and
freestanding jq, csv, envsubst, colrm, sponge, semver, ini, diff3,
diffstat, cronexpr and urlparse. Shared window chrome verified at 1x
and 2x in parallel QEMU boots. US-031 partial, phase3_complete=false.
First gap for Lot 159: shell job control and background pipelines plus
streaming mixed builtin-and-ELF stages. Details: docs/lot158_plan.md.

### Lot 157 (12 December 2026, base cc01637, PR 317)

First gap of Lot 156 closed: spawned Ring 3 ELF programs in shell
pipelines and awk (piped standard input through SYS_STDIN_READ and
SYS_GETS, output captured into the next stage) on the one shell path,
and xargs on the same path.
paste, fold, nl, uniq and tac follow coreutils; make coverage uses an
object cache. Spawned programs get their full argv (kernel/exec_args.c).
POSIX ed, patch, pr, csplit and more on the shared path. The browser
lays out and keeps POST search answers, follows links from the console
and searches a wiki on its own wiki (live DuckDuckGo Lite and
Wikipedia verified). US-031 partial, phase3_complete=false. First gap for Lot
158: streaming kernel pipes between spawned stages. (make qemu-lot157,
CI job lot157-elf-pipes), host test test_lot157_stdin.c,
docs/lot157_plan.md.

### Lot 156 (12 December 2026, base 29074b0, PR 315)

First gap of Lot 155 closed: JavaScript atom (intern table) collection.
Dead atoms leave the bounded table, built-in names are pinned, and a
full table collects inside the run. A page makes 200000 distinct keys
in QEMU. fetch enforces RequestInit integrity (Subresource Integrity)
and redirect, with the redirect mode in the network hook ('manual' and
'error' never fetch the target). The QEMU harness types capitals and
symbols, the text tools take POSIX quoting, and awk gains sub, gsub,
match, sprintf, getline, output files, binary64 numbers with exact
printf %f %e %g, math built-ins, array parameters, close(), cmd | getline
and system(); new md5sum, sha1sum, sha512sum, sha384sum, b2sum, cksum, expand,
unexpand and base32; shell pipelines with a bounded stdin, tee, awk
print | cmd and bc (with -l: s c a l e j, checked against GNU bc 1.07.1). paste, fold, nl, uniq and tac follow coreutils. Every window type passes the shared chrome at 2x.
US-031 partial, phase3_complete=false. First gap for Lot 157: spawned
guest programs in pipelines (stage input and captured output). /lot156/app.html (`make qemu-lot156`, CI
job lot156-atoms-chrome2x), host tests test_lot156_*.c,
docs/lot156_plan.md.

### Lot 155 (12 December 2026, base 96a774f, PR 314)

First gap of Lot 154 closed: the guest network send path. One relay
send now carries up to 8192 bytes, copied once into the kernel relay
ring and sent by the Ring 3 network worker in 1460-byte segments; the
kernel rights model is unchanged. A 3 MiB chunked upload takes about
3.7 s in QEMU (was about 95 s for 1.5 MiB). The shell gains text tools
(diff -u, cmp, seq, tr, base64, xxd and others) and file tools (find,
du, tree, basename, dirname, realpath), sed with a hand-written POSIX
regex engine, expr, calc, factor, printf, od, strings, cal, column, join
and numfmt, an integer awk, one code path for console and GUI terminal. US-031 partial, phase3_complete=false. First gap for
Lot 156: JavaScript atom collection. /lot155/app.html
(`make qemu-lot155`, CI job lot155-relay-ring-apps2x), host
tests test_lot155_*.c, docs/lot155_plan.md.

### Lot 154 (12 December 2026, base 1769b82, PR 313)

US-031 web compatibility plus shell and GUI archives: garbage
collection inside a running script and string builders for s += x
(first gap of Lot 153), streaming CompressionStream and
DecompressionStream with backpressure, live typed array iterators,
chunked streamed fetch uploads (Transfer-Encoding: chunked, 307/308
refused, abort cuts the body), archive metadata (RTC dates, pax and
GNU tar headers, ZIP64, tar -tvf, unzip -l -v, gzip -l dates) and
tar / unzip member selection, --exclude / -x, -O / -p, tar -r, -d and --delete,
zip -d, gzip -r / -d / -c,
and the file
explorer's [Info] and archive browsing through the shell code.
US-031 partial, phase3_complete=false. The 72-byte guest network
send path is the first gap (Lot 155). /lot154/app.html
(`make qemu-lot154`, CI job lot154-upload-archives-apps2x), host
tests test_lot154_*.c, docs/lot154_plan.md.

### Lot 153 (6 December 2026, base d3c5b30, PR 312)

US-031 web compatibility and JavaScript bundle plus shell and GUI
archives: abort signals in the engine (AbortSignal.any, timeout,
pipeTo signal, WritableStreamDefaultController.signal), ArrayBuffer
detach / transfer / resizable buffers and structuredClone transfer,
byte stream transfers, Request and ReadableStream request bodies
(read then sent), Iterator helpers and live URLSearchParams /
FormData iterators, CompressionStream and DecompressionStream on a
hand-written DEFLATE codec, the shell commands gzip, gunzip, zcat,
tar and zip / unzip, and the file explorer's [Zip] on the same code.
US-031 partial, phase3_complete=false. Garbage collection inside a
long run is the first gap (Lot 154). /lot153/app.html
(`make qemu-lot153`, CI job lot153-gzip-streams-files2x), host
tests test_lot153_*.c, docs/lot153_plan.md.

### Lot 152 (5 December 2026, base 7503e4b, PR 311)

US-031 web compatibility and JavaScript bundle: Intl time zones
with their rule history from 1970 (82 zones, every node offset
change 1970-2037 checked), the generic zone names (shortGeneric,
longGeneric) and ICU's date-time join, public-key SubtleCrypto
(RSASSA-PKCS1-v1_5, RSA-PSS, RSA-OAEP, ECDSA, ECDH, Ed25519,
X25519 with raw, spki, pkcs8 and jwk; hand-written bignum, curve
and DER code), byte streams (BYOB readers, autoAllocateChunkSize,
Blob.stream by part), and the chat and editor windows minimized and
restored from the dock at 2x. US-031 partial,
phase3_complete=false. The stream abort signal is the first gap
(Lot 153). /lot152/app.html
(`make qemu-lot152`, CI job lot152-zones-pubkey-dock2x), host
tests test_lot152_*.c, docs/lot152_plan.md.

### Lot 151 (5 December 2026, base d95afe7, PR 310)

US-031 web compatibility and JavaScript bundle: the outer table
ends at a nested table (the later rows become body content after
the inner table), WHATWG Streams (ReadableStream, WritableStream,
TransformStream, queuing strategies, TextEncoderStream and
TextDecoderStream), Blob.stream and Response.body, a stream as a
Response body, Response.formData and FormData File values,
SubtleCrypto secret-key algorithms (HMAC, AES-GCM/CBC/CTR/KW,
PBKDF2, HKDF, CryptoKey), Intl time zones (about 80 IANA zones,
current rule for every year), the it-IT and pt-BR locales, and the editor window chrome
checked at 2x. US-031 partial, phase3_complete=false.
/web/lot151.html and /lot151/app.html (`make qemu-lot151`, CI
job lot151-table-close-streams-chrome2x), host tests
test_lot151_*.c, docs/lot151_plan.md.

### Lot 150 (4 December 2026, base 96af4a5, PR 309)

US-031 web compatibility and JavaScript bundle: typed arrays
and DataView, TextEncoder/TextDecoder, Intl (five locales, UTC),
MutationObserver, crypto.getRandomValues / randomUUID /
subtle.digest (guest entropy), Blob / File / FileReader and
blob: URLs, Response.blob/arrayBuffer/bytes, the editor window
in the shared chrome check, weak tables compacted in place,
and a table directly inside a table, section or row laid out
after the outer table (no more "table child refused"). US-031
partial, phase3_complete=false. /web/lot150.html and
/lot150/app.html (`make qemu-lot150`, CI job
lot150-nested-tables-web-apis), host tests test_lot150_*.c,
docs/lot150_plan.md.

### Lot 149 (2 December 2026, base 20f26ef, PR not opened)

CSS-wide keywords on text-align-last, text-justify,
list-style-position, white-space-collapse, text-wrap
(and text-wrap-mode), and line-clamp (and
-webkit-line-clamp), in WE_WIDE3. line-clamp is not
inherited. The undeclared root default of list-style-type
is disc. US-031 partial, phase3_complete=false.
/web/lot149.html (`make qemu-lot149`, CI job
lot149-engine-css-wide-last-align-clamp), host tests
test_lot149_engine.c, docs/lot149_plan.md.

### Lot 148 (1 December 2026, base 9d2ec90, PR not opened)

CSS-wide keywords on word-break, tab-size, list-style-type,
font-variant (and font-variant-caps), and overflow-wrap
(word-wrap is an alias), in a third computed mask (WE_WIDE3).
These properties are inherited. A silent table-under-tbody
diagnostic is also reported. US-031 partial, phase3_complete=false.
/web/lot148.html (`make qemu-lot148`, CI job
lot148-engine-css-wide-keywords), host tests
test_lot148_engine.c, docs/lot148_plan.md.

### Lot 147 (1 December 2026, base be5bdfc, PR not opened)

CSS-wide keywords on logical padding and margin
(padding-block, padding-inline, margin-block, margin-inline)
mapped onto the existing per-side bits, per-side border
longhands (WE_WIDE2 bits 28 to 31), and @media re-evaluation
after we_set_media without a reparse.
/web/lot147.html (`make qemu-lot147`, CI job
lot147-engine-css-wide-logical-media), host tests
test_lot147_engine.c, docs/lot147_plan.md.

### Lot 146 (1 December 2026, base 399b58f, PR 305 merged be5bdfc)

CSS-wide keywords on the physical padding and margin
longhands (one WE_WIDE2 bit per side, bits 17 to 24),
user-select, text-overflow and hyphens (bits 25 to 27).
/web/lot146.html (`make qemu-lot146`, CI job
lot146-engine-css-wide-perside), host tests
test_lot146_engine.c, docs/lot146_plan.md.

### Lot 145 (1 December 2026, base 5b763ad, PR 304 merged 399b58f)

CSS-wide keywords on vertical-align, pointer-events,
overflow-x and overflow-y (WE_WIDE2 bits 13 to 16), and
INITRD_FILE_MAX raised from 168 to 192 so the after-make-all
count keeps 8 spare. /web/lot145.html (`make qemu-lot145`,
CI job lot145-engine-css-wide-more), host tests
test_lot145_engine.c, docs/lot145_plan.md.

### Lot 144 (30 November 2026, base 0a70ff8, PR 303 merged 5b763ad)

CSS-wide keywords on text-transform (WE_WIDE2 bit 12).
/web/lot144.html (`make qemu-lot144`, CI job
lot144-engine-css-wide-text-transform), host tests
test_lot144_engine.c, docs/lot144_plan.md.

### Lot 143 (30 November 2026, base d2484c0, PR 302)

CSS-wide keywords on overflow (WE_WIDE2 bit 11). /web/lot143.html
(`make qemu-lot143`, CI job lot143-engine-css-wide-overflow), host
tests test_lot143_engine.c, docs/lot143_plan.md.

### Lot 142 (30 November 2026, base 7eccba8, PR 301)

CSS-wide keywords on clear (WE_WIDE2 bit 10). /web/lot142.html
(`make qemu-lot142`, CI job lot142-engine-css-wide-clear), host
tests test_lot142_engine.c, docs/lot142_plan.md.

### Lot 141 (30 November 2026, base f04f431, PR 300)

CSS-wide keywords on word-spacing and text-indent (WE_WIDE2 bits
8 and 9). /web/lot141.html (`make qemu-lot141`, CI job
lot141-engine-css-wide-space), host tests test_lot141_engine.c,
docs/lot141_plan.md.

### Lot 140 (29 November 2026, base 66a4974, PR not opened)

CSS-wide keywords on position and z-index (WE_WIDE2 bits 6 and 7).
/web/lot140.html (`make qemu-lot140`, CI job
lot140-engine-css-wide-pos), host tests test_lot140_engine.c,
docs/lot140_plan.md.

### Lot 139 (29 November 2026, base 5939124, PR not opened)

US-031 partial, phase3_complete=false. inherit, initial, unset, revert
and revert-layer work on font-size, line-height and letter-spacing
(the typography properties still off the map after lot 138). The
increment uses bits 3..5 of the existing second mask. QEMU page
/web/lot139.html (`make qemu-lot139`, CI job
lot139-engine-css-wide-type), host tests test_lot139_engine.c,
docs/lot139_plan.md.

### Lot 138 (29 November 2026, base 30067be, PR 297 merged 5939124)

US-031 partial, phase3_complete=false. inherit, initial, unset, revert
and revert-layer work on outline, opacity and text-decoration (the
visual properties still off the map after lot 137). The uint32 wide
map is full; a second mask holds the new groups. QEMU page
/web/lot138.html (`make qemu-lot138`, CI job
lot138-engine-css-wide-visual), host tests test_lot138_engine.c,
docs/lot138_plan.md.

### Lot 137 (29 November 2026, base 869032e, PR 296 merged 30067be)

US-031 partial, phase3_complete=false. inherit, initial, unset, revert
and revert-layer work on padding, border, background-color, font-weight,
text-align, display, float, visibility and white-space (the remaining
properties after lots 129, 134 and 135). QEMU page /web/lot137.html
(`make qemu-lot137`, CI job lot137-engine-css-wide-rest), host tests
test_lot137_engine.c, docs/lot137_plan.md.

### Lot 136 (29 November 2026, base 10a6295, PR 295 merged 869032e)

US-031 partial, phase3_complete=false. HTML foster parenting of
non-table-element strays of a table, section or row: the content is
moved in the box tree to immediately before the nearest HTML table.
A form around a row keeps the row; a table in a table stays refused.
QEMU page /web/lot136.html (`make qemu-lot136`, CI job
lot136-engine-foster-parent), host tests test_lot136_engine.c,
docs/lot136_plan.md; converted host tests
test_l133_foster_content_is_parented and
test_l132_only_what_came_through_contents (stricter, never weakened).

### Lot 135 (28 November 2026, base c99b439, PR 294 merged 10a6295)

US-031 partial, phase3_complete=false. inherit, initial, unset, revert and
revert-layer work on color and on margin (ignored before, except that
margin:revert became 0). revert takes the user-agent origin; revert-layer
uses the Lot 134 snapshots. QEMU page /web/lot135.html (`make qemu-lot135`,
CI job lot135-engine-color-margin), host tests test_lot135_engine.c,
docs/lot135_plan.md; no page converted, no host test converted.

### Lot 134 (28 November 2026, base 3d8829d, PR 293 merged c99b439)

US-031 partial, phase3_complete=false. `revert-layer` works on the 26
layout properties of Lot 129 (refused or dropped before): it rolls the
cascade back layer by layer (CSS Cascade 5), important declarations and the
style attribute included. QEMU page /web/lot134.html (`make qemu-lot134`, CI
job lot134-engine-revert-layer), host tests test_lot134_engine.c,
docs/lot134_plan.md; no page converted, two host tests converted (lot121,
lot129).

### Lot 133 (28 November 2026, base 45b331d, PR not opened)

US-031 partial, phase3_complete=false. Stray children of a plain table,
section or row (refused before, their content vanished) are wrapped in
anonymous rows and cells; content an HTML parser would foster parent stays
refused. A white space only text before the closing tag of an inline box is
a space again. QEMU page /web/lot133.html (`make qemu-lot133`, CI job
lot133-engine-table-strays), host tests test_lot133_engine.c,
docs/lot133_plan.md; no page converted, one host test converted (lot132).

### Lot 132 (28 November 2026, base 845be6c, PR not opened)

US-031 partial, phase3_complete=false. `display: contents` on a tr, td or th
(cells and content were refused before): anonymous rows and cells are built
for what the contents element hands over, at the end of splice_contents,
dropped by the next pass. QEMU page /web/lot132.html (`make qemu-lot132`, CI
job lot132-engine-table-contents), host tests test_lot132_engine.c,
docs/lot132_plan.md; no page converted, no host test converted.

### Lot 131 (28 November 2026, base 0b15d23, PR not opened)

US-031 partial, phase3_complete=false. `display: contents` (refused
before): the element makes no box and its children belong to its
parent; splice at the end of we_style, DOM links restored by the next
pass. QEMU page /web/lot131.html (`make qemu-lot131`, CI job
lot131-engine-display-contents), host tests test_lot131_engine.c,
docs/lot131_plan.md; no page converted, no host test converted.

### Lot 130 (27 November 2026, base 209af85, PR not opened)

US-031 partial, phase3_complete=false. A style pass after the first
(container query settling, viewport-unit re-style, we_style called
again) starts from the full initial style: 52 fields only a declaration
wrote kept an earlier pass's value. scroll_paint_x no longer divides by
zero for an img with padding wider than itself. QEMU page
/web/lot130.html (`make qemu-lot130`, CI job
lot130-engine-restyle-initial-style), host tests test_lot130_engine.c,
docs/lot130_plan.md; no page converted, no host test converted.

### Lot 129 (27 November 2026, base d644827, PR not opened)

US-031 partial, phase3_complete=false. The CSS-wide keywords inherit,
initial, unset and revert apply on the flex, order, alignment, gap and
box sizing properties (27 properties, refused or ignored before).
QEMU page /web/lot129.html (`make qemu-lot129`, CI job
lot129-engine-css-wide-keywords), host tests test_lot129_engine.c,
docs/lot129_plan.md; no page converted, one host test converted
(lot121).

### Lot 128 (26 November 2026, base 7355829, PR not opened)

US-031 partial, phase3_complete=false. flex-grow, flex-shrink and the
flex shorthand take fractional factors (hundredths), and a line whose
unfrozen factors sum below 1 uses only that fraction of its free space
or overflow (CSS Flexbox 9.7 step 4b). QEMU page /web/lot128.html
(`make qemu-lot128`, CI job lot128-engine-fractional-flex), host tests
test_lot128_engine.c, docs/lot128_plan.md; no page converted, three
host tests converted (lot52, lot53, lot121).

### Lot 127 (26 November 2026, base fdde1fb, PR not opened)

US-031 partial, phase3_complete=false. Column flex items that do not
stretch and grid items that do not fill their area take fit-content
(capped by the space, not the full width under start nor an uncapped
max-content), column items are measured at that width (their own width
and max-width too), wrapping columns size their lines from their items, and
self-start / self-end / left / right are parsed and resolved per axis
and direction. QEMU page /web/lot127.html (`make qemu-lot127`, CI job
lot127-engine-self-positions), host tests test_lot127_engine.c,
docs/lot127_plan.md; no page converted.

### Lot 126 (26 November 2026, base 3179618, PR not opened)

US-031 partial, phase3_complete=false. safe and unsafe are parsed on the
alignment properties (safe starts an overflowing subject, unsafe aligns
it truly), overflowing flex lines and grid tracks align truly by default,
and grid items stretch by default (not replaced, no aspect ratio). QEMU
page /web/lot126.html (`make qemu-lot126`, CI job
lot126-engine-safe-alignment), host tests test_lot126_engine.c,
docs/lot126_plan.md; pages lot52, lot62, lot82 converted by markup.

### Lot 125 (25 November 2026, base 62de290, PR not opened)

US-031 partial, phase3_complete=false. Flex items larger than their line
and overflowing lines take true alignment (center overflows both sides,
end the start side), start / end follow the writing mode apart from
flex-start / flex-end (row-reverse, column-reverse, wrap-reverse), and
grid align-content normal stretches the auto rows, so a grid stretched as
a flex item gives its children's percentages the stretched row. QEMU page
/web/lot125.html (`make qemu-lot125`, CI job lot125-engine-true-alignment),
host tests test_lot125_engine.c, docs/lot125_plan.md.

### Lot 124 (25 November 2026, base af6e831, PR not opened)

US-031 partial, phase3_complete=false. align-content normal stretches
the lines of wrapping flex containers (a row with a definite height, a
column), wrap-reverse places the items of a line from its far edge, and
place-items / place-content accept normal. A stretched item's height was
already definite for its children's percentages (pinned). QEMU page
/web/lot124.html (`make qemu-lot124`, CI job lot124-engine-flex-lines),
host tests test_lot124_engine.c, docs/lot124_plan.md.

### Lot 123 (24 November 2026, base 2f6c517, PR not opened)

US-031 partial, phase3_complete=false. Every flex row takes the flex
algorithm: plain rows lost their equal slots (content bases, default
shrink, automatic minimum), and items stretch to their line by
default (align-items normal; an indefinite percentage height counts as
auto; the items of wrapping columns too); a single line is as large as a
definite container cross size. normal is accepted on the container alignment properties. QEMU
page /web/lot123.html (`make qemu-lot123`, CI job
lot123-engine-plain-rows), host tests test_lot123_engine.c,
docs/lot123_plan.md.

### Lot 122 (24 November 2026, base a1c5f9c, PR not opened)

US-031 partial, phase3_complete=false. Rows on the flex algorithm give
auto bases their max-content width (an auto item was laid out 0 wide
next to a flex-basis item), shrink every item by the default factor 1,
and keep row items with min-width auto at their min-content width
(automatic minimum size). Plain rows keep their equal slots. QEMU page
/web/lot122.html (`make qemu-lot122`, CI job lot122-engine-rows), host
tests test_lot122_engine.c, docs/lot122_plan.md.

### Lot 121 (24 November 2026, base 8056dbe, PR not opened)

US-031 partial, phase3_complete=false. The engine reads the flex
shorthand and flex-flow, gives column flex items their automatic minimum
size (content height) and lays every column container out with the flex
algorithm (definite and percentage heights, auto bases from content,
default shrink), and accepts min-height auto and max-height none. The
guest page pipeline hands the style sheet's custom properties to the
engine. QEMU page /web/lot121.html (`make qemu-lot121`, CI job
lot121-engine-flex), host tests test_lot121_engine.c, docs/lot121_plan.md.

### Lot 120 (23 November 2026, base bf47b2a, PR not opened)

US-031 partial, phase3_complete=false. The engine lays the root box out
in the initial containing block: html percentage heights resolve against
the viewport height, absolute boxes without a positioned ancestor are
placed in the viewport, and the root's background color (else its
body's) paints the canvas. @container reads style queries (style(--x:
v), style(--x), not/and/or, names, mixed with size features) on the
container's custom properties. Angle units are read on the hue channel
only (rgb(10deg 20 30) is refused). A QEMU page (`make qemu-lot120`, CI
job lot120-engine-root) checks it with web-inspect. First gaps for Lot
121: background images on the canvas, overflow propagation to the
viewport, flex growth in a definite column (docs/lot120_plan.md).

### Lot 119 (22 November 2026, base de44f7d, PR not opened)

US-031 partial, phase3_complete=false. The engine evaluates container
queries: @container with names and the size features (width, height,
inline-size, block-size, aspect-ratio, orientation) against the nearest
query container, container-type, container-name and container, size and
inline-size containment, and the cqw/cqh/cqi/cqb/cqmin/cqmax units; the
layout styles the document again while container sizes change (at most
three passes). rgb(), hsl() and hwb() read relative colors (from <color>
with the channel keywords in math). A QEMU page (`make qemu-lot119`, CI
job lot119-engine-cq) checks it with web-inspect. First gaps for Lot
120: style() queries, vertical container axes, root html margins
(docs/lot119_plan.md).

### Lot 118 (22 November 2026, base 0f909e9, PR not opened)

US-031 partial, phase3_complete=false. The engine evaluates CSS Values 4
math in thousandths (one core for every consumer: the functions round,
mod, rem, abs, sign, pow, sqrt, hypot, log, exp and the trigonometry,
the constants, typed arithmetic, scientific notation), reads the viewport
units, takes math in numbers, angles, whole-px lengths, transforms and
color channels, parses hwb() and the modern color forms, and registers
custom properties with @property. A QEMU page (`make qemu-lot118`, CI job
lot118-engine-math) checks it with web-inspect. First gap for Lot 119:
container queries and the cq* units (docs/lot118_plan.md).

### Lot 117 (22 November 2026, base 6aeb9b5, PR not opened)

US-031 partial, phase3_complete=false. The engine reads font-relative
lengths as CSS does: em of the element's own font (was 10 px), rem, ex,
ch, cap, ic, lh and rlh, in every length it reads, in its math, in
font-size (against the parent) and in line-height; font sizes keep
hundredths of a px, so number line heights follow fractional fonts and
the reader passes them as numbers; line-height reads math; line-clamp
ends at the carried sum of fractional lines. A QEMU page (`make
qemu-lot117`, CI job lot117-engine-units) checks it with web-inspect.
First gap for Lot 118: viewport units in the engine (docs/lot117_plan.md).

### Lot 116 (21 November 2026, base 326cd7e, PR not opened)

US-031 partial, phase3_complete=false. The engine reads line-height as
CSS does (a number inherited as a number and multiplied by each
element's font, px with hundredths carried from line to line, em and %,
1..400 px) and the reader passes it that way; the engine's math bounds
are 32 nodes, 8 deep and 8 arguments (the reader mirrors them); var()
invalid at computed-value time is unset for the box lengths, overflow,
timelines and animation lists; the body's percentage width is of the
viewport less html's margins and padding; cap, ic and the root font
units are read against the engine's font. A QEMU page (`make
qemu-lot116`, CI job lot116-engine-lh) checks it. The work started as a
"lot 113" on 2268ae3 and was moved onto the Lot 115 base. First gap for
Lot 117: see docs/lot116_plan.md.

### Lot 115 (18 November 2026, PR 273 in progress)

US-031 partial, phase3_complete=false. The layout values page scripts
read now come from the engine the GUI paints with (webeng.c) for the
first 150 nodes of the page, instead of the Lot 114 block model. A QEMU
page (`make qemu-lot115`, CI job lot115-js-layout) checks it. The
JavaScript subset gains Symbol, the iterator protocol, class private
members and static blocks, UTF-16 string indexes, and an arena
collector (mark and sweep between runs) for the REPL and live pages,
with WeakMap, WeakSet, WeakRef and FinalizationRegistry on top of it,
Reflect, Proxy, async generators and for await. Fifteen real-page fixtures log in the guest what jsdom logs for them
(test_lot115_compat.c), and window titles and desktop labels stay clear
of the title buttons and the screen edge at every text scale
(test_lot115_chrome.c).
First gap
for Lot 116: more of the page laid out by the engine. See
docs/lot115_plan.md.

### Lot 114 (18 November 2026, PR 272 merged)

US-031 partial, phase3_complete=false. The JavaScript subset gains
generators, async/await and Promise (REPL and pages). With `web-js on`
(off by default) pages run external scripts through the guest fetch
path, scripts inserted by scripts, on* attributes, fetch() and
XMLHttpRequest on their own origin, get approximate layout values and the web APIs URL,
URLSearchParams, FormData, localStorage/sessionStorage (in the shell
process), AbortController, DOMException, history (pushState,
popstate) and structuredClone.
The page realm stays alive after load: clicks, keys, input, focus and
submit from the console, the GUI input line, GUI clicks on marked
elements, unused GUI keys and the reader's own form controls (GUI and
console) reach the scripts through one shared path, and the rewritten
page goes through the unchanged sanitizer. The host
coverage CI job is back under 15 minutes (parallel test runner, gcov
pool, platform boot in its own job). A QEMU page (`make qemu-lot114`,
CI job lot114-js-page) checks it. First gap for Lot 115: layout values
from the renderer instead of the block model. See docs/lot114_plan.md.

### Lot 113 (17 November 2026, PR 270 merged)

US-031 partial, phase3_complete=false. A bounded JavaScript subset runs
in Ring 3 in the shell: software binary64 numbers, a parser and
tree-walking interpreter on a private stack, the common built-ins,
regular expressions, JSON, Map/Set and a fixed-clock Date. `js CODE` is
a REPL (console and GUI, one code path). With `web-js on` (off by
default) the inline scripts of a fetched HTML page run against a bounded
DOM (selectors, events, document.write, DOMContentLoaded/load, timers on
a virtual clock) before the reader and the sanitizer, which still drops
every script. External scripts, fetch/XHR, layout values, events after
load, generators, async/Promise, Symbol and eval are not done. A QEMU
page (`make qemu-lot113`, CI job lot113-js-subset) checks it.
US-068/073, US-076, US-080 and US-081 stay partial. US-078 and US-097
stay simule. See docs/lot113_plan.md.

### Lot 112 (17 November 2026, base 48709b8, PR 269 merged)

US-031 partial, phase3_complete=false. The reader passes line-height to
the engine (whole px within its bounds, or normal); line-height takes
math functions with percentages or numbers, rlh, all, revert and
revert-layer; mixed min()/max() drop the arguments another one covers;
var() in opacity, color and background-color keyframes is the animated
element's; var() invalid at computed-value time is unset for opacity and
line-height. webeng.c unchanged. A QEMU page (`make qemu-lot112`, CI job
lot112-reader-lh) checks it. US-068/073, US-076, US-080 and US-081 stay
partial. US-078 and US-097 stay simule. A second commit adds ex and ch
of the engine's actual font, ex/ch/lh/rlh in font-size, var() in
registered properties' keyframes, var() invalid at computed-value time
unset for every property kind, and the body's percentage width against
an html width left auto (no engine, kernel or ABI change). See
docs/lot112_plan.md.

### Lot 111 (16 November 2026, base f9668e2, PR 268 merged)

US-031 partial, phase3_complete=false. The reader reads line-height and
takes lh against it; relative colours carry the origin's missing
components; mixed min()/max()/clamp() nest and take part in sums and
products (within the engine's math bounds); the body's percentages are
resolved against an html size given as an expression, widths included;
scroll-padding math percentages are of the scrollport; opacity takes
calc(), var(), all, revert and revert-layer. A QEMU page
(`make qemu-lot111`, CI job lot111-reader-box) checks it. US-068/073,
US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule.
See docs/lot111_plan.md.

### Lot 110 (16 November 2026, base 46704f5, PR 267 merged)

US-031 partial, phase3_complete=false. The body is a box scroller of its
own when html's overflow is not visible (CSS Overflow 3): its timelines
run on its own scroll state and its percentage heights are of html's
height; the engine keeps the body's offset across a relayout. Opacity is
read, inherited, animated by keyframes and transitioned from
@starting-style. A QEMU page (`make qemu-lot110`, CI job
lot110-reader-body) checks it. US-068/073, US-076, US-080 and US-081
stay partial. US-078 and US-097 stay simule. See docs/lot110_plan.md.

### Lot 109 (16 November 2026, base bbe75f5, PR 266 merged)

US-031 partial, phase3_complete=false. Box scroller lengths take ex, ch
and lh and a percentage inside calc()/min()/max()/clamp() (resolved by
the engine against the containing block); heights in px go up to 16000;
relative colours cover lab(), lch(), hwb() and color(), and an origin
outside the sRGB gamut keeps its unclamped channels. A QEMU page
(`make qemu-lot109`, CI job lot109-reader-box) checks it. US-068/073,
US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule.
See docs/lot109_plan.md.

### Lot 108 (16 November 2026, base ae7df5a, PR 265 merged)

US-031 partial, phase3_complete=false. Box scrollers scroll along x too
(overflow-x auto or scroll, a bar and web-bscroll along x, width,
max-width and min-height passed by the reader); scroll and view timelines
run on the inline axis of a box scroller; relative colour syntax (rgb(),
hsl(), oklab(), oklch() from an origin colour). A QEMU page
(`make qemu-lot108`, CI job lot108-reader-x) checks it. US-068/073,
US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule.
See docs/lot108_plan.md.

### Lot 107 (15 November 2026, base 1ba29cf, PR 264 merged)

US-031 partial, phase3_complete=false. Box scrollers take heights in
percentages, font and viewport units and math functions, and max-height;
scroll-padding gives the auto insets of view timelines; the reader view
writes the body's own style (the GUI sections take a body tag with a
style); legacy colour interpolation past the ends
follows CSS Color 4 12.3. A QEMU page (`make qemu-lot107`, CI job
lot107-reader-box) checks it. US-068/073, US-076, US-080 and US-081 stay
partial. US-078 and US-097 stay simule. See docs/lot107_plan.md.

### Lot 106 (15 November 2026, base 419085f, PR 263 merged)

US-031 partial, phase3_complete=false. Keyframes and transitions of
colours are interpolated in Oklab unless both colours are legacy sRGB
forms (CSS Color 4 12.1), with the alpha sum past the ends as CSS Color
4 12.3 gives it. The layout hands the body box back in its own record,
so body is a view timeline subject; html's view timeline is inactive. A
QEMU page (`make qemu-lot106`, CI job lot106-reader-body) checks it.
US-068/073, US-076, US-080 and US-081 stay partial. US-078 and US-097
stay simule. See docs/lot106_plan.md.

### Lot 105 (15 November 2026, base da0e8fc, PR 262 merged)

US-031 partial, phase3_complete=false. The reader reads overflow and
height, finds scroll containers, and runs scroll(nearest), scroll(self),
named scroll timelines and view() subjects against box scrollers from
their own scroll state in the layout geometry; such a box is passed on
to the engine and kept as a div. "web-css scroll gui" uses the GUI
scroll offset, and the GUI styles the page again after scrolling
(web-scroll, web-bscroll, arrow keys, box scrollbar clicks). A QEMU page
(`make qemu-lot105`, CI job lot105-reader-scroll) checks it. US-068/073,
US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule.
See docs/lot105_plan.md.

### Lot 104 (15 November 2026, base 67c8f67, PR 261 merged)

US-031 partial, phase3_complete=false. The layout hands a bounded box
geometry record back to the reader (two passes, layout results
unchanged), so view() and named view timelines run against the root
scroller with view-timeline-inset, the named ranges cover, contain,
entry, exit, entry-crossing and exit-crossing, and absolute lengths in
animation-range. A QEMU page (`make qemu-lot104`, CI job
lot104-reader-view) checks the reader at three scroll positions.
US-068/073, US-076, US-080 and US-081 stay partial. US-078 and US-097
stay simule. See docs/lot104_plan.md.

### Lot 103 (15 November 2026, base aaca718, PR 260 merged)

US-031 partial, phase3_complete=false. The reader gamut-maps colours
outside sRGB (CSS Color 4 OKLCh chroma reduction) instead of clipping
them, mixes colours in every CSS Color 5 interpolation space with the
four hue methods and powerless hues, and carries missing components by
analogous sets. View timelines stay inactive (no layout geometry in the
reader). A QEMU page (`make qemu-lot103`, CI job lot103-reader-gamut)
checks the mapped and mixed colours. US-068/073, US-076, US-080 and
US-081 stay partial. US-078 and US-097 stay simule. See
docs/lot103_plan.md.

### Lot 102 (15 November 2026, base 440a644, PR 259 merged)

US-031 partial, phase3_complete=false. The reader takes none
components in every colour function and carries missing components in
color-mix() and colour animations, runs animations on scroll() (view()
stays inactive), maps part of the scroll range with animation-range,
and honours timeline-scope in the named timeline lookup. A QEMU page
(`make qemu-lot102`, CI job lot102-reader-ranges) checks the reader at
three scroll positions. US-068/073, US-076, US-080 and US-081 stay
partial. US-078 and US-097 stay simule. See docs/lot102_plan.md.

### Lot 101 (14 November 2026, base 9dd02b6, PR 258 merged)

US-031 partial, phase3_complete=false. The reader paints lab(), lch(),
oklab(), oklch() and color() in nine colour spaces (clipped to sRGB)
and currentcolor in color, background-color and the background
shorthand. The scroll-timeline and view-timeline properties are taken,
and an animation named on the scroll timeline of the root element runs
at the reader scroll position (web-css scroll N). A QEMU page (`make
qemu-lot101`, CI job lot101-reader-spaces) checks the reader at three
scroll positions. US-068/073, US-076, US-080 and US-081 stay partial.
US-078 and US-097 stay simule. See docs/lot101_plan.md.

### Lot 100 (14 November 2026, base 0c1b716, PR 257 merged)

US-031 partial, phase3_complete=false. The reader paints every CSS
Color 4 named colour, hwb() and color-mix(in srgb, ...), and colours
with an alpha (rgba(), hsla(), #rgba, #rrggbbaa, hwb() and color-mix()
with an alpha), written #rrggbbaa for the engine to composite; rgb()
takes the CSS Color 4 grammar. @keyframes and transitions from
@starting-style animate the reader's own color and background-color at
the reader clock. A QEMU page (`make qemu-lot100`, CI job
lot100-reader-colors) checks the reader at two clock values.
US-068/073, US-076, US-080 and US-081 stay partial. US-078 and US-097
stay simule. See docs/lot100_plan.md.

### Lot 99 (14 November 2026, base c3f691d, PR 256 merged)

US-031 partial, phase3_complete=false. The reader paints opaque hsl()
and hsla() colours (color, background-color, the background shorthand,
var() values) with hues in deg, grad, rad or turn; accumulate is told
apart from add on transforms (add concatenates transform lists,
accumulate sums matching functions); the 0% and 100% keyframes a rule
leaves out take the element's own value composed with the animation's
composition (CSS Animations 2); animation-timeline is read, cascaded
(reset by the shorthand), coordinated and stored, and an animation
without an auto timeline is idle. A QEMU page (`make qemu-lot99`, CI
job lot99-reader-composition) checks the reader at two clock values.
US-068/073, US-076, US-080 and US-081 stay partial. US-078 and US-097
stay simule. See docs/lot99_plan.md.

### Lot 98 (14 November 2026, base bec0eba, PR 255 head)

US-031 partial, phase3_complete=false. The reader reads the animation and
transition longhands (cascaded one by one with the shorthands, lists
coordinated), animation-composition (add and accumulate put keyframe
values on the value below, per animation or per keyframe), @keyframes
inside @scope, interpolates hsl() colours in sRGB (Lot 97 switched them
at 50%) and takes ex as 5/16 em and ch as 1/2 em from the 8x8 font the
engine draws (Lot 97: half an em). A QEMU page (`make qemu-lot98`, CI job
lot98-reader-longhands) checks the reader at two clock values.
US-068/073, US-076, US-080 and US-081 stay partial. US-078 and US-097
stay simule. See docs/lot98_plan.md.

### Lot 97 (14 November 2026, base aa74fac, PR 254 merged)

US-031 partial, phase3_complete=false. The reader computes em, rem, ex
and ch in registered values with the element's font size and animates
registered custom properties with @keyframes, the animation and
transition shorthands and @starting-style at a reader clock set by
"web-css time N" (interpolated numbers, lengths, mixes, angles, lists and
colours; other values discrete). The engine paints a period of 0 in its
average colour, gradients along an axis per pixel run and vertical-rl
cells from the physical left, with a repeating radial centre mirrored
(no longer refused). A QEMU page (`make qemu-lot97`, CI job
lot97-reader-engine) checks the painted rectangles and the reader at two
clock values. US-068/073, US-076, US-080 and US-081 stay partial. US-078
and US-097 stay simule. See docs/lot97_plan.md.

### Lot 96 (14 November 2026, base fc0fdc9, PR 253 head)

US-031 partial, phase3_complete=false. The engine keeps gradient angles
in 1/100 degree and paints repeating-linear, repeating-radial and
repeating-conic gradients in at most 32 flat cells per box. The reader
passes repeating gradients on (a period of 0 is refused), writes radians
in 1/100 degree, reads a conic "from" in radians and checks the
gradients of a registered <image>. A QEMU page (`make qemu-lot96`, CI job
lot96-engine) checks the painted cells and the reader. Transitions and
animations of registered properties and em/rem/ex/ch are left for lot
97. US-068/073, US-076, US-080 and US-081 stay partial. US-078 and
US-097 stay simule. See docs/lot96_plan.md.

### Lot 95 (14 November 2026, base 3173f47, Lot 94 head)

US-031 partial, phase3_complete=false. The reader's @property takes 8
alternatives, 31-byte names, 127-byte values and 16 registrations, and
the types <url>, <image>, <resolution>, <transform-function>,
<transform-list> and <string>. Registered values are computed for plain
dimensions, lists, length-percentage mixes in calc(), viewport units and
transform arguments. A QEMU page (`make qemu-lot95`, CI job lot95-reader)
checks the limits and computed values in the reader. Fractional degrees
and repeating gradients are left for lot 96. US-068/073, US-076, US-080
and US-081 stay partial. US-078 and US-097 stay simule. See
docs/lot95_plan.md.

### Lot 94 (13 November 2026, base 8bc8ef5, Lot 93 head)

US-031 partial, phase3_complete=false. The engine paints linear
gradients at any angle and to a corner, and conic gradients, in at most
32 flat cells per box (integer trigonometry, no libgcc helper); quarter
turns keep their bands. The reader passes any deg, turn or grad angle,
writes radians as whole degrees and reads corners and conic-gradient().
A QEMU page (`make qemu-lot94`, CI job lot94-reader) checks 94 painted
rectangles against an independent model and the reader page. US-068/073,
US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule.
See docs/lot94_plan.md.

### Lot 93 (13 November 2026, base ebb64fc, Lot 92 head)

US-031 partial, phase3_complete=false. The reader simplifies sin(),
cos(), tan(), asin(), acos(), atan() and atan2(), types and simplifies
pow(), sqrt(), hypot(), log() and exp(), and reads the constants e and pi
(infinity and nan typed and kept), in 62-bit fixed point without libm,
rounded to 1/10000. Registered values that use them are computed, so
atan2(1, 0) reaches a gradient as 90deg and hypot(30px, 40px) a radial
radius as 50px. A QEMU page (`make qemu-lot93`, CI job lot93-reader)
checks them. The engine is unchanged (quarter turns only). US-068/073,
US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule.
See docs/lot93_plan.md.

### Lot 92 (13 November 2026, base 4def6ce, Lot 91 head)

US-031 partial, phase3_complete=false. The reader types and simplifies
abs(), sign(), round(), mod() and rem(), types the trigonometric
functions, and computes registered numeric values that are one math
function (in px, deg, s, numbers or percentages, 1/10000 steps), so a
registered calc() reaches a radial radius or a gradient angle as a plain
value. linear-gradient angles in radians within half a degree of a
quarter turn are written as whole degrees. A QEMU page (`make
qemu-lot92`, CI job lot92-reader) checks both. US-068/073, US-076,
US-080 and US-081 stay partial. US-078 and US-097 stay simule. See
docs/lot92_plan.md.

### Lot 91 (12 November 2026, base 0576849, Lot 90 with the text-scale fix)

US-031 partial, phase3_complete=false. The reader passes radial
gradients with explicit radii, gradian angles, background-clip and
background-origin and the box keywords of the background shorthand, all
of which the engine already drew. @property takes syntaxes with
alternatives, lists and keywords, and calc(), min(), max() and clamp()
are type checked. Autofill adds eu, us and au summer time rules to its
time zone and runs the expiry before every offer list. A QEMU page
(`make qemu-lot91`, CI job lot91-reader) sets the guest clock and crosses
local midnight. US-068/073, US-076, US-080 and US-081 stay partial.
US-078 and US-097 stay simule. See docs/lot91_plan.md.

### Lot 90 (12 November 2026, base Lot 89 e051615, PR #247)

US-031 partial, phase3_complete=false. The reader passes background
images, gradients, positions, sizes and repeats and list marker images,
keeps values up to 127 bytes and resolves mixed em/px and rem font sizes
in px. Custom properties are computed where declared and @property is
read. @scope lists hold six selectors and proximity counts 14
generations. Autofill dates each value, expires on its own and knows a
time zone; public suffixes follow the PSL wildcard and exception rules
(360 hand-written entries). The net worker drains the NE2000 ring between
relay ops. The mesh shaping queue has 16 slots and run-time settings.
Title bars follow the chrome scale and a TV without the underscan bit
keeps a 2.5% safe area (US-080 partial, kernel drawing change).
US-068/073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay
simule. See docs/lot90_plan.md.

### Lot 89 (10 November 2026, in progress)

US-031 partial, phase3_complete=false. The reader resolves calc(),
min(), max() and clamp() in its lengths and substitutes var() anywhere
in a value; @scope keeps the root with a second pseudo-class and takes
selector lists. Autofill sites compare internationalised hosts in their
Punycode form, and autofill keys are dated (autofill ages,
autofill forget-older DAYS). The idle desktop reports what its paints
cost per dim level (US-081 partial, battery simulated).
US-068/073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay
simule. See docs/lot89_plan.md.

### Lot 88 (10 November 2026, PR #246 merged)

US-031 partial, phase3_complete=false. Autofill is shared between the
hosts of one site (registrable domain, short hand-written suffix list).
Desktop panels trace each key so the panel QEMU tests wait for it.
The reader stylesheet handles @scope, the all shorthand,
text-transform and white-space, then background-color, list-style,
font-size, text-indent and letter-spacing. A QEMU tablet test clicks the chrome
of every window type at 1x and 1.5x (a resize clamp bug was fixed).
A CEA TV sink sets a safe first-boot scale (US-080 partial, no DDC).
The idle desktop paints within the energy refresh budget and dims
after power-dim seconds (US-081 partial, battery simulated). The ARM
kernel self-tests three more shared sources (US-076 partial).
The mesh shaping queue keeps each peer's order, weights messages
over KV puts and lets peers take turns (US-068/073 partial).
US-068/073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay
simule. See docs/lot88_plan.md.

### Lot 87 (9 November 2026)

US-031 partial, phase3_complete=false. The reader fetches external
stylesheets and one @import level and applies a larger bounded sheet
(cascade layers, revert-layer, revert, initial, inherit and unset).
Script walls are named with a fallback URL. Google, measured again on
2026-11-09, is still the enablejs page (93419 bytes); no JavaScript VM.
Autofill works on the rendered page: click, a drawn list of up to three
values, Down/Up/Esc, Delete forgets the highlighted value. The boot EDID
CEA extension is parsed and reported by display-info (no DDC). A
delay-gradient detector caps the P2P pacer on the probe path. US-068/073,
US-076, US-080 and US-081 stay partial. US-078 and US-097 stay simule. See
docs/lot87_plan.md.

### Lot 86 (9 November 2026)

US-031 partial, phase3_complete=false. Page 5 draws the 16 Vietnamese
double marks and 72 more Latin letters. History, bookmarks, eight tabs,
cookie expiry and persistence, HTTP Age/Vary, a settings panel for scale,
net and search engine, and a reader table. web-fill offers a remembered
value, web-preview builds the GET or POST request, and the reader can
apply a bounded stylesheet. Google, measured again on
2026-11-09, is still the enablejs page (92874 bytes). US-068/073, US-076,
US-080 and US-081 stay partial. US-078 and US-097 stay simule. See
docs/lot86_plan.md.

### Lot 85 (9 November 2026)

US-031 partial, phase3_complete=false. Masonry-rows auto columns follow the
packed column. Border sides are 0..64 px. The reader keeps an article, a
main, or a news/docs class, and a header search form (GET and POST).
web-read prints that text. Wikipedia forms use the API. Google, measured
again on 2026-11-09, still answers with the enablejs page. SYS_DISPLAY_INFO
carries the extra EDID facts from the boot read; DDC is not driven.
US-068/073, US-076, US-080 and US-081 stay partial. US-078 and US-097 stay
simule. See docs/lot85_plan.md.

### Lot 66 (31 October 2026)

US-G23 done: deploy apply/verify, refused apply, rollback and named
restore driven from /release in QEMU; phase 9 done 24 partial 0 (100%).
Phase 5 hardening: P2P cache LRU without duplicate keys, Raft lines kept
on peer down (US-070); a healed partition starts anti-entropy by itself,
proved in `make qemu-p2p` 2c (US-069). US-001 (ATA) and US-064 were
already done (Lots 2, 46). See docs/lot66_plan.md.

### Lot 65 (31 October 2026)

GUI panels cover whole terminal command families (pm-, task-, child-,
p2p-, collab-), checked by a unit test against the shell registry; live
P2P node and collab ledger driven from /mesh and /keys in QEMU
(`make qemu-gui-mesh`). US-G19, US-G20, US-G21, US-G22, US-G24 done;
US-G23 partial. See docs/lot65_plan.md.

### Lot 64 (31 October 2026)

US-031 partial, phase3_complete=false. The same bounded guest engine adds
writing-mode vertical-rl/vertical-lr for block containers (logical layout
mapped to physical space, glyphs stacked upright), direction rtl and the
dir attribute (start/end alignment, logical properties, flex, grid and
table columns from the right, rtl list markers, list padding and
text-indent; no bidi reordering), translucent radial-gradient stops as
disjoint rings, dotted and dashed patterns along rounded corner arcs,
background-image layers (comma lists), background-repeat space and round,
the background shorthand with images, background-position edge offsets
(3/4 values) and -x/-y longhands, list-style-image, background images on
inline boxes, a bounded multi-column layout (column-count/width/gap/fill/
rule, column-span all, forced column breaks) and per-side and logical
borders on boxes (border-<side>-width/style/color, border-inline/block
and their sides, logical corner radii). Kernel, rights and shared ABI
unchanged. No Chromium, WebKit, network loading, JavaScript VM, new font
engine or margin collapsing. US-059/060/063/074 unchanged; US-G19..US-G24
remain partial. Margin collapsing remains absent. Roadmap statuses and the
complete non-done assertion stay unchanged. Subset, remaining gaps, line
counts and measured results: docs/lot64_plan.md.

### Lot 63 (30 October 2026)

US-031 partial, phase3_complete=false. The same bounded guest engine adds
::before/::after boxes with content strings, attr(), counter()/counters()
(counter-reset/increment/set, CSS Lists 3 scoping) and quotes, numeric and
named character references mapped to ASCII, overflow-x/overflow-y with
clip/auto/scroll clipping, the white-space longhands, word-wrap and word-
break keep-all/break-word, radial-gradient explicit sizes and "at
<position>" centres, rotate by any whole degree (deg/grad/rad/turn) and
skew painted as at most 8 row bands per rectangle with nested matrices
composed when no clip separates them, rounded dashed and dotted borders
(solid arcs, patterned straight parts) rounded overflow clips under
transforms, preserved tabs with tab-size and white-space break-spaces,
collapsed table bands per grid line, soft hyphens with hyphens
none/manual, transform matrix() and background-image url() of initrd
images with bounded repeat/position/size. Kernel, rights and shared ABI unchanged. No Chromium, WebKit,
network loading, JavaScript VM, new font engine or margin collapsing.
US-059/060/063/074 unchanged; US-G19..US-G24 remain partial. Margin
collapsing remains absent. Roadmap statuses and the complete non-done
assertion stay unchanged. Subset, remaining gaps, line counts and measured
results: docs/lot63_plan.md.

### Lot 62 (30 October 2026)

US-031 partial, phase3_complete=false. The same bounded guest engine adds
alpha colours (rgb/rgba/hsl/hsla, #rgba, #rrggbbaa, transparent) with
engine-side source-over compositing of translucent paint and opacity
groups (the kernel painter still receives opaque colours), shaded
groove/ridge/inset/outset borders, paint-time transforms (translate,
scale, quarter-turn rotate) about transform-origin, outline and
box-shadow (outer, inset, spread, two-layer blur), text-decoration,
text-transform, text-shadow, text-overflow ellipsis, percentage margins and
paddings against the containing block width (0 in intrinsic sizes),
linear-gradient backgrounds as at most 8 bands, background-clip/origin,
border-radius as row slices, CSS 2.1 appendix E order of block
backgrounds, floats, inline content and positioned boxes, and ol
start/reversed/value/type with alpha and roman markers. A second round
adds rounded overflow clipping, rounded double/3D borders and shadows,
letter-spacing, word-spacing, text-align justify and text-align-last,
radial-gradient rings, and grid-area / padding-box percentage containing
blocks. Kernel, rights and
shared ABI unchanged. No Chromium, WebKit, network loading, JavaScript VM,
new font engine or margin collapsing. US-059/060/063/074 unchanged;
US-G19..US-G24 remain partial. Margin collapsing remains absent.
Roadmap statuses and the complete non-done assertion stay unchanged.
Subset, remaining gaps, line counts and measured results:
docs/lot62_plan.md.

### Lot 61 (30 October 2026)

US-031 partial, phase3_complete=false. The same bounded guest engine adds
last baselines (row flex, grid with row spans), nested flex/grid/table
baseline export through a bounded probe, vertical-align:baseline for table
cells and inline-block, grid line occurrences, named spans and area aliases,
repeat(auto-fill/auto-fit) bounded to 1..8 tracks, a bounded subgrid on both
axes, an explicit viewport with position:fixed, static positions and bounded
GUI scroll, partial glyph clipping from kernel/gfx_font8.h and per-edge collapsed table borders (CSS 2.1 width, style, origin with col/colgroup and the table outer border, half-border content insets), dashed/dotted/double border painting, subgrid own gaps with parent content distribution and shared parent baselines, column flex and rowspan cell baselines, and bounded z-index and opacity stacking contexts with negative z below in-flow content (opacity 0 hides paint; partial opacity paints opaque). Kernel,
rights and shared ABI unchanged. No
Chromium, WebKit, network loading, JavaScript VM, new font engine or margin
collapsing. US-059/060/063/074 unchanged; US-G19..US-G24 remain partial.
Alpha blending, transform and margin collapsing remain absent. Roadmap statuses and the complete non-done
assertion stay unchanged. Subset, remaining gaps, line counts and measured
results: docs/lot61_plan.md.

### Lot 60 (29 October 2026)

US-031 partial, phase3_complete=false. The same bounded guest engine adds
first-baseline alignment for row flex and single-row grid items, plus
named grid lines/aliases and negative explicit-line indices on both axes.
Measurement reuses the existing text formatter; all name/request tables
are caller-owned and fixed. Kernel/rights/shared ABI/shell unchanged.
No Chromium, WebKit, network loading, JavaScript VM or new font engine.
US-059/060/063/074 unchanged; US-G19..US-G24 remain partial. Roadmap statuses
and the complete non-done assertion stay unchanged. Subset, remaining gaps,
line counts and measured results: docs/lot60_plan.md.

### Lot 59 (29 October 2026)

US-031 stays partial, phase3_complete=false. The same bounded guest engine
adds intrinsic width constraints and fit-content(length-percentage),
intrinsic flex bases, anywhere/break-all text breaks, bounded relative
right/bottom and atomic physical/logical insets. One shared measurement,
layout and imgdec path; i386 caller document 554816 bytes under its 1 MiB
cap. Kernel/rights/shared ABI unchanged. No Chromium, WebKit, network
loading, JavaScript VM or new font engine. US-059/060/063/074 unchanged;
US-G19..US-G24 stay partial. Roadmap statuses and complete non-done list
unchanged. Subset, remaining gaps and results: docs/lot59_plan.md.

### Lot 58 (29 October 2026)

US-031 stays partial, phase3_complete=false. The same bounded guest engine
adds typed integer calc/min/max/clamp for dimensions, constraints, flex
bases, gaps and positioned offsets; aspect-ratio; horizontal block/grid
auto margins; horizontal LTR logical dimensions and spacing aliases.
Measure/paint share the grid item width. Local images reuse one imgdec
workspace and its existing ceilings. The caller-owned document has a
compile-time 1 MiB cap (i386 actual 554176 bytes); no heap is added.
Kernel/rights/shared ABI unchanged. No Chromium, WebKit, network loading,
JavaScript VM or new font engine. US-059/060/063/074 unchanged;
US-G19..US-G24 remain partial. Roadmap statuses and the exact complete
non-done list are unchanged. Subset, limits and results: docs/lot58_plan.md.

### Lot 57 (29 October 2026)

US-031 stays partial, phase3_complete=false. The same bounded guest webeng
adds grid minmax/capped intrinsic tracks, mixed repeat groups, dense and
column placement, named areas and implicit track descriptors; explicit
object-fit/position and natural image ratio sizing through the one imgdec;
flex cross-axis auto margins; bounded combinator/attribute/structural CSS
selectors and !important cascade. Kernel/rights/syscall ABI unchanged.
No Chromium, WebKit, network loading, JavaScript VM or new font engine.
US-059/060/063/074 unchanged; US-G19..US-G24 remain partial. Roadmap statuses
and the exact complete non-done id list are unchanged. Detailed subset,
limits and measured results: docs/lot57_plan.md.

### Lot 56 (28 October 2026)

The same guest web engine places absolute boxes, flex reverse, order and
wrap-reverse, main-axis auto margins, table rowspan and two-axis spacing,
pre/pre-wrap/pre-line, clear, line-height, text-indent, inline-block,
table vertical-align and absolute z-index.
US-031 partial, phase3_complete=false. No Chromium, WebKit, JavaScript VM,
network or font loading; kernel/rights and roadmap statuses unchanged.
Details and actual validation: docs/lot56_plan.md.

### Lot 55 (28 October 2026)

Large bounded layout increment in the same guest web engine: intrinsic
sizes/content bases, flex alignment/gaps, grid tracks/placements/spans,
percentage heights/border-box, table colspan, word wrapping, clipping and
visibility/link hits. Shared measurement/paint formatter, one decoder.
US-031 partial, phase3_complete=false. No Chromium, WebKit, JavaScript VM,
network or font loading; kernel/rights and all other statuses unchanged.
Details and actual validation: docs/lot55_plan.md.

### Lot 54 (28 October 2026)

The same guest web engine now sizes flex columns with basis/shrink and
px min/max-height, reusing the row solver. Wrap/grow and bounded cross
widths are tested. No intrinsic sizing, network, JavaScript or font
loading. US-031 partial, phase3_complete=false; all other statuses and
kernel/rights unchanged. Details: docs/lot54_plan.md.

### Lot 53 (28 October 2026)

Bounded row flex-basis/shrink in webeng.c; scaled bases, minimum freezes,
integer remainder and overflow diagnostic. One console/GUI engine, kernel
and rights unchanged. US-031 partial, phase3_complete=false. No Chromium,
WebKit, JavaScript, network or font loading. Other statuses unchanged.
Details: docs/lot53_plan.md.

### Lot 52 (28 October 2026)

US-031 remains **partial**, `phase3_complete=false`. Guest C layout in the
existing webeng: flex wrap/grow, bounded grid rows, floats, tables, local
images through shared imgdec; then min/max widths, bounded relative offsets
and list markers. One shell and one console/GUI path. Kernel and rights
unchanged. No Chromium, WebKit, network loading or JavaScript VM. Image
limits and measured gates: `docs/lot52_plan.md`. Phase 6-9 roadmap statuses
and the complete non-done id list are unchanged. US-059, US-060, US-063,
US-074 and US-G19..US-G24 are not advanced by this lot.

### Lot 51 (28 octobre 2026)
- GUI parity, same shell. `/child`, `/release` and `/keys` are menus in `userspace/osui_parity.c`. US-G22, US-G23 and US-G24 are `partial`. Phase 9 is done 18 partial 6, progress 75%, 69 roadmap entries. `/p2p` stays the pane. deploy-verify with no manifest writes nothing. collab-keys while the node is down prints the shell refusal. No second shell. US-059, US-060, US-063 and US-074 are unchanged. Detail: `docs/lot51_plan.md`.

### Lot 50 (28 octobre 2026)
- GUI parity, same shell. `/pm`, `/proc` and `/mesh` are menus in `userspace/osui_parity.c`. `/p2p` stays the desktop pane. US-G19, US-G20 and US-G21 are `partial`. Phase 9 is done 18 partial 3, progress 85%, 66 roadmap entries. pm-ide stays in the terminal. The mesh panel does not start a node; QEMU checks the shell refusal `p2p down`. Progressive JPEG (`mire-prog.jpg`) is asserted as a successful decode in `qemu-gui-parity`, and the explorer opens `.jpg` through the shared viewer. No second copy of the shell, no JavaScript VM, no native compiler. US-059, US-060, US-063 and US-074 are unchanged. Detail: `docs/lot50_plan.md`.

### Lot 49 (28 octobre 2026, PR #206)
- US-120 `done` (status table, `make roadmap-check`). US-031, US-055 and US-058 stay `partial`: flex/grid in `webeng.c` (no JavaScript), `pm-cross FILE py` beside C99 (no native generator), `pm-assist` still rules. US-059, US-060, US-063, US-074 not changed (local catalogue, local CA with a per-boot seal, lab routing, STUN with a simulated NAT). Progressive JPEG (SOF2) in the shared imgdec; US-G03 stays `done`. `/docs` and `/home` enter the kernel VFS when the desktop starts, so a text boot leaves the overlay empty. Detail: `docs/lot49_plan.md`.

### Suite de Tests
- `make test-all` rejoue la suite de non-regression sur l'arbre courant :
  - **963 tests executes / 963 tests reussis** (0 echec, 0 ignore).
  - 54 modules kernel, 9 modules userspace, 1 performance, 1 robustness. Couverture hote mesuree par `make coverage` : 79.55% de lignes (24434/30716). Pas l'image guest. Pas dans `make test-all`.
- Les compteurs plus anciens de ce fichier (563/563 et autres) decrivent la livraison de leur paragraphe, pas l'arbre courant.
- `make strict-image-check`, `make secrets-check` et `make tree-clean-check` sont les gardes d'image et d'arbre.

### Contrats d'Intégration QEMU OS-UI
- `python3 tests/scripts/test_qemu_osui_runtime.py` : **PASSED** (Contrat Ring 3, origin checking, IPC VFS, MCP invoice).
- `python3 tests/scripts/test_qemu_osui_gui.py` : **PASSED** (Contrat bureau VBE, injection d'événements tablette USB via UHCI QMP, switch console/gui).
- `make gguf-kvm-benchmark-check` : **PASSED** (Protocole de benchmark de latence KVM/GGUF).

---

## 2. Capture d'Écran VBE Desktop (Preuve Visuelle)

La capture d'écran du framebuffer VBE QEMU 1024x768 (`test_logs/qemu-osui-gui-desktop.png`) a été générée et convertie depuis le screendump PPM produit par `test_qemu_osui_gui.py`.

Elle confirme visuellement :
- Le bureau graphique autonome VBE piloté par le guest C (`userspace/osui_runtime.c` & `userspace/osui_gui.c`).
- L'affichage de la fenêtre centrale Mohhdy avec invite de commande et barre de statut.
- La scène IA graphique d'affichage réflexif/action/résultats.
- Les icônes du dock latéral (`Browser-OS`, `Shell`, `Admin`, `Support`, `Statut`, `Fichiers`).
- Le curseur de la tablette USB UHCI positionné dynamiquement.

---

## 3. Descriptif des Prochaines Tranches d'Implémentation (Priorités 1 à 3)

### Piste GUI parity (UX5, 25 octobre 2026) : le terminal dans le bureau

Fait (PR #200) : tas utilisateur (`SYS_HEAP_GROW`, umalloc), editeur sans
plafond de 96 lignes et a la taille de la fenetre, visionneuse PGM/PPM en
pixels, modele de droits des fenetres outils = registre du shell (plus de
liste fixe), panneaux par famille de commandes (/net, /disk, /services,
/logs, /ledger, /ci, /security, /search, /devtools, /notes, /cmd) et
`grep -r`. Etat par famille : `docs/GUI_PARITY.md` ; statuts US-G01 a
US-G17 dans le fichier US maitre et dans `/roadmap.txt` (phase 9).

Fait : fichiers, recherche, fenetre de commande, droits. Partiel : editeur
(lignes de 72 colonnes, sauvegardes de plus de 384 octets refusees par le
magasin overlay), visionneuse (pas de PNG/JPEG), processus, services,
reseau, p2p, stockage, journaux, registre collab, production, securite,
outils web, notes, PromptMessage, IA, parametres. A faire : sessions, mcp,
media, pwa, devsync (seulement via /cmd), grille a la taille de la fenetre
pour toutes les apps (US-G15), ecriture de gros fichiers persistants
(US-G16), panneaux vfs/task/session/mcp/media/grpc (US-G17), formulaires
du registre collab, redemarrage de pilote depuis /services.

Lot 44 (PR #201 de Jules, revue et corrigee) : fichiers overlay jusqu'a
30 Kio (blocs chaines, image v3 dense dans la zone AIOV de 32 Kio, relais
atadriver par morceaux de 4 Kio), panneaux /vfs /sessions /mcp /media
/grpc /pwa /devsync /sysadmin /api, `driver-restart`, formulaires du
registre collab, `grep -r` pagine. US-G16 et US-G17 passent a partiel ;
US-G15 reste a faire. Non fait : lignes de plus de 72 colonnes, fichiers
de 64 Kio, BMP/PNG, presse-papiers de plus de 4 Kio, capture des
programmes lances, Raft avec partition, acceleration HTTPS, ports TCP.
Etat par point : `docs/lot44_plan.md`.

Lot 45 (branche `cursor/lot45`) : les corrections de la revue du lot 44
sont remises (le dernier commit de Jules dans #201, 0f82add, les avait
annulees, dont l'image overlay de 241 Ko qui pouvait ecraser FAT16) ;
`/help` du chat ouvre la fenetre Aide (programmes slash tires de la table
de dispatch, aide du terminal) ; toutes les fenetres outils et
l'explorateur suivent la grille de leur fenetre (US-G15) ; lignes de
l'editeur jusqu'a 256 colonnes avec defilement horizontal ; decodeurs
partages BMP 24/32 et PNG (profondeur 8, sans entrelacement, inflate
borne) pour la visionneuse (zoom, ajuster, deplacer) et `img-info` ;
presse-papiers de 64 Kio ; `grep -r` et /search lisent les fichiers
entiers jusqu'a 1 Mio via le tas du shell ; preuves QEMU du formulaire
d'offre du registre, de /grpc, /devsync et du respawn supervise de
pcidriver. Non fait : JPEG, sortie des programmes lances, US-001, Raft
avec partition, ports TCP, fichiers overlay de plus de 30 Kio. Etat par
point : `docs/lot45_plan.md`.

Lot 46 PR A (branche `lot46-a-gui-parity`) : la sortie des programmes
lances depuis une fenetre (spawn, exec) est capturee par le noyau
(`SYS_OUT_CAPTURE`, 16 Kio et 16 taches par execution, seulement les
descendants du shell, droits du noyau inchanges) et affichee dans la
fenetre avec une note des octets perdus ; la sortie deja affichee se
re-replie au redimensionnement et la colonne des noms de l'explorateur
suit la largeur ; driver-restart de atadriver et networker prouve en QEMU
(nouveau pid, service utilise ensuite) ; chaque entree de /net /disk
/services /logs /ci /security /devtools /notes passe dans
`make qemu-gui-panels`. Phase 9 : 14 faites, 4 partielles (US-G02,
US-G03, US-G04, US-G16). Plan des 4 PR et etat par point :
`docs/lot46_plan.md`.

Lot 46 PR B-D (meme branche, avant fusion) : image overlay v4 sur deux
zones, LBA 0-63 et une extension de 128 secteurs placee apres le volume
FAT16 et les journaux (LBA 4225-4352 sur le disque de test), activee par
atadriver seulement si IDENTIFY annonce assez de secteurs ; magasin de
96 Kio, fichiers de 64 Kio ; les images v1, v2 et v3 se chargent toujours.
Preuve `make qemu-gui-bigsave` : Enregistrer sous de 64 Kio dans
l'editeur, octet pour octet sur le disque, LBA 64-4221 identiques au
disque neuf, apres redemarrage a froid ; 64 Kio + 1 refuse. US-G02 et
US-G16 faites ; phase 9 : 16 faites, 2 partielles (US-G03 JPEG, US-G04
configuration d'interface : non commencees). US-001 : IDENTIFY et repli
FAT PIO deja hors Ring 0 depuis le lot 2, redemarrage supervise reprouve
(`make qemu-ata-driver`). US-064 : scenario QEMU 2c (le leader lui-meme
coupe du reseau, reelection, retour en suiveur apres reparation). Ports
TCP : aucun chemin ignorant le port demande ; `make qemu-osui-web` sert
aussi GET /status sur le port 9137. Raft : scenario 2b ajoute un pre-vote
isole (terme inchange, leader conserve apres reparation) ; trois bugs
corriges dans `userspace/p2p.c` avec tests unitaires qui echouent sans le
correctif (commit suiveur = min(leaderCommit, index apparie), pre-candidats
qui s'accordent le pre-vote, renvoi du leader cadence par pair). Editeur :
un Enregistrer sous refuse remet l'ancien nom. US-G04 non faite : aucune
commande shell de configuration d'interface n'existe.

Lot 47 (PR #204, `docs/lot47_plan.md`) :
- US-G04 faite : commande `net-if` (afficher, `static IP MASQUE
  PASSERELLE`, `dhcp`) par le networker Ring 3. Les changements sont
  reserves au shell racine, controle par le noyau. Entrees /net 6 et 7.
  En QEMU : TCP sur l'adresse statique, puis apres le retour en DHCP ; un
  programme lance (`ifcrogue`) est refuse.
- US-G03 faite : JPEG baseline et PNG 1/2/4/8/16 bits et Adam7 dans
  l'imgdec partage (`img-info`, visionneuse). Le JPEG progressif est
  refuse avec sa raison.
- Image initrd de test separee (`my_initrd_test.tar`, 28 programmes de
  preuve). L'image de production n'en contient aucun, verifie par `make
  strict-image-check`.
- `make roadmap-check` en CI : depuis le lot 49 il compare aussi les statuts des phases 6 a 8 a la table du maitre US (US-120 done).
- Phase 9 : 18 faites, 0 partielle.

### Lot 11 (19 octobre 2026) : Extensions Moteur Web, P2P mesh avance & Production
- **Moteur Web & Securite (US-039 / US-031)** : Validation dynamique CSP des origines de ressources (images, styles, scripts) lors de la construction de la liste d'affichage (`webrt_csp_validate_display_list_resource`). Journalisation des acces bloques dans `osui-audit`.
- **Reseau P2P & Resilience Mesh (US-063 / US-070)** : Fenetre glissante EWMA pour le RTT par pair (`rtt_ewma_ms`), renforçant la selection dans la table de routage (`link_cost`). Invalidation/purge automatique des entrees de cache P2P perimees (`p2p_cache_on_peer_down`) lors des deconnexions de pairs.
- **Telemetrie et Energie HAL (US-081)** : Integration du gestionnaire de profils de puissance (`plat_power_schedule_tick`) au tick d'ordonnancement de l'OS-UI runtime pour ajuster dynamiquement le niveau d'activite de fond (`background_ms`).

### Lot 12 (20 octobre 2026) : Moteur de session, conteneurisation Navigateur-OS & Latence GGUF KVM
- **Moteur de session & Conteneurisation Onglets (US-031 / US-038)** : Evolution du conteneur d'onglets du Navigateur-OS avec persistance de session isolee par site/origine (`extract_origin_from_url`, `origin_ok`). Stockage local par onglet (`browser-storage-set`, `browser-storage-get`) chiffre sur disque (`browser-fs-save`, `browser-fs-load`).
- **Vues d'inspection VFS & FS-as-Web (US-045)** : Integration directe de l'inspection VFS et vue du systeme de fichiers sandboxe dans les panneaux natifs OS-UI (`/browser` et `/fs`, `osui_gui_browser_inspect`, `osui_gui_vfs_inspect`).
- **Evaluation Latence GGUF KVM (Garde 3)** : Validation du protocole de benchmark de latence KVM avec reutilisation du cache KV multi-tours (`gpt2_gguf_infer_preload_kv_cache`, `benchmark_qemu_gguf_kvm_latency.py`).

### Lot 13 (20 octobre 2026) : Moteur PWA, Media Stream Freestanding & Audit de Securite
- **Moteur PWA et Origines Isolees (US-034)** : Execution sous origines isolees `pwa://<app_id>`, verification obligatoire de manifest (`pwa-manifest`, `pwa-install`), verifications d'installation avant execution (`pwa-run`), et controle d'accès aux connecteurs MCP (`mcp-auth`, `mcp-credentials`, `mcp-invoke`).
- **Media Stream Freestanding (US-048)** : Gestion autonome des etats de flux media (`browser-media`, `media-play`, `media-pause`, `media-stop`, `media-stream`), telemetrie (`telemetry_media_ticks`) et affichage VBE desktop QEMU.
- **Journal d'Audit de Securite Structure (US-081)** : Traçabilite et journalisation de securite (`osui-audit`, `audit_log_add`) pour les refus d'origine (`origin_denied`), violations de capacite/authentification MCP (`mcp_capability_denied`, `mcp_auth_required`), et evenements du cycle de vie PWA (`pwa_manifest`, `pwa_install`, `pwa_run`).

### Lot 14 (20 octobre 2026) : Performance Navigateur-OS, Inspection VFS & Latence GGUF KVM
- **Moteur Web & Performance Telemetrie (US-043 / US-045)** : Calcul de latence par cycle d'ordonnancement (`telemetry_sched_cycles`, `perf_min_us`, `perf_max_us`, `perf_avg_us`, `perf_last_us`, `render_ms`) pour `web-perf` et `browser-telemetry perf`.
- **Inspection VFS & FS-as-Web (US-045)** : Inspection hierarchique du DOM (`browser-dom-tree`) et evaluation d'expressions sandboxees VFS (`browser-eval`) directement accessibles dans `/browser` et `/fs`.
- **Evaluation de Latence & Benchmarks GGUF (Garde 3)** : Cache KV multi-tours consolide avec rembobinage dynamique du prefixe commun (`gpt2_gguf_cache_match_prefix`, `gpt2_gguf_align_cache_prefix`) dans `kernel/llm/gpt2_gguf_infer.c`. Validation du protocole KVM (`make gguf-kvm-benchmark-check`).

### Lot 43 (24 octobre 2026) : Extension Systeme Industrielle Avancee & Haute Disponibilite Systeme
- **Moteur Stockage Distribue VFS PCIe NVMe-over-Fabrics (NVMe-oF) & Multi-Tenant Resource Allocator Engine (US-015 / US-048)** : Moteur de stockage VFS NVMe-oF avec cibles reseau/RDMA virtuelles, decouplage SQ/CQ (`vfs_nvmf_engine_init`, `vfs_nvmf_register_target`, `vfs_nvmf_submit_sq`, `vfs_nvmf_process_cq`) et allocateur de ressources VFS multi-locataires avec isolation stricte des quotas d'E/S et garanties de latence (`vfs_res_allocator_init`, `vfs_res_allocator_register_tenant`, `vfs_res_allocator_allocate_io`).
- **Moteur Web Runtime WASM SIMD MoE Sparse Router & WebGPU Multi-Pipeline Async Compute Engine (US-065 / US-090)** : Routeur Sparse MoE pour modeles LLM vectorise WASM SIMD en virgule fixe 16.16 (`webrt_moe_router_init`, `webrt_moe_route_tokens`) et moteur d'execution asynchrone WebGPU multi-pipelines de Compute Shaders (`webrt_webgpu_multi_pipeline_init`, `webrt_webgpu_multi_pipeline_create`, `webrt_webgpu_multi_pipeline_dispatch_parallel`).
- **Reseau Mesh P2P Cross-WAN Geo-Distributed Post-Quantum ZK-STARK Batch Aggregator & BFT Anti-Entropy Engine (US-078 / US-090)** : Maillage de consensus BFT geodistribue Cross-WAN avec reconciliation anti-entropie epidemique (`p2p_bft_anti_entropy_init`, `p2p_bft_anti_entropy_add_node`, `p2p_bft_anti_entropy_reconcile`) et moteur d'agregation/verification par lot de preuves Zero-Knowledge STARK / FRI post-quantiques (`p2p_zk_stark_batch_init`, `p2p_zk_stark_batch_add_proof`, `p2p_zk_stark_batch_verify_all`).
- **Daemon de Production Autonomous AI Workload Rebalancer Engine & Predictive Power/Thermal Core Affinity Scheduler (US-126 / US-135)** : Moteur de reequilibrage automatique de charges de travail autonome guide par l'IA (`prod_ai_rebalancer_init`, `prod_ai_rebalancer_record_node_load`, `prod_ai_rebalancer_rebalance_and_isolate`) et ordonnanceur autonome de coeur de processeur optimisant la consommation energetique et l'affinite thermique (`prod_predictive_power_sched_init`, `prod_predictive_power_sched_bind_affinity`, `prod_predictive_power_sched_tick`).

### Lot 42 (24 octobre 2026) : Extension Systeme Industrielle Avancee & Haute Disponibilite Systeme
- **Stockage VFS PCIe NVMe SR-IOV Virtualization & Multi-Tenant QoS Isolation Engine (US-014 / US-047)** : Moteur de virtualisation SR-IOV NVMe avec gestion des fonctions virtuelles (`vfs_nvme_sriov_init`, `vfs_nvme_sriov_alloc_vf`, `vfs_nvme_sriov_submit_cmd`) et isolateur VFS QoS multi-locataires Token Bucket (`vfs_qos_isolator_init`, `vfs_qos_register_tenant`, `vfs_qos_consume_tokens`).
- **Moteur Web Runtime WASM SIMD KV-Cache Compressor & WebGPU Async Pipeline Compute Shader Engine (US-064 / US-089)** : Compresseur/decompresseur de KV-cache LLM Q4_K/Q8_0 en virgule fixe 16.16 (`webrt_kv_compressor_init`, `webrt_kv_compress_block`, `webrt_kv_decompress_block`) et moteur d'execution asynchrone WebGPU avec JIT simule (`webrt_webgpu_async_engine_init`, `webrt_webgpu_async_compile_jit`, `webrt_webgpu_async_dispatch_barrier`).
- **Reseau Mesh P2P Cross-WAN Geo-Distributed BFT Consensus Mesh & ZK Bulletproofs Batch Aggregator (US-077 / US-089)** : Maillage de consensus BFT Cross-WAN avec detection de noeuds lents et quorum EWMA (`p2p_bft_consensus_mesh_init`, `p2p_bft_consensus_mesh_add_node`, `p2p_bft_consensus_mesh_evaluate_quorum`) et moteur d'agregation par lot de preuves Zero-Knowledge Bulletproofs (`p2p_zk_bulletproof_batch_aggregator_init`, `p2p_zk_bulletproof_batch_add_proof`, `p2p_zk_bulletproof_batch_verify_all`).
- **Daemon de Production Multi-Region Autonomous AI Incident Remediation Engine & Dynamic Core Scheduler (US-125 / US-134)** : Moteur de remediation d'incidents IA multi-regions autonome (`prod_ai_remediation_engine_init`, `prod_ai_remediation_record_incident`, `prod_ai_remediation_dispatch_playbook`) et ordonnanceur dynamique thermique/puissance (`prod_thermal_power_scheduler_init`, `prod_thermal_power_scheduler_bind`, `prod_thermal_power_scheduler_tick`).

### Lot 35 (23 octobre 2026) : Extension Systeme Industrielle Avancee & Haute Disponibilite Systeme
- **Stockage Distribue VFS PCIe NVMe Direct-I/O & Multi-Stream Transactional Journaling Engine (US-008 / US-041)** : Pilote Ring 3 PCIe NVMe Direct-I/O (`vfs_nvme_direct_io_init`, `vfs_nvme_direct_io_submit`) et Moteur de journalisation multi-stream transactionnelle (`vfs_nvme_multi_stream_journal_init`, `vfs_nvme_multi_stream_journal_append`, `vfs_nvme_multi_stream_journal_flush`).
- **Moteur Web Runtime Service Workers PWA Offscreen Cache Engine & WebAssembly SIMD Vector Acceleration (US-056 / US-058)** : Service Workers PWA Offscreen Cache (`webrt_service_worker_register`, `webrt_offscreen_cache_put`, `webrt_offscreen_cache_match`) et Acceleration Vectorielle WASM SIMD 128-bit (`webrt_wasm_simd_vec_add_f32`, `webrt_wasm_simd_vec_dot_i32`).
- **Reseau Mesh P2P Cross-WAN Resilient Raft Group Sharding & Zero-Knowledge Bulletproof Inner-Product Proofs (US-071 / US-083)** : Resilient Raft Group Sharding Cross-WAN (`p2p_cross_wan_raft_shard_init`, `p2p_cross_wan_raft_propose_sharded`, `p2p_cross_wan_raft_sync_groups`) et Validation Zero-Knowledge Bulletproof Inner-Product Proofs (`p2p_zk_bulletproof_inner_product_create`, `p2p_zk_bulletproof_inner_product_verify`).
- **Daemon de Production Autonomous Fault Mitigation & Real-Time Predictive AI Anomaly Remediation Engine (US-119 / US-128)** : Moteur de mitigation autonome des pannes materielles/services (`prod_autonomous_fault_mitigation_init`, `prod_autonomous_fault_mitigation_eval`) et Moteur de remediation predictive temps reel des pannes et anomalies IA (`prod_ai_anomaly_remediation_init`, `prod_ai_anomaly_remediation_record`, `prod_ai_anomaly_remediation_eval`, `prod_ai_anomaly_remediation_execute`).

### Lot 33 (23 octobre 2026) : Extension Systeme Industrielle Avancee & Haute Disponibilite Systeme
- **Stockage Distribue VFS CRDT Replicated Conflict-Free Resolution & Distributed Transaction Isolation Engine (US-006 / US-039)** : Moteur de resolution de conflits sans conflit (LWW-Element-Set CRDT) pour les replicas VFS distribues (`vfs_crdt_merge`, `vfs_crdt_resolve_conflict`) et Moteur d'isolation de transactions distribuees 2PL / MVCC (`vfs_dist_tx_begin`, `vfs_dist_tx_isolation_check`, `vfs_dist_tx_commit_iso`, `vfs_dist_tx_rollback_iso`).
- **Moteur Web Runtime WebGPU Fixed-Point Compute Shader & WebAssembly Threads Atomic Futex Engine (US-053 / US-055)** : Pipeline Compute Shader WebGPU en virgule fixe 16.16 (`webrt_webgpu_compute_init`, `webrt_webgpu_dispatch_compute`) et Moteur WebAssembly Threads Atomics / Futex Sync (`webrt_wasm_threads_init`, `webrt_wasm_atomic_op`, `webrt_futex_wait`, `webrt_futex_wake`).
- **Reseau Mesh P2P Cross-WAN Geo-Sharded Multi-Region Consensus & Zero-Knowledge Bulletproof Validation (US-068 / US-080)** : Consensus multi-regions Cross-WAN Geo-Sharded (`p2p_geo_shard_init`, `p2p_geo_consensus_propose`, `p2p_geo_cross_region_sync`) et Moteur de validation de preuves de plage Zero-Knowledge Bulletproof (`p2p_zk_bulletproof_create_commitment`, `p2p_zk_bulletproof_verify`).
- **Daemon de Production Autonomous SLA Self-Healing & Predictive Anomaly Risk Mitigation Engine (US-117 / US-126)** : Daemon d'auto-reparation SLA autonome (`prod_sla_self_heal_init`, `prod_sla_self_heal_eval`) et Moteur de mitigation predictive des risques d'anomalies (`prod_anomaly_predict_init`, `prod_anomaly_predict_record`, `prod_anomaly_predict_eval`, `prod_anomaly_mitigate_action`).

### Lot 31 (23 octobre 2026) : Extension Industrielle Avancee & Haute Disponibilite Systeme
- **Subsysteme VFS Distributed Replicated State & Write-Ahead Log Engine (US-004 / US-037)** : Moteur de replication distribuee d'etat VFS base sur des journaux WAL a deux phases (`vfs_wal_log_append`, `vfs_wal_checkpoint_apply`), verrouillage distribue multi-noeuds avec bail dynamique et detection de verrous orphelins (`vfs_distributed_lock_acquire`, `vfs_distributed_lock_release`), et analyse d'integrite de la table d'inodes distribuee avec reconciliation automatique post-partition VFS (`vfs_distributed_reconcile`).
- **Moteur Web Runtime WebGL 3D Vector Pipeline & AssemblyScript JIT VM (US-049 / US-051)** : Moteur de rendu 3D WebGL Ring 3 sans flottants (virgule fixe 16.16) avec projection perspective 3D, z-buffering entier, et calculs d'illumination de Phong (`webrt_webgl3d_init`, `webrt_webgl3d_render_mesh`, `webrt_webgl3d_set_matrix`), interprete / executeur d'instructions AssemblyScript JIT bytecode en C Freestanding (`webrt_assemblyscript_exec`, `webrt_assemblyscript_register_host_fn`), et partage de memoire Shared ArrayBuffer avec Atomics wait/notify (`webrt_arraybuffer_share`, `webrt_atomics_wait_notify`).
- **Reseau P2P WAN Mesh Multi-Topology & Dynamic Byzantine Fault Tolerance (BFT) (US-066 / US-078)** : Routage WAN Multi-Topologies (Ring, Star, Mesh) avec selection dynamique basee sur la metrique EWMA d'accord Byzantine (`p2p_topology_select_route`), consensus Byzantine Fault Tolerance (PBFT / Ring-BFT) supportant jusqu'a f noeuds malveillants (`p2p_bft_preprepare`, `p2p_bft_prepare`, `p2p_bft_commit`), et mecanisme d'anti-entropie accelere par filtres de Bloom distribues (`p2p_bloom_sync_init`, `p2p_bloom_sync_diff`).
- **Moteur de Production Chaos Engineering & Incident Auto-Remediation (US-115 / US-124)** : Injecteur de pannes controlees Ring 3 (Chaos Engineering Daemon) pour simuler latence reseau, pertes de paquets et saturation memoire (`prod_chaos_inject_fault`, `prod_chaos_clear_faults`), moteur d'auto-remediation d'incidents executant des playbooks d'urgence automatises (`prod_remediation_run_playbook`), et generateur de rapport post-mortem FNV-1a avec audit d'execution (`prod_audit_postmortem_report`).

### Lot 29 (22 octobre 2026) : Extension et Consolidation Industrielle VFS, Web Runtime Shadow DOM / Event Loop, P2P Zero-Trust & Pipeline CI/CD Ring 3
- **Subsysteme VFS & Journalisation Transactionnelle (US-002 / US-034)** : Table circulaire de journaux de mutations VFS (`vfs_mutation_log_t`) avec roll-forward post-crash, isolation transactionnelle multi-fichiers avec verrouillage hierarchique de repertoires (`vfs_dir_lock_tree`), et verification d'integrite de table de noeuds avec detection de cycles (`vfs_integrity_check`).
- **Web Runtime Shadow DOM & Complete DOM Event Loop (US-032 / US-043)** : Isolation d'arbre DOM avec Shadow Roots (`open`/`closed`) pour Custom Elements, propagation d'evenements DOM avec phases capture, target et bubbling (`webrt_dom_dispatch_event_path`), et gestion microtasks (Promises) / macrotasks (Timers/Events) dans `webrt_event_loop_tick`.
- **Reseau P2P WAN Zero-Trust Mesh & Dynamic Re-keying (US-064 / US-075)** : Rotation dynamique automatique des clefs AES-128-GCM (`p2p_rekey_check_and_rotate`), verification Zero-Trust avec revocation instantanee sur rejeu/anomalie (`p2p_zero_trust_verify_pkt`, `p2p_peer_revoke`), et consensus Two-Phase Commit over Raft (`p2p_raft_2pc_prepare`, `p2p_raft_2pc_commit`, `p2p_raft_2pc_abort`).
- **Moteur CI/CD Autonome & Detection de Regression (US-108 / US-118)** : Pipeline CI/CD autonome Ring 3 (`prod_cicd_run_pipeline`), detecteur automatique de regressions de performance comparant les metriques historiques (`prod_perf_regression_eval`), et systeme d'alerte adapte base sur la derivee seconde (`prod_adaptive_alert_eval`).

### Lot 27 (22 octobre 2026) : Consolidation Industrielle VFS Virtuel, Moteur Web/Flexbox/MutationObserver, Reseau P2P Multi-Cluster & AI SLA Monitor / Fault Engine
- **Systeme de Fichiers Virtuel (VFS) Journalise & Transactions (US-035)** : Journalisation circulaire des mutations (`vfs_journal_begin`, `vfs_journal_commit`, `vfs_journal_rollback`) et instantanes transactionnels (`vfs_snapshot_create`, `vfs_snapshot_restore`).
- **Moteur Web Runtime, Layout CSS Flexbox & MutationObserver DOM (US-047 / US-063)** : DOM MutationObserver (`webrt_dom_observe_mutation`, `webrt_dom_notify_mutation`), moteur de layout CSS Flexbox Light Ring 3 (`webrt_flex_compute_layout`) et streaming d'agents IA (`pm_stream_init`, `pm_stream_append`, `pm_stream_read`).
- **Reseau P2P Mesh Multi-Cluster & Fast Recovery (US-080)** : Routage inter-cluster (`p2p_cluster_route_forward`) et re-election/rattrapage rapide Raft post-partition (`p2p_raft_fast_recovery`).
- **Telemesure de Production, AI SLA Monitor & Modele de Prediction de Pannes (US-122)** : AI SLA Monitor (`prod_ai_sla_init`, `prod_ai_sla_record`, `prod_ai_sla_eval`) et moteur de prediction de pannes materielles/services (`prod_fault_predict_init`, `prod_fault_predict_record`, `prod_fault_predict_eval`).

### Lot 26 (22 octobre 2026) : Extension Avancee VFS Virtuel, Event Loop JS / Bus Multi-Agents, Reseau P2P Multi-Regions & Diagnostic Auto-Healing
- **VFS Quotas, Droits, Swap Atomique & Verrouillage (US-033 / US-034)** : Gestionnaire de quotas par sous-arborescence VFS (`vfs_quota_set`, `vfs_quota_check`), droits ACL (`vfs_access_grant`, `vfs_access_control`), permutation atomique de fichiers (`vfs_atomic_swap`) et verrous de lecture/ecriture (`vfs_flock`).
- **Web Runtime, JS Event Loop & Bus Multi-Agents Async (US-043 / US-046 / US-062)** : Minuteurs DOM et boucle d'evenements (`webrt_timer_schedule`, `webrt_event_loop_tick`), controle KeyUsage/EKU X.509 (`webrt_x509_verify_key_usage`), statut OCSP simule (`webrt_ocsp_check_status`), et file de messages/bus inter-agents PromptProgram (`pm_bus_init`, `pm_bus_publish`, `pm_bus_subscribe`, `pm_bus_dequeue`).
- **Reseau P2P Mesh Multi-Regions, Raft Streaming & Dynamic QoS (US-071 / US-079)** : Routage multi-regions (`p2p_region_set`), transfert d'instantanes Raft decoupe par trames (`raft_stream_snapshot_chunk`), et controle de debit adaptatif BBR-like (`p2p_qos_bbr_step`).
- **Diagnostic Production, KPI Metier & Auto-Healing (US-119 / US-121)** : Auto-redemarrage de services sous fuite ou saturation (`auto_restarts`), calculateur KPI metier (`prod_biz_kpi_eval`), et controle d'integrite FNV-1a sur la persistance overlay.

### Lot 17 (21 octobre 2026) : Consolidation Web Runtime, Robustesse Inférence GGUF KVM & Synchronisation P2P/Production
- **Moteur Web & Sandbox VFS Extended (US-040 / US-081)** : Évaluation avancée des media queries (`aspect-ratio`) et traçabilité renforcée des opérations VFS sandboxées (`vfs_read`, `vfs_scope_denied`, `vfs_traversal_denied`, `vfs_fs_save`, `vfs_fs_load`, `fetch_allowed`) dans `osui-audit`.
- **Réseau P2P & Résilience Consensus Mesh (US-070 / US-076)** : Purge systématique des propositions obsolètes lors du changement de terme/leader et synchronisation propre des snapshots/cache (`raft_install_snapshot`, `p2p_raft_compact`).
- **Métriques Production & Autoscaling (US-110 / US-121)** : Gestion des pics de charge sous scénarios de stress dans `prod_autoscale_workload_eval` et intégration de l'état de santé système global (`health_score`) dans `prod_support_bundle_text`.

### Lot 15 (20 octobre 2026) : Securite Web Runtime, Resilience P2P Mesh & Metriques de Production
- **Securite Web Runtime & Inspection CSP (US-039 / US-031)** : Isolation CSP et verification stricte des ressources d'affichage (`webrt_csp_enforce`, `webrt_csp_validate_display_list_resource`) sur feuilles de style, scripts, images, medias et connexions réseau, avec journalisation des rejections dans le journal d'audit (`osui-audit`).
- **Maillage P2P & Resilience Mesh (US-063 / US-070)** : Coût de lien dynamique (`p2p_calc_link_cost`) mis a jour selon le RTT EWMA (`rtt_ewma_ms`), le taux de perte de paquets et la charge. Purge et invalidation automatique des entrees de cache perimees (`p2p_cache_on_peer_down`) lors des deconnexions de pairs.
- **Metriques de Production & Evaluation Feuille de Route (US-120 / Garde 1)** : Evaluation dynamique de la feuille de route avec verification d'integrite par checksum FNV-1a (`prod_roadmap_parse`, `prod_roadmap_eval`), exposant les indicateurs de sante et la somme FNV dans `prod-roadmap` et la telemetrie OS-UI.

### Etape 1 : Tranche 4, ce qui reste Ring 0
- Lot 6 part de `ca04007` (merge #154), PR #155. `make test-all` : 848/848. US-001 : souris PS/2 prouvee en QEMU, Shift garde a la mort du pilote. Phase 3 : moteur web minimal en C guest (US-031), `web-perf` (US-043), `web-dom`/`web-inspect`/`web-console` (US-045), pipeline composants/`@media`/`var()`/a11y. Phase 4 : cle CA scellee par le noyau (cle de scellement par boot, simule). Phase 5 : gRPC sur TCP entre deux invites (`make qemu-grpc-guests`), lissage QoS, cache via Raft, anomalie attribuee par pair.
- Lot 7 part de `a44e95c` (merge #155), PR #156. `make test-all` : 867/867. US-001 : console texte VGA peinte par le pilote Ring 3 `bin/vgadriver` (repli Ring 0 au debut du boot, a la mort, au blocage, en panique) ; US-001 reste ouvert (tablette UHCI en Ring 0 ; PIC/PIT noyau assume). US-039 : assainisseur dans le pipeline web (partiel, `phase3_complete=false`). US-067 : plusieurs appels par connexion et controle de flux. Phases 6-8 : sorties figees remplacees (US-086, 094, 099, 101, 106, 108, 112, 115, 116, 119) ou marquees simule (US-078, 097), inventaire `docs/lot7_inventory.md`.
- Lot 5 part de `c4fb0c8` (merge #153), PR #154. `make test-all` : 830/830. US-001 : PS/2 et COM1 dans des pilotes Ring 3 supervises (repli Ring 0 honnete au boot, a la mort et au blocage d'un pilote, et en panique), `make qemu-input-drivers`. Phase 3 partiels US-038 a US-042 et US-044 (`userspace/webrt.c`, commandes `web-*`). Phase 4 : `pm-cross` (C99), `pm-assist` (regles), revocation CA locale. Phase 5 : `grpc-wire` (trames HTTP/2 et HPACK en memoire, US-067 partiel).
- Lot 4 part de `0254a81` (merge #152), PR #153. `make test-all` : 801/801. Reprise sur perte TCP/TLS du client guest (doublons, segments futurs, retransmission du ClientHello et du vol Finished avec recul), prouvee par `make qemu-net-loss-recovery` (pertes et doublon de trames voulus).
- US-001 reste ouvert : enumeration PCI en worker Ring 3 `bin/pcidriver` supervise (relance paresseuse, budget 4), lectures de config Ring 0 fermees apres la remise. Restent Ring 0 : sondes de debut de boot, PIC, PIT, PS/2, VGA texte, serie.
- Phase 5 : US-063 deux relais et US-069 crash/rejoin prouves en QEMU (`make qemu-p2p-mesh`, 4 invites), US-074 vrai codec STUN sur NAT simule. Phase 4 : US-050 coloration, completion, volet de sortie.
- Lot 3 part de `7cfcf0b` (merge #151), PR #152. `make test-all` : 783/783. `make coverage COVERAGE_MIN=78` tourne en CI (79.82% mesure).
- US-001 reste ouvert, plus etroit : journaux de montage et d'evenements lus par `bin/atadriver` Ring 3 (`jkread 0`), image legacy sans montage FAT Ring 0 (elle garde seulement le NIC Ring 0, noyau de comparaison). Restent Ring 0 : PIC, PIT, PS/2, VGA, serie, PCI, `usb_tablet`.
- Phase 5 (partiels, plus avances) : US-063 multi-relais (unitaire 4 noeuds), US-068/073 controleur adaptatif (QEMU), US-070 cache versionne a invalidation acquittee (QEMU), US-075 base EWMA (pas de ML). Phase 4 : US-050 IDE plein ecran dans le bureau OS-UI (partiel). Phase 3 : vrai moteur de regles CSS (cascade, specificite, heritage).
- Lot 2 part de `708917b` (merge #149). `make test-all` : 770/770. Le compteur du lot 1 (768/768) reste dans `docs/ETAT_REEL.md`.
- US-001 reste ouvert. IDENTIFY Ring 0 et le PIO FAT de repli ne sont lies dans aucune image. L'image legacy garde le NIC et `kernel_ring0_boot_fat_mount`. Le respawn de `bin/atadriver` (budget 4) rend le budget quand le pid publie le store, et ne rearme le canal que s'il est BSY ou DRQ. Le journal de regime permanent passe par le pilote quand l'appelant peut attendre. Restent Ring 0 : lecture du journal au boot, chargement overlay au boot, PIC, PIT, PS/2, VGA, serie, PCI, `usb_tablet`, montage FAT de boot legacy. Preuve : `make strict-image-check`, `make qemu-ata-driver` (269 s).
- US-064 est ferme pour le journal Raft du guest (pas Paxos). InstallSnapshot, lease de leader 10 s, pre-vote, fenetre 16, compaction. Le scenario QEMU 2 coupe le fil du hub (`cut_pair`, pas `p2p-block`). Le scenario 2b installe le snapshot puis commit l'index 3. Preuve : `make qemu-p2p` (183 s).
- US-068 et US-073 restent partiels (fenetre AIMD, unitaire). US-069, US-070 et US-075 restent partiels (coupure hub, invalidation de cache, regle fixe `congestion`). US-067 reste un RPC type. US-074 reste un STUN/NAT simule. US-063 reste un relais.
- Couverture hote mesuree par `make coverage` : 79.55% de lignes (24434/30716), 143 fichiers, 572 `.gcda`. Pas l'image guest. Pas dans CI.

### Etape 1b : Phase 4, ce que la pull request #147 livre vraiment
- US-050 reste partiel. `pm-ide` est l'editeur de lignes `pm-edit` (`userspace/shell.c`) : numeros (`.l`), controle syntaxique (`.c`), execution VM (`.r`), sauvegarde (`.`), abandon (`.q`). Pas un IDE plein ecran. Pas dans `userspace/osui_runtime.c`.
- US-059 reste partiel. `pm-catalog-search` filtre les fichiers locaux `/pm/*.pm`. `pm-catalog-fetch` copie un programme local qui compile (meme depot que `pm-install`). Pas de marketplace reseau.
- US-060 reste partiel. `pm-ca-init`, `pm-ca-sign`, `pm-ca-verify` : cle Schnorr locale, `/etc/pm_ca.pub`, cle privee en clair `/etc/pm_ca.key`, signature `FILE.ca`. Pas une autorite de certification publique, pas de revocation. `pm-certify` / `pm-verify` restent le registre FNV-1a et le `.sig` du noeud.
- Non livres : US-055 compilateur croise, US-058 assistance IA.
- Preuve : `make qemu-promptmessage`.

### Etape 1c : Phase 3, le rendu texte de la pull request #147
- `browser-html-render` est un imprimeur texte. Liste plate d'au plus 32 balises, pas de liens parent, pas de boites de mise en page. `osui_css_apply_styles` ignore le texte CSS et applique quelques regles fixes (h1/b, lien bleu, bouton gris, marge 8 si id `app`). `phase3_complete` reste false. Pas US-031.
- `bigint_modexp` saute les bits de poids fort a zero du membre haut. Primitive partagee, pas un changement de poignee de main TLS a lui seul. Preuve `test_bigint_modexp_leading_zeros`.
- La table fil du worker (`kernel/net_wire.c`) accepte une ecoute `0.0.0.0` port distant 0 et prefere un 4-tuple precis. La pompe `web-serve` de `kernel/net_llm_client.c` est une autre table : elle compte et jette encore les trames dont le port de destination n'est pas le sien.
- La couverture n'est pas mesuree.

### Étape 2 : Moteur de session et conteneurisation du Navigateur-OS (US-031)
- **Objectif** : Faire évoluer le simulateur DOM vers la première version du conteneur d'onglets du Navigateur-OS avec persistance des sessions par site et intégration des vues d'inspection VFS (FS-as-web).
- **Gestionnaire d'onglets et persistance** : Faire évoluer les fonctions d'onglets dans `userspace/osui_runtime.c` (`browser-tab-new`, `browser-tab-use`, `browser-tab-close`) avec une persistance du stockage local par onglet/site (`browser-storage-set`, `browser-storage-get`).
- **Vues d'inspection VFS (FS-as-web) dans l'OS-UI** : Intégrer la vue du système de fichiers sandboxé et l'inspection de statut VFS directement dans les panneaux natifs de l'OS-UI (`/browser` et `/fs`) dans `userspace/osui_gui.c`.
- **Validation** : Tests unitaires `test_osui_runtime` et `test_osui_gui` + `python3 tests/scripts/test_qemu_osui_gui.py`.

### Étape 3 : Gestionnaire de mémoire et latence GGUF sous KVM / Matériel de référence (Garde 3)
- **Objectif** : Évaluer et optimiser les gains de latence du cache KV réutilisé lors de l'inférence GGUF locale sur plateforme KVM/matériel par rapport à QEMU TCG.
- **Mesure** : un echantillon KVM, 2 octobre 2026, poids residents. Premier jeton 43,916 s, continuation 20,224 s. `sub_second_claim_allowed` faux.
- **Déploiement du harnais de mesure** : Exécuter le harnais `tests/scripts/benchmark_qemu_gguf_kvm_latency.py` sous KVM (`make gguf-kvm-benchmark`).
- **Évaluation des métriques de latence** : Établir le rapport (min, médiane, max, dispersion) isolant le temps du premier jeton et la réutilisation du cache KV multi-tours.
- **Validation** : Exécution de `make gguf-kvm-benchmark-check`.

### Lot 16 : Extension Sécurité Audit, Consolidation QoS P2P Mesh & Robustesse Démarrage/VFS (US-045 / US-068 / US-081)
- **Moteur Web & Sécurité Audit** : Tracé complet dans `osui-audit` pour violations CSP, refus d'origine (`origin_denied`), et tentatives/refus de connecteurs MCP avec persistance overlay VFS.
- **Maillage P2P & Contrôle QoS** : Pénalisation des anomalies de trafic par pair dans `p2p_calc_link_cost` et réajustement AIMD.
- **Diagnostic Production** : Calcul FNV-1a de la feuille de route (`checksum_fnv`) dans `prod_support_bundle_text` et sécurisation des bornes de `prod_maint_model_risk`.

### Lot 18 : Consolidation Web Runtime, Robustesse Consensus P2P & Métriques de Production / Sécurité (US-041 / US-075 / US-112)
- **Moteur Web Runtime & Styles CSS** : Extension de la table `WEBRT_VARS` a 32 variables et evaluation dynamique cascade/fallback (`var()`) dans `userspace/webrt.c` et `userspace/osui_runtime.c`.
- **Sandbox VFS & Stockage Local** : Tracabilite et journalisation de la sandbox VFS et du stockage local par onglet dans `osui-audit`.
- **Maillage P2P & AIMD** : Detection fine des anomalies de trafic par pair, regulation AIMD sous charge/latence et invalidation automatique du cache P2P sous partitions reseau dans `userspace/p2p.c`.
- **Securite Production & Roadmap** : Ajout d'empreintes dans `prod-secdb` (`MSA-2026-0006`), validation FNV-1a de `prod-roadmap` et mise a jour de `prod-support-bundle` dans `userspace/prod.c`.

### Lot 19 : Optimisation du Moteur Multi-Onglets OS-UI, Résilience du Routage P2P Mesh & Consolidation Diagnostic / Modèle de Maintenance (US-038 / US-068 / US-115)
- **Moteur Web Runtime & Multi-Onglets** : Perfectionnement de la gestion dynamique des onglets (`browser-tab-rename`, `browser-tab-pin`, `browser-tab-duplicate`, `browser-tab-next`, `browser-tab-prev`), isolation du stockage local par site et traçabilité étendue dans `osui-audit` pour les navigations (`browser-navigate`, `browser-back`, `browser-forward`), inspections DOM/VFS (`/browser`, `/fs`) et persistance chiffrée (`ENC_V1:`).
- **Maillage P2P & Routage Mesh** : Optimisation du coût de lien EWMA (`p2p_calc_link_cost`) intégrant RTT, taux de perte de paquets et pénalités d'anomalies, détection des chemins (`p2p_route_find`), réinvalidation automatique du cache et anti-entropie Raft dans `userspace/p2p.c`.
- **Diagnostic Production & Modèle de Maintenance** : Affinement de la prédiction de risque de maintenance logistique Q12 (`prod_maint_model_risk`), vérification d'intégrité FNV-1a des bundles de support (`prod-support-bundle`) et évaluation dynamique de la feuille de route (`prod-roadmap`) dans `userspace/prod.c` et `userspace/shell_prod.c`.

### Lot 20 : Perfectionnement Moteur Web Runtime & Responsive, Résilience Consensus Raft P2P & Baseline Sécurité / Production (US-040 / US-076 / US-112)
- **Moteur Web Runtime & Styles CSS Responsive** : Évaluation perfectionnée des requêtes médias (`@media aspect-ratio`, `min-aspect-ratio`, `max-aspect-ratio`), substitution dynamique récursive des variables CSS (`webrt_css_resolve_vars`, 32 slots `WEBRT_VARS`), et extension de `osui-audit` (refus CSP, connecteurs MCP, stockage local Same-Origin).
- **Consensus Mesh P2P & Anti-Entropie** : Réinvalidation automatique optimisée du cache P2P (`p2p_cache_on_peer_down`, `p2p_cache_invalidate_v`), contrôle anti-entropie Raft lors des partitions et régulation AIMD du débit (`p2p_qos_note_loss`).
- **Base de Signatures Sécurité & Pipeline CI/CD** : Consolidation de `prod-secdb` (`MSA-2026-0001` à `MSA-2026-0006`) avec vérification FNV-1a et audits W^X ELF32 (`prod_elf_audit`), et exécution du pipeline CI/CD local (`prod-cicd`) pour les conteneurs PromptMessage et `prod-roadmap`.

### Lot 21 : Perfectionnement de l'Orchestration des PromptPrograms (.pm), Consolidation du Moteur P2P Multi-Sauts & Systeme de Fichiers Virtuel (US-038 / US-069 / US-081)
- **Orchestration PromptPrograms (.pm) & Isolation Runtime** : Verification systematique des signatures Schnorr (.sig / pmsig1) via csig_verify, controle de la chaine de confiance CA local (/etc/pm_ca.pub) et gestion des revocations (CRL / pm_crl_has) avec tracabilite et jalonnement dans osui-audit (US-038 / US-045).
- **Maillage P2P Multi-Sauts & Auto-Healing** : Routage mesh multi-sauts optimise (p2p_route_find) avec detection et evitement des boucles a 2 nœuds, cout de lien EWMA dynamique, appels gRPC-Wire types avec controle de deadline (p2p_grpc_call_deadline) et traversement NAT / STUN RFC 5389 avec repli automatique (p2p_nat_punch, p2p_stun_probe) (US-069 / US-074).
- **VFS Sandbox & Persistance** : Persistance chiffree (ENC_V1:) des 5 overlays VFS (node, prod, collab, p2pkv, web) consolidee (browser-fs-sync, browser-fs-save, browser-fs-load), tracabilite VFS (/browser, /fs) et verification FNV-1a d'integrite des bundles de diagnostic (prod-support-bundle) (US-081 / US-115).

### Lot 22 : Consolidation de l'Ecosysteme OS-UI / PromptMessage, Resilience Economique Collaborative & Surveillance de Production Continue (US-041 / US-060 / US-082 / US-116)
- **Ecosysteme OS-UI & Directives PromptMessage** : Execution sandboxee PromptMessage (cmd_browser_pm_run), verification des certificats CA (/etc/pm_ca.pub), signatures Schnorr (csig_verify) et revocations CRL (pm_crl_has), avec tracabilite d'audit de securite (osui-audit, audit_log_add) pour la rotation de cles CA (pm_ca_rotate_status) et le cycle de vie des sessions utilisateur (cmd_session_new, cmd_session_use, cmd_session_end, cmd_session_ttl, cmd_session_restore, cmd_session_cleanup) (US-041 / US-060).
- **Reseau P2P, Consensus & Economie Collaborative** : Synchronisation d'etat P2P (p2p_sync), consensus Raft (p2p_raft_elect, raft_start_election, p2p_raft_append, raft_send_one, p2p_raft_compact), resolution LWW du registre collaboratif et scellement AES-128-GCM des cles de signature (g_collab_locked, shell_persist_line) (US-075 / US-082).
- **Metriques de Production, Alertes & Auto-Scaling** : Prediction de risque de maintenance (prod_maint_model_risk, prod_predict), autoscaling de charge (prod_autoscale_workload_eval), surveillance de performance (prod_perf_monitor_eval), evaluation dynamique de la feuille de route (prod_roadmap_eval, prod_roadmap_parse, checksum_fnv) et paquets de diagnostic (prod-support-bundle, prod_support_bundle_text) avec empreinte FNV-1a verifiee (US-112 / US-116).

### Lot 23 : Perfectionnement de la Securite Web Runtime, Resilience Multi-Noeuds P2P/Raft & Supervision Avancee de Production (US-039 / US-070 / US-110 / US-120)
- **Ecosysteme Web Runtime & Securite CSP** : Consolidation du filtrage dynamique CSP (webrt_csp_enforce, webrt_csp_validate_display_list_resource) et de l'isolation des origines pour les ressources d'affichage, scripts, styles et medias. Tracabilite renforcee des refus CSP, des acces d'origines non autorisees et des autorisations MCP dans le journal d'audit de securite osui-audit (US-039 / US-041).
- **Reseau P2P Mesh, Anti-Entropie & Consensus Raft** : Anti-entropie du journal Raft afinee lors des reconnexions apres partitions reseau et de la gestion des instantanes (p2p_raft_compact, raft_install_snapshot). Consolidation du calcul du cout de lien EWMA (p2p_calc_link_cost), du controle de debit AIMD sous charge/perte de paquets (p2p_qos_note_loss) et de l'invalidation automatique du cache P2P lors de deconnexions (p2p_cache_on_peer_down) (US-070 / US-076).
- **Metriques de Production, Diagnostic & Auto-Scaling** : Autoscaling dynamique consolide sous scenarios de charge extreme (prod_autoscale_workload_eval) et moniteur de performance global (prod_perf_monitor_eval). Verification d'integrite FNV-1a de la feuille de route (/roadmap.txt, prod_roadmap_eval) et inclusion du score de sante global dans les bundles de support diagnostic (prod-support-bundle, prod_support_bundle_text) (US-110 / US-120).

### Lot 24 : Consolidation de la Sandbox Web Runtime, Resilience Reseau Mesh P2P/Raft & Supervision Haute Disponibilite de Production (US-039 / US-070 / US-076 / US-110 / US-120)
- **Web Runtime, Isolation d'Origines & Securite CSP** : Evaluation dynamique CSP consolidee (webrt_csp_enforce, webrt_csp_validate_display_list_resource) pour tous les types de ressources. Politiques Same-Origin (webrt_site_storage_validate_origin) et tracabilite dans osui-audit des refus CSP (csp_blocked), refus d'acces d'origines (origin_denied) et des credentials MCP (mcp_auth, mcp_credentials, mcp_invoke) (US-039 / US-041).
- **Reseau P2P Mesh, Anti-Entropie & Consensus Raft** : Synchronisation anti-entropie du journal Raft afinee lors des reconnexions post-partition reseau et de la compaction d'instantanes (p2p_raft_compact, raft_install_snapshot). Calcul du cout de lien EWMA (p2p_calc_link_cost), controle AIMD (p2p_qos_note_loss) et invalidation automatique du cache P2P a la deconnexion de pairs (p2p_cache_on_peer_down) (US-070 / US-076).
- **Supervision de Production, Autoscaling & Diagnostic** : Autoscaling dynamique sous forte charge (prod_autoscale_workload_eval) doublant la capacite sous stress (queue_depth > 50 ou cpu_load_pct > 90%). Moniteur de performance global (prod_perf_monitor_eval), controle FNV-1a de la feuille de route (/roadmap.txt, prod_roadmap_eval) et inclusion du score de sante global dans les bundles de support (prod-support-bundle, prod_support_bundle_text) (US-110 / US-120).

### Lot 28 : Phase Majeure d'Infrastructure Systeme, Web Engine Vectoriel & P2P WAN Distributed Mesh (US-001 / US-031 / US-040 / US-061 / US-063 / US-107 / US-115)
- **VFS Page Cache & Writeback** : Gestionnaire LRU/Clock de virtual page cache (32 Mo max), dirty-writeback transactionnel (vfs_cache_flush, vfs_cache_sync) et scheduler E/S par priorite avec sector coalescing (userspace/ramfs.c, userspace/ramfs.h).
- **Web Runtime Box Model & Rendu Vectoriel** : Calcul du CSS Box Model (margin/border/padding/content), line wrapping multi-lignes, alignement texte, composants de formulaires interactifs (<input>, <button>, <textarea>) et moteur 2D vectoriel (lignes, rectangles arrondis, degrades) traduisant l'arbre DOM en VBE Framebuffer (userspace/webrt.c, userspace/webrt.h).
- **P2P WAN Mesh, Gossip & Hole Punching** : Protocole de Gossip epidemique, table d'etats NAT keepalive et selection multi-chemins EWMA RTT (userspace/p2p.c, userspace/p2p.h).
- **Telemetrie & Auto-Healing** : Profiler CPU/memoire Ring 3 avec detection de fuites/boucles, runtime d'auto-guerison autonome (prod_auto_heal_tick) et moteur de percentiles de latence p50/p95/p99 (userspace/prod.c, userspace/prod.h).

### Lot 37 : Extension Systeme Industrielle Avancee & Haute Disponibilite Systeme (US-009 / US-042 / US-057 / US-059 / US-072 / US-084 / US-120 / US-129)
- **VFS Storage & Erasure Coding** : Dechargement dynamique NVMe Queue Pair (SQ/CQ ring buffer submission & completion polling) et moteur transactionnel Erasure Coding Reed-Solomon K=4 + M=2 sur GF(2^8) avec encodage, reconstruction et validation transactionnelle (userspace/ramfs.c, userspace/ramfs.h).
- **Web Runtime Service Workers & WASM SIMD Tensor** : Moteur de synchronisation en arriere-plan Service Workers (file d'attente, retries) et acceleration WASM SIMD 128-bit pour la multiplication matricielle 4x4 et la contraction tensorielle 3D en virgule fixe 16.16 (userspace/webrt.c, userspace/webrt.h).
- **P2P WAN Raft Leader Election & Batch ZK Bulletproofs** : Election de leader de groupe Raft WAN resiliente avec bails dynamiques et moteur de verification par lot de preuves inner-product Zero-Knowledge Bulletproofs (userspace/p2p.c, userspace/p2p.h).
- **Production Daemon Adaptive LB & AI Self-Healing** : Equilibrage de charge adaptatif en temps reel avec ajustement dynamique des poids et moteur d'auto-guerison IA en temps reel avec enregistrement de telemetrie, evaluation de risque et remediation automatique (userspace/prod.c, userspace/prod.h).

### Lot 38 : Extension Systeme Industrielle Avancee & Haute Disponibilite Systeme (US-010 / US-043 / US-058 / US-060 / US-073 / US-085 / US-121 / US-130)
- **VFS NVMe DMA Scatter-Gather & Distributed Erasure Coding** : Moteur DMA Scatter-Gather PRD/SGL pour NVMe sans allocation dynamique et synchronisation distribuee inter-noeuds des bandes Erasure Coding Reed-Solomon (K=4, M=2) avec reconstruction a chaud (userspace/ramfs.c, userspace/ramfs.h).
- **Web Runtime SAB Atomics Futex & WASM SIMD Tensor Convolutions** : Synchronisation futex atomique multi-workers sur SharedArrayBuffer sans mutex OS hote et acceleration WASM SIMD 128-bit pour convolutions tensorielles 2D et multiplications matricielles 8x8 en virgule fixe 16.16 (userspace/webrt.c, userspace/webrt.h).
- **P2P Multi-Raft WAN Sharding & ZK Range Proof Verification** : Sharding de consensus Multi-Raft geo-distribue avec basculement de leader et reequilibrage de bails, et verification par lot de preuves de plage Zero-Knowledge Bulletproofs (userspace/p2p.c, userspace/p2p.h).
- **Production Daemon Predictive Failure Mitigation & AI Auto-Remediation** : Prediction des pannes d'infrastructure d'apres l'analyse de series temporelles de telemetrie et moteur d'auto-remediation autonome dirige par l'IA Ring 3 (userspace/prod.c, userspace/prod.h).

### Lot 39 : Extension Systeme Industrielle Avancee & Haute Disponibilite Systeme (US-011 / US-044 / US-059 / US-061 / US-074 / US-086 / US-122 / US-131)
- **VFS Storage NVMe DIF/DIX & Distributed MVCC GC** : Protection d'integrite de donnees NVMe bout en bout DIF/DIX (T10-PI 8-octets, CRC16, Ref Tag) sans allocation dynamique, et collecteur de memoire morte distribue pour MVCC avec nettoyage asynchrone des versions d'inodes et de blocs VFS (userspace/ramfs.c, userspace/ramfs.h).
- **Web Runtime WASM SIMD 256-bit Acceleration & WebGPU Compute** : Acceleration SIMD WASM 256-bit / AVX2 simulee pour operations tensorielles (dot product 256-bit, fma256, activations GELU/ReLU) et machine d'etat d'execution de pipelines de calcul WebGPU Compute Pass sans dependances hote (userspace/webrt.c, userspace/webrt.h).
- **P2P Mesh Cross-WAN Consensus Replication & ZK-PLONK Engine** : Moteur de replication asynchrone de consensus Cross-WAN avec fenetres glissantes et compression de deltas Raft, et moteur de verification de preuves ZK-PLONK pour validation de circuits arithmetiques complexes et transactions confidentielles (userspace/p2p.c, userspace/p2p.h).
- **Production Multi-Region Incident Isolation & Self-Driving Engine** : Moteur de prediction et d'isolation preventive d'incidents multi-regions base sur le clustering d'anomalies de telemetrie, et moteur d'optimisation autonome Self-Driving ajustant la repartition des processus, l'ordonnancement de charge et la memoire cache en temps reel (userspace/prod.c, userspace/prod.h).

### Lot 40 : Extension Systeme Industrielle Avancee & Haute Disponibilite Systeme (US-012 / US-045 / US-062 / US-087 / US-075 / US-087 / US-123 / US-132)
- **VFS Storage NVMe ZBD Zone Append & Multi-Master Metadata Rebalancing** : Moteur de gestion des zones ZBD NVMe (Zone Allocation, Zone Reset, Zone Append sans allocation dynamique) et reequilibreur de metadonnees distribuees multi-maitres avec basculement automatique de noeuds et resolution de conflits par arbre d'horloges vectorielles (userspace/ramfs.c, userspace/ramfs.h).
- **Web Runtime WASM SIMD 512-bit Acceleration & WebGPU Parallel Encoder** : Acceleration SIMD WASM 512-bit / AVX-512 simulee pour operations tensorielles complexes (dot product 512-bit, fma512, activations SiLU/Swish et Softmax vectorise 16.16) et encodeur parallele de commandes WebGPU Compute (ParallelRenderPassEncoder, Multi-Threaded CommandBuffer Builder) sans dependances hote (userspace/webrt.c, userspace/webrt.h).
- **P2P Mesh Geo Consensus Sharding & ZK-STARK FRI Verification Engine** : Sharding dynamique geo-distribue Cross-WAN avec reequilibrage automatique des bails de leaders, compression d'etat Merkle-Patricia Trie, et moteur de verification de preuves ZK-STARK FRI pour validation post-quantique de transactions P2P (userspace/p2p.c, userspace/p2p.h).
- **Production Multi-Cluster Incident Auto-Healing & Self-Driving Resource Engine** : Moteur d'auto-guerison multi-clusters preventif et d'isolation de pannes d'infrastructure par clustering de telemetrie, et moteur d'allocation autonome de ressources Self-Driving Resource Scheduler reajustant en temps reel coeurs CPU, bande passante memoire et cache (userspace/prod.c, userspace/prod.h).

### Lot 41 : Extension Systeme Industrielle Avancee & Haute Disponibilite Systeme (US-013 / US-046 / US-063 / US-088 / US-076 / US-088 / US-124 / US-133)
- **VFS NVMe Host Memory Buffer & Multi-Region Zone Rebalancer** : Gestion de la memoire hote partagee NVMe HMB (Allocation, Enregistrement de page, Ring Buffer direct) et reequilibreur de zones dynamiques multi-regions VFS avec basculement automatique et tolérance aux pannes par bandes d'Erasure Coding (userspace/ramfs.c, userspace/ramfs.h).
- **Web Runtime WASM SIMD LLM Attention Kernel & WebGPU Multi-Queue Submission** : Noyau d'attention MHA vectorise WASM SIMD pour projection QKV et Softmax rapide en virgule fixe 16.16, et soumissionnaire multi-files de commandes WebGPU Compute (Graphics, Compute, Transfer) sans dependances hote (userspace/webrt.c, userspace/webrt.h).
- **P2P Cross-WAN Geo-Replicated Consensus Mesh & ZK Proof Aggregator Engine** : Maillage de consensus geo-replique Cross-WAN avec reequilibrage dynamique de topologie, agregation d'etat Merkle Tree et moteur d'agregation de preuves Zero-Knowledge (STARK/PLONK Batch Verification) (userspace/p2p.c, userspace/p2p.h).
- **Production Multi-Region Chaos Resilience Engine & Predictive Core Scheduler** : Resilience autonome multi-regions contre l'injection de fautes chaotiques, isolement d'incidents par telemetrie en temps reel et ordonnanceur autonome de coeurs processeur (Affinite, Migration de threads, Scaling thermique et puissance) (userspace/prod.c, userspace/prod.h).

### Lot 67 : Internet reel dans Mohhdy et estimateur de debit (US-068 / US-073)

- Client HTTP/1.1 et TLS 1.2 en Ring 3 avec verification X.509 reelle (`fetch`, `http-get`, `web URL` dans le GUI), racines publiques dans `/etc/ca-roots.pem`. Preuve hors ligne : `make qemu-lot67-web`. Verification manuelle : https://example.com/ ouvert dans Mohhdy.
- Corrections TCP (fenetre reelle, pas de perte d'octets, fin de flux apres FIN, passerelle).
- US-068/US-073 partiels : estimateur de debit et pacer (`p2p-probe`, `p2p-bwe`), pas encore applique au chemin de donnees. US-076, US-080, US-081 inchanges (partiels). Voir docs/lot67_plan.md.

### Lot 68 : textes agrandissables, cadence pilotee par l'estimateur, formats d'ecran, energie (US-068 / US-073 / US-080 / US-081)

- Echelle globale `ui-scale` (1x a 4x, auto selon l'ecran), zoom par fenetre `text-size`, Ctrl+'+'/'-'/'0', persistance `/persist/ui.cfg`, glyphes lisses Scale2x/Scale3x, zoom web avec reflow. Preuve `make qemu-gui-text-scale`.
- US-068/US-073 partiels : le pacer de donnees suit le debit de l'estimateur (`p2p-pace`). US-080 partiel : `form-factor`. US-081 partiel : `power-apply`, batterie simulee (`power-sim`). US-076 inchange. Voir docs/lot68_plan.md.

### Lot 69 : tailles de police CSS, recherche Internet, formats appliques, cadence par pair, ARM (US-031 / US-068 / US-073 / US-076 / US-080)

- `font-size` par element et `line-height` relatif (US-031 partiel), textes agrandis dans la bulle du dock, la barre d'etat, l'explorateur et la scene IA, polices carrees natives (`ui-font`). Preuve `make qemu-gui-text-scale`.
- Recherche Internet sans JavaScript : `search`, `search-open`, `search-engine`, barre d'adresse de `/browser`, `/search` dans le chat. Preuve hors ligne `make qemu-lot67-web` ; moteur reel seulement a la main (`LOT69_REAL=1`).
- US-080 partiel : `form-factor apply` regle dock, menus et chat (`ui-layout`), taille physique lue dans l'EDID (`display-info`). US-068/US-073 partiels : cadence par pair alimentee par des acquittements par paquet (`p2p-flow`). US-076 partiel : auto-tests ARM de `aes_gcm.c`, `edid.c`, `p2p_flow.c`. Voir docs/lot69_plan.md.
