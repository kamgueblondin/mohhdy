#!/usr/bin/env python3
"""QEMU contract of Lot 145: CSS-wide keywords on vertical-align,
pointer-events, overflow-x and overflow-y.

/web/lot145.html. On the base those keywords were refused after a
local value (the previous mode was kept). pointer-events inherit
at start was also missing. The page now (divs only, no iframe):
#a145 vertical-align:initial is va 0, box 0 0 640x10;
#b145 vertical-align:middle stays va 1, box 0 10 640x10;
#c145 vertical-align:inherit is va 1 from #c145p;
#d145 vertical-align:unset is va 0 (not inherited);
#e145 vertical-align:revert is va 0 (UA silent);
#f145 pointer-events:initial is pe 0;
#g145 pointer-events:none stays pe 1;
#h145 pointer-events:inherit is pe 1 from #h145p;
#i145 pointer-events:unset is pe 1 from #i145p;
#j145 pointer-events:revert (inherited already initial) is pe 0;
#k145 pointer-events:revert under an authored parent is pe 1;
#l145 no declaration under none is pe 1 (inherit at start);
#m145 overflow-x:initial is oa 0;
#n145 overflow-x:hidden stays oa 1;
#o145 overflow:hidden then overflow-x:initial is oa 2;
#oxc145 overflow-x:inherit is oa 1 from #oxp145;
#r145 overflow-x:unset is oa 0;
#s145 overflow-y:initial is oa 0;
#t145 overflow-y:scroll stays oa 2 os 2;
#u145 overflow-x:initial after hidden and scroll-y is oa 2 os 2;
#v145 overflow-x:initial leaves ws 4;
#w145 word-spacing:initial leaves oa 1.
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot145-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot145-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot145-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot145-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot145-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot145.html"
# (tag, id, display, box, color, margin, padding, extra required fragments)
ROWS = [
    ("html", "p145", "block", "0 0 640x280", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("body", "q145", "block", "0 0 640x280", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "a145", "block", "0 0 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" va 0 ",)),
    ("div", "b145", "block", "0 10 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" va 1 ",)),
    ("div", "c145p", "block", "0 20 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" va 1 ",)),
    ("div", "c145", "block", "0 20 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" va 1 ",)),
    ("div", "d145", "block", "0 40 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" va 0 ",)),
    ("div", "e145", "block", "0 50 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" va 0 ",)),
    ("div", "f145", "block", "0 60 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pe 0 ",)),
    ("div", "g145", "block", "0 70 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pe 1 ",)),
    ("div", "h145p", "block", "0 80 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" pe 1 ",)),
    ("div", "h145", "block", "0 80 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pe 1 ",)),
    ("div", "i145p", "block", "0 100 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" pe 1 ",)),
    ("div", "i145", "block", "0 100 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pe 1 ",)),
    ("div", "j145", "block", "0 120 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pe 0 ",)),
    ("div", "k145p", "block", "0 130 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" pe 1 ",)),
    ("div", "k145", "block", "0 130 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pe 1 ",)),
    ("div", "l145p", "block", "0 150 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" pe 1 ",)),
    ("div", "l145", "block", "0 150 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" pe 1 ",)),
    ("div", "m145", "block", "0 170 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" oa 0 ",)),
    ("div", "n145", "block", "0 180 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" oa 1 ", " ov 1 ")),
    ("div", "o145", "block", "0 190 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" oa 2 ", " ov 1 ")),
    ("div", "oxp145", "block", "0 200 640x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" oa 1 ",)),
    ("div", "oxc145", "block", "0 200 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" oa 1 ",)),
    ("div", "r145", "block", "0 220 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" oa 0 ",)),
    ("div", "s145", "block", "0 230 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" oa 0 ",)),
    ("div", "t145", "block", "0 240 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" oa 2 ", " os 2 ")),
    ("div", "u145", "block", "0 250 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" oa 2 ", " os 2 ")),
    ("div", "v145", "block", "0 260 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" oa 0 ", " ws 4 ")),
    ("div", "w145", "block", "0 270 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" oa 1 ", " ws 0 ")),
]
# what the base would have kept after a refused keyword, or after a
# missing inherit at start
NEVER = {
    "a145": " va 1 ",
    "c145": " va 2 ",
    "d145": " va 1 ",
    "e145": " va 1 ",
    "f145": " pe 1 ",
    "h145": " pe 0 ",
    "i145": " pe 0 ",
    "j145": " pe 1 ",
    "k145": " pe 0 ",
    "l145": " pe 0 ",
    "m145": " oa 1 ",
    "o145": " oa 3 ",
    "oxc145": " oa 0 ",
    "r145": " oa 1 ",
    "s145": " oa 2 ",
    "u145": " oa 3 ",
    "v145": " oa 1 ",
    "w145": " ws 4 ",
}


def say(msg):
    print("[lot145] %s" % msg, flush=True)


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
    for refused in ("rule refused", "vertical align refused", "pointer-events refused",
                    "overflow refused", "image"):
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
        say("lot145 qemu ok in %.1fs" % (time.monotonic() - t0))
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
