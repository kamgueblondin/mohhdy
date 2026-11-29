#!/usr/bin/env python3
"""QEMU contract of Lot 138: CSS-wide keywords on outline, opacity
and text-decoration.

/web/lot138.html. On the base, inherit/initial/unset/revert were
refused on these properties (the previous value was kept, or the CSS
initial was left when the property was never set). The page now:
#a138 opacity:initial is 100 (not 40); #b138 opacity:inherit is 40
from #b138p; #c138 outline:initial is 0 3 (not 3 4); #d138
outline:inherit is 3 4 from #d138p; #e138 text-decoration:initial is
deco 0 (not 1); #f138 (a <u>) text-decoration:revert is deco 1 (the
UA underline, not 0); #g138 outline-width:initial is 0 3 (not 0 8);
#h138 opacity:initial leaves outline 3 4 and deco 1. web-console
reports no diagnostic.
"""
from __future__ import print_function

import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
LOGS = os.path.abspath(os.path.join(HERE, "..", "..", "test_logs"))
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot138-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot138-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot138-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot138-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot138-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot138.html"
# (tag, id, display, box, color, margin, padding, extra required fragments)
ROWS = [
    ("html", "p138", "block", "0 0 640x100", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("body", "q138", "block", "0 0 640x100", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "a138", "block", "0 0 640x10", "#000000", "0 0 0 0", "0 0 0 0", (" opacity 100 ", " outline 0 3 ", " deco 0")),
    ("div", "b138p", "block", "0 10 640x20", "#000000", "0 0 0 0", "0 0 0 0", (" opacity 40 ",)),
    ("div", "b138", "block", "0 20 640x10", "#000000", "0 0 0 0", "0 0 0 0", (" opacity 40 ",)),
    ("div", "c138", "block", "0 30 640x10", "#000000", "0 0 0 0", "0 0 0 0", (" outline 0 3 ",)),
    ("div", "d138p", "block", "0 40 640x20", "#000000", "0 0 0 0", "0 0 0 0", (" outline 3 4 ",)),
    ("div", "d138", "block", "0 50 640x10", "#000000", "0 0 0 0", "0 0 0 0", (" outline 3 4 ",)),
    ("div", "e138", "block", "0 60 640x10", "#000000", "0 0 0 0", "0 0 0 0", (" deco 0",)),
    ("u", "f138", "inline", "0 0 0x0", "#000000", "0 0 0 0", "0 0 0 0", (" deco 1",)),
    ("div", "g138", "block", "0 80 640x10", "#000000", "0 0 0 0", "0 0 0 0", (" outline 0 3 ",)),
    ("div", "h138", "block", "0 90 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" opacity 100 ", " outline 3 4 ", " deco 1")),
]
# what the base would have kept after a refused keyword
NEVER = {
    "a138": " opacity 40 ",
    "b138": " opacity 100 ",
    "c138": " outline 3 4 ",
    "d138": " outline 0 3 ",
    "e138": " deco 1",
    "f138": " deco 0",
    "g138": " outline 0 8 ",
    "h138": " opacity 40 ",
}


def say(msg):
    print("[lot138] %s" % msg, flush=True)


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
        require(line, " font100 1600 lh100 1000", what)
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
    for refused in ("rule refused", "opacity refused", "outline refused",
                    "text-decoration refused", "image"):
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
        say("lot138 qemu ok in %.1fs" % (time.monotonic() - t0))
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
