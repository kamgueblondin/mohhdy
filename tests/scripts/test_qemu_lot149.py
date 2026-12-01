#!/usr/bin/env python3
"""QEMU contract of Lot 149: CSS-wide keywords on text-align-last,
text-justify, list-style-position, text-wrap, and line-clamp, plus
the undeclared root default of list-style-type (disc).

/web/lot149.html. On the base, the CSS-wide keywords were refused
and html/body stored list-style-type none. The page is divs only,
no iframe:
#p149 / #q149 box 0 0 640x100, lst 1
#a149 box 0 0 640x10 (text-align-last:initial, al 0)
#b149p / #b149 box 0 10 640x10 (inherit, al 1)
#c149 box 0 20 640x10 (text-justify:initial, tj 0)
#d149p / #d149 box 0 30 640x10 (revert under authored none, tj 1)
#e149 box 0 40 640x10 (list-style-position:initial, lp 0)
#f149p / #f149 box 0 50 640x10 (unset, lp 1)
#g149 box 0 60 640x10 (line-clamp:initial, lc 0)
#h149p box 0 70 640x10 (authored 3, lc 3)
#h149 box 0 70 640x10 (unset of non-inherited, lc 0)
#i149 box 0 80 640x10 (text-wrap:initial, tw 0)
#j149p / #j149 box 0 90 640x10 (inherit, tw 1).
web-console reports no diagnostic.
"""
from __future__ import print_function

import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
LOGS = os.path.abspath(os.path.join(HERE, "..", "..", "test_logs"))
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot149-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot149-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot149-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot149-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot149-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot149.html"
# (tag, id, display, box, color, margin, padding, extra required fragments)
ROWS = [
    ("html", "p149", "block", "0 0 640x100", "#000000", "0 0 0 0", "0 0 0 0",
     (" lst 1 ",)),
    ("body", "q149", "block", "0 0 640x100", "#000000", "0 0 0 0", "0 0 0 0",
     (" lst 1 ",)),
    ("div", "a149", "block", "0 0 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" al 0 ",)),
    ("div", "b149p", "block", "0 10 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" al 1 ",)),
    ("div", "b149", "block", "0 10 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" al 1 ",)),
    ("div", "c149", "block", "0 20 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tj 0 ",)),
    ("div", "d149p", "block", "0 30 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tj 1 ",)),
    ("div", "d149", "block", "0 30 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tj 1 ",)),
    ("div", "e149", "block", "0 40 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" lp 0 ",)),
    ("div", "f149p", "block", "0 50 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" lp 1 ",)),
    ("div", "f149", "block", "0 50 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" lp 1 ",)),
    ("div", "g149", "block", "0 60 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" lc 0 ",)),
    ("div", "h149p", "block", "0 70 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" lc 3 ",)),
    ("div", "h149", "block", "0 70 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" lc 0 ",)),
    ("div", "i149", "block", "0 80 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tw 0 ",)),
    ("div", "j149p", "block", "0 90 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tw 1 ",)),
    ("div", "j149", "block", "0 90 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tw 1 ",)),
]
# what the base would have kept after refusing the keyword
NEVER = {
    "p149": " lst 0 ",
    "q149": " lst 0 ",
    "a149": " al 1 ",
    "b149": " al 0 ",
    "c149": " tj 1 ",
    "d149": " tj 0 ",
    "e149": " lp 1 ",
    "f149": " lp 0 ",
    "g149": " lc 3 ",
    "h149": " lc 2 ",
    "i149": " tw 1 ",
    "j149": " tw 0 ",
}


def say(msg):
    print("[lot149] %s" % msg, flush=True)


def require(text, fragment, what):
    if fragment not in text:
        raise RuntimeError("%s: missing %r in serial output:\n%s" % (what, fragment, text[-2500:]))


def refuse(text, fragment, what):
    if fragment in text:
        raise RuntimeError("%s: unexpected %r in serial output:\n%s" % (what, fragment, text[-2500:]))


def inspect_line(text, tag, ident):
    for line in text.splitlines():
        if line.startswith("inspect %s#%s " % (tag, ident)):
            return line
    raise RuntimeError("no inspect line for #%s:\n%s" % (ident, text[-2500:]))


def check(monitor, proc):
    for tag, ident, display, box, color, margin, padding, extra in ROWS:
        start = g.send_command_until(monitor, "web-inspect %s %s" % (PAGE, ident), "inspect ", proc)
        g.wait_for(proc, " lh100 ", g.CMD_TIMEOUT, start)
        line = inspect_line(g.normalized_log(g.log_text()[start:]), tag, ident)
        what = "#" + ident
        require(line, " display %s " % display, what)
        require(line, " box %s " % box, what)
        require(line, " color %s " % color, what)
        require(line, " margin %s " % margin, what)
        require(line, " padding %s " % padding, what)
        for frag in extra:
            require(line, frag, what)
        refuse(line, " bg ", what)
        if ident in NEVER:
            refuse(line, NEVER[ident], what)
        refuse(line, " canvas ", what)
        say("#%s display %s box %s" % (ident, display, box))
    start = g.send_command_until(monitor, "web-console %s" % PAGE, "web-console ok", proc)
    text = g.normalized_log(g.log_text()[start:])
    require(text, "web-console ok diag 0 ", "web-console")
    for refused in ("rule refused", "text-shadow refused", "caption side refused",
                    "list marker refused", "white space refused", "image"):
        refuse(text, refused, "web-console")


def main():
    os.makedirs(LOGS, exist_ok=True)
    for path in (g.LOG, g.QEMU_ERR, g.MON_SOCK):
        try:
            os.remove(path)
        except FileNotFoundError:
            pass
    g.prepare_test_disk()
    proc = None
    monitor = None
    t0 = time.monotonic()
    try:
        with open(g.QEMU_ERR, "w") as err:
            proc = subprocess.Popen([
                "qemu-system-i386", "-fw_cfg", "name=opt/mohhdy/ui-scale,string=4", "-cpu", "pentium3",
                "-kernel", g.KERNEL, "-initrd", g.INITRD, "-m", "1024M", "-display", "none", "-vga", "std",
                "-usb", "-device", "usb-tablet", "-serial", "file:" + g.LOG,
                "-monitor", "unix:%s,server,nowait" % g.MON_SOCK,
                "-machine", "type=pc,accel=tcg", "-no-reboot", "-no-shutdown",
            ] + g.qemu_disk_args(), cwd=g.ROOT, stdout=err, stderr=err)
            g.wait_for(proc, "[0m : ", g.BOOT_TIMEOUT)
            monitor = g.monitor_connect()
            check(monitor, proc)
        say("lot149 qemu ok in %.1fs" % (time.monotonic() - t0))
        return 0
    finally:
        if monitor is not None:
            monitor.close()
        g.terminate(proc)
        try:
            os.remove(g.MON_SOCK)
        except FileNotFoundError:
            pass


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        say("FAIL: %s" % exc)
        sys.exit(1)
