# Lot 150 plan

Base 96af4a5 (main). One large bundle on US-031 (web
compatibility and JavaScript). US-031 stays partial.
phase3_complete stays false. Simulated parts stay simulated.

## Delivered

### JavaScript: typed arrays (wf_jstyped.c)

ArrayBuffer, DataView and the nine typed arrays Int8Array ..
Float64Array (Uint8ClampedArray included). Elements are
little-endian. Float32 rounding is done with integer operations
only (nearest, ties to even, subnormals). The integer-indexed
exotic behaviour lives in wf_jsrt.c: a canonical numeric key
reads the element or undefined and never the prototype chain;
an out-of-range write is dropped. The prototype methods are
there (at, copyWithin, entries, every, fill, filter, find,
findIndex, findLast, findLastIndex, forEach, includes, indexOf,
join, keys, lastIndexOf, map, reduce, reduceRight, reverse, set,
slice, some, sort, subarray, toLocaleString, toReversed,
toSorted, toString, values, with; from and of on each
constructor; ArrayBuffer.isView and slice; the DataView get and
set methods).
Bound: 1 MiB per buffer, and never more than the free arena
minus 64 KiB (RangeError, no abort).

Not done: BigInt64Array and BigUint64Array (no BigInt),
Float16Array, resizable and transferable buffers (no detach),
SharedArrayBuffer and Atomics, Symbol.species,
Object.defineProperty and Object.freeze on elements.

### JavaScript: TextEncoder and TextDecoder (wf_jstext.c)

UTF-8 encode (a lone surrogate becomes U+FFFD) and encodeInto
(whole characters only). Decode utf-8 (WHATWG maximal subparts),
utf-16le/be and windows-1252 (with the latin1 and ascii labels),
with fatal, ignoreBOM and stream (at most three pending bytes).

### JavaScript: Intl (wf_jsintl.c)

NumberFormat (decimal, percent, currency; fraction and
significant digits, minimumIntegerDigits, useGrouping,
signDisplay, compact short and long, scientific and engineering;
format, formatToParts, resolvedOptions), PluralRules (cardinal
and ordinal), ListFormat, RelativeTimeFormat, DateTimeFormat
(dateStyle, timeStyle, the common component sets), Collator
(sensitivity, numeric, ignorePunctuation), and
getCanonicalLocales / supportedLocalesOf. Five locales (en-US,
en-GB, fr-FR, de-DE, es-ES), negotiated down the requested list;
another language falls back to en-US and says so in
resolvedOptions().locale. Number.prototype.toLocaleString,
String.prototype.localeCompare and the Date locale methods go
through it.

Not done: other locales, style 'unit', currencyDisplay 'name',
time zones (UTC only), Segmenter, DisplayNames, DurationFormat;
collation is a Latin primary / accent / case key, not the UCA.

### JavaScript: MutationObserver (wf_jsmo.c)

new MutationObserver(callback), observe(node, options) with
childList, attributes, characterData, subtree, attributeOldValue,
characterDataOldValue and attributeFilter (the WHATWG option
rules), disconnect() and takeRecords(). wf_jsdom.c calls the
hooks from its mutation primitives (insert, detach, attribute
set and remove, character data), so every DOM API that changes
the tree is seen. A compound change (innerHTML, textContent,
replaceChildren, replaceWith, replaceChild, outerHTML,
insertAdjacentHTML, append/prepend/before/after, a fragment
insert, document.write) is one childList record per target, as
browsers give. The fragment parser is muted. Records are
delivered after the script in one microtask, callback(records,
observer); a throwing callback is reported and the next observer
still runs. Bounds: 64 observers, 64 registrations each, 4096
queued records per observer, 256 nodes per batched record.
Root fix on the way: removeAttribute did not bump the DOM change
counter, so the layout cache missed a removed hidden, class or
style attribute.

Not done: transient registrations (a node removed from an
observed subtree is not followed); addedNodes/removedNodes are
arrays (no item()); attributeNamespace is always null.

### JavaScript: crypto (wf_jscrypto.c)

crypto.getRandomValues (integer typed arrays up to 65536 bytes;
TypeMismatchError for float arrays and DataView,
QuotaExceededError past 65536), crypto.randomUUID (version 4),
crypto.subtle.digest with SHA-1, SHA-256, SHA-384 and SHA-512
(a promise of an ArrayBuffer; NotSupportedError for other names).
Random bytes come from a ChaCha20 generator (RFC 8439 block) that
rekeys after every request. The guest shell seeds it with 32
bytes of wf_guest entropy (RDRAND, else the TSC-jitter pool)
before each page pass and REPL line (wf_jsweb_set_entropy,
wf_guest_random). Unseeded (host unit tests) the values are well
formed but predictable, and js_crypto_seeded() says so.

Not done: the rest of SubtleCrypto (encrypt, sign, importKey,
deriveBits), CryptoKey, the secure-context gate.

### JavaScript: Blob, File, FileReader and blob: URLs (wf_jsblob.c)

Blob (parts: strings as UTF-8 with lone surrogates as U+FFFD,
BufferSources, blobs; type lowercased, dropped when not printable
ASCII; size, slice with negative and swapped bounds, text,
arrayBuffer, bytes), File (name, lastModified, Date.now when not
given), FileReader (readAsArrayBuffer, readAsBinaryString,
readAsText with BOM sniffing then the label then UTF-8,
readAsDataURL with application/octet-stream for an untyped blob;
readyState, result, error, abort; loadstart, progress, load,
loadend in one microtask; abort and loadend at once from abort();
InvalidStateError while busy; the on* handlers take their place
among the addEventListener listeners as in HTML; once and
handleEvent). One blob holds at most 1 MiB (the ArrayBuffer cap).
In pages: URL.createObjectURL / revokeObjectURL
(blob:<origin>/<uuid>, "null" for an opaque origin; at most 256
live URLs), fetch of a blob: URL answers from memory (200, the
blob type; a revoked URL is a network error), Response.blob,
arrayBuffer and bytes, and a Blob or BufferSource as a fetch or
Response body (the blob type, or no Content-Type).

Not done: Blob.stream (no ReadableStream), Response.formData,
FileReader on a blob larger than 1 MiB, blob: URLs in img or
iframe src.

### JavaScript runtime fixes

- Weak tables (WeakMap, WeakSet, WeakRef, FinalizationRegistry)
  compact in place when less than half full instead of growing:
  the peak memory of test_lot115_weak went from 1.07 MB to 847 KB
  and the top-growth oscillation is gone.

### Engine: a table directly inside a table, section or row

Up to Lot 149, a table whose parent is a table, tbody, thead,
tfoot or tr was a 0x0 box with "table child refused". As an HTML
parser does (a table start tag in table context closes the open
table), the box tree now places it right after the outer table:
several keep source order, one nested in a moved one follows it
in turn, a table in a cell or a caption stays, and content
fostered out of the inner table goes before it. The DOM lists are
untouched (unsplice restores them). The lot133, lot136 and lot148
host assertions that pinned the refusal now pin the new layout
(not refused, laid out, after the outer table).

Difference kept and documented: rows that follow the inner table
in the source stay in the outer table (a parser would close the
outer table and turn them into body text).

## Tests

Host (make test-all): test_lot150_typed.c, test_lot150_text.c,
test_lot150_intl.c, test_lot150_crypto.c and the Blob/File part
of test_lot150_blob.c compare console lines with what node v24
prints for the same source (expectations produced by node,
TZ=UTC); the FileReader cases of test_lot150_blob.c are written
from the File API (node has no FileReader); test_lot150_mo.c
runs pages through wf_jspage_run with expectations written from
the WHATWG DOM record steps, plus blob: URLs, Response bytes and
Blob bodies through a request hook; test_lot150_engine.c covers
the nested tables.

QEMU (make qemu-lot150, CI job lot150-nested-tables-web-apis):
one boot at scale 4. web-inspect of /web/lot150.html (the two
inner tables are laid out below the outer one, in order, with no
diagnostic); web-js on and /lot150/app.html
(tests/fixtures/lot150/app.html) shows the MutationObserver,
typed array, TextEncoder, Intl, crypto and Blob (FileReader data
URL, fetch of a blob: URL) line that the host test also checks;
the js REPL answers randomUUID, a typed-array reduce,
TextEncoder, a Blob size and FileReader, and two randomUUID draws
differ. GUI: the chat window and the editor window (/edit) pass
the shared chrome check of Lot 88 (maximize, grip resize clamped
to the screen, close) at text scale q=4, the same scale for
both.

## Not in this lot

US-068/US-073, US-076, US-080 and US-081 are unchanged and stay
partial. US-078 and US-097 stay simule. The window chrome tests
of Lot 88 (every window type at 1x and 2x) and the text scale
test are unchanged; Lot 150 adds the editor window to the chrome
check at 1x only.

## First gap for Lot 151

Rows that follow a nested table in the source stay in the outer
table; an HTML parser closes the outer table there and makes them
body text. Lot 151 should end the outer table at the inner one in
the box tree (the rows after it become stray content after the
inner table), with the same unsplice guarantee.
