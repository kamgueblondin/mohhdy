#!/usr/bin/env python3
"""QEMU contract of Lot 153 (US-031): the Lot 153 page-script web APIs,
the gzip shell commands, the js REPL, and the file explorer's [Zip]
action with the shared window chrome, in one boot at scale 8 (2x).

1. With "web-js on", /lot153/app.html (tests/fixtures/lot153/app.html,
   served by scripts/lot67_web_server.py) builds a Request, posts a
   ReadableStream body (duplex: 'half') that the server echoes,
   decompresses a gzip file from the server with DecompressionStream,
   posts CompressionStream output that the server gunzips with Python's
   gzip (another implementation), runs iterator helpers and a live
   URLSearchParams iterator, transfers an ArrayBuffer, clones with a
   transfer list, and aborts with AbortSignal.timeout and a pipeTo
   signal; web-read shows the line that test_lot153_page.c checks on
   the host.
2. The shell (the same dispatch as the desktop terminal): gzip, gzip -l,
   gzip -t, zcat and gunzip on a file of the kernel VFS
   (userspace/shell_gzip.c over the DEFLATE codec of the pages), then
   tar -czf / -tf / -xvf on a tree (userspace/shell_tar.c, ustar) and
   zip / unzip -l / -t / -d (userspace/shell_zip.c, PKZIP).
3. The js REPL answers CompressionStream, Iterator.from and
   ArrayBuffer.prototype.transfer.
4. The desktop at 2x (q=8): the chat window's shared chrome (maximize
   and back, grip resize, minimize and dock restore, close), then the
   file explorer opened on /z153 archives a directory with z (the
   shell's tar -czf), compresses and decompresses a file (gzip /
   gunzip), refuses to extract over existing files, then the same chrome on the
   explorer (test_qemu_lot88_chrome.window_chrome, the one chrome path).
"""
from __future__ import print_function

import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "..", "scripts"))
LOGS = os.path.join(HERE, "..", "..", "test_logs")
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot153-serial.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot153-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot153-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot153-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402
import test_qemu_lot67_web as lw  # noqa: E402
import test_qemu_lot88 as l88  # noqa: E402  (boot, stop, need, refuse, keep_log)
import test_qemu_lot88_chrome as chrome  # noqa: E402

ROOT = g.ROOT
SRV_LOG = os.path.join(g.LOG_DIR, "lot153-web-server.log")
need, refuse = l88.need, l88.refuse
lw.ALIASES.update({"(": "shift-9", ")": "shift-0", "[": "bracket_left", "]": "bracket_right", ",": "comma",
                   "'": "apostrophe", ">": "shift-dot", "+": "shift-equal", "!": "shift-1"})
lw.ALIASES.update({"\\": "backslash", "*": "shift-8", "{": "shift-bracket_left", "}": "shift-bracket_right"})

# the Chat and Fichiers dock icons (kernel/gfx_desktop.c gfx_desktop_dock_names)
CHAT_DOCK = 0
FILES_DOCK = 6
# test_lot153_page.c WANT153 with its double space collapsed: web-read
# renders the line as HTML text (white space runs become one space)
WANT_PAGE = ("js153 req POST 1 xx true true | up echo153 text/plain abcd | gz 300 mohhdy | zip unzip153 100 hello | "
             "iter 4,6,8 a,b | tr true 4 0 1,2 | abort TimeoutError stop")
TEXT = "mohhdy lot153 gzip mohhdy lot153 gzip mohhdy lot153 gzip mohhdy lot153 gzip"


def say(msg):
    print("[lot153] %s" % msg, flush=True)


def step_page_js(mon, proc, u):
    lw.run(mon, proc, "web-js on", "osui web-js on", 20)
    lw.run(mon, proc, "web-open %s/lot153/app.html" % u, "osui web page sections", fail=["error="])
    read = lw.run(mon, proc, "web-read", "end153", 60)
    need(read, [WANT_PAGE], "web-read of the Lot 153 page")
    refuse(read, ["js153 wait", "js153 fail"], "web-read of the Lot 153 page")
    out = lw.run(mon, proc, "web-js status", "osui web-js on", 20)
    need(out, [" failed 0"], "web-js status after the Lot 153 page")
    say("Request, stream upload, gzip both ways with the server, iterators, transfer and abort ran in the page")


def step_shell(mon, proc):
    lw.run(mon, proc, "mkdir /z153", "mkdir ok", 20)
    lw.run(mon, proc, "write /z153/a.txt " + TEXT, "write ok", 20)
    n = len(TEXT) + 1
    out = lw.run(mon, proc, "gzip /z153/a.txt", "gzip ok a.txt.gz", 20, fail=["[ERROR]"])
    need(out, ["gzip ok a.txt.gz %d -> " % n], "gzip of a %d-byte file" % n)
    out = lw.run(mon, proc, "gzip -l /z153/a.txt.gz", "nom a.txt", 20, fail=["[ERROR]"])
    need(out, [" original %d ratio " % n], "gzip -l")
    lw.run(mon, proc, "gzip -t /z153/a.txt.gz", "gzip ok a.txt.gz intact (%d octets)" % n, 20, fail=["[ERROR]"])
    out = lw.run(mon, proc, "zcat /z153/a.txt.gz", TEXT, 20, fail=["[ERROR]"])
    lw.run(mon, proc, "gunzip /z153/a.txt.gz", "gunzip ok a.txt %d octets" % n, 20, fail=["[ERROR]"])
    lw.run(mon, proc, "cat /z153/a.txt", TEXT, 20)
    lw.run(mon, proc, "zcat /z153/a.txt", "pas au format gzip", 20)
    say("gzip, gzip -l, gzip -t, zcat and gunzip round-trip a %d-byte file of the VFS" % n)
    # (the harness types lower case only, so -C is spelled --directory)
    # tar: a gzip-compressed ustar archive of the tree, listed, extracted
    # elsewhere, and a second extraction that refuses to overwrite
    lw.run(mon, proc, "mkdir /z153/dd", "mkdir ok", 20)
    lw.run(mon, proc, "write /z153/dd/b.txt beta lot153", "write ok", 20)
    lw.run(mon, proc, "mkdir /t153", "mkdir ok", 20)
    out = lw.run(mon, proc, "tar -czf /t153/z.tgz /z153", "tar ok z.tgz 4 entrees ", 30, fail=["[ERROR]"])
    out = lw.run(mon, proc, "tar -tf /t153/z.tgz", "tar ok 4 entrees (gzip)", 30, fail=["[ERROR]"])
    need(out, ["z153/", "z153/dd/b.txt 12", "z153/a.txt %d" % n], "tar -tf")
    out = lw.run(mon, proc, "tar -xvf /t153/z.tgz --directory=/t153", "tar ok 4 entrees extraites dans /t153", 30,
                 fail=["[ERROR]"])
    need(out, ["x z153/dd/b.txt"], "tar -xvf")
    lw.run(mon, proc, "cat /t153/z153/dd/b.txt", "beta lot153", 20)
    lw.run(mon, proc, "tar -xf /t153/z.tgz --directory /t153", "existe deja", 20)
    say("tar -czf, -tf and -xvf moved a tree through a gzip ustar archive; re-extraction refused to overwrite")
    # zip / unzip: the same tree as a PKZIP archive
    lw.run(mon, proc, "zip -v /t153/w.zip /z153/dd", "zip ok w.zip 2 entrees ", 30, fail=["[ERROR]"])
    out = lw.run(mon, proc, "unzip -l /t153/w.zip", "unzip ok 2 entrees", 30, fail=["[ERROR]"])
    need(out, ["z153/dd/", "z153/dd/b.txt 12"], "unzip -l")
    lw.run(mon, proc, "unzip -t /t153/w.zip", "unzip ok w.zip intact (2 entrees)", 30, fail=["[ERROR]"])
    lw.run(mon, proc, "mkdir /t153/u", "mkdir ok", 20)
    lw.run(mon, proc, "unzip /t153/w.zip -d /t153/u", "unzip ok 2 entrees extraites dans /t153/u", 30,
           fail=["[ERROR]"])
    lw.run(mon, proc, "cat /t153/u/z153/dd/b.txt", "beta lot153", 20)
    lw.run(mon, proc, "unzip /t153/w.zip -d /t153/u", "existe deja", 20)
    say("zip -v, unzip -l, unzip -t and unzip -d moved the tree through a PKZIP archive")


def js(mon, proc, code, want):
    out = lw.run(mon, proc, "js " + code, "osui js ", 30, fail=["error="])
    need(out, ["osui js => " + want], "js " + code)
    return out


# the key echo check of type_line compares lower case: capitals are spelled
# as \\x escapes inside strings (A 41, B 42, C 43, D 44, I 49, S 53)
REPL = (
    ("typeof this['\\x43ompression\\x53tream']", "'function'"),
    ("typeof this['\\x44ecompression\\x53tream']", "'function'"),
    ("this['\\x49terator'].from([1,2,3]).map(x=>x*2)['to\\x41rray']().join()", "'2,4,6'"),
    ("new this['\\x41rray\\x42uffer'](8).transfer(3)['byte\\x4cength']", "3"),
)


def step_repl(mon, proc):
    for code, want in REPL:
        js(mon, proc, code, want)
    say("the js REPL has CompressionStream, DecompressionStream, Iterator helpers and ArrayBuffer transfer")


def gui_key(mon, proc, name, marker, label):
    start = len(g.log_text())
    g.send_key(mon, name)
    g.wait_for(proc, marker, g.CMD_TIMEOUT, start)
    say("%s -> %s" % (label, marker))


def move_to(mon, proc, name, path):
    """One arrow key, then i (info) logs the selected path."""
    start = len(g.log_text())
    g.send_key(mon, name)
    time.sleep(0.3)
    g.send_key(mon, "i")
    g.wait_for(proc, "osui files info %s  fichier" % path, g.CMD_TIMEOUT, start)
    say("explorer %s -> %s" % (name, path))


def step_gui(qmp, mon, proc):
    g.send_command_until(mon, "gui", "osui gui live", proc, wait_prompt=False)
    g.wait_for(proc, "OSUI-SNAP", g.CMD_TIMEOUT)
    time.sleep(1.5)
    docks = g.desktop_hit_centers(chrome.W, chrome.H)["docks"]
    # the chat window opens with the desktop: its chrome first, and its
    # close leaves the explorer alone on screen
    chat = chrome.window_chrome(qmp, mon, proc, "chat", dock=docks[CHAT_DOCK])
    g.send_command_until(mon, "/files /z153", "osui files open dir=/z153", proc, mode="getc", wait_prompt=False)
    time.sleep(1.5)
    # entries: dd/ (selected), a.txt. z on dd: dd.tar.gz (tar -czf);
    # up to a.txt: z compresses it, z again restores it; then z on the
    # archive refuses to overwrite dd/b.txt (tar -xf checks every name first)
    gui_key(mon, proc, "z", "osui files tar ok dd.tar.gz 2 entrees", "explorer [Zip] on the dd directory")
    move_to(mon, proc, "up", "/z153/a.txt")
    gui_key(mon, proc, "z", "osui files gzip ok a.txt.gz", "explorer [Zip] on a.txt")
    gui_key(mon, proc, "z", "osui files gunzip ok a.txt", "explorer [Zip] on a.txt.gz")
    move_to(mon, proc, "down", "/z153/dd.tar.gz")
    gui_key(mon, proc, "z", "osui files tar: dd/b.txt: existe deja", "explorer [Zip] on dd.tar.gz")
    files = chrome.window_chrome(qmp, mon, proc, "app", dock=docks[FILES_DOCK])
    if files["q"] != 8 or chat["q"] != 8:
        raise RuntimeError("explorer chrome scale q=%d, chat q=%d (want 8 at 2x)" % (files["q"], chat["q"]))
    if files["btn"] != chrome.py_btn(files["title"], files["q"]) or files["btn"] <= chrome.BTN:
        raise RuntimeError("explorer button side %d at 2x (gfx_wm_btn %d, 1x %d)"
                           % (files["btn"], chrome.py_btn(files["title"], files["q"]), chrome.BTN))
    say("the explorer archived, zipped and unzipped through the shell commands; chat and explorer chrome at q=%d, btn %d"
        % (files["q"], files["btn"]))


def boot(hp):
    proc, mon, qmp = l88.boot(8, hp)
    try:
        g.wait_for(proc, "net-driver stack ring3 ready", g.CMD_TIMEOUT)
        time.sleep(0.5)
        u = "http://10.0.2.2:%d" % hp
        step_page_js(mon, proc, u)
        step_shell(mon, proc)
        step_repl(mon, proc)
        step_gui(qmp, mon, proc)
    finally:
        l88.stop(proc, mon, qmp)
        l88.keep_log("qemu-lot153-serial-2x.log")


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
        say("lot153 qemu ok in %.1fs" % (time.monotonic() - t0))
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
        print("[lot153] FAIL: %s" % exc, flush=True)
        sys.exit(1)
