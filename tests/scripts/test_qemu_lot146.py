#!/usr/bin/env python3
"""QEMU contract of Lot 146: CSS-wide keywords on the physical
padding and margin longhands (one bit per side), user-select,
text-overflow and hyphens.

/web/lot146.html. On the base, padding-left:inherit and
margin-left:inherit copied all four sides, and the CSS-wide
keywords on user-select, text-overflow and hyphens were refused
after a local value (the previous mode was kept). user-select
inherit at start was also missing. The page now (divs only, no iframe):
#p146 box 0 0 640x340
#q146 box 0 0 640x340
#a146 padding 0 2 0 0
#b146 padding 0 2 0 4
#c146p padding 0 2 0 4
#c146 padding 0 0 0 4
#d146p margin 0 8 0 6
#d146 margin 0 0 0 6
#e146 margin 0 8 0 0
#f146 us 0, to 0, hy 0
#g146 us 1, to 0, hy 0
#h146p us 1, to 0, hy 0
#h146 us 1, to 0, hy 0
#i146p us 1, to 0, hy 0
#i146 us 1, to 0, hy 0
#j146 us 0, to 0, hy 0
#k146p us 1, to 0, hy 0
#k146 us 1, to 0, hy 0
#l146p us 1, to 0, hy 0
#l146 us 1, to 0, hy 0
#m146 us 0, to 0, hy 0
#n146 us 0, to 1, hy 0
#o146p us 0, to 1, hy 0
#o146 us 0, to 1, hy 0
#r146 us 0, to 0, hy 0
#s146 us 0, to 0, hy 0
#t146p us 0, to 1, hy 0
#t146 us 0, to 0, hy 0
#v146 us 0, to 0, hy 0
#w146 us 0, to 0, hy 1
#x146p us 0, to 0, hy 1
#x146 us 0, to 0, hy 1
#y146p us 0, to 0, hy 1
#y146 us 0, to 0, hy 1
#z146p us 0, to 0, hy 1
#z146 us 0, to 0, hy 1.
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot146-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot146-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot146-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot146-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot146-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot146.html"
# (tag, id, display, box, color, margin, padding, extra required fragments)
ROWS = [
    ("html", "p146", "block", "0 0 640x340", "#000000", "0 0 0 0", "0 0 0 0",
     ()),
    ("body", "q146", "block", "0 0 640x340", "#000000", "0 0 0 0", "0 0 0 0",
     ()),
    ("div", "a146", "block", "0 0 640x10", "#000000", "0 0 0 0", "0 2 0 0",
     ()),
    ("div", "b146", "block", "0 10 640x10", "#000000", "0 0 0 0", "0 2 0 4",
     ()),
    ("div", "c146p", "block", "0 20 640x20", "#000000", "0 0 0 0", "0 2 0 4",
     ()),
    ("div", "c146", "block", "4 20 634x10", "#000000", "0 0 0 0", "0 0 0 4",
     ()),
    ("div", "d146p", "block", "6 40 626x20", "#000000", "0 8 0 6", "0 0 0 0",
     ()),
    ("div", "d146", "block", "12 40 620x10", "#000000", "0 0 0 6", "0 0 0 0",
     ()),
    ("div", "e146", "block", "0 60 632x10", "#000000", "0 8 0 0", "0 0 0 0",
     ()),
    ("div", "f146", "block", "0 70 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 0 ")),
    ("div", "g146", "block", "0 80 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 1 ", " to 0 ", " hy 0 ")),
    ("div", "h146p", "block", "0 90 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 1 ", " to 0 ", " hy 0 ")),
    ("div", "h146", "block", "0 90 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 1 ", " to 0 ", " hy 0 ")),
    ("div", "i146p", "block", "0 110 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 1 ", " to 0 ", " hy 0 ")),
    ("div", "i146", "block", "0 110 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 1 ", " to 0 ", " hy 0 ")),
    ("div", "j146", "block", "0 130 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 0 ")),
    ("div", "k146p", "block", "0 140 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 1 ", " to 0 ", " hy 0 ")),
    ("div", "k146", "block", "0 140 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 1 ", " to 0 ", " hy 0 ")),
    ("div", "l146p", "block", "0 160 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 1 ", " to 0 ", " hy 0 ")),
    ("div", "l146", "block", "0 160 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 1 ", " to 0 ", " hy 0 ")),
    ("div", "m146", "block", "0 180 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 0 ")),
    ("div", "n146", "block", "0 190 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 1 ", " hy 0 ")),
    ("div", "o146p", "block", "0 200 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 1 ", " hy 0 ")),
    ("div", "o146", "block", "0 200 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 1 ", " hy 0 ")),
    ("div", "r146", "block", "0 220 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 0 ")),
    ("div", "s146", "block", "0 230 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 0 ")),
    ("div", "t146p", "block", "0 240 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 1 ", " hy 0 ")),
    ("div", "t146", "block", "0 240 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 0 ")),
    ("div", "v146", "block", "0 260 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 0 ")),
    ("div", "w146", "block", "0 270 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 1 ")),
    ("div", "x146p", "block", "0 280 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 1 ")),
    ("div", "x146", "block", "0 280 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 1 ")),
    ("div", "y146p", "block", "0 300 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 1 ")),
    ("div", "y146", "block", "0 300 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 1 ")),
    ("div", "z146p", "block", "0 320 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 1 ")),
    ("div", "z146", "block", "0 320 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" us 0 ", " to 0 ", " hy 1 ")),
]
# what the base would have kept after a refused keyword, or after a
# missing inherit at start
NEVER = {
    "a146": " padding 0 2 0 4 ",
    "c146": " padding 0 2 0 4 ",
    "d146": " margin 0 8 0 6 ",
    "e146": " margin 0 8 0 6 ",
    "f146": " us 1 ",
    "h146": " us 2 ",
    "i146": " us 2 ",
    "j146": " us 1 ",
    "k146": " us 2 ",
    "l146": " us 0 ",
    "m146": " to 1 ",
    "o146": " to 0 ",
    "r146": " to 1 ",
    "s146": " to 1 ",
    "v146": " hy 1 ",
    "x146": " hy 0 ",
    "y146": " hy 0 ",
}


def say(msg):
    print("[lot146] %s" % msg, flush=True)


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
    for refused in ("rule refused", "user-select refused", "text-overflow refused",
                    "hyphens refused", "padding refused", "image"):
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
        say("lot146 qemu ok in %.1fs" % (time.monotonic() - t0))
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
