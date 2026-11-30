#!/usr/bin/env python3
"""QEMU contract of Lot 140: CSS-wide keywords on position and z-index.

/web/lot140.html. On the base, inherit/initial/unset/revert were
refused on position and z-index after a local value (the previous
value was kept). The page now:
#a140 position:initial is pos 0, box 640x10 (not absolute 8x10);
#b140 position:inherit is pos 1 from #b140p (not static 0);
#c140 position:fixed then initial is pos 0 (not 3);
#d140 position:sticky then initial is pos 0 (not 4);
#e140 z-index:initial is z 0 zs 0 (not 3/1);
#f140 z-index:inherit is z 3 zs 1 from #f140p (not 0/1);
#g140 position:initial leaves z 3 zs 1;
#h140 z-index:initial leaves pos 2, box 8x10, and z 0 zs 0; #i140 is fixed (pos 3); #j140 is sticky (pos 4).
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot140-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot140-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot140-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot140-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot140-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot140.html"
# (tag, id, display, box, color, margin, padding, extra required fragments)
ROWS = [
    ("html", "p140", "block", "0 0 640x100", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("body", "q140", "block", "0 0 640x100", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "a140", "block", "0 0 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pos 0 ", " z 0 ", " zs 0 ")),
    ("div", "b140p", "block", "0 10 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" pos 1 ",)),
    ("div", "b140", "block", "0 20 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pos 1 ",)),
    ("div", "c140", "block", "0 30 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pos 0 ",)),
    ("div", "d140", "block", "0 40 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pos 0 ",)),
    ("div", "e140", "block", "0 50 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" z 0 ", " zs 0 ")),
    ("div", "f140p", "block", "0 60 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" z 3 ", " zs 1 ",)),
    ("div", "f140", "block", "0 70 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" z 3 ", " zs 1 ",)),
    ("div", "g140", "block", "0 80 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pos 0 ", " z 3 ", " zs 1 ")),
    ("div", "h140", "block", "0 90 8x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pos 2 ", " z 0 ", " zs 0 ")),
    ("div", "i140", "block", "0 90 8x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pos 3 ",)),
    ("div", "j140", "block", "0 90 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pos 4 ",)),
]
# what the base would have kept after a refused keyword
NEVER = {
    "a140": " pos 2 ",
    "b140": " pos 0 ",
    "c140": " pos 3 ",
    "d140": " pos 4 ",
    "e140": " z 3 ",
    "f140": " z 0 ",
    "g140": " pos 2 ",
    "h140": " z 3 ",
}


def say(msg):
    print("[lot140] %s" % msg, flush=True)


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
    for refused in ("rule refused", "position refused", "z-index refused",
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
        say("lot140 qemu ok in %.1fs" % (time.monotonic() - t0))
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
