#!/usr/bin/env python3
"""QEMU contract of Lot 156 (US-031), one boot at scale 8 (2x).

1. With "web-js on", /lot156/app.html (tests/fixtures/lot156/app.html,
   served by scripts/lot67_web_server.py) makes 200 000 distinct property
   names, each on a short-lived object, in eight timer callbacks, then
   5 000 generated ids through JSON.parse and 1 000 live keys. Before
   Lot 156 the intern table kept every atom and the page stopped near
   7 168 keys; now the collector drops dead atoms inside the run
   (userspace/wf_jsatom.c). web-read shows the page's line; web-js status
   shows the table: atoms now, peak, bound (7168) and atoms dropped
   (at least 190 000). The same page checks RequestInit.integrity (a good
   sha256 passes, a wrong one is a TypeError, no usable metadata passes)
   and RequestInit.redirect on a 302 ('error' TypeError, 'manual' an
   opaqueredirect response with status 0, 'follow' redirected true).
2. The desktop at 2x (q=8): every window type (chat, status pane, file
   explorer, full-screen browser) through the shared chrome
   (test_qemu_lot88_chrome.run): enlarged title and buttons, maximize,
   restore, resize inside the screen, minimize, restore from the dock and
   close, all at the same chrome scale.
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot156-serial.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot156-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot156-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot156-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402
import test_qemu_lot67_web as lw  # noqa: E402
import test_qemu_lot88 as l88  # noqa: E402  (boot, stop, need, refuse, keep_log)
import test_qemu_lot88_chrome as chrome  # noqa: E402

ROOT = g.ROOT
SRV_LOG = os.path.join(g.LOG_DIR, "lot156-web-server.log")
need, refuse = l88.need, l88.refuse

WANT_PAGE = ("js156 keys 200000 sum 19999900000 | json 12497500 | live 1000 | sri ok bad TypeError none ok | "
             "redir error TypeError manual opaqueredirect 0 follow true 200 end156")


def say(msg):
    print("[lot156] %s" % msg, flush=True)


def step_atoms(mon, proc, u):
    t0 = time.monotonic()
    lw.run(mon, proc, "web-js on", "osui web-js on", 20)
    lw.run(mon, proc, "web-open %s/lot156/app.html" % u, "osui web page sections", 600, fail=["error="])
    read = lw.run(mon, proc, "web-read", "end156", 120)
    need(read, [WANT_PAGE], "web-read of the Lot 156 page")
    refuse(read, ["js156 wait", "js156 fail"], "web-read of the Lot 156 page")
    out = lw.run(mon, proc, "web-js status", "osui web-js on", 20)
    need(out, [" failed 0"], "web-js status after the Lot 156 page")
    m = re.search(r" atoms (\d+) peak (\d+) of (\d+) swept (\d+)", out)
    if not m:
        raise RuntimeError("web-js status shows no atom counters: %r" % out[-400:])
    now, peak, bound, swept = (int(x) for x in m.groups())
    if bound != 7168 or peak > bound or now > bound:
        raise RuntimeError("intern table not bounded: now %d peak %d bound %d" % (now, peak, bound))
    if swept < 190000:
        raise RuntimeError("only %d atoms dropped for 200 000 distinct keys" % swept)
    say("200 000 distinct keys: table bounded (now %d, peak %d of %d), %d atoms dropped, in %.1fs"
        % (now, peak, bound, swept, time.monotonic() - t0))


def step_gui(qmp, mon, proc):
    docks = g.desktop_hit_centers(chrome.W, chrome.H)["docks"]
    q = chrome.run(qmp, mon, proc, docks=docks, want_q=lambda q: q == 8)
    say("chat, status pane, explorer and full-screen browser: one chrome at q=%d (2x), minimize/dock for all" % q)


def boot(hp):
    proc, mon, qmp = l88.boot(8, hp)
    try:
        g.wait_for(proc, "net-driver stack ring3 ready", g.CMD_TIMEOUT)
        time.sleep(0.5)
        u = "http://10.0.2.2:%d" % hp
        step_atoms(mon, proc, u)
        step_gui(qmp, mon, proc)
    finally:
        l88.stop(proc, mon, qmp)
        l88.keep_log("qemu-lot156-serial-2x.log")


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
        say("lot156 qemu ok in %.1fs" % (time.monotonic() - t0))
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
        print("[lot156] FAIL: %s" % exc, flush=True)
        sys.exit(1)
