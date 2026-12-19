# Lot 158 plan

Base: origin/main 301f78c (after PR 317 and PR 316).
Branch: cursor/lot158-big-bundle. PR 318. Status: sections 1 to 6 done; live
Google search remains blocked by its enablejs wall. US-031 partial,
phase3_complete=false.

## 1. Streaming kernel pipes between spawned Ring 3 ELF stages (first gap of Lot 157) - done

Before Lot 158, spawned Ring 3 ELF pipeline stages ran sequentially
through the bounded 16 KiB capture buffer of kernel/out_capture.c: a
producer could not stream more than 16 KiB to a downstream ELF, and an
infinite producer could not be stopped early when a downstream reader
exited.

Kernel (kernel/pipe.h, kernel/pipe.c, include/os_syscalls.h,
kernel/syscall/syscall.c, kernel/task/task.c):

- Static pool of OS_PIPE_MAX (16) kernel pipes, each backed by a
  4096-byte ring buffer (OS_PIPE_BUF) with up to 8 reader PIDs and 8
  writer PIDs. Zero heap allocation; kernel rights model unchanged.
- SYS_PIPE (166) with operations OS_PIPE_CREATE, OS_PIPE_READ,
  OS_PIPE_WRITE, OS_PIPE_CLOSE, OS_PIPE_BIND_NEXT, OS_PIPE_STAT and
  OS_PIPE_DESTROY.
- Cooperative blocking via kctx_save() + schedule() when a writer hits a
  full ring buffer or a reader hits an empty ring buffer while writers
  remain open.
- Automatic endpoint cleanup on task exit/kill via pipe_task_gone() in
  task_report_parent_exit(): closing the last writer delivers EOF (0) to
  readers; closing the last reader delivers OS_PIPE_BROKEN (-3) to
  writers and terminates an uncooperative writer after
  OS_PIPE_BROKEN_KILL (16) ignored broken-pipe writes.
- SYS_PUTC, SYS_PUTS, SYS_STDIN_READ and SYS_GETS route transparently
  through a task's bound stdout/stdin pipe when present, so existing
  Ring 3 ELF programs (pipeupper, pipecount) stream with zero changes.

Test-initrd proof ELF programs (TEST_ONLY_PROGRAMS in Makefile and
userspace/Makefile; never shipped in production my_initrd.tar):
userspace/pipeseq.c, userspace/pipeyes.c, userspace/pipehead.c,
userspace/pipecat.c.

Shell concurrent pipeline runner (userspace/shell_stream.h/.c, wired
into shell_run_pipeline in userspace/shell.c on the single shared shell
path for console and GUI terminal):
- Detects contiguous runs of 2..4 spawned ELF stages, allocates
  inter-stage kernel pipes, binds stdin/stdout per child via
  OS_PIPE_BIND_NEXT, spawns all stages concurrently, pumps upstream
  input and downstream output cooperatively, waits for upstream writers
  to stop on OS_PIPE_BROKEN, and destroys pipes cleanly.
- Verified in host unit tests (tests/unit/kernel/test_lot158_pipe.c,
  43,305 checks; tests/unit/userspace/test_lot158_stream.c, 31 checks)
  and live in QEMU (make qemu-lot158):
  - pipeseq 5000 | pipeupper | pipecount streams 23,915 bytes (>16 KiB)
    across 3 concurrent Ring 3 ELF stages with zero truncation.
  - pipeyes hello | pipehead 5 | pipecount stops the infinite producer
    cleanly via OS_PIPE_BROKEN after 5 lines.
  - pipeseq 25 | pipecat | pipecount streams 3 ELF stages cleanly.

## 2. Browser reader link-density fix (Lot 157 section 10 gap) - done

Root cause in userspace/wf_score.c: <td> was classified as a standalone
block_tag. On search result pages with 17+ result rows beside a small
0-option form, the enclosing <table> exceeded the 85% whole-page cap
(score 0), so a single snippet <td> won as the page root and dropped
all result links.

Fix in userspace/wf_score.c:
- Track row count (<tr>) on enclosing <table> frames in the scorer stack.
- Reject unclassed <td> cells inside multi-row tables (rows >= 2) as
  standalone document roots while preserving 1-row layout tables and
  navigation/chrome rejection.
- Verified by tests/unit/userspace/test_lot158_reader.c (152 checks,
  sweeping 1..30 result rows x 0..30 options across table and paragraph
  layouts) and live in QEMU on /lot158/many.html (25-row search results
  table beside a 0-option form) at both 1x and 2x.
- Second cause found in QEMU at 2x: the page viewport is narrower at 2x
  (about 496 px), text wraps more, and the first reader section of that
  page needed 105 display items while the display list holds
  OS_FB_WEB_ITEMS (96), so links 19 and 20 were dropped (items 96,
  dropped 9). Raising the display list to 128 broke the existing display
  budget tests, and lowering WF_SECTION_NODES changed the section count
  of long pages (lot67 host "long page end" expects 26 sections), so
  both stay unchanged. The reduced reader document turns table rows into
  <p> blocks, so a row-based cut never fired in the guest. Instead, when
  the GUI lays out a reader section and the display list dropped items,
  the section is split in two near its middle at a block start
  (wf_section_split, userspace/wf_section.c, called from
  web_show_section through shell_page_split_section) and laid out again,
  up to 6 times. The open elements at the cut are reopened in the new
  section, and the next sections keep their content. Sections that fit
  the display list are never split, so their counts stay the same. On
  the host reproduction at the 2x viewport the first section splits into
  two sections of 55 items with 0 dropped (links 1..10 and 11..20), and
  the last section keeps links 21..25.
- The QEMU test collects web-links of every reader section
  (web-section k) and requires all 25 result links at 1x and at 2x.

## 3. Shell POSIX redirections on the shared shell path - done

userspace/shell_redir.h/.c, wired into handle_line in userspace/shell.c,
with cmd_cat stdin fallback when invoked without file arguments:
- Output redirection: >, >>, 2>, 2>>, 2>&1, &>, &>>.
- Input redirection: < file and <<< here-string.
- Verified by tests/unit/userspace/test_lot158_redir.c (67 checks) and
  live in QEMU.

## 4. Freestanding pipeline, data and developer tools - done

All tools are freestanding C (zero heap, no libc, no 64-bit division),
registered on the single shared shell path (console and GUI terminal):
- jq (userspace/shell_json.h/.c): RFC 8259 JSON parser, pretty/compact/
  sorted formatter, path/index/slice/pipe/builtin filter engine (-r, -c,
  -S, -e, -n, -s, --tab). 70 host checks.
- csv (userspace/shell_csv.h/.c): RFC 4180 CSV/TSV parser and query tool
  (headers, select, where, sort, head, tail, stats, fmt, to-json, count;
  interoperates with jq). 30 host checks.
- envsubst, colrm, sponge, semver, ini (userspace/shell_pipeutil.h/.c):
  template variable expansion, column deletion, in-place pipeline file
  rewrite, SemVer 2.0.0 parse/cmp/bump/sort, INI config get/set/del/
  to-json. 34 host checks.
- diff3, diffstat (userspace/shell_diff3.h/.c): 3-way merge with
  conflict markers and unified diff histogram summary. 16 host checks.
- cronexpr, urlparse (userspace/shell_cron.h/.c): 5-field POSIX cron
  parser/matcher/Gregorian leap-year next-N calculator and RFC 3986 URL
  parser/percent-coder/query extractor. 22 host checks.

## 5. Shared window chrome at 1x and 2x in parallel QEMU - done

tests/scripts/test_qemu_lot158.py runs 1x (q=4) and 2x (q=8) QEMU boots
in parallel, verifying streaming pipes, redirections, new tools, the
25-row search table reader fix, and the shared window chrome (close,
minimize/dock, maximize, resize, enlargeable text) for chat, status
pane, file explorer and full-screen browser at both 1x and 2x.

## 6. Documentation regression fix from PR 316 merge - done

Restored the Lot 157 (PR 317) Phase 3 status paragraph in
US/mohhdy_user_stories_master.md that was accidentally dropped when
PR 316 merged after PR 317 (9975622..301f78c).

## Partial / remaining

- Live Google search still stops at Google's enablejs wall (no
  client-side V8/Chromium JS runtime in the guest).
- US-031 remains partial; phase3_complete remains false.

## First gap for Lot 159

First gap for Lot 159: shell job control and background pipelines
(&, jobs, fg, bg, wait, kill on streaming Ring 3 ELF pipelines and
redirected commands) plus streaming pipes for mixed builtin-and-ELF
stages without an intermediate 16 KiB capture buffer.
