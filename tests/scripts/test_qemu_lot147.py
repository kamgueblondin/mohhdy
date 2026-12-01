#!/usr/bin/env python3
"""QEMU contract of Lot 147: CSS-wide keywords on logical padding
and margin (padding-block, padding-inline, margin-block,
margin-inline), per-side border longhands, and an @media rule
that applies at the 640-wide viewport.

/web/lot147.html. On the base, padding-block:inherit and
margin-block:inherit copied all four sides, padding-block:initial
and margin-inline:initial reset every side, and
border-left:initial after border-top:5px reset every edge.
The page now (divs only, no iframe):
#p147 / #q147 box 0 0 640x137
#b147 padding 2 0 6 0
#c147 padding 0 4 0 8
#d147 padding 0 4 0 8
#e147 margin 2 0 6 0
#f147 margin 2 0 6 0
#g147 box 0 82 640x15 (border-top kept)
#h147 box 9 102 631x10 (border-left inherit only)
#i147 box 9 117 631x15 (border-block inherit: top kept)
#j147 box 0 127 100x10 (@media min-width 400 at 640).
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot147-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot147-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot147-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot147-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot147-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot147.html"
# (tag, id, display, box, color, margin, padding, extra required fragments)
ROWS = [
    ("html", "p147", "block", "0 0 640x137", "#000000", "0 0 0 0", "0 0 0 0",
     ()),
    ("body", "q147", "block", "0 0 640x137", "#000000", "0 0 0 0", "0 0 0 0",
     ()),
    ("div", "b147p", "block", "0 0 640x18", "#000000", "0 0 0 0", "2 4 6 8",
     ()),
    ("div", "b147", "block", "8 2 628x18", "#000000", "0 0 0 0", "2 0 6 0",
     ()),
    ("div", "c147p", "block", "0 18 640x18", "#000000", "0 0 0 0", "2 4 6 8",
     ()),
    ("div", "c147", "block", "8 20 628x10", "#000000", "0 0 0 0", "0 4 0 8",
     ()),
    ("div", "d147", "block", "0 36 640x10", "#000000", "0 0 0 0", "0 4 0 8",
     ()),
    ("div", "e147p", "block", "8 48 628x10", "#000000", "2 4 6 8", "0 0 0 0",
     ()),
    ("div", "e147", "block", "8 50 628x10", "#000000", "2 0 6 0", "0 0 0 0",
     ()),
    ("div", "f147", "block", "0 66 640x10", "#000000", "2 0 6 0", "0 0 0 0",
     ()),
    ("div", "g147", "block", "0 82 640x15", "#000000", "0 0 0 0", "0 0 0 0",
     ()),
    ("div", "h147p", "block", "0 97 640x15", "#000000", "0 0 0 0", "0 0 0 0",
     ()),
    ("div", "h147", "block", "9 102 631x10", "#000000", "0 0 0 0", "0 0 0 0",
     ()),
    ("div", "i147p", "block", "0 112 640x15", "#000000", "0 0 0 0", "0 0 0 0",
     ()),
    ("div", "i147", "block", "9 117 631x15", "#000000", "0 0 0 0", "0 0 0 0",
     ()),
    ("div", "j147", "block", "0 127 100x10", "#000000", "0 0 0 0", "0 0 0 0",
     ()),
]
# what the base would have kept after a shared-group copy or reset
NEVER = {
    "b147": " padding 2 4 6 8 ",
    "c147": " padding 2 4 6 8 ",
    "d147": " padding 0 0 0 0 ",
    "e147": " margin 2 4 6 8 ",
    "f147": " margin 0 0 0 0 ",
    "g147": " box 0 82 640x10 ",
    "j147": " box 0 127 50x10 ",
}


def say(msg):
    print("[lot147] %s" % msg, flush=True)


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
    for refused in ("rule refused", "border edge refused", "logical spacing refused",
                    "padding refused", "image"):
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
        say("lot147 qemu ok in %.1fs" % (time.monotonic() - t0))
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
