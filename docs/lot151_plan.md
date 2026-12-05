# Lot 151 plan

Base d95afe7 (main). One large bundle on US-031 (web
compatibility and JavaScript). US-031 stays partial.
phase3_complete stays false. Simulated parts stay simulated.
Guest code is freestanding C in Ring 3 with bounded memory; the
kernel, its rights model and the syscall ABI are unchanged.

## Delivered

### Engine: the outer table ends at a nested table (webeng.c)

Lot 150 placed a table found directly in a table, section or row
after the outer table but kept the rows that followed it in the
outer table (first gap for Lot 151). An HTML parser closes the
outer table at the inner table's start tag: what follows (later
cells of the row, later rows, later sections) is parsed in body
context, where the table part tags are dropped and their content
(text, inline and block elements, other tables) is kept. The box
tree now does the same: the content after the inner table moves,
in source order, to just after it; the table parts themselves
(and the anonymous row and cell boxes built for them) leave the
box tree, and their children take their place. A hidden inner
table closes the outer one too (the parser does not see CSS). A
table in a cell or a caption is unchanged. The DOM lists are
untouched: a second style pass gives the same geometry (unsplice
guarantee of Lot 150).

### JavaScript: SubtleCrypto secret-key algorithms (wf_jssubtle.c)

encrypt, decrypt, sign, verify, generateKey, importKey,
exportKey, deriveBits, deriveKey, wrapKey and unwrapKey, each a
promise (an error is a rejection), with the Web Crypto algorithm
normalization and the checks in the order of the specification.
HMAC (SHA-1/256/384/512; raw and jwk), AES-GCM (any IV length,
additionalData, tagLength 32..128), AES-CBC (PKCS#7), AES-CTR
(counter wrap refused), AES-KW (RFC 3394), PBKDF2 and HKDF.
CryptoKey with type, extractable, algorithm and usages (the same
objects on each read). AES is FIPS 197 with the S-box computed
at first use. Bounds: 1 MiB data (the ArrayBuffer cap), PBKDF2
at most 10^6 iterations per block (OperationError beyond, a
guest bound), HKDF at most 255 hash blocks (RFC 5869).

Not done: RSA, ECDSA, ECDH, Ed25519, X25519, the spki and pkcs8
formats, the secure-context gate. Operations settle in the same
job (a browser runs them on a worker).

### JavaScript: Streams (wf_jsstream.c)

ReadableStream (start, pull, cancel, strategies, desiredSize;
default reader, tee, pipeTo with preventClose / preventAbort /
preventCancel, pipeThrough, values and for await,
ReadableStream.from), WritableStream (start, write, close,
abort, backpressure, the default writer), TransformStream
(transform, flush, cancel, enqueue, error, terminate),
CountQueuingStrategy, ByteLengthQueuingStrategy,
TextEncoderStream and TextDecoderStream. The abstract operations
of the Streams Standard are written step by step so the
microtask order matches node. Each stream, controller, reader
and writer keeps its internal slots in an array the collector
sees. Bound: a queue holds at most 16384 chunks (the stream
errors with a RangeError beyond).

Not done: byte streams (type 'bytes', BYOB readers and
autoAllocateChunkSize are refused), the signal option of pipeTo,
WritableStreamDefaultController.signal, transferable streams.

### JavaScript: Blob.stream, Response.body, Response.formData

Blob.prototype.stream() gives one Uint8Array chunk with all the
bytes (node gives one chunk per part; the bytes are the same).
In pages, Response.body is a ReadableStream (null for a null
body and for the 204, 205 and 304 statuses), bodyUsed follows
the stream, text() and the other readers lock it, clone() tees
it, and a ReadableStream can be a Response body (refused when
locked or disturbed). Response.formData() parses a multipart
(boundary from the Content-Type) or urlencoded body into a new
FormData (at most 256 parts; a TypeError otherwise). FormData
now holds File values (a Blob becomes a File named "blob" or the
given filename), has and delete take the name, keys, values and
entries are iterators, and a FormData body is sent as multipart
with escaped names and filenames, CRLF newlines and the part
Content-Type.

Not done: fetch() with a ReadableStream request body (the guest
sends whole bodies); the FormData and URLSearchParams iterators
are array iterators over a snapshot, not live iterators.

### JavaScript: Intl time zones (wf_jstz.c, wf_jsintl.c)

Intl.DateTimeFormat and the Date locale methods take timeZone:
UTC, fixed offsets (+04:00, -0330, +05), Etc/GMT+N and about 80
IANA zones and their old names (case-insensitive), and
timeZoneName short, long, shortOffset and longOffset in the seven
locales; resolvedOptions() gives the canonical zone. An unknown
zone is a RangeError ("Invalid time zone specified: X"), as in
node; Lot 150 printed UTC for every zone without a word. The
zone table (wf_jstz_data.h) is generated from node v24 / ICU 77
output; the rules (US, EU, south-east Australia, New Zealand, or
none) are computed in C on int32 minutes, with 400-year cycles
for far dates. Root fix on the way: the 24-hour clock now pads
the hour as ICU does (not in es-ES; not with seconds and a zone
name), and resolvedOptions().hour says "2-digit" when it pads;
one Lot 150 expectation that pinned "UTC" for Europe/Paris now
pins the zone.

Not done: the current daylight saving rule is used for every
year (dates before the rule began, or zones that changed their
rule, get today's offset); zones outside the table are a
RangeError; shortGeneric and longGeneric are a RangeError.

### JavaScript: the it-IT and pt-BR locales and two Intl root fixes (wf_jsintl.c)

it-IT joins en-US, en-GB, fr-FR, de-DE and es-ES, written by hand
from node v24 / ICU 77 output like the others: numbers (grouping
from five digits, "1234,50 EUR-sign" style currency with the code for
USD and JPY), compact K / Mln / Mld / Bln and the long words
("mille" alone for one thousand, "mila miliardi"), plural rules
(one, many for a non-zero multiple of a million; ordinal many for
8, 11, 80 and 800), lists (e / o), relative time (tra ... / ... fa,
ieri, domani, l'altro ieri), dates (05/01/26, 5 gen 2026, 5
gennaio 2026, lunedi (with the grave accent) 5 gennaio 2026, " alle ore " before the
time) and the Italian zone names of the table zones (the zone
table is regenerated with it-IT). An it tag with another region
resolves to "it" (the guest has no regional data; node keeps the
region).

pt-BR is written the same way: the currency before the number
with a no-break space (R$ 1.234,50; R$ for BRL in every locale
whose CLDR data has the symbol, the code in es-ES and it-IT),
compact mil / mi / bi / tri and milhao / milhoes, plural one for
an integer part 0 or 1 (0,5 and 1,5 too) and many for a multiple
of a million, lists (e / ou), relative time (em ... / ha ...,
ontem, amanha, anteontem), dates (05/01/2026, 5 de jan. de 2026,
5 de janeiro de 2026, segunda-feira, 5 de janeiro de 2026, " as "
before the time) and the Portuguese zone names. pt-PT and pt
resolve to "pt" with the Brazilian data (node has pt-PT data of
its own).

Root fixes found on the way, both pre-existing in Lot 150:
useGrouping: true now means "always" (ECMA-402; it was "auto", so
es-ES printed 1234 where node prints 1.234), and the numeric date
widths follow ICU: a month-day-year request that mixes numeric and
2-digit takes the widths it asks for (en-US 01/5/2026, de 05.1.),
the y/M pattern pads the month in en-GB and fr (01/2026), and
resolvedOptions() reports the month and day width the pattern
prints (en-GB and fr default dates say 2-digit, as in node).

### GUI: the editor window chrome at 2x

`make qemu-lot151` boots at ui-scale 8 (2x) and runs the shared
chrome check of Lot 88 (test_qemu_lot88_chrome.window_chrome) on
the chat window and then the text editor (/edit): close button
where the guest's hit test puts it, button side from gfx_wm_btn
(28 px at q=8, 14 at 1x), maximize and restore to the same rect,
grip resize clamped to the screen and an exact 100 x 60 shrink,
close. Lot 150 ran the editor at 1x only. No guest change was
needed: the editor already used the one chrome path. The shell
commands (web-*, js) go through the same shell path in the
console and the GUI.

## Tests

Host (make test-all): test_lot151_engine.c (the table close:
rows, cells and sections after the inner table, chains, hidden
inner tables, tables in cells, a second style pass, 40 rows, and
initrd_content/web/lot151.html), test_lot151_subtle.c,
test_lot151_stream.c and test_lot151_intl.c (console lines
compared with what node v24 prints for the same source, TZ=UTC,
plus C tests of the zone rules on every year, unknown zones and
far dates; RFC test vectors for HMAC, HKDF, PBKDF2 and AES-KW),
test_lot151_intl_it.c and test_lot151_intl_pt.c (it-IT and
pt-BR against node, the numeric date widths in all seven locales,
useGrouping, BRL),
test_lot151_page.c (pages through wf_jspage_run: Response.body,
formData, multipart encoding, a fetch round trip through a
request hook, a fetched body as a stream, the part bound, and
tests/fixtures/lot151/app.html).

QEMU (make qemu-lot151, CI job
lot151-table-close-streams-chrome2x): one boot at scale 8.
web-inspect of /web/lot151.html (the outer table is one row
high, the inner table, the content of the two later rows and the
div follow in order, no diagnostic); web-js on and
/lot151/app.html shows the streams, Blob.stream, formData,
HMAC, AES-GCM and time zone line the host test checks; the js
REPL answers a time zone format, ReadableStream, importKey and a
queuing strategy; the chat and editor windows pass the chrome
check at q=8. Local run: 268 s.

## Not in this lot

US-068/US-073, US-076, US-080 and US-081 are unchanged and stay
partial. US-078 and US-097 stay simule. Other Intl locales
(nl, ja, zh, pt-PT data, ...) still fall back to en-US or to the
data of their language. Minimize and dock
restore of the editor are checked at 1x only (the Lot 88 dock
centres are known at 1x).

## First gap for Lot 152

Intl.DateTimeFormat uses today's daylight saving rule for every
year. A page that shows a 2006 New York date in summer, or any
Brazil or Mexico date before their rule changed, prints the
wrong hour. Lot 152 should keep the historical rule changes of
the table zones (start year, end year and rule per period, from
the same node / ICU source) and pick the period by the UTC year.
