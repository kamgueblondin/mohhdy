#!/usr/bin/env python3
"""QEMU contract of Lot 158, two parallel boots at 1x (q=4) and 2x (q=8).

1. Concurrent streaming kernel pipes (kernel/pipe.c, SYS_PIPE 166,
   userspace/shell_stream.c) between spawned Ring 3 ELF stages on the
   one shared shell path:
   - pipeseq 5000 | pipeupper | pipecount (>23 KiB, proving >16 KiB with
     zero truncation via 4 KiB kernel ring buffers and cooperative
     scheduler blocking).
   - pipeyes | pipehead 5 (infinite producer stops cleanly via
     OS_PIPE_BROKEN when downstream reader exits).
   - pipeseq 20 | pipecat | pipecount (3-stage streaming ELF pipeline).
2. Shell POSIX redirections (>, >>, <, <<<) and new freestanding tools
   (jq, csv, envsubst, colrm, sponge, semver, ini, diff3, diffstat,
   cronexpr, urlparse).
3. Browser reader link-density fix (userspace/wf_score.c) on a 25-row
   search results table beside a 0-option form (/lot158/many.html) plus
   shared window chrome (close, minimize, maximize, resize, enlargeable
   text) at both 1x (q=4) and 2x (q=8) in parallel.
"""
from __future__ import print_function

import os
import signal
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "..", "scripts"))
LOGS = os.path.join(HERE, "..", "..", "test_logs")
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot158-serial.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot158-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot158-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot158-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402
import test_qemu_lot67_web as lw  # noqa: E402
import test_qemu_lot88 as l88  # noqa: E402
import test_qemu_lot88_chrome as chrome  # noqa: E402
import test_qemu_lot156 as l156  # noqa: E402

SRV_LOG = os.path.join(g.LOG_DIR, "lot158-web-server.log")
ROOT = g.ROOT

need, refuse, in_order = l88.need, l88.refuse, l156.in_order


def say(msg):
    print("[lot158] %s" % msg, flush=True)


def server_log():
    with open(SRV_LOG, "r", encoding="utf-8", errors="replace") as f:
        return f.read()


def step_streaming_pipes(mon, proc):
    """Verify concurrent Ring 3 ELF streaming pipes (>16 KiB & broken-pipe)."""
    t0 = time.monotonic()

    # >23 KiB across 3 concurrent Ring 3 ELF stages (pipeseq 5000 = 23,893 bytes)
    out = lw.run(mon, proc, "pipeseq 5000 | pipeupper | pipecount", "pipecount lines", 120)
    need(out, ["pipecount lines 5001 bytes 23915 longest 21 first 1"], "3-stage streaming ELF pipeline > 16 KiB")

    # Infinite producer stops cleanly via OS_PIPE_BROKEN when pipehead exits
    out = lw.run(mon, proc, "pipeyes hello | pipehead 5 | pipecount", "pipecount lines", 120)
    need(out, ["pipecount lines 5 bytes 30 longest 5 first hello"], "broken-pipe early stop (pipeyes | pipehead 5)")

    # 3-stage pass-through with pipecat
    out = lw.run(mon, proc, "pipeseq 25 | pipecat | pipecount", "pipecount lines", 90)
    need(out, ["pipecount lines 25 bytes 66 longest 2 first 1"], "pipeseq 25 | pipecat | pipecount")

    say("streaming kernel pipes ok in %.1fs" % (time.monotonic() - t0))


def step_shell_tools(mon, proc):
    """Verify POSIX redirections and Lot 158 data/dev/pipeline tools."""
    t0 = time.monotonic()
    lw.run(mon, proc, "mkdir /x158", "", 20)

    # Redirections: >, >>, <, <<<
    lw.run(mon, proc, "echo first > /x158/r.txt", "", 20)
    lw.run(mon, proc, "echo second >> /x158/r.txt", "", 20)
    out = lw.run(mon, proc, "cat < /x158/r.txt", "second", 30)
    in_order(out, ["first", "second"], "redirections >, >>, <")

    out = lw.run(mon, proc, "wc -w <<< 'one two three four'", "4", 30)
    need(out, ["4"], "here-string <<<")

    # jq JSON filter
    out = lw.run(mon, proc, "jq -r '.user.name' <<< '{\"user\":{\"name\":\"mohhdy\",\"lot\":158}}'", "mohhdy", 30)
    need(out, ["mohhdy"], "jq nested path extraction")

    # csv + jq interop
    lw.run(mon, proc, "write /x158/d.csv name,score", "", 20)
    lw.run(mon, proc, "append /x158/d.csv alice,95", "", 20)
    lw.run(mon, proc, "append /x158/d.csv bob,80", "", 20)
    out = lw.run(mon, proc, "csv to-json /x158/d.csv | jq -r '.[0].name'", "alice", 40)
    need(out, ["alice"], "csv to-json | jq interop")

    # envsubst, colrm, sponge, semver, ini
    out = lw.run(mon, proc, "APP=mohhdy ; envsubst <<< 'os=$APP'", "os=mohhdy", 30)
    need(out, ["os=mohhdy"], "envsubst with shell variable")

    out = lw.run(mon, proc, "colrm 3 5 <<< 'abcdefg'", "abfg", 30)
    need(out, ["abfg"], "colrm column removal")

    lw.run(mon, proc, "printf 'z\\na\\n' > /x158/s.txt", "", 20)
    lw.run(mon, proc, "sort /x158/s.txt | sponge /x158/s.txt", "", 30)
    out = lw.run(mon, proc, "cat /x158/s.txt", "z", 30)
    need(out, ["a\nz\n"], "sponge in-place pipeline rewrite")

    out = lw.run(mon, proc, "semver bump minor 1.5.7", "1.6.0", 30)
    need(out, ["1.6.0"], "semver bump minor")

    lw.run(mon, proc, "write /x158/c.ini [net]", "", 20)
    lw.run(mon, proc, "append /x158/c.ini port=8080", "", 20)
    out = lw.run(mon, proc, "ini get net port /x158/c.ini", "8080", 30)
    need(out, ["8080"], "ini get")

    # diff3 & diffstat
    lw.run(mon, proc, "printf 'a\\nb\\nc\\n' > /x158/base.txt", "", 20)
    lw.run(mon, proc, "printf 'A\\nb\\nc\\n' > /x158/mine.txt", "", 20)
    lw.run(mon, proc, "printf 'a\\nb\\nC\\n' > /x158/theirs.txt", "", 20)
    out = lw.run(mon, proc, "diff3 -m /x158/mine.txt /x158/base.txt /x158/theirs.txt", "C", 30)
    need(out, ["A\nb\nC\n"], "diff3 clean 3-way merge")

    # cronexpr & urlparse
    out = lw.run(mon, proc, "cronexpr next '30 8 29 FEB *' 2026-12-19 10:00 1", "2028-02-29", 30)
    need(out, ["2028-02-29 08:30"], "cronexpr leap-year next")

    out = lw.run(mon, proc, "urlparse query 'https://example.org/s?q=mohhdy+158&lang=fr' q", "mohhdy 158", 30)
    need(out, ["mohhdy 158"], "urlparse query decode")

    say("shell redirections and tools ok in %.1fs" % (time.monotonic() - t0))


def step_browser_reader(mon, proc, u, tag):
    """Verify Lot 158 reader link-density fix on 25-row results table."""
    lw.run(mon, proc, "web-open %s/lot158/many.html" % u, "osui web page sections", 120, fail=["error="])
    out = lw.run(mon, proc, "web-links", "osui web links", 30, fail=["render error"])
    need(out, ["hit158 number 1", "hit158 number 10", "hit158 number 18"],
         "multi-row search table links kept (%s)" % tag)
    seen = set(re.findall(r"hit158 number (\d+) ->", out))
    # the reader splits the table into sections; collect links of every section
    sec = lw.run(mon, proc, "web-section", "osui web section", 30)
    m = re.search(r"osui web section (\d+)/(\d+)", sec)
    nsec = int(m.group(2)) if m else 1
    # Lot 158: a section that drops display items at this scale is split
    # when shown, so the section count can grow during the walk
    k = 1
    while k <= nsec and k <= 16:
        shown = lw.run(mon, proc, "web-section %d" % k, "osui web section", 30)
        m = re.search(r"osui web section (\d+)/(\d+)", shown)
        if m:
            nsec = max(nsec, int(m.group(2)))
        more = lw.run(mon, proc, "web-links", "osui web links", 30, fail=["render error"])
        seen |= set(re.findall(r"hit158 number (\d+) ->", more))
        k += 1
    missing = [i for i in range(1, 26) if str(i) not in seen]
    if missing:
        raise RuntimeError("result links missing across %d sections (%s): %r" % (nsec, tag, missing))
    # link 18 may sit in a later section once a dropped section was split
    m = None
    for k in range(1, nsec + 1):
        lw.run(mon, proc, "web-section %d" % k, "osui web section", 30)
        out = lw.run(mon, proc, "web-links", "osui web links", 30, fail=["render error"])
        m = re.search(r"link (\d+) hit158 number 18[^\n]*-> (\S+)", out)
        if m:
            break
    if not m or "/lot158/item/18" not in m.group(2):
        raise RuntimeError("link 18 missing (%s):\n%s" % (tag, out[-1500:]))
    lw.run(mon, proc, "web-follow %s" % m.group(1), "osui web", 120, fail=["error="])
    out = lw.run(mon, proc, "web-read", "item158 page 18", 60)
    need(out, ["item158 page 18"], "followed link 18 (%s)" % tag)
    log = server_log()
    need(log, ["LOT158 GET /lot158/many.html", "LOT158 GET /lot158/item/18"], "server log (%s)" % tag)
    say("browser reader 25-row table ok at %s" % tag)


def step_chrome(qmp, mon, proc, scale_q, tag):
    docks = g.desktop_hit_centers(chrome.W, chrome.H)["docks"]
    q = chrome.run(qmp, mon, proc, docks=docks, want_q=lambda v: v == scale_q)
    say("shared window chrome ok at %s (q=%d)" % (tag, q))


def boot_1x(hp):
    u = "http://10.0.2.2:%d" % hp
    proc, mon, qmp = l88.boot(4, hp)
    try:
        g.wait_for(proc, "net-driver stack ring3 ready", g.CMD_TIMEOUT)
        time.sleep(0.5)
        step_streaming_pipes(mon, proc)
        step_shell_tools(mon, proc)
        step_browser_reader(mon, proc, u, "1x")
        step_chrome(qmp, mon, proc, 4, "1x")
    finally:
        l88.stop(proc, mon, qmp)
        l88.keep_log("qemu-lot158-serial-1x.log")


def boot_2x(hp):
    u = "http://10.0.2.2:%d" % hp
    proc, mon, qmp = l88.boot(8, hp)
    try:
        g.wait_for(proc, "net-driver stack ring3 ready", g.CMD_TIMEOUT)
        time.sleep(0.5)
        step_browser_reader(mon, proc, u, "2x")
        step_chrome(qmp, mon, proc, 8, "2x")
    finally:
        l88.stop(proc, mon, qmp)
        l88.keep_log("qemu-lot158-serial-2x.log")


def start_2x(hp):
    env = dict(os.environ)
    env["OSUI_GUI_LOG"] = os.path.join(LOGS, "qemu-lot158-serial-b.log")
    env["OSUI_GUI_ERR"] = os.path.join(LOGS, "qemu-lot158-stderr-b.log")
    env["OSUI_GUI_MON_SOCK"] = "/tmp/mohhdy-lot158-mon-b-%d.sock" % os.getpid()
    env["OSUI_GUI_QMP_SOCK"] = "/tmp/mohhdy-lot158-qmp-b-%d.sock" % os.getpid()
    env["OVERLAY_DISK"] = os.path.join(LOGS, "qemu-lot158-overlay-b-%d.img" % os.getpid())
    return subprocess.Popen([sys.executable, os.path.abspath(__file__), "--boot-2x", str(hp)], env=env, start_new_session=True)


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--boot-2x":
        t0 = time.monotonic()
        boot_2x(int(sys.argv[2]))
        say("2x boot ok in %.1fs" % (time.monotonic() - t0))
        return 0
    if not os.path.isfile(os.path.join(lw.PKI, "test_ca.pem")):
        subprocess.run([sys.executable, os.path.join(ROOT, "scripts", "lot67_gen_pki.py"), lw.PKI], check=True)
    os.makedirs(g.LOG_DIR, exist_ok=True)
    hp = 32000 + os.getpid() % 8000
    srv_log = open(SRV_LOG, "w")
    srv = subprocess.Popen([sys.executable, os.path.join(ROOT, "scripts", "lot67_web_server.py"), lw.PKI,
                            str(hp), str(hp + 1)], stdout=srv_log, stderr=subprocess.STDOUT)
    t0 = time.monotonic()
    child = None
    try:
        time.sleep(1.0)
        child = start_2x(hp)
        boot_1x(hp)
        rc = child.wait(timeout=900)
        child = None
        if rc != 0:
            raise RuntimeError("the 2x boot failed (rc %d), see test_logs/qemu-lot158-serial-2x.log" % rc)
    finally:
        if child is not None and child.poll() is None:
            try:
                os.killpg(child.pid, signal.SIGTERM)
            except OSError:
                child.terminate()
            child.wait()
        srv.terminate()
        srv.wait()
        srv_log.close()
    say("lot158 qemu ok in %.1fs" % (time.monotonic() - t0))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print("[lot158] FAIL: %s" % exc, flush=True)
        sys.exit(1)
