#!/usr/bin/env python3
"""QEMU contract of Lot 152 (US-031): the Lot 152 page-script web APIs, the
js REPL, and the editor window minimized and restored from the dock at the
enlarged text scale, in one boot at scale 8 (2x).

1. With "web-js on", /lot152/app.html (tests/fixtures/lot152/app.html,
   served by scripts/lot67_web_server.py) formats dates with the Intl zone
   rule history (Paris without summer time in 1975, New York with summer
   time in January 1974) and the generic zone names, signs with Ed25519
   (RFC 8032 test 1) and checks the signature, signs and verifies with
   ECDSA P-256, agrees on an ECDH P-256 secret, and reads Blob.stream()
   by part and with a BYOB reader (byte streams); web-read shows the line
   that test_lot152_page.c checks on the host (node prints the same).
2. The js REPL (the same shell path as the GUI's web command) answers a
   1975 and a 2026 Paris hour, the public-key SubtleCrypto methods and
   ReadableStreamBYOBReader.
3. The window chrome at 2x (q=8): the chat window, then the text editor
   (/edit), each with the shared
   chrome (maximize and back, grip resize), then minimize hides it and the
   Editeur dock icon brings it back to its rect, then close closes it
   (test_qemu_lot88_chrome.window_chrome, the one shared chrome path).
   The chat goes first and is closed, so nothing else draws a close
   button while the editor is minimized. Lot 151 checked the editor at 2x
   without minimize and dock restore; the
   dock geometry does not depend on the text scale (kernel/gfx_desktop.c
   dock_geom), so the 1x dock centres hold at 2x.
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot152-serial.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot152-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot152-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot152-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402
import test_qemu_lot67_web as lw  # noqa: E402
import test_qemu_lot88 as l88  # noqa: E402  (boot, stop, need, refuse, keep_log)
import test_qemu_lot88_chrome as chrome  # noqa: E402

ROOT = g.ROOT
SRV_LOG = os.path.join(g.LOG_DIR, "lot152-web-server.log")
need, refuse = l88.need, l88.refuse
lw.ALIASES.update({"(": "shift-9", ")": "shift-0", "[": "bracket_left", "]": "bracket_right", ",": "comma",
                   "'": "apostrophe", ">": "shift-dot", "+": "shift-equal", "!": "shift-1"})
lw.ALIASES.update({"\\": "backslash", "{": "shift-bracket_left", "}": "shift-bracket_right"})

# the Chat and Editeur dock icons (kernel/gfx_desktop.c gfx_desktop_dock_names)
CHAT_DOCK = 0
EDITOR_DOCK = 7
WANT_PAGE = ("js152 tz 1 PM GMT+1 / 8 AM EDT / 12/31/2025, PT / Central European Time "
             "ed25519 e5564300 true ecdsa 64 true public false ecdh 32 true bytes 2,3 hel")


def say(msg):
    print("[lot152] %s" % msg, flush=True)


def step_page_js(mon, proc, u):
    lw.run(mon, proc, "web-js on", "osui web-js on", 20)
    lw.run(mon, proc, "web-open %s/lot152/app.html" % u, "osui web page sections", fail=["error="])
    read = lw.run(mon, proc, "web-read", "end152", 60)
    need(read, [WANT_PAGE], "web-read of the Lot 152 page")
    refuse(read, ["js152 wait", "js152 fail"], "web-read of the Lot 152 page")
    out = lw.run(mon, proc, "web-js status", "osui web-js on", 20)
    need(out, [" failed 0"], "web-js status after the Lot 152 page")
    say("zone history, generic names, Ed25519, ECDSA, ECDH and byte streams ran in the page script")


def js(mon, proc, code, want):
    out = lw.run(mon, proc, "js " + code, "osui js ", 30, fail=["error="])
    need(out, ["osui js => " + want], "js " + code)
    return out


# the key echo check of type_line compares lower case: capitals are spelled
# as \\x escapes inside strings (B 42, D 44, E 45, F 46, G 47, I 49,
# O 4f, P 50, R 52, S 53, T 54, Y 59, Z 5a)
DTF = "new this['\\x49ntl']['\\x44ate\\x54ime\\x46ormat']"
PARIS = "{'time\\x5aone':'\\x45urope/\\x50aris',hour:'2-digit'}"
REPL = (
    (DTF + "('en-\\x47\\x42'," + PARIS + ").format(173448000000)", "'13'"),
    (DTF + "('en-\\x47\\x42'," + PARIS + ").format(1782907200000)", "'14'"),
    ("typeof crypto.subtle['derive\\x42its']", "'function'"),
    ("typeof crypto.subtle['generate\\x4bey']", "'function'"),
    ("typeof this['\\x52eadable\\x53tream\\x42\\x59\\x4f\\x42\\x52eader']", "'function'"),
)


def step_repl(mon, proc):
    # the REPL prints a string result quoted
    for code, want in REPL:
        js(mon, proc, code, want)
    say("the js REPL keeps the Paris rule history (13 h in 1975, 14 h in 2026), the key methods and BYOB readers")


def step_gui(qmp, mon, proc):
    g.send_command_until(mon, "gui", "osui gui live", proc, wait_prompt=False)
    g.wait_for(proc, "OSUI-SNAP", g.CMD_TIMEOUT)
    time.sleep(1.5)
    docks = g.desktop_hit_centers(chrome.W, chrome.H)["docks"]
    # the chat window opens with the desktop: its chrome (with minimize and
    # the Chat dock icon) first, and its close leaves the editor alone on
    # screen, so the minimized editor leaves no close button at all
    chat = chrome.window_chrome(qmp, mon, proc, "chat", dock=docks[CHAT_DOCK])
    g.send_command_until(mon, "/edit /hello.txt", "osui edit open file=/hello.txt", proc, mode="getc",
                         wait_prompt=False)
    time.sleep(2.0)
    edit = chrome.window_chrome(qmp, mon, proc, "app", dock=docks[EDITOR_DOCK])
    if edit["q"] != 8 or chat["q"] != 8:
        raise RuntimeError("editor chrome scale q=%d, chat q=%d (want 8 at 2x)" % (edit["q"], chat["q"]))
    if edit["btn"] != chrome.py_btn(edit["title"], edit["q"]) or edit["btn"] <= chrome.BTN:
        raise RuntimeError("editor button side %d at 2x (gfx_wm_btn %d, 1x %d)"
                           % (edit["btn"], chrome.py_btn(edit["title"], edit["q"]), chrome.BTN))
    say("the chat and editor windows minimized and came back from the dock at q=%d, btn %d"
        % (edit["q"], edit["btn"]))


def boot(hp):
    proc, mon, qmp = l88.boot(8, hp)
    try:
        g.wait_for(proc, "net-driver stack ring3 ready", g.CMD_TIMEOUT)
        time.sleep(0.5)
        u = "http://10.0.2.2:%d" % hp
        step_page_js(mon, proc, u)
        step_repl(mon, proc)
        step_gui(qmp, mon, proc)
    finally:
        l88.stop(proc, mon, qmp)
        l88.keep_log("qemu-lot152-serial-2x.log")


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
        say("lot152 qemu ok in %.1fs" % (time.monotonic() - t0))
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
        print("[lot152] FAIL: %s" % exc, flush=True)
        sys.exit(1)
