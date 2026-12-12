# Lot 154 plan

Base 1769b82 (main after PR 312), branch cursor/lot154-big-bundle,
PR 313. US-031 stays partial, phase3_complete stays false.

## Delivered

### JavaScript: collection inside a running script (wf_jsgc.c, wf_jsrun.c)

- First gap of Lot 153 closed. The engine collects at safe points
  inside one synchronous run and inside one microtask chain, not
  only when idle: allocation pressure triggers a collection, and a
  failed allocation retries once after a full collection.
- Roots: the interpreter value stack, the coroutine stacks, the
  registers of the current frame, and extra roots for the parser,
  JSON and RegExp statics that were reachable only from C locals.
- String builders: `s += piece` appends into a growing builder
  instead of copying the whole string each time, so a loop of
  100 000 pieces stays linear.
- Proof: test_lot154_gc and test_lot154_sb (node expectations, stress
  and poison modes), make test-gc-stress (every allocation collects).

### JavaScript: streaming compression (wf_zstream.c, wf_jsstream.c)

- CompressionStream emits deflate segments as input arrives (it no
  longer waits for flush); DecompressionStream uses a resumable
  inflater, so a chunk boundary can fall anywhere. Backpressure
  pauses the transform when the readable side is full.
- A chain of four DecompressionStream('gzip') inflates a file the
  server gzipped four times (1 050 000 bytes out).
- Typed array iterators are live (a for-of sees writes made during
  the loop).
- Proof: test_lot154_zstream (Python zlib vectors, every split
  point), test_lot154_zjs (node expectations).

### JavaScript: chunked streamed uploads (wf_upload.c, wf_jsnet.c)

- Partial of Lot 153 closed: fetch with a ReadableStream body and
  duplex 'half' sends the body with Transfer-Encoding: chunked as
  the stream produces it (one HTTP chunk per piece, pieces cut at
  64 KiB), on its own connection. The 1 MiB whole-body bound does
  not apply; a page upload is bounded at 32 MiB.
- A 303 answer is followed with GET; 307 and 308 are refused
  ("redirect 30x: a stream body cannot be sent again", TypeError in
  the page) because the body cannot be replayed.
- Abort closes the connection without the last chunk, so the server
  sees a cut body. Closing the page or a new realm aborts an
  upload in flight.
- Without the upload hook (host tests of earlier lots) the Lot 153
  read-then-send path is kept.
- Proof: test_lot154_upload (8 tests against a scripted server),
  test_lot154_page (the fixture page through wf_jspage_run).

### Shell: archive metadata (shell_arcmeta.c, shell_tar.c, shell_zip.c, shell_gzip.c)

- The shell sets an archive clock from the RTC (SYS_RTC_UTC). New
  tar, zip and gzip files carry that time; without a clock the Lot
  153 bytes are kept (time 0, DOS 1980-01-01).
- tar reads pax extended headers ('x' and 'g': path, linkpath, size,
  mtime, uid, gid, uname, gname), GNU long names ('L', 'K') and
  base-256 numbers. tar -tvf prints a GNU-style line (mode,
  owner/group, size, date, name). Hard links are extracted as copies
  of their earlier target; symbolic links are listed and skipped.
  Names up to 259 bytes are read whole; extraction refuses a name
  the VFS cannot hold ("nom trop long pour le VFS") instead of
  cutting it.
- zip and unzip read the ZIP64 extra field and the ZIP64 end of
  central directory; unix modes come from the external attributes;
  symbolic link members are listed "name -> target" and skipped on
  extraction. unzip -l -v prints a detailed listing (length, method,
  size, ratio, date, time, CRC-32, mode, name).
- gzip writes MTIME from the clock and gzip -l prints the date.
- Proof: test_lot154_arc (14 tests; pax and GNU archives made by
  Python tarfile, a ZIP64 archive made by Python zipfile, vectors in
  the generated lot154_arc.inc).

### Shell: GNU tar member selection, append, compare and delete (shell_tar.c)

- Names after the archive select members in -t and -x: the name
  itself, everything under a directory name (by whole components:
  "docs/dee" does not select "docs/deep"), or a shell glob (* ? [set],
  backslash escapes; * crosses '/', as GNU tar's default). A name
  that matches nothing is an error ("introuvable dans l'archive") and
  extraction then writes nothing (checked in the first pass).
- --exclude=PATTERN (or --exclude PATTERN, up to 16) drops members in
  -c, -t and -x when the pattern matches the whole name, its last
  component or a leading directory; the roots named on a -c command
  line are kept.
- -O / --to-stdout prints the selected files to the console instead
  of writing them (nothing is created, existing files do not matter).
- -r / --append adds paths after the last member (pax and GNU
  records are skipped to find the end). The whole archive is in
  memory, so a gzip archive is decompressed, extended and compressed
  again (GNU tar refuses compressed archives); the bounds of -c apply
  and the archive cannot be added to itself.
- --delete removes the selected members with the pax / GNU records
  that precede them (bytes moved down in place, gzip compressed again
  when it was); a missing name writes nothing and an archive left
  empty is refused.
- -d / --compare / --diff checks every selected member against the
  file of the same name (under -C DIR when given): "absent du disque",
  "taille differente", "contenu different", "(n')est (pas) un dossier
  sur le disque"; the command fails when there is a difference and
  -v lists the identical members. Long forms --list, --extract and
  --create are accepted too.
- The usage line is unchanged; the glob is iterative with one
  backtrack point (cost bounded by pattern length times name length).
- Proof: test_lot154_arc (test_tar_glob, _select_members, _exclude,
  _to_stdout, _append, _compare, _delete), make qemu-lot154
  (step_tar_select).

### Shell: Info-ZIP member selection and deletion (shell_zip.c)

- unzip takes member names or wildcards after the archive (whole-name
  match with the same glob as tar; a directory entry is compared
  without its trailing '/'), in -l, -t, extraction and the new -p.
  A name that matches nothing is an error and extraction then writes
  nothing.
- -x PATTERN... excludes members in unzip and leaves matching paths
  out of a new zip (the roots named on the command line stay).
- unzip -p prints the selected files to the console (CRC checked,
  nothing written).
- zip -d ARCHIVE NAMES... removes the matching members: the other
  local records are copied as they are (data descriptors included)
  and the central directory is rewritten with the new offsets. A name
  that matches nothing is an error and nothing is written; an archive
  left empty is refused; a ZIP64 archive is refused (its 8-byte
  offsets would need rewriting).
- Proof: test_lot154_arc (test_unzip_select_members,
  test_zip_exclude_and_print, test_zip_delete,
  test_zip_delete_zip64_refused, test_zip_delete_descriptors: a
  hand-built archive with signed and unsigned data descriptors), make
  qemu-lot154.

### Shell: gzip -r, -d, -c and several files (shell_gzip.c)

- gzip -r DIR compresses every file under DIR that does not end in
  .gz (6 levels, 64 entries a level); gzip -d -r and gunzip -r
  restore every .gz. A file that fails is reported and the walk goes
  on; the summary line counts files, skipped names and errors, and the
  command fails when there was an error. -r on a file is that file.
- gzip -d is gunzip and takes several files; gzip and gzip -d go on
  after a failing file. -c with -d (or gunzip -c) prints the
  decompressed bytes like zcat, nothing written; gzip -c alone stays
  a usage error (it would print binary data).
- The Lot 153 forms and usage lines are unchanged ("gunzip a.gz
  destination" keeps its destination argument).
- Proof: test_lot154_arc (test_gzip_recursive,
  test_gzip_several_and_stdout), make qemu-lot154.

### GUI: archive listing and browsing in the file explorer (osui_files.c)

- [Info] (i) on a .tar.gz, .tgz, .tar, .zip or .gz appends the
  summary line of the shell's own listing (tar -tf, unzip -l,
  gzip -l: one code path with the console) to the info line; a
  damaged archive shows the error line instead.
- Enter on a .tar, .tar.gz, .tgz or .zip browses it in the same
  window: the members (from the shell's tar -tf / unzip -l) are listed
  with sizes and kinds, the archive is the last crumb of the
  breadcrumb and the title. Enter (or e, or a double click) extracts
  the selected member, a directory with what lies under it, into the
  current directory through the shell's tar -xf / unzip (no
  overwrite, no absolute or ".." names); p previews the first line of
  a file member (tar -O / unzip -p, nothing written); i shows its
  size; Suppr (or the [Suppr] button) then o removes the member, a
  directory with its content, through the shell's tar --delete /
  zip -d and reads the listing again (the shell refuses to empty an
  archive); Backspace, Left, Escape or a click on the breadcrumb go back
  to the directory. Up to 64 members are shown (the explorer list
  bound); the status says when an archive has more.
- The chat and explorer windows pass the shared chrome check at 2x
  (title, enlargeable buttons, maximize, restore, close).
- Proof: test_osui_files (test_info_lists_archives,
  test_browse_tar_archive, test_browse_zip_archive,
  test_browse_errors, test_browse_delete_member), make qemu-lot154.

## Tests

- Host: test_lot154_gc, _sb, _zstream, _zjs, _upload, _page, _arc,
  test_osui_files; make test-all; make test-gc-stress.
- QEMU (make qemu-lot154, CI job lot154-upload-archives-apps2x): one
  boot at scale 8. The page /lot154/app.html (concatenation of 100 000
  pieces, the four-level gzip chain, a 1.5 MiB chunked upload in 24
  chunks of at most 64 KiB, a CompressionStream upload the server
  gunzips, the 307 refusal, an aborted upload, live typed iterator);
  the server log is checked for the chunk sizes and the cut body.
  Then date, tar -czf / -tvf, gzip -l, zip / unzip -l -v with the RTC
  date; tar -tf with a member name, --to-stdout, a missing name and
  --exclude=*.gz on creation; tar -r on the gzip archive and tar -d
  before and after a change; unzip -l / -p with a member name and
  zip -x, zip -d; gzip -r, gzip -dc and gunzip -r on a tree; then the explorer [Info] on m.tgz and m.zip, Enter into
  both archives (info, preview, extraction, refusal, Suppr, leave) and the shared
  chrome of the chat and explorer windows at q=8.

## Not in this lot (honest)

- The guest network relay sends at most 72 bytes per system call, so
  an upload moves about 16 KiB/s in QEMU; the page test uses 1.5 MiB
  for that reason (3 MiB passed locally in 306 s).
- The JS intern table (atoms) is never reclaimed by the collector.
- Archives stay bounded by the 64 KiB VFS file limit; the VFS has no
  owners, modes, times or links, so extraction cannot restore them
  (they are listed only); no encrypted zip.
- RequestInit mode, cache, credentials, referrer, integrity and
  keepalive are still shown but not enforced.
- zip -d refuses ZIP64 archives; tar -r on a gzip archive rewrites it
  whole (the archive is in memory, 64 KiB compressed at most); the
  explorer lists at most 64 members of an archive.
- US-068/US-073, US-076, US-080 and US-081 are unchanged and stay
  partial. US-078 and US-097 stay simule.

## First gap for Lot 155

The guest network send path. OS_NET_RELAY_MAX_IN limits one send
system call to 72 bytes, so a chunked upload or any large POST moves
at about 230 frames per second (1.5 MiB takes about 95 s in QEMU).
Lot 155 should let the Ring 3 network service accept a larger buffer
per call (bounded, copied once into the kernel relay ring) and prove
a 3 MiB chunked upload in QEMU under one minute without changing the
rights model.
