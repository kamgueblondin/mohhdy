#!/usr/bin/env python3
"""QEMU contract of Lot 155, one boot at scale 8 (2x).

1. Relay ring (first gap of Lot 154): with "web-js on",
   /lot155/app.html (tests/fixtures/lot155/app.html, served by
   scripts/lot67_web_server.py) streams 3 MiB to the server in 48
   chunks of 64 KiB and downloads 240 KiB. The guest now hands the
   Ring 3 network service up to 8 KiB per SYS_SOCKET_SEND (copied once
   into the kernel relay ring, cut into 1460-byte segments by the
   worker) and receives up to 4 KiB per SYS_SOCKET_RECEIVE. The server
   log must show the whole 3 MiB body in under 60 s; "net-relay-status"
   (shell) shows the ring counters.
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot155-serial.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot155-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot155-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot155-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402
import test_qemu_lot67_web as lw  # noqa: E402
import test_qemu_lot88 as l88  # noqa: E402  (boot, stop, need, refuse, keep_log)
import test_qemu_lot88_chrome as chrome  # noqa: E402,F401

ROOT = g.ROOT
SRV_LOG = os.path.join(g.LOG_DIR, "lot155-web-server.log")
need, refuse = l88.need, l88.refuse
lw.ALIASES.update({"(": "shift-9", ")": "shift-0", "[": "bracket_left", "]": "bracket_right", ",": "comma",
                   "'": "apostrophe", ">": "shift-dot", "+": "shift-equal", "!": "shift-1"})
lw.ALIASES.update({"\\": "backslash", "*": "shift-8", "{": "shift-bracket_left", "}": "shift-bracket_right"})

WANT_PAGE = "js155 up3m count155 48 3145728 true fast true | down 245760 19754 fast true"
UPLOAD_LIMIT_S = 60.0


def say(msg):
    print("[lot155] %s" % msg, flush=True)


def server_log():
    with open(SRV_LOG, "r", errors="replace") as fh:
        return fh.read()


def step_relay_ring(mon, proc, u):
    t0 = time.monotonic()
    lw.run(mon, proc, "web-js on", "osui web-js on", 20)
    lw.run(mon, proc, "web-open %s/lot155/app.html" % u, "osui web page sections", 300, fail=["error="])
    read = lw.run(mon, proc, "web-read", "end155", 60)
    need(read, [WANT_PAGE], "web-read of the Lot 155 page")
    refuse(read, ["js155 wait", "js155 fail"], "web-read of the Lot 155 page")
    log = server_log()
    need(log, ["POST /lot155/count155 ctype=application/octet-stream chunked chunks=48 bytes=3145728 max=65536 "
               "complete=True"], "server log of the 3 MiB upload")
    m = re.search(r"TIMING /lot155/count155 bytes=3145728 secs=([0-9.]+)", log)
    if not m:
        raise RuntimeError("no timing line for the 3 MiB upload")
    secs = float(m.group(1))
    if secs >= UPLOAD_LIMIT_S:
        raise RuntimeError("3 MiB upload took %.1fs (limit %.0fs)" % (secs, UPLOAD_LIMIT_S))
    out = lw.run(mon, proc, "net-relay-status", "net-relay ring sends", 20)
    m2 = re.search(r"net-relay ring sends (\d+) recvs (\d+) in (\d+) out (\d+)", out)
    if not m2 or int(m2.group(1)) < 384 or int(m2.group(3)) < 3145728 or int(m2.group(2)) < 1:
        raise RuntimeError("relay ring counters: %r" % (m2.group(0) if m2 else out[-300:]))
    say("3 MiB chunked upload in %.1fs on the server (limit %.0fs), 240 KiB download; %s (page step %.1fs)"
        % (secs, UPLOAD_LIMIT_S, m2.group(0), time.monotonic() - t0))


def step_text_tools(mon, proc):
    """Lot 155 text tools (userspace/shell_text.c, the console and the
    desktop terminal run the same code)."""
    lw.run(mon, proc, "mkdir /x155", "mkdir ok", 20)
    lw.run(mon, proc, "write /x155/a.txt alpha beta gamma", "write ok", 20)
    lw.run(mon, proc, "write /x155/b.txt alpha beta delta", "write ok", 20)
    out = lw.run(mon, proc, "diff -u /x155/a.txt /x155/b.txt", "+alpha beta delta", 20)
    need(out, ["--- /x155/a.txt", "+++ /x155/b.txt", "@@ -1 +1 @@", "-alpha beta gamma"], "diff -u")
    lw.run(mon, proc, "cmp /x155/a.txt /x155/b.txt", "differ: byte 12, line 1", 20)
    out = lw.run(mon, proc, "seq -s , 1 2 9", "1,3,5,7,9", 20)
    lw.run(mon, proc, "tr a-z n-za-m /x155/a.txt", "nycun orgn tnzzn", 20)
    lw.run(mon, proc, "base64 /x155/a.txt /x155/a.b64", "base64 ok /x155/a.b64 ", 20, fail=["[ERROR]"])
    lw.run(mon, proc, "base64 -d /x155/a.b64 /x155/c.txt", "base64 ok /x155/c.txt ", 20, fail=["[ERROR]"])
    out = lw.run(mon, proc, "sha256sum /x155/a.txt /x155/c.txt", "  /x155/c.txt", 20)
    sums = re.findall(r"([0-9a-f]{64})  /x155/[ac]\.txt", out)
    if len(sums) != 2 or sums[0] != sums[1]:
        raise RuntimeError("sha256sum after a base64 round trip: %r" % sums)
    lw.run(mon, proc, "xxd -l 5 /x155/a.txt", "00000000: 616c 7068 61", 20)
    lw.run(mon, proc, "rev /x155/a.txt", "ammag ateb ahpla", 20)
    lw.run(mon, proc, "cut -d . -f 1 /x155/a.txt", "alpha beta gamma", 20)
    out = lw.run(mon, proc, "find /x155 -name *.txt", "/x155/c.txt", 20)
    need(out, ["/x155/a.txt", "/x155/b.txt"], "find -name")
    refuse(out, ["/x155/a.b64"], "find -name")
    out = lw.run(mon, proc, "tree /x155", " fichiers", 20)
    need(out, ["|-- a.b64", "0 dossiers, 4 fichiers"], "tree")
    lw.run(mon, proc, "du -s /x155", "/x155", 20)
    lw.run(mon, proc, "basename /x155/a.txt .txt", "\na\n", 20)
    lw.run(mon, proc, "sed s/beta/zeta/ /x155/a.txt", "alpha zeta gamma", 20)
    lw.run(mon, proc, "sed s/a/o/g /x155/a.txt", "olpho beto gommo", 20)  # QEMU typing has no capitals
    lw.run(mon, proc, "awk END{print(length*100+NR)} /x155/a.txt", "1601", 20)
    lw.run(mon, proc, "printf %05d-%x 42 255", "00042-ff", 20)
    lw.run(mon, proc, "cal 12 2026", "28 29 30 31", 20)
    lw.run(mon, proc, "numfmt --to=iec 3145728", "3.0M", 20)
    lw.run(mon, proc, "od -c /x155/a.txt", "0000020", 20)
    lw.run(mon, proc, "split -b 7 /x155/a.txt /x155/p", "split: 3 morceau", 20)
    lw.run(mon, proc, "cat /x155/pab", "a gamm", 20)
    lw.run(mon, proc, "factor 360", "360: 2 2 2 3 3 5", 20)
    lw.run(mon, proc, "calc (1+2)*-3", "\n-9", 20)
    lw.run(mon, proc, "expr length hello", "\n5", 20)
    say("diff -u, cmp, seq, tr (rot13), base64 round trip checked by sha256sum, xxd, rev and cut in the shell")


def boot(hp):
    proc, mon, qmp = l88.boot(8, hp)
    try:
        g.wait_for(proc, "net-driver stack ring3 ready", g.CMD_TIMEOUT)
        time.sleep(0.5)
        u = "http://10.0.2.2:%d" % hp
        step_relay_ring(mon, proc, u)
        step_text_tools(mon, proc)
    finally:
        l88.stop(proc, mon, qmp)
        l88.keep_log("qemu-lot155-serial-2x.log")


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
        say("lot155 qemu ok in %.1fs" % (time.monotonic() - t0))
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
        print("[lot155] FAIL: %s" % exc, flush=True)
        sys.exit(1)
