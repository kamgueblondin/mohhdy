# Lot 153 plan

Base origin/main after Lot 152 (PR 311, d3c5b30). One large bundle
on US-031 (web compatibility and JavaScript) plus the shell and the
file explorer. US-031 stays partial. phase3_complete stays false.
Simulated parts stay simulated and are named below. Guest code is
freestanding C in Ring 3 with bounded memory; the kernel, its rights
model and the syscall ABI are unchanged. PR 312.

## Delivered

### JavaScript: abort signals in the engine (wf_jsabort.c)

The first gap of Lot 152 is closed. AbortController, AbortSignal,
EventTarget-style listeners, Event and DOMException now live in the
engine (Lot 114 had a plain-object AbortController in the page
runtime). AbortSignal has aborted, reason, onabort,
throwIfAborted(), add/removeEventListener with {once, signal},
dispatchEvent, AbortSignal.abort(reason), AbortSignal.timeout(ms) (a
TimeoutError through the page timers) and AbortSignal.any(signals)
with dependent signals, ordered as the DOM Standard says (every
dependent's reason is set before any event runs). The engine keeps
"abort algorithms" that run before the listeners. DOMException has
name, message, the legacy code table and its 25 constants.

pipeTo(dest, {signal}) takes the signal: abort with the signal's
reason, abort the destination and cancel the source unless
preventAbort / preventCancel, reject the pipe promise; pipeTo waits
for the writes already started, as node 24 does (a write tracker).
WritableStreamDefaultController.signal is aborted by
WritableStream.abort before the sink's abort runs.

Bounds: 256 listeners and 256 abort algorithms per signal, 256
sources in AbortSignal.any. Kept difference: the dependent and source
lists are strong (the standard's are weak); the default reason uses
the browser message.

### JavaScript: ArrayBuffer detach and transfer (wf_jstyped.c, wf_jshist.c)

ArrayBuffer.prototype.detached, transfer(), transferToFixedLength(),
resizable buffers ({maxByteLength}, resize, resizable,
maxByteLength) and length-tracking typed arrays and DataViews. Every
typed array method checks for a detached or out-of-bounds view with
V8's messages, including after user code ran (valueOf that detaches).
structuredClone clones buffers, views and blobs and honours the
transfer list. Byte streams now transfer as the Streams Standard
says (enqueue, BYOB read, respond detach the caller's buffer) and a
byte stream tee is the byte tee: the Lot 152 copy differences are
closed, and the Lot 152 tests that pinned them now check node's
results. Bound: a resizable buffer owns maxByteLength bytes from the
start (at most 16 MiB by the field width, and the arena).

### JavaScript: Request and stream request bodies (wf_jsnet.c)

The Request class with undici's checks and messages (method token,
CONNECT/TRACE/TRACK refused, URL resolved against the page,
credentials in the URL refused, RequestInit enumerations, no body
with GET/HEAD, a ReadableStream body only with duplex 'half'),
clone(), the body methods shared with Response, and fetch(input,
init) builds a Request. A ReadableStream request body works.
Simulated: the stream body is read to the end and then sent in one
request (no chunked upload); mode, credentials, cache, redirect,
referrer, integrity and keepalive are kept and shown but the
guest's network hook ignores them. Response(blob).body gives one
chunk per blob part.

### JavaScript: iterator helpers and live iterators (wf_jsiter.c, wf_jsapi.c)

%IteratorPrototype%, the Iterator global (abstract; Iterator.from)
and the ES2025 helpers map, filter, take, drop, flatMap, reduce,
toArray, forEach, some, every, find with V8's messages (re-entrant
next() throws, a throwing callback closes the iterator). Map, Set,
String and generator iterators get their own prototypes under it.
URLSearchParams and FormData iterators are live (an append after
keys() is seen), closing the Lot 151 snapshot partial. super() into
a native constructor binds this.

### JavaScript: CompressionStream and DecompressionStream (wf_deflate.c, wf_jsstream.c)

A hand-written DEFLATE encoder (LZ77 with hash chains and lazy
matching, a 32 KiB window, each block the cheapest of stored, fixed
and dynamic Huffman with length-limited codes) and checked decoders
for raw deflate, zlib and gzip (CRC-32, Adler-32, sizes, truncation,
trailing junk). CompressionStream and DecompressionStream for
'deflate', 'deflate-raw' and 'gzip' with node's messages and error
codes (Z_DATA_ERROR, Z_BUF_ERROR, ERR_TRAILING_JUNK_AFTER_STREAM_END,
ERR_STREAM_NULL_VALUES, ERR_INVALID_ARG_TYPE). Output decodes with
Python's zlib and gzip; the ratio is close to zlib's level 6.
Bounds: 512 KiB of input and 1 MiB of output per stream (the
message names the bound). Kept differences: the compressor emits its
output at flush (one chunk); the decompressor re-decodes the input
so far on each chunk; a write with no reader waits (TransformStream
backpressure, node takes it at once).

### Shell: gzip, gunzip, zcat, tar, zip, unzip (shell_gzip.c, shell_tar.c, shell_zip.c)

The same DEFLATE code serves the shell, on files of the kernel VFS:

- gzip [-k] [-l] [-t] FILE, gunzip [-k] FILE.gz [DEST], zcat FILE.gz
  (the original name in the header; gzip -lN and gzip -dc of the
  host read the output).
- tar -c[z][v]f ARCHIVE PATH..., tar -tf, tar -x[v]f ARCHIVE [-C DIR
  | --directory=DIR]: POSIX ustar (prefix field for long names),
  optional gzip layer detected by its bytes, .tgz / .tar.gz imply -z.
  GNU tar and Python's tarfile read the archives; Python pax
  archives with links are read (links listed as skipped).
- zip [-r] [-v] ARCHIVE.zip PATH..., unzip -l / -t / [-v] ARCHIVE
  [-d DIR]: PKZIP with deflate or stored members (stored when deflate
  does not shrink), unix modes in the central directory; Info-ZIP
  unzip and Python's zipfile read the archives.

Extraction (tar and unzip) checks every member before writing
anything: absolute names, ".." parts and backslashes are refused,
an existing file is never overwritten (existing directories are
reused), the CRC-32 of each zip member is checked; encrypted members,
ZIP64 and other methods are refused with their reason.

Bounds (labeled): files, archives and members are at most 64 KiB
(the VFS file limit FSOPS_FILE_MAX); a tar image at most 192 KiB
before compression; 64 entries per archive, 6 directory levels.
No owners, modes or times are kept (the VFS has none): files are
written 0644, mtime 0 (tar) or 1980-01-01 (zip).

### GUI: the file explorer [Zip] (osui_files.c)

The explorer's new [Zip] button and z key call the same shell
functions on the selection: a directory D becomes D.tar.gz, a
D.tar.gz / D.tgz / D.zip is extracted in place, another .gz is
gunzipped, any other file gzipped. The status line and the serial
log show the shell's own line ("osui files tar ok dd.tar.gz 2
entrees ..."), and the new entry is selected. One code path for the
console shell, the desktop terminal and the explorer.

## Tests

Host (make test-all): test_lot153_abort.c (signals, any, timeout,
DOMException against node), test_lot153_transfer.c (detach,
transfer, resizable buffers, structuredClone transfer),
test_lot153_stream.c (pipeTo signal, controller signal, the write
tracker, byte transfers), test_lot153_iter.c (helpers and live
iterators against node), test_lot153_deflate.c (28 C tests: Python
zlib vectors, every truncated prefix, junk, stored/fixed/dynamic
blocks), test_lot153_zip.c (CompressionStream and
DecompressionStream against node), test_lot153_page.c (the fixture
page tests/fixtures/lot153/app.html through wf_jspage_run with the
server routes emulated), test_lot153_gzip.c, test_lot153_tar.c (13
tests, including a Python pax archive) and test_lot153_ziparc.c (7
tests, Python zipfile archives with deflate, stored and bzip2
members), and test_osui_files.c (z on files, directories, .tar.gz
and .zip, errors).

QEMU (make qemu-lot153, CI job lot153-gzip-streams-files2x): one boot
at scale 8. web-js on and /lot153/app.html posts a Request, uploads a
ReadableStream body that the server echoes, decompresses the server's
gzip file with DecompressionStream, sends CompressionStream output
that the server gunzips with Python, runs iterator helpers, transfer
and the pipeTo signal; the shell runs gzip, gzip -l, gzip -t, zcat,
gunzip, tar -czf / -tf / -xvf and zip / unzip -l / -t / -d on a tree;
the js REPL answers CompressionStream, Iterator.from and transfer;
the explorer archives a directory, compresses and restores a file and
refuses to extract over existing files; the chat and explorer windows
pass the shared chrome check (maximize, resize, minimize and dock
restore, close) at q=8. Local run: 396 s.

## Not in this lot (honest)

- No chunked request upload (the stream body is read then sent);
  the RequestInit fields other than method, headers, body, signal
  and duplex are not enforced by the network hook.
- CompressionStream emits one chunk at flush; no 'deflate64' or
  'brotli'; the stream bounds above.
- Archives are bounded by the 64 KiB VFS file limit; no symbolic
  links, owners, modes or times; no ZIP64 or encrypted zip.
- US-068/US-073, US-076, US-080 and US-081 are unchanged and stay
  partial. US-078 and US-097 stay simule.

## First gap for Lot 154

Garbage collection inside a long script. The engine collects only
when idle (js_gc_idle, between tasks), never inside one synchronous
run or one microtask chain. A page loop that builds a string with
`s += piece` thousands of times, or decodes many stream chunks in one
promise chain, keeps every intermediate value alive and exhausts the
3 MiB arena ("out of memory") although little of it is reachable.
Lot 153 works around it (one output buffer per DecompressionStream,
tests build strings with join). Lot 154 should collect at safe points
inside a run (allocation pressure, with the interpreter's stack and
registers as roots) or add rope strings for concatenation, and prove
it with a page that concatenates 100 000 pieces and a long
DecompressionStream chain in QEMU.
