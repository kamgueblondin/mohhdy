#!/usr/bin/env python3
"""QEMU contract of Lot 134: revert-layer on the layout properties.

/web/lot134.html. CSS Cascade 5 7.3.5: revert-layer rolls the cascade back
as if no rule of its cascade layer applied. The engine refused it on flex,
gap and alignment ("flex refused", "gap refused", "alignment refused") and
dropped it on the sizes, so the earlier value of the same layer stayed.
Now: #a134 goes back from layer theme to layer base (0 0 80x10, before
90x10); the unlayered #d134 goes back to auto (0 10 640x10, before
200x10); #f1134 goes back to the flex: 1 of layer base and shares the 300
px with its siblings (0 20 100x10, before 180x10); #u134 goes back to the
10 px gap of layer base (#u2134 18 30 8x10, before 38 30); #y134 goes back
to justify-content: center (#y1134 316 40 8x10, before 632 40). The
important revert-layer of layer theme on #w134 drops the theme rules and
the unlayered 300px between its two levels: layer base's 100px (0 50
100x10, before 200x10). In the style attribute of #r134 it goes back to the
rules (0 60 120x10, before 50x10); the important one of #k134 drops both
levels of the attribute and keeps the author rule (0 70 60x10, before
40x10). @supports (flex-grow: revert-layer) holds (#s134 0 80 50x10,
before 640x10). The width attribute of #t134 is a presentational hint,
which revert-layer keeps (0 90 200x10, before 100x10).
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot134-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot134-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot134-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot134-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot134-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot134.html"
# (tag, id, display, box)
Z = ("#000000", "0 0 0 0", "0 0 0 0", 1600, 1000)
ROWS = [
    ("html", "p134", "block", "0 0 640x100"), ("body", "q134", "block", "0 0 640x100"),
    ("div", "a134", "block", "0 0 80x10"), ("div", "d134", "block", "0 10 640x10"),
    ("div", "f134", "flex", "0 20 300x10"), ("b", "f1134", "inline", "0 20 100x10"),
    ("b", "f2134", "inline", "100 20 100x10"), ("b", "f3134", "inline", "200 20 100x10"),
    ("div", "u134", "flex", "0 30 640x10"), ("b", "u1134", "inline", "0 30 8x10"), ("b", "u2134", "inline", "18 30 8x10"),
    ("div", "y134", "flex", "0 40 640x10"), ("b", "y1134", "inline", "316 40 8x10"),
    ("div", "w134", "block", "0 50 100x10"), ("div", "r134", "block", "0 60 120x10"),
    ("div", "k134", "block", "0 70 60x10"), ("div", "s134", "block", "0 80 50x10"),
    ("table", "t134", "table", "0 90 200x10"), ("td", "c134", "cell", "0 90 200x10"),
]
# what the base gave (revert-layer refused or dropped)
NEVER = {"a134": " 90x10 ", "d134": " 200x10 ", "f1134": " 180x10 ", "f2134": " box 180 20 ", "f3134": " box 240 20 ",
         "u2134": " box 38 30 ", "y1134": " box 632 40 ", "w134": " 200x10 ", "r134": " 50x10 ", "k134": " 40x10 ",
         "s134": " 640x10 ", "t134": " 100x10 ", "c134": " 100x10 "}


def say(msg):
    print("[lot134] %s" % msg, flush=True)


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
    for row in ROWS:
        tag, ident, display, box = row[:4]
        bg, margin, padding = None, Z[1], Z[2]
        start = g.send_command_until(monitor, "web-inspect %s %s" % (PAGE, ident), "inspect ", proc)
        g.wait_for(proc, " lh100 ", g.CMD_TIMEOUT, start)
        line = inspect_line(g.normalized_log(g.log_text()[start:]), tag, ident)
        what = "#" + ident
        require(line, " display %s " % display, what)
        require(line, " box %s " % box, what)
        require(line, " color %s " % Z[0], what)
        if bg:
            require(line, " bg %s " % bg, what)
        else:
            refuse(line, " bg ", what)
        require(line, " margin %s " % margin, what)
        require(line, " padding %s " % padding, what)
        require(line, " font100 %d lh100 %d" % (Z[3], Z[4]), what)
        if ident in NEVER:
            refuse(line, NEVER[ident], what)
        refuse(line, " canvas ", what)
        say("#%s display %s box %s" % (ident, display, box))
    start = g.send_command_until(monitor, "web-console %s" % PAGE, "web-console ok", proc)
    text = g.normalized_log(g.log_text()[start:])
    require(text, "web-console ok diag 0 ", "web-console")
    for refused in ("rule refused", "flex refused", "gap refused", "alignment refused", "width constraint refused", "flex-grow refused", "image"):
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
        say("lot134 qemu ok in %.1fs" % (time.monotonic() - t0))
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
