#!/usr/bin/env python3
"""QEMU contract of Lot 141: CSS-wide keywords on word-spacing and
text-indent.

/web/lot141.html. On the base, inherit/initial/unset/revert were
refused on word-spacing and text-indent after a local value (the
previous value was kept). The page now:
#a141 word-spacing:initial is ws 0 (not 4);
#b141 word-spacing:inherit is ws 4 from #b141p (not 0);
#c141 text-indent:initial is ti 0 (not 8);
#d141 text-indent:inherit is ti 8 from #d141p (not 0);
#e141 word-spacing:initial leaves ti 8;
#f141 text-indent:initial leaves ws 4.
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot141-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot141-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot141-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot141-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot141-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot141.html"
# (tag, id, display, box, color, margin, padding, extra required fragments)
ROWS = [
    ("html", "p141", "block", "0 0 640x80", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("body", "q141", "block", "0 0 640x80", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "a141", "block", "0 0 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ws 0 ", " ti 0 ")),
    ("div", "b141p", "block", "0 10 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" ws 4 ",)),
    ("div", "b141", "block", "0 20 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ws 4 ",)),
    ("div", "c141", "block", "0 30 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ti 0 ",)),
    ("div", "d141p", "block", "0 40 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" ti 8 ",)),
    ("div", "d141", "block", "0 50 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ti 8 ",)),
    ("div", "e141", "block", "0 60 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ws 0 ", " ti 8 ")),
    ("div", "f141", "block", "0 70 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ws 4 ", " ti 0 ")),
]
# what the base would have kept after a refused keyword
NEVER = {
    "a141": " ws 4 ",
    "b141": " ws 0 ",
    "c141": " ti 8 ",
    "d141": " ti 0 ",
    "e141": " ws 4 ",
    "f141": " ti 8 ",
}


def say(msg):
    print("[lot141] %s" % msg, flush=True)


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
    for refused in ("rule refused", "word-spacing refused", "text indent refused",
                    "image"):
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
        say("lot141 qemu ok in %.1fs" % (time.monotonic() - t0))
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
