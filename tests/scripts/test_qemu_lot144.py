#!/usr/bin/env python3
"""QEMU contract of Lot 144: CSS-wide keywords on text-transform.

/web/lot144.html. On the base, inherit/initial/unset/revert were
refused on text-transform after a local value (the previous
mode was kept). inherit-at-start already copied the parent.
The page now:
#a144 text-transform:initial is tt 0, box 0 0 640x10;
#b144 text-transform:uppercase stays tt 1, box 0 10 640x10;
#c144 text-transform:inherit is tt 1 from #c144p;
#d144 text-transform:unset is tt 1 from #d144p;
#e144 text-transform:revert (inherited already initial) is tt 0;
#f144 text-transform:revert under an authored parent is tt 1;
#j144 text-transform:initial leaves ws 4;
#k144 word-spacing:initial leaves tt 1.
The page uses divs only (no iframe).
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot144-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot144-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot144-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot144-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot144-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot144.html"
# (tag, id, display, box, color, margin, padding, extra required fragments)
ROWS = [
    ("html", "p144", "block", "0 0 640x110", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("body", "q144", "block", "0 0 640x110", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "a144", "block", "0 0 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tt 0 ",)),
    ("div", "b144", "block", "0 10 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tt 1 ",)),
    ("div", "c144p", "block", "0 20 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" tt 1 ",)),
    ("div", "c144", "block", "0 30 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tt 1 ",)),
    ("div", "d144p", "block", "0 40 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" tt 1 ",)),
    ("div", "d144", "block", "0 50 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tt 1 ",)),
    ("div", "e144", "block", "0 60 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tt 0 ",)),
    ("div", "f144p", "block", "0 70 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" tt 1 ",)),
    ("div", "f144", "block", "0 80 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tt 1 ",)),
    ("div", "j144", "block", "0 90 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tt 0 ", " ws 4 ")),
    ("div", "k144", "block", "0 100 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" tt 1 ", " ws 0 ")),
]
# what the base would have kept after a refused keyword
NEVER = {
    "a144": " tt 1 ",
    "c144": " tt 0 ",
    "d144": " tt 0 ",
    "e144": " tt 1 ",
    "f144": " tt 0 ",
    "j144": " tt 1 ",
    "k144": " ws 4 ",
}


def say(msg):
    print("[lot144] %s" % msg, flush=True)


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
    for refused in ("rule refused", "text-transform refused", "overflow refused", "image"):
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
        say("lot144 qemu ok in %.1fs" % (time.monotonic() - t0))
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
