#!/usr/bin/env python3
"""Lot 157: live search engines in the Mohhdy browser (MANUAL, needs Internet).

Boots Mohhdy headless with QEMU user-mode networking (-netdev user +
ne2k_isa, test_qemu_lot88.boot) and types the given console commands one
after the other (default: a DuckDuckGo lite and a Wikipedia search with
web-open, web-forms, web-input, web-submit, web-links and web-follow).
Each command's output goes to stdout and to
test_logs/lot157-live-search.log. Not run in CI: it depends on the
Internet and on the sites' answers. Usage:
  LOT157_LIVE=1 python3 tests/scripts/lot157_live_search.py ["cmd" ...]
"""
from __future__ import print_function

import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
LOGS = os.path.join(HERE, "..", "..", "test_logs")
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot157-live-serial.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot157-live-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot157-live-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot157-live-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402
import test_qemu_lot67_web as w  # noqa: E402
import test_qemu_lot88 as l88  # noqa: E402

DEFAULT = [
    "web-open https://lite.duckduckgo.com/lite/",
    "web-forms",
    "web-input 1 mohhdy os",
    "web-submit 1",
    "web-links",
    "web-follow 1",
    "web-back",
    "web-open https://en.wikipedia.org/wiki/Special:Search",
    "web-forms",
    "web-input 1 operating system",
    "web-submit 1",
    "web-links",
]


def run(mon, proc, line, timeout):
    start = len(g.log_text())
    w.type_line(mon, proc, line)
    try:
        g.wait_for(proc, "[0m : ", timeout, start)
    except Exception as e:  # noqa: BLE001
        print("[lot157-live] timeout on %r: %s" % (line, str(e)[:120]))
    return g.normalized_log(g.log_text()[start:])


def main():
    if os.environ.get("LOT157_LIVE") != "1":
        print("[lot157-live] skipped: set LOT157_LIVE=1 (needs Internet)")
        return 0
    cmds = sys.argv[1:] or DEFAULT
    os.makedirs(LOGS, exist_ok=True)
    rep = []
    proc, mon, qmp = l88.boot(int(os.environ.get("LOT157_SCALE", "4")), 0)
    try:
        g.wait_for(proc, "net-driver stack ring3 ready", g.CMD_TIMEOUT)
        time.sleep(0.5)
        for c in cmds:
            out = run(mon, proc, c, float(os.environ.get("LOT157_TIMEOUT", "180")))
            lines = [x for x in out.splitlines() if not x.startswith("SYS_GETS") and "caract" not in x]
            text = "\n".join(lines)[-int(os.environ.get("LOT157_TAIL", "2500")):]
            print("===== %s\n%s" % (c, text), flush=True)
            rep.append("===== %s\n%s" % (c, text))
    finally:
        l88.stop(proc, mon, qmp)
    with open(os.path.join(LOGS, "lot157-live-search.log"), "w") as fh:
        fh.write("\n".join(rep) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
