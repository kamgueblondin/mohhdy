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


def in_order(text, want, what):
    """every item present, each after the one before (lines of a pipeline)"""
    at = text.rfind(want[0])
    if at < 0:
        raise RuntimeError("%s: missing %r in %r" % (what, want[0], text[-900:]))
    for w in want[1:]:
        nxt = text.find(w, at + 1)
        if nxt < 0:
            raise RuntimeError("%s: %r not after %r in %r" % (what, w, want[0], text[-900:]))
        at = nxt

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
    with open(SRV_LOG) as fh:
        srv = fh.read()
    for path in ("/lot156/r302e", "/lot156/r302m", "/lot156/r302", "/lot156/sri.txt"):
        if ("REQ http %s " % path) not in srv:
            raise RuntimeError("server log has no request for %s" % path)
    for path in ("/lot156/te.txt", "/lot156/tm.txt"):
        if path in srv:
            raise RuntimeError("redirect 'error'/'manual' fetched its target %s" % path)
    say("server log: r302e and r302m asked once each, their targets never fetched (redirect stops in the hook)")
    say("200 000 distinct keys: table bounded (now %d, peak %d of %d), %d atoms dropped, in %.1fs"
        % (now, peak, bound, swept, time.monotonic() - t0))


def step_shell(mon, proc):
    """Lot 156: the key injector types capitals and symbols with shift
    (test_qemu_lot67_web.key_name) and the text tools take POSIX quoting,
    so awk, printf and sed -E run as typed."""
    t0 = time.monotonic()
    lw.run(mon, proc, "mkdir /x156", "", 20)
    lw.run(mon, proc, "write /x156/t.txt Alpha 10", "", 20)
    lw.run(mon, proc, "append /x156/t.txt Beta 20", "", 20)
    lw.run(mon, proc, "append /x156/t.txt Gamma 30", "", 20)
    out = lw.run(mon, proc, "awk '{ s += $2; print NR\":\"$1 } END { print \"sum\", s }' /x156/t.txt", "sum", 120)
    need(out, ["1:Alpha", "2:Beta", "3:Gamma", "sum 60"], "awk with braces and quotes")
    out = lw.run(mon, proc, "awk '{ gsub(/a/, \"A\"); match($0, /[0-9]+/); print $0, RSTART, sprintf(\"%c\", 33) }' /x156/t.txt",
                 "GAmmA 30 7 !", 120)
    need(out, ["AlphA 10 7 !", "BetA 20 6 !", "GAmmA 30 7 !"], "awk gsub, match and sprintf")
    lw.run(mon, proc, "awk '{ print $1 > \"/x156/n.txt\" }' /x156/t.txt", "", 120)
    out = lw.run(mon, proc, "awk 'BEGIN { while ((getline l < \"/x156/n.txt\") > 0) s = s l \"+\"; print s }'",
                 "Alpha+Beta+Gamma+", 120)
    need(out, ["Alpha+Beta+Gamma+"], "awk print > file then getline < file")
    # Lot 156: checksums of the file awk wrote (expected: Python hashlib, GNU cksum)
    out = lw.run(mon, proc, "md5sum /x156/n.txt", "n.txt", 60)
    need(out, ["dacc7f5e49b08dfd8dc38e1ee3238723  /x156/n.txt"], "md5sum")
    out = lw.run(mon, proc, "sha1sum /x156/n.txt", "n.txt", 60)
    need(out, ["0409aaf964a5ce0aafaff775fefa3432a94b99ae"], "sha1sum")
    out = lw.run(mon, proc, "base32 /x156/n.txt", "IFWHA2DBBJBG", 60)
    need(out, ["IFWHA2DBBJBGK5DBBJDWC3LNMEFA===="], "base32")
    out = lw.run(mon, proc, "b2sum /x156/n.txt", "n.txt", 60)
    need(out, ["d6de9c27598382d0f94050c21764479242dfa64947902e36"], "b2sum")
    out = lw.run(mon, proc, "cksum /x156/n.txt", "n.txt", 60)
    need(out, ["482101174 17 /x156/n.txt"], "cksum")
    out = lw.run(mon, proc, "awk '{ s += $2 } END { printf \"%.3f %g %s\", s / 7, 2 ^ 0.5, s / 8 }' /x156/t.txt",
                 "8.571", 120)
    need(out, ["8.571 1.41421 7.5"], "awk binary64 numbers and printf %f %g")
    out = lw.run(mon, proc, "awk 'BEGIN { \"echo q1 q2\" | getline; print \"got \" $2; r = system(\"echo sys1\"); print \"rc \" r }'",
                 "rc ", 120)
    need(out, ["got q2", "sys1", "rc 0"], "awk cmd | getline and system() through the shell")
    # Lot 156: pipelines on the shared shell path, tee, awk print | cmd
    out = lw.run(mon, proc, "awk '{ print $1 }' /x156/t.txt | tr a-z A-Z | tee /x156/up.txt | tac", "ALPHA", 120)
    in_order(out, ["GAMMA", "BETA", "ALPHA"], "pipeline awk | tr | tee | tac")
    out = lw.run(mon, proc, "awk '{ printf \"%s,\", $0 }' /x156/up.txt", "ALPHA,", 60)
    need(out, ["ALPHA,BETA,GAMMA,"], "tee wrote the file")
    out = lw.run(mon, proc, "awk '{ print $2 | \"tac\" } END { close(\"tac\"); print \"n=\" NR }' /x156/t.txt", "n=", 120)
    in_order(out, ["30", "20", "10", "n=3"], "awk print | cmd and close(cmd)")
    out = lw.run(mon, proc, "printf 'scale=3\\n2^100\\n22/7\\n' | bc", "3.142", 60)
    need(out, ["1267650600228229401496703205376", "3.142"], "printf | bc")
    out = lw.run(mon, proc, "printf 'a[3] = 9\\na[4] = 16\\nobase = 16\\na[3] + a[4]\\n255\\n' | bc", "FF", 60)
    in_order(out, ["19", "FF"], "bc arrays and obase")
    out = lw.run(mon, proc, "printf 's(1)\\nl(2)\\ne(1)\\n' | bc -l", "2.718281828", 90)
    in_order(out, [".84147098480789650665", ".69314718055994530941", "2.71828182845904523536"], "bc -l math library")
    out = lw.run(mon, proc, "printf '1\\n2\\n3\\n4\\n' | paste -d, - - | tac | nl -n rz -w 3 -s :", "001:", 60)
    in_order(out, ["001:3,4", "002:1,2"], "paste - - | tac | nl")
    out = lw.run(mon, proc, "printf 'a 1\\nb 1\\nc 2\\n' | uniq -c -f 1 | fold -w 6", "1 c 2", 60)
    in_order(out, ["2 a 1", "1 c 2"], "uniq -f | fold")
    out = lw.run(mon, proc, "cat /x156/n.txt | md5sum", "dacc7f5e", 60)
    need(out, ["dacc7f5e49b08dfd8dc38e1ee3238723  /dev/stdin"], "cat | md5sum")
    out = lw.run(mon, proc, "printf '%.2f|%e|' 3.14159 1234.5", "3.14|", 60)
    need(out, ["3.14|1.234500e+03|"], "shell printf %f %e")
    out = lw.run(mon, proc, "printf '%s=%d|%s' Key 42 'a b'", "Key=", 60)
    need(out, ["Key=42|a b"], "printf with % and a quoted blank")
    out = lw.run(mon, proc, "sed -E 's/([A-Z])([a-z]+)/<\\2-\\1>/' /x156/t.txt", "<amma-G>", 120)
    need(out, ["<lpha-A> 10", "<eta-B> 20", "<amma-G> 30"], "sed -E with capitals and groups")
    out = lw.run(mon, proc, "awk '{ print $1", "guillemet", 60)
    need(out, ["guillemet non ferme"], "an open quote")
    say("awk, printf and sed -E typed with capitals, braces and quotes in %.1fs" % (time.monotonic() - t0))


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
        only = os.environ.get("LOT156_ONLY", "")
        if only in ("", "shell"):
            step_shell(mon, proc)
        if only in ("", "atoms"):
            step_atoms(mon, proc, u)
        if only in ("", "gui"):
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
