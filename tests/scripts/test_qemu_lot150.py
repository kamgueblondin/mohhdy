#!/usr/bin/env python3
"""QEMU contract of Lot 150 (US-031): nested tables and the page-script
web APIs of the lot, in one boot at scale 4 (1x).

1. /web/lot150.html (initrd): a table whose tbody holds two more tables
   (#i150, #j150). Up to Lot 149 they were "table child refused" 0x0
   boxes; now, as an HTML parser closes the open table, each is laid
   out right after the outer table #o150, in source order, and the
   div #f150 after them. web-inspect reads the four boxes (non-empty,
   stacked in that order) and web-console reports no diagnostic.
2. With "web-js on", /lot150/app.html (tests/fixtures/lot150/app.html,
   served by scripts/lot67_web_server.py) runs a MutationObserver (one
   childList record for append(a, b), then the attribute record), typed
   arrays and a DataView, TextEncoder/TextDecoder, Intl.NumberFormat,
   crypto.subtle.digest('SHA-256') and crypto.randomUUID(); web-read
   shows the line the host test test_lot150_mo.c also checks (node
   prints the same for the non-DOM parts).
3. The js REPL (the same shell path as the GUI's web command) answers
   crypto.randomUUID().length, a typed-array reduce and
   TextEncoder().encode().length, and two randomUUID() draws differ
   (the guest seeds the generator from its entropy, wf_guest_random).
4. The window chrome of the text editor app (/edit, an app slot that
   the Lot 88 chrome test, which opens Fichiers, never reached):
   through the USB tablet, the close button is where the guest's hit
   test puts it, maximize toggles and restores the same rect, the grip
   grows (clamped), shrinks by exactly 100 x 60 and comes back, and
   close closes it; the chat window goes through the same checks first
   (test_qemu_lot88_chrome.window_chrome, one shared chrome path).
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot150-serial.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot150-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot150-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot150-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402
import test_qemu_lot67_web as lw  # noqa: E402
import test_qemu_lot88 as l88  # noqa: E402  (boot, stop, need, refuse, keep_log)
import test_qemu_lot88_chrome as chrome  # noqa: E402

ROOT = g.ROOT
SRV_LOG = os.path.join(g.LOG_DIR, "lot150-web-server.log")
need, refuse = l88.need, l88.refuse
lw.ALIASES.update({"(": "shift-9", ")": "shift-0", "[": "bracket_left", "]": "bracket_right", ",": "comma",
                   "'": "apostrophe", ">": "shift-dot", "+": "shift-equal", "!": "shift-1"})
lw.ALIASES.update({"\\": "backslash"})
# the key echo check of type_line compares lower case: the REPL lines spell
# capitals as \x escapes inside property names (U 55, I 49, D 44, T 54,
# E 45, A 41)
UUID = "crypto['random\\x55\\x55\\x49\\x44']"

PAGE = "/web/lot150.html"
BOX = re.compile(r" box (-?\d+) (-?\d+) (\d+)x(\d+) ")


def say(msg):
    print("[lot150] %s" % msg, flush=True)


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
    for tag, ident in (("table", "o150"), ("table", "i150"), ("table", "j150"), ("div", "f150")):
        box, line = inspect_box(mon, proc, tag, ident)
        if box[2] <= 0 or box[3] <= 0:
            raise RuntimeError("#%s is an empty box (refused?): %r" % (ident, line))
        boxes[ident] = box
        say("#%s box %d %d %dx%d" % ((ident,) + box))
    order = ["o150", "i150", "j150", "f150"]
    for a, b in zip(order, order[1:]):
        ya, ha, yb = boxes[a][1], boxes[a][3], boxes[b][1]
        if yb < ya + ha:
            raise RuntimeError("#%s (y %d) is not below #%s (y %d h %d)" % (b, yb, a, ya, ha))
    out = lw.run(mon, proc, "web-console %s" % PAGE, "web-console ok", 60)
    need(out, ["web-console ok diag 0 "], "web-console of the nested tables")
    refuse(out, ["table child refused", "table cell refused"], "web-console of the nested tables")
    say("the inner tables follow the outer table in source order; no diagnostic")


def step_page_js(mon, proc, u):
    lw.run(mon, proc, "web-js on", "osui web-js on", 20)
    lw.run(mon, proc, "web-open %s/lot150/app.html" % u, "osui web page sections", fail=["error="])
    read = lw.run(mon, proc, "web-read", "end150", 30)
    need(read, ["js150 mo childList+2 attributes:title typed 0,1 0.1000 258 2 text 5 ",
                " intl 1.234,5 1,234.5 sha ba7816bf uuid 36 4 blob 3 text/plain data:text/plain;base64,YWJj abc items 3"], "web-read of the Lot 150 page")
    refuse(read, ["js150 wait"], "web-read of the Lot 150 page")
    out = lw.run(mon, proc, "web-js status", "osui web-js on", 20)
    need(out, [" failed 0"], "web-js status after the Lot 150 page")
    say("MutationObserver, typed arrays, TextEncoder, Intl, crypto and Blob ran in the page script")


def js(mon, proc, code, want):
    out = lw.run(mon, proc, "js " + code, "osui js ", 30, fail=["error="])
    need(out, ["osui js => " + want], "js " + code)
    return out


def step_repl(mon, proc):
    js(mon, proc, UUID + "().length", "36")
    js(mon, proc, "new this['\\x55int8\\x41rray']([200,100,7]).reduce((a,b)=>a+b)", "307")
    js(mon, proc, "new this['\\x54ext\\x45ncoder']().encode('abc').length", "3")
    js(mon, proc, UUID + "()!=" + UUID + "()", "true")
    js(mon, proc, "new this['\\x42lob'](['ab',new this['\\x55int8\\x41rray']([1])]).size", "3")
    js(mon, proc, "typeof this['\\x46ile\\x52eader']=='function'", "true")
    say("the js REPL has crypto, typed arrays, TextEncoder, Blob and FileReader")


def step_gui(qmp, mon, proc):
    g.send_command_until(mon, "gui", "osui gui live", proc, wait_prompt=False)
    g.wait_for(proc, "OSUI-SNAP", g.CMD_TIMEOUT)
    time.sleep(1.5)
    chat = chrome.window_chrome(qmp, mon, proc, "chat")
    g.send_command_until(mon, "/edit /hello.txt", "osui edit open file=/hello.txt", proc, mode="getc",
                         wait_prompt=False)
    time.sleep(2.0)
    edit = chrome.window_chrome(qmp, mon, proc, "app")
    if edit["q"] != chat["q"] or edit["q"] != 4:
        raise RuntimeError("editor chrome scale q=%d, chat q=%d (want 4 at 1x)" % (edit["q"], chat["q"]))
    say("the editor window has the shared chrome: maximize, grip resize and close at q=%d" % edit["q"])


def boot(hp):
    proc, mon, qmp = l88.boot(4, hp)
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
        l88.keep_log("qemu-lot150-serial-1x.log")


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
        say("lot150 qemu ok in %.1fs" % (time.monotonic() - t0))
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
        print("[lot150] FAIL: %s" % exc, flush=True)
        sys.exit(1)
