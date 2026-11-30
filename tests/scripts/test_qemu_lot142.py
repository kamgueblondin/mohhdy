#!/usr/bin/env python3
"""QEMU contract of Lot 142: CSS-wide keywords on clear.

/web/lot142.html. On the base, inherit/initial/unset/revert were
refused on clear after a local value (the previous value was kept,
so a cleared block stayed below a float). The page now:
#a142 clear:initial stands beside #f1 (box 80 0 560x10, cl 0);
#b142 clear:left stays below #f2 (box 0 80 640x10, cl 1);
#c142 clear:inherit is cl 1 from #c142p;
#d142 clear:unset stands beside #f4 (box 80 150 560x10, cl 0);
#e142 clear:revert is cl 0;
#g142 clear:initial leaves ws 4;
#h142 word-spacing:initial leaves cl 1.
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot142-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot142-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot142-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot142-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot142-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot142.html"
# (tag, id, display, box, color, margin, padding, extra required fragments)
ROWS = [
    ("html", "p142", "block", "0 0 640x220", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("body", "q142", "block", "0 0 640x220", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "s1", "block", "0 0 640x40", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "f1", "block", "0 0 80x40", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "a142", "block", "80 0 560x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" cl 0 ",)),
    ("div", "s2", "block", "0 40 640x50", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "f2", "block", "0 40 80x40", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "b142", "block", "0 80 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" cl 1 ",)),
    ("div", "s3", "block", "0 90 640x60", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "f3", "block", "0 90 80x40", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "c142p", "block", "0 130 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" cl 1 ",)),
    ("div", "c142", "block", "0 140 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" cl 1 ",)),
    ("div", "s4", "block", "0 150 640x40", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "f4", "block", "0 150 80x40", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "d142", "block", "80 150 560x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" cl 0 ",)),
    ("div", "e142", "block", "0 190 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" cl 0 ",)),
    ("div", "g142", "block", "0 200 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" cl 0 ", " ws 4 ")),
    ("div", "h142", "block", "0 210 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" cl 1 ", " ws 0 ")),
]
# what the base would have kept after a refused keyword
NEVER = {
    "a142": " cl 1 ",
    "b142": " cl 0 ",
    "c142": " cl 0 ",
    "d142": " cl 1 ",
    "e142": " cl 1 ",
    "g142": " cl 3 ",
    "h142": " ws 4 ",
}


def say(msg):
    print("[lot142] %s" % msg, flush=True)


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
    for refused in ("rule refused", "clear refused", "image"):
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
        say("lot142 qemu ok in %.1fs" % (time.monotonic() - t0))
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
