#!/usr/bin/env python3
"""QEMU contract of Lot 151 (US-031): the outer table ends at a nested
table, the Lot 151 page-script web APIs, and the editor window chrome at
the enlarged text scale, in one boot at scale 8 (2x).

1. /web/lot151.html (initrd): a table whose tbody holds a row, a table
   (#i151), then two more rows. Up to Lot 150 the two later rows stayed in
   the outer table (#o151); now, as an HTML parser closes the outer table
   at the inner table's start tag, their content (#t151, #u151) is laid
   out after the inner table, then the div #f151. web-inspect reads the
   five boxes (non-empty, stacked in that order, the outer table one row
   high) and web-console reports no diagnostic.
2. With "web-js on", /lot151/app.html (tests/fixtures/lot151/app.html,
   served by scripts/lot67_web_server.py) runs ReadableStream through
   TextDecoderStream and a TransformStream, Blob.stream and Response.body,
   Response.formData (multipart and urlencoded), crypto.subtle HMAC and
   AES-GCM, and Intl.DateTimeFormat with time zones; web-read shows the
   line that test_lot151_page.c checks on the host (node prints the same).
3. The js REPL (the same shell path as the GUI's web command) answers a
   time zone format, a HMAC key type and a stream class check.
4. The window chrome at 2x (q=8): the chat window, then the text editor
   (/edit): the close button is where the guest's hit test puts it, the
   button side follows q=8 (gfx_wm_btn), maximize toggles and restores the
   same rect, the grip grows (clamped), shrinks by exactly 100 x 60 and
   comes back, and close closes it (test_qemu_lot88_chrome.window_chrome,
   the one shared chrome path). Lot 150 checked the editor at 1x only.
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot151-serial.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot151-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot151-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot151-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402
import test_qemu_lot67_web as lw  # noqa: E402
import test_qemu_lot88 as l88  # noqa: E402  (boot, stop, need, refuse, keep_log)
import test_qemu_lot88_chrome as chrome  # noqa: E402

ROOT = g.ROOT
SRV_LOG = os.path.join(g.LOG_DIR, "lot151-web-server.log")
need, refuse = l88.need, l88.refuse
lw.ALIASES.update({"(": "shift-9", ")": "shift-0", "[": "bracket_left", "]": "bracket_right", ",": "comma",
                   "'": "apostrophe", ">": "shift-dot", "+": "shift-equal", "!": "shift-1"})
lw.ALIASES.update({"\\": "backslash", "{": "shift-bracket_left", "}": "shift-bracket_right"})
# the key echo check of type_line compares lower case: the REPL lines spell
# capitals as \x escapes inside property names (U 55, I 49, D 44, T 54,
# E 45, A 41)
UUID = "crypto['random\\x55\\x55\\x49\\x44']"

PAGE = "/web/lot151.html"
BOX = re.compile(r" box (-?\d+) (-?\d+) (\d+)x(\d+) ")


def say(msg):
    print("[lot151] %s" % msg, flush=True)


def inspect_box(mon, proc, tag, ident):
    out = lw.run(mon, proc, "web-inspect %s %s" % (PAGE, ident), "inspect %s#%s " % (tag, ident), 60,
                 fail=["error="])
    for line in out.splitlines():
        if line.startswith("inspect %s#%s " % (tag, ident)):
            m = BOX.search(line)
            if not m:
                raise RuntimeError("#%s: no box in %r" % (ident, line))
            return tuple(int(v) for v in m.groups()), line
    raise RuntimeError("no inspect line for #%s:\n%s" % (ident, out[-1500:]))


def step_tables(mon, proc):
    boxes = {}
    order = (("table", "o151"), ("table", "i151"), ("div", "t151"), ("div", "u151"), ("div", "f151"))
    for tag, ident in order:
        box, line = inspect_box(mon, proc, tag, ident)
        if box[2] <= 0 or box[3] <= 0:
            raise RuntimeError("#%s is an empty box (refused?): %r" % (ident, line))
        boxes[ident] = box
        say("#%s box %d %d %dx%d" % ((ident,) + box))
    ids = [i for _, i in order]
    for a, b in zip(ids, ids[1:]):
        ya, ha, yb = boxes[a][1], boxes[a][3], boxes[b][1]
        if yb < ya + ha:
            raise RuntimeError("#%s (y %d) is not below #%s (y %d h %d)" % (b, yb, a, ya, ha))
    # the outer table holds its first row only (10 px cells; the later rows
    # used to make it 34 px high), the inner one its single row
    if boxes["o151"][3] != boxes["i151"][3]:
        raise RuntimeError("outer table h %d, inner h %d: the later rows stayed in the outer table"
                           % (boxes["o151"][3], boxes["i151"][3]))
    out = lw.run(mon, proc, "web-console %s" % PAGE, "web-console ok", 60)
    need(out, ["web-console ok diag 0 "], "web-console of the nested table close")
    refuse(out, ["table child refused", "table cell refused"], "web-console of the nested table close")
    say("the outer table ends at the inner table; the later rows follow it; no diagnostic")


def step_page_js(mon, proc, u):
    lw.run(mon, proc, "web-js on", "osui web-js on", 20)
    lw.run(mon, proc, "web-open %s/lot151/app.html" % u, "osui web page sections", fail=["error="])
    read = lw.run(mon, proc, "web-read", "end151", 30)
    need(read, ["js151 stream A%2B%C3%89B blob xyz true false form v1 a.txt 2 x y hmac f7bc83f4 gcm 22 mohhdy",
                " tz 8 AM EDT 14:00 17:30"], "web-read of the Lot 151 page")
    refuse(read, ["js151 wait", "js151 fail"], "web-read of the Lot 151 page")
    out = lw.run(mon, proc, "web-js status", "osui web-js on", 20)
    need(out, [" failed 0"], "web-js status after the Lot 151 page")
    say("streams, Blob.stream, Response.formData, SubtleCrypto and time zones ran in the page script")


def js(mon, proc, code, want):
    out = lw.run(mon, proc, "js " + code, "osui js ", 30, fail=["error="])
    need(out, ["osui js => " + want], "js " + code)
    return out


# capitals are spelled as \\x escapes (see the key echo note above):
# A 41, B 42, C 43, D 44, F 46, G 47, I 49, K 4b, M 4d, Q 51, R 52, S 53,
# T 54, W 57, Z 5a
DTF = "new this['\\x49ntl']['\\x44ate\\x54ime\\x46ormat']"
HWM = "'high\\x57ater\\x4dark'"
REPL = (
    (DTF + "('en-\\x47\\x42',{'time\\x5aone':'\\x41sia/\\x54okyo',hour:'2-digit'}).format(0)", "'09'"),
    ("typeof this['\\x52eadable\\x53tream']", "'function'"),
    ("typeof crypto.subtle['import\\x4bey']", "'function'"),
    ("new this['\\x43ount\\x51ueuing\\x53trategy']({" + HWM + ":3})[" + HWM + "]", "3"),
)


def step_repl(mon, proc):
    # the REPL prints a string result quoted
    for code, want in REPL:
        js(mon, proc, code, want)
    say("the js REPL has time zones, ReadableStream, importKey and the queuing strategies")


def step_gui(qmp, mon, proc):
    g.send_command_until(mon, "gui", "osui gui live", proc, wait_prompt=False)
    g.wait_for(proc, "OSUI-SNAP", g.CMD_TIMEOUT)
    time.sleep(1.5)
    chat = chrome.window_chrome(qmp, mon, proc, "chat")
    g.send_command_until(mon, "/edit /hello.txt", "osui edit open file=/hello.txt", proc, mode="getc",
                         wait_prompt=False)
    time.sleep(2.0)
    edit = chrome.window_chrome(qmp, mon, proc, "app")
    if edit["q"] != chat["q"] or edit["q"] != 8:
        raise RuntimeError("editor chrome scale q=%d, chat q=%d (want 8 at 2x)" % (edit["q"], chat["q"]))
    if edit["btn"] != chrome.py_btn(edit["title"], edit["q"]):
        raise RuntimeError("editor button side %d, gfx_wm_btn gives %d" % (edit["btn"],
                                                                         chrome.py_btn(edit["title"], edit["q"])))
    if edit["btn"] <= chrome.BTN:
        raise RuntimeError("editor buttons %d px at 2x, not enlarged past the 1x %d" % (edit["btn"], chrome.BTN))
    say("the editor window has the shared chrome at 2x: maximize, grip resize and close at q=%d, btn %d"
        % (edit["q"], edit["btn"]))


def boot(hp):
    proc, mon, qmp = l88.boot(8, hp)
    try:
        g.wait_for(proc, "net-driver stack ring3 ready", g.CMD_TIMEOUT)
        time.sleep(0.5)
        u = "http://10.0.2.2:%d" % hp
        step_tables(mon, proc)
        step_page_js(mon, proc, u)
        step_repl(mon, proc)
        step_gui(qmp, mon, proc)
    finally:
        l88.stop(proc, mon, qmp)
        l88.keep_log("qemu-lot151-serial-2x.log")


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
        say("lot151 qemu ok in %.1fs" % (time.monotonic() - t0))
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
        print("[lot151] FAIL: %s" % exc, flush=True)
        sys.exit(1)
