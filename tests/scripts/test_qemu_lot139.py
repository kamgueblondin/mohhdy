#!/usr/bin/env python3
"""QEMU contract of Lot 139: CSS-wide keywords on typography.

/web/lot139.html. On the base, inherit/initial/unset/revert were
refused on font-size, line-height and letter-spacing after a local
value (the previous value was kept). The page now:
#a139 font-size:initial is font100 1600 (not 2400); #b139
font-size:inherit is 2400 from #b139p (not 1000); #c139 (an <h1>)
font-size:revert is 3200 (the UA 2em, not 1000); #d139
line-height:initial is lh100 1000 (not 2000); #e139
line-height:inherit is 2000 from #e139p (not 1000); #f139
letter-spacing:initial is ls 0 (not 2); #g139 letter-spacing:inherit
is ls 2 from #g139p (not 0); #h139 font-size:initial leaves lh100
2000 and ls 2. web-console reports no diagnostic.
"""
from __future__ import print_function

import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
LOGS = os.path.abspath(os.path.join(HERE, "..", "..", "test_logs"))
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot139-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot139-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot139-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot139-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot139-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot139.html"
# (tag, id, display, box, color, margin, padding, extra required fragments)
ROWS = [
    ("html", "p139", "block", "0 0 640x176", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("body", "q139", "block", "0 0 640x176", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "a139", "block", "0 0 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" font100 1600 ", " lh100 1000", " ls 0 ")),
    ("div", "b139p", "block", "0 10 640x30", "#000000", "0 0 0 0", "0 0 0 0",
     (" font100 2400 ", " lh100 1500",)),
    ("div", "b139", "block", "0 25 640x15", "#000000", "0 0 0 0", "0 0 0 0",
     (" font100 2400 ", " lh100 1500",)),
    ("h1", "c139", "block", "0 48 640x20", "#000000", "8 0 8 0", "0 0 0 0",
     (" font100 3200 ", " lh100 2000", " bold 1")),
    ("div", "d139", "block", "0 76 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" font100 1600 ", " lh100 1000",)),
    ("div", "e139p", "block", "0 86 640x40", "#000000", "0 0 0 0", "0 0 0 0",
     (" lh100 2000",)),
    ("div", "e139", "block", "0 106 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" lh100 2000",)),
    ("div", "f139", "block", "0 126 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ls 0 ",)),
    ("div", "g139p", "block", "0 136 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" ls 2 ",)),
    ("div", "g139", "block", "0 146 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ls 2 ",)),
    ("div", "h139", "block", "0 156 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" font100 1600 ", " lh100 2000", " ls 2 ")),
]
# what the base would have kept after a refused keyword
NEVER = {
    "a139": " font100 2400 ",
    "b139": " font100 1000 ",
    "c139": " font100 1000 ",
    "d139": " lh100 2000",
    "e139": " lh100 1000",
    "f139": " ls 2 ",
    "g139": " ls 0 ",
    "h139": " font100 2400 ",
}


def say(msg):
    print("[lot139] %s" % msg, flush=True)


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
    for refused in ("rule refused", "font size refused", "line height refused",
                    "letter-spacing refused", "image"):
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
        say("lot139 qemu ok in %.1fs" % (time.monotonic() - t0))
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
