# Lot 152 plan

Base origin/main after Lot 151 (PR 310). One large bundle on
US-031 (web compatibility and JavaScript). US-031 stays partial.
phase3_complete stays false. Simulated parts stay simulated.
Guest code is freestanding C in Ring 3 with bounded memory; the
kernel, its rights model and the syscall ABI are unchanged.

## Delivered

### JavaScript: Intl zone rule history (wf_jstz.c, wf_jstz_data.h)

The first gap of Lot 151 is closed: each of the 82 table zones
keeps its rule history from 1970. A zone is a list of periods
(start minute, standard offset, daylight saving amount, the
daylight state at the start of the year, up to three yearly
transitions such as "second Sunday of March at 02:00" or
"October 9"), generated from node v24 / ICU 77 and picked by the
instant, the transitions evaluated in its UTC year. A 2006 New
York summer date, Brazil before 2019, Mexico before 2022, Paris in
1975 (no summer time) and New York in January 1974 (summer time
all year) now print node's hour. The short and long names are
kept per offset and daylight state with the date they began
(metazone changes). The check: every offset change node reports
for the 82 zones from 1970 to 2037 (test_lot152_tz.c and its
generated table lot152_tz_vectors.h).

### JavaScript: generic zone names and the date-time join (wf_jsintl.c)

timeZoneName shortGeneric and longGeneric ("PT", "Pacific Time",
"Central European Time") in the seven locales, in ICU's order
(the standard name away from daylight time, the generic name near
it, a partial location form when the metazone is shared). Lot 151
refused them with a RangeError. Date and time component sets are
joined as ICU does (", " in en-US, " " or " a las " where the
locale says so).

### JavaScript: public-key SubtleCrypto (wf_jssubtle.c and new files)

RSASSA-PKCS1-v1_5, RSA-PSS and RSA-OAEP (SHA-1 to SHA-512, 512 to
4096 bits), ECDSA and ECDH (P-256, P-384, P-521), Ed25519 and
X25519: generateKey (a CryptoKeyPair), importKey and exportKey in
raw (public EC and OKP keys, compressed points accepted on
import), spki, pkcs8 and jwk, sign and verify, encrypt and decrypt
(OAEP with a label), deriveBits and deriveKey (ECDH, X25519),
wrapKey and unwrapKey of these keys. CryptoKey.type is "public" or
"private" for them, and the usage errors use node's words. The
arithmetic is hand-written freestanding C: wf_jsbn.c (fixed-size
bignums, Montgomery multiplication, modular inverse, Miller-Rabin),
wf_jsec.c (the NIST curves in Jacobian coordinates, point
decompression), wf_jsed.c (Ed25519 and X25519 over GF(2^255-19),
RFC 8032 and RFC 7748), wf_jsrsa.c (PKCS#1 v1.5, PSS, OAEP, key
generation with CRT), wf_jsasn1.c (the DER of spki, pkcs8 and
PKCS#1, strict: malformed lengths, trailing bytes and wrong OIDs
are a DataError).

### GUI: editor minimize and dock restore at 2x

`make qemu-lot152` boots at ui-scale 8 (2x) and runs the shared
Lot 88 chrome check with the dock on the chat window (Chat dock
icon), which it then closes, and on the text editor (/edit):
maximize and back to the same rect, grip resize, then minimize
(no close button left on screen) and a click on the Editeur dock
icon brings the window back, then close. The chat goes first so
that no other window draws a close button while the editor is
minimized (a first run with the chat left open saw its button). Lot 151 checked the
editor at 2x without minimize; the dock geometry does not depend
on the text scale (kernel/gfx_desktop.c dock_geom), so the dock
centres of the 1x check hold at 2x. No guest change was needed:
the editor uses the one chrome path, and the web-* and js commands
go through the same shell path in the console and the GUI.

## Tests

Host (make test-all): test_lot152_tz.c (every node offset change
of the 82 zones 1970-2037, names and generic names in the seven
locales, the date-time join, far dates), test_lot152_pk.c (console
lines compared with node v24 for generate/import/export/sign/
verify/encrypt/decrypt/derive/wrap of every algorithm and format,
node's error names and messages; C tests: RFC 8032 vectors and the
s >= L rejection, RFC 7748 vectors including 1000 iterations, node
signatures verified, DER forms and malformed DER, bignum bounds,
RSA generation, ECDSA edge cases), test_lot152_page.c (the
fixture page tests/fixtures/lot152/app.html through wf_jspage_run,
twice in one arena, key errors in a page).

QEMU (make qemu-lot152, CI job lot152-zones-pubkey-dock2x): one
boot at scale 8. web-js on and /lot152/app.html shows the zone
history, generic name, Ed25519, ECDSA and ECDH line the host test
checks; the js REPL answers a 1975 and a 2026 Paris hour and the
key methods; the chat and editor windows pass the chrome check
with minimize and dock restore at q=8. Local run: 243 s.

## Not in this lot (honest)

- Before 1970 a zone uses its first period (ICU knows older
  offsets: New York war time in 1943 prints EST here, EWT/GMT-4 in
  node). The generic names use today's metazone for every year
  (Lisbon before 1996, Kyiv before 1990, Istanbul, Anchorage before
  1983, Algiers before 1981, Vancouver after its 2026 change differ
  from node).
- SubtleCrypto: no secure-context gate, no Ed448 or X448, no RSA
  keys with more than two primes; the RSA and ECDSA private
  operations are not constant-time; Ed25519 does not refuse a
  non-canonical y >= p in a public key; the operations settle in
  the same job (a browser uses a worker).
- Streams partials of Lot 151 are still open: byte streams (type
  'bytes', BYOB readers, autoAllocateChunkSize; a RangeError), the
  pipeTo signal and WritableStreamDefaultController.signal,
  Blob.stream gives one chunk (node: one per part), fetch with a
  ReadableStream request body, the FormData and URLSearchParams
  iterators are snapshots. A byte stream draft (the controller,
  the BYOB reader and request after the Streams Standard, node's
  messages probed) was started but is not in this lot.
- US-068/US-073, US-076, US-080 and US-081 are unchanged and stay
  partial. US-078 and US-097 stay simule.

## First gap for Lot 153

Byte streams. `new ReadableStream({type: 'bytes'})` is a
RangeError, getReader({mode: 'byob'}) a TypeError, and
Blob.stream / Response.body are default streams with one chunk, so
a page that reads a download into its own buffer (the common BYOB
loop) fails. Lot 153 should add ReadableByteStreamController,
ReadableStreamBYOBReader and ReadableStreamBYOBRequest after the
Streams Standard (pull-into descriptors, autoAllocateChunkSize,
read(view, {min}), respond and respondWithNewView, the release and
cancel steps), make Blob.stream and Response.body byte streams with
one chunk per blob part as node does, and compare with node v24.
The guest has no ArrayBuffer detach: enqueue copies the chunk and
a BYOB read fills the view's own buffer; that difference should be
documented and tested.
