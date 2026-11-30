#!/usr/bin/env python3
"""QEMU contract of Lot 143: CSS-wide keywords on overflow.

/web/lot143.html. On the base, inherit/initial/unset/revert were
refused on overflow after a local value (the previous flags were
kept). The page now:
#a143 overflow:initial is ov 0 oa 0 os 0, box 0 0 80x40;
#b143 overflow:hidden stays ov 1 oa 3 os 0, box 0 40 80x40;
#c143 overflow:inherit is ov 1 oa 3 os 0 from #c143p;
#d143 overflow:unset is ov 0 oa 0 os 0;
#e143 overflow:revert on a div is ov 0 oa 0 os 0;
The desktop sanitizer (US-039) strips iframe, so the page
uses divs; iframe UA revert is proven on the host.
#j143 overflow:initial leaves ws 4;
#k143 word-spacing:initial leaves ov 1 oa 3 os 0.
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot143-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot143-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot143-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot143-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot143-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot143.html"
# (tag, id, display, box, color, margin, padding, extra required fragments)
ROWS = [
    ("html", "p143", "block", "0 0 640x140", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("body", "q143", "block", "0 0 640x140", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "a143", "block", "0 0 80x40", "#000000", "0 0 0 0", "0 0 0 0",
     (" ov 0 ", " oa 0 ", " os 0 ")),
    ("div", "b143", "block", "0 40 80x40", "#000000", "0 0 0 0", "0 0 0 0",
     (" ov 1 ", " oa 3 ", " os 0 ")),
    ("div", "c143p", "block", "0 80 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" ov 1 ", " oa 3 ", " os 0 ")),
    ("div", "c143", "block", "0 90 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ov 1 ", " oa 3 ", " os 0 ")),
    ("div", "d143", "block", "0 100 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ov 0 ", " oa 0 ", " os 0 ")),
    ("div", "e143", "block", "0 110 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ov 0 ", " oa 0 ", " os 0 ")),
    ("div", "j143", "block", "0 120 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ov 0 ", " oa 0 ", " os 0 ", " ws 4 ")),
    ("div", "k143", "block", "0 130 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ov 1 ", " oa 3 ", " os 0 ", " ws 0 ")),
]
# what the base would have kept after a refused keyword
NEVER = {
    "a143": " ov 1 ",
    "c143": " ov 0 ",
    "d143": " ov 1 ",
    "e143": " ov 1 ",
    "j143": " ov 1 ",
    "k143": " ws 4 ",
}


def say(msg):
    print("[lot143] %s" % msg, flush=True)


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
    for refused in ("rule refused", "overflow refused", "image"):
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
        say("lot143 qemu ok in %.1fs" % (time.monotonic() - t0))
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
