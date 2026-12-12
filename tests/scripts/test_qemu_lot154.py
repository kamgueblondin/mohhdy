#!/usr/bin/env python3
"""QEMU contract of Lot 154 (US-031), one boot at scale 8 (2x).

1. With "web-js on", /lot154/app.html (tests/fixtures/lot154/app.html,
   served by scripts/lot67_web_server.py) builds a string of 100 000
   pieces with s += piece (the engine collects inside the run), chains
   four DecompressionStream('gzip') on a file the server gzipped four
   times (1 050 000 bytes out), streams 1.5 MiB to the server chunk by
   chunk (Transfer-Encoding: chunked, over the 1 MiB a whole body may
   be), streams CompressionStream output that the server gunzips with
   Python, sees a 307 refuse a stream body, aborts an upload in the
   middle and reads a typed array live with for-of. web-read shows the
   line test_lot154_page.c checks on the host; the server log shows the
   chunk sizes it received (at most 64 KiB each) and the aborted body
   cut before its last chunk.
2. The shell (one code path with the explorer): date reads the RTC;
   tar -czf / -tvf, gzip -l and zip / unzip -l -v show that date, the
   modes and the owners of new archives (shell_arcmeta.c); tar selects
   members by name or glob, prints one with -O and honours --exclude;
   unzip selects members and prints them with -p, zip -x excludes;
   tar -r appends to the gzip archive and tar -d compares it with the disk;
   zip -d removes a member; gzip -r / -dc / gunzip -r on a tree.
3. The desktop at 2x (q=8): the chat window's shared chrome, then the
   explorer in /t154: i on m.tgz and on m.zip appends the summary of
   the shell's own listing (tar -tf, unzip -l) to the info line; then
   Enter on m.zip and m.tgz browses them in the window (members listed
   by the shell's tar -tf / unzip -l), i shows a member, p previews
   m154/a.txt, Enter extracts it into /t154 and refuses a second time,
   Suppr then o removes it from m.tgz (tar --delete),
   Backspace and Escape leave the archive; then
   the explorer's shared chrome (test_qemu_lot88_chrome.window_chrome:
   enlargeable title and buttons, maximize, restore, close).
"""
from __future__ import print_function

import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "..", "scripts"))
LOGS = os.path.join(HERE, "..", "..", "test_logs")
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot154-serial.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot154-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot154-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot154-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402
import test_qemu_lot67_web as lw  # noqa: E402
import test_qemu_lot88 as l88  # noqa: E402  (boot, stop, need, refuse, keep_log)
import test_qemu_lot88_chrome as chrome  # noqa: E402

ROOT = g.ROOT
SRV_LOG = os.path.join(g.LOG_DIR, "lot154-web-server.log")
need, refuse = l88.need, l88.refuse
lw.ALIASES.update({"(": "shift-9", ")": "shift-0", "[": "bracket_left", "]": "bracket_right", ",": "comma",
                   "'": "apostrophe", ">": "shift-dot", "+": "shift-equal", "!": "shift-1"})
lw.ALIASES.update({"\\": "backslash", "*": "shift-8", "{": "shift-bracket_left", "}": "shift-bracket_right"})

# the Chat and Fichiers dock icons (kernel/gfx_desktop.c gfx_desktop_dock_names)
CHAT_DOCK = 0
FILES_DOCK = 6
# test_lot154_page.c WANT154 without the console warnings (web-read shows
# the paragraph the page wrote)
WANT_PAGE = ('js154 cat 200000 p8p9 | chain 4 1050000 true "chain\\n" | up3 count154 chunked 24 1572864 true | '
             'zup gunzip154 chunked true true line | r307 TypeError | abort AbortError | typed 1249925002')


def say(msg):
    print("[lot154] %s" % msg, flush=True)


def server_log():
    with open(SRV_LOG, "r", errors="replace") as fh:
        return fh.read()


def step_page_js(mon, proc, u):
    t0 = time.monotonic()
    lw.run(mon, proc, "web-js on", "osui web-js on", 20)
    lw.run(mon, proc, "web-open %s/lot154/app.html" % u, "osui web page sections", 400, fail=["error="])
    read = lw.run(mon, proc, "web-read", "end154", 60)
    need(read, [WANT_PAGE], "web-read of the Lot 154 page")
    refuse(read, ["js154 wait", "js154 fail"], "web-read of the Lot 154 page")
    out = lw.run(mon, proc, "web-js status", "osui web-js on", 20)
    need(out, [" failed 0"], "web-js status after the Lot 154 page")
    log = server_log()
    need(log, ["POST /lot154/count154 ctype=application/octet-stream chunked chunks=24 bytes=1572864 max=65536 complete=True",
               "POST /lot154/redir307 ctype=None chunked chunks=1 bytes=1 max=1 complete=True"], "server log of the uploads")
    m = re.search(r"POST /lot154/gunzip154 ctype=None chunked chunks=(\d+) bytes=(\d+) max=(\d+) complete=True", log)
    if not m or int(m.group(1)) < 2 or int(m.group(3)) > 65536:
        raise RuntimeError("gunzip154 upload not streamed in chunks: %r" % (m.group(0) if m else None))
    m2 = re.search(r"POST /lot154/count154 ctype=None chunked chunks=(\d+) bytes=\d+ max=\d+ complete=False", log)
    if not m2:
        raise RuntimeError("the aborted upload did not reach the server as a cut body")
    say("100 000-piece concat, 4-stage DecompressionStream chain, 1.5 MiB chunked upload (24 x 64 KiB), streamed "
        "CompressionStream upload (%s chunks), 307 refused, abort mid-body (%s chunks, no last chunk), typed for-of "
        "in %.1fs" % (m.group(1), m2.group(1), time.monotonic() - t0))


def step_archives(mon, proc):
    """Lot 154 archive metadata: new archives carry the RTC time; tar -tvf
    and unzip -l -v list modes, owners and dates (shell_arcmeta.c)."""
    out = lw.run(mon, proc, "date", "date ok ", 20)
    m = re.search(r"date ok (\d{4}-\d{2}-\d{2}) ", out)
    if not m:
        raise RuntimeError("date: no RTC date in %r" % out[-300:])
    day = m.group(1)
    lw.run(mon, proc, "mkdir /m154", "mkdir ok", 20)
    lw.run(mon, proc, "write /m154/a.txt metadata lot154", "write ok", 20)
    lw.run(mon, proc, "mkdir /t154", "mkdir ok", 20)
    lw.run(mon, proc, "tar -czf /t154/m.tgz /m154", "tar ok m.tgz 2 entrees ", 30, fail=["[ERROR]"])
    out = lw.run(mon, proc, "tar -tvf /t154/m.tgz", "tar ok 2 entrees (gzip)", 30, fail=["[ERROR]"])
    need(out, ["drwxr-xr-x root/root         0 %s " % day, "-rw-r--r-- root/root        16 %s " % day,
               " m154/a.txt"], "tar -tvf of a new archive")
    lw.run(mon, proc, "gzip -k /m154/a.txt", "gzip ok a.txt.gz", 20, fail=["[ERROR]"])
    out = lw.run(mon, proc, "gzip -l /m154/a.txt.gz", "nom a.txt", 20, fail=["[ERROR]"])
    need(out, ["nom a.txt date %s " % day], "gzip -l MTIME")
    lw.run(mon, proc, "zip /t154/m.zip /m154", "zip ok m.zip ", 30, fail=["[ERROR]"])
    out = lw.run(mon, proc, "unzip -l -v /t154/m.zip", "unzip ok 3 entrees", 30, fail=["[ERROR]"])
    need(out, ["Length   Method", " %s " % day, "-rw-r--r-- m154/a.txt", "drwxr-xr-x m154/"], "unzip -l -v")
    say("tar -tvf, gzip -l and unzip -l -v show the RTC date %s, modes and owners of new archives" % day)


def gui_key(mon, proc, name, marker, label):
    start = len(g.log_text())
    g.send_key(mon, name)
    if marker:
        g.wait_for(proc, marker, g.CMD_TIMEOUT, start)
        say("%s -> %s" % (label, marker))
    else:
        time.sleep(0.4)


def info_key(mon, proc, key, marker, label):
    start = len(g.log_text())
    if key:
        g.send_key(mon, key)
        time.sleep(0.3)
    g.send_key(mon, "i")
    out = g.wait_for(proc, marker, g.CMD_TIMEOUT, start)
    say("%s -> %s" % (label, marker))
    return out


def step_gui(qmp, mon, proc):
    g.send_command_until(mon, "gui", "osui gui live", proc, wait_prompt=False)
    g.wait_for(proc, "OSUI-SNAP", g.CMD_TIMEOUT)
    time.sleep(1.5)
    docks = g.desktop_hit_centers(chrome.W, chrome.H)["docks"]
    chat = chrome.window_chrome(qmp, mon, proc, "chat", dock=docks[CHAT_DOCK])
    g.send_command_until(mon, "/files /t154", "osui files open dir=/t154", proc, mode="getc", wait_prompt=False)
    time.sleep(1.5)
    # entries: m.tgz (selected), m.zip
    info_key(mon, proc, None, "osui files info /t154/m.tgz  fichier", "explorer [Info] on m.tgz")
    g.wait_for(proc, " | tar ok 2 entrees (gzip)", g.CMD_TIMEOUT)
    info_key(mon, proc, "down", "osui files info /t154/m.zip  fichier", "explorer [Info] on m.zip")
    g.wait_for(proc, " | unzip ok 3 entrees", g.CMD_TIMEOUT)
    # Enter on m.zip browses it; i on a member; Backspace leaves
    gui_key(mon, proc, "ret", "osui files arc open /t154/m.zip 3 membres", "explorer Enter on m.zip")
    gui_key(mon, proc, "down", "", "member down")
    gui_key(mon, proc, "i", "osui files arc info m154/", "explorer [Info] on a zip member")
    gui_key(mon, proc, "backspace", "osui files arc close /t154/m.zip", "explorer leaves m.zip")
    # m.tgz (m154/, m154/a.txt): preview and extract a.txt into /t154
    gui_key(mon, proc, "up", "", "up to m.tgz")
    gui_key(mon, proc, "ret", "osui files arc open /t154/m.tgz 2 membres", "explorer Enter on m.tgz")
    gui_key(mon, proc, "down", "", "member down")
    gui_key(mon, proc, "p", "osui files arc view m154/a.txt metadata lot154", "explorer preview of m154/a.txt")
    gui_key(mon, proc, "ret", "osui files arc extract m154/a.txt | tar ok 1 entree extraite dans /t154",
            "explorer extracts m154/a.txt")
    gui_key(mon, proc, "ret", "osui files arc refused m154/a.txt | tar: m154/a.txt: existe deja",
            "explorer refuses to overwrite m154/a.txt")
    # Suppr then o: the member leaves the archive (the shell's tar --delete)
    gui_key(mon, proc, "delete", "", "Suppr on m154/a.txt")
    gui_key(mon, proc, "o", "osui files arc delete m154/a.txt | tar ok m.tgz -1 entree, 1 restante ",
            "explorer removes m154/a.txt from m.tgz")
    gui_key(mon, proc, "esc", "osui files arc close /t154/m.tgz", "explorer leaves m.tgz")
    files = chrome.window_chrome(qmp, mon, proc, "app", dock=docks[FILES_DOCK])
    if files["q"] != 8 or chat["q"] != 8:
        raise RuntimeError("explorer chrome scale q=%d, chat q=%d (want 8 at 2x)" % (files["q"], chat["q"]))
    if files["btn"] != chrome.py_btn(files["title"], files["q"]) or files["btn"] <= chrome.BTN:
        raise RuntimeError("explorer button side %d at 2x (gfx_wm_btn %d, 1x %d)"
                           % (files["btn"], chrome.py_btn(files["title"], files["q"]), chrome.BTN))
    say("the explorer listed m.tgz and m.zip through the shell's tar -tf and unzip -l; chat and explorer chrome "
        "at q=%d, btn %d" % (files["q"], files["btn"]))


def step_tar_select(mon, proc):
    """Lot 154 GNU tar member selection: names after the archive, -O to
    the console and --exclude on creation (shell_tar.c)."""
    out = lw.run(mon, proc, "tar -tf /t154/m.tgz m154/a.txt", "tar ok 1 entree (gzip)", 30, fail=["[ERROR]"])
    need(out, ["m154/a.txt 16"], "tar -tf with a member name")
    lw.run(mon, proc, "tar -xf /t154/m.tgz --to-stdout m154/a.txt", "metadata lot154", 30, fail=["[ERROR]"])
    lw.run(mon, proc, "tar -tf /t154/m.tgz m154/zz", "introuvable dans l'archive", 30)
    lw.run(mon, proc, "mkdir /x154", "mkdir ok", 20)
    lw.run(mon, proc, "tar -czf /x154/x.tgz /m154 --exclude=*.gz", "tar ok x.tgz 2 entrees ", 30, fail=["[ERROR]"])
    out = lw.run(mon, proc, "tar -tf /x154/x.tgz", "tar ok 2 entrees (gzip)", 30, fail=["[ERROR]"])
    refuse(out, ["a.txt.gz"], "tar --exclude")
    say("tar selected one member, printed it with --to-stdout, refused a missing name and excluded *.gz on creation")
    lw.run(mon, proc, "write /x154/n.txt append lot154", "write ok", 20)
    lw.run(mon, proc, "tar -rf /x154/x.tgz /x154/n.txt", "tar ok x.tgz +1 entree, 3 au total ", 30, fail=["[ERROR]"])
    lw.run(mon, proc, "tar -df /x154/x.tgz --directory=/", "tar ok 3 entrees identiques dans /", 30, fail=["[ERROR]"])
    lw.run(mon, proc, "write /x154/n.txt changed", "write ok", 20)
    out = lw.run(mon, proc, "tar -df /x154/x.tgz --directory=/", "tar: 1 difference, 2 identiques", 30)
    need(out, ["x154/n.txt: taille differente"], "tar -d after a change")
    say("tar -r appended to a gzip archive; tar -d found it identical, then the changed file")
    out = lw.run(mon, proc, "unzip -l /t154/m.zip m154/a.txt", "unzip ok 1 entree", 30, fail=["[ERROR]"])
    need(out, ["m154/a.txt 16"], "unzip -l with a member name")
    lw.run(mon, proc, "unzip -p /t154/m.zip m154/a.txt", "metadata lot154", 30, fail=["[ERROR]"])
    lw.run(mon, proc, "zip /x154/y.zip /m154 -x *.gz", "zip ok y.zip 2 entrees", 30, fail=["[ERROR]"])
    out = lw.run(mon, proc, "unzip -l /x154/y.zip", "unzip ok 2 entrees", 30, fail=["[ERROR]"])
    refuse(out, ["a.txt.gz"], "zip -x")
    lw.run(mon, proc, "zip -d /x154/y.zip m154/a.txt", "zip ok y.zip -1 entree, 1 restante ", 30, fail=["[ERROR]"])
    out = lw.run(mon, proc, "unzip -l /x154/y.zip", "unzip ok 1 entree", 30, fail=["[ERROR]"])
    refuse(out, ["m154/a.txt"], "zip -d")
    say("unzip selected and printed one member (-p); zip -x left *.gz out; zip -d removed a member")
    lw.run(mon, proc, "mkdir /x154/g", "mkdir ok", 20)
    lw.run(mon, proc, "write /x154/g/one.txt gzip tree one", "write ok", 20)
    lw.run(mon, proc, "mkdir /x154/g/sub", "mkdir ok", 20)
    lw.run(mon, proc, "write /x154/g/sub/two.txt gzip tree two", "write ok", 20)
    lw.run(mon, proc, "gzip -r /x154/g", "gzip ok /x154/g: 2 fichiers", 30, fail=["[ERROR]"])
    lw.run(mon, proc, "gzip -dc /x154/g/sub/two.txt.gz", "gzip tree two", 30, fail=["[ERROR]"])
    lw.run(mon, proc, "gunzip -r /x154/g", "gunzip ok /x154/g: 2 fichiers", 30, fail=["[ERROR]"])
    lw.run(mon, proc, "cat /x154/g/sub/two.txt", "gzip tree two", 20)
    say("gzip -r compressed a tree, gzip -dc printed one file, gunzip -r restored the tree")


def boot(hp):
    proc, mon, qmp = l88.boot(8, hp)
    try:
        g.wait_for(proc, "net-driver stack ring3 ready", g.CMD_TIMEOUT)
        time.sleep(0.5)
        u = "http://10.0.2.2:%d" % hp
        step_page_js(mon, proc, u)
        step_archives(mon, proc)
        step_tar_select(mon, proc)
        step_gui(qmp, mon, proc)
    finally:
        l88.stop(proc, mon, qmp)
        l88.keep_log("qemu-lot154-serial-2x.log")


def main():
    if not os.path.isfile(os.path.join(lw.PKI, "test_ca.pem")):
        subprocess.run([sys.executable, os.path.join(ROOT, "scripts", "lot67_gen_pki.py"), lw.PKI], check=True)
    os.makedirs(g.LOG_DIR, exist_ok=True)
    hp = 31000 + os.getpid() % 9000
    srv_log = open(SRV_LOG, "w")
    srv = subprocess.Popen([sys.executable, os.path.join(ROOT, "scripts", "lot67_web_server.py"), lw.PKI,
                            str(hp), str(hp + 1)], stdout=srv_log, stderr=subprocess.STDOUT)
    t0 = time.monotonic()
    try:
        boot(hp)
        say("lot154 qemu ok in %.1fs" % (time.monotonic() - t0))
        return 0
    finally:
        srv.terminate()
        try:
            srv.wait(timeout=5)
        except Exception:
            srv.kill()
        srv_log.close()


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print("[lot154] FAIL: %s" % exc, flush=True)
        sys.exit(1)
