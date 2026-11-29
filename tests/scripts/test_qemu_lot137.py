#!/usr/bin/env python3
"""QEMU contract of Lot 137: CSS-wide keywords on the remaining properties.

/web/lot137.html. On the base, inherit/initial/unset/revert were ignored
(or treated as 0 px) on padding, border, background-color, font-weight,
display, float, visibility and white-space. The page now: #b137 inherits
padding 10 from #a137 (box 10 20 620x30); #u137 padding:revert is the UA
padding-left 16 (li #i137 at x 16); #g137 inherits bold from #k137;
#s137 display:initial is inline (0x0, not a block); #d137 display:revert
is block (not flex, height 10); #f137 float:initial is not floated so
#v137 is a full-width box below it; #m137 background-color:revert is the
UA mark yellow; #t137 border:initial has no border (height 10, not 18).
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot137-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot137-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot137-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot137-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot137-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot137.html"
# (tag, id, display, box, color, margin, padding, extra required fragments)
ROWS = [
    ("html", "p137", "block", "0 0 640x186", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("body", "q137", "block", "0 0 640x186", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "a137", "block", "0 0 640x60", "#000000", "0 0 0 0", "10 10 10 10", ()),
    ("div", "b137", "block", "10 20 620x30", "#000000", "0 0 0 0", "10 10 10 10", ()),
    ("ul", "u137", "block", "0 68 640x10", "#000000", "8 0 8 0", "0 0 0 16", ()),
    ("li", "i137", "block", "16 68 624x10", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "k137", "block", "0 86 640x20", "#000000", "0 0 0 0", "0 0 0 0", (" bold 1 ",)),
    ("div", "g137", "block", "0 96 640x10", "#000000", "0 0 0 0", "0 0 0 0", (" bold 1 ",)),
    ("div", "l137", "block", "0 106 640x10", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("span", "s137", "inline", "0 0 0x0", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "d137", "block", "0 116 640x10", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "f137", "block", "0 126 80x10", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "v137", "block", "0 136 640x10", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "n137", "block", "0 146 640x10", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("mark", "m137", "inline", "0 0 0x0", "#000000", "0 0 0 0", "0 0 0 0", (" bg #ffff00 ",)),
    ("div", "w137", "block", "0 156 640x10", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "x137", "block", "0 166 640x10", "#000000", "0 0 0 0", "0 0 0 0", ()),
    ("div", "t137", "block", "0 176 640x10", "#000000", "0 0 0 0", "0 0 0 0", (" border 0 ",)),
]
# what the base gave (keyword ignored, or padding:revert became 0)
NEVER = {
    "p137": " 640x174 ",
    "b137": " 620x10 ",
    "u137": " padding 0 0 0 0 ",
    "i137": " box 0 48 ",
    "g137": " bold 0 ",
    "l137": " 640x30 ",
    "s137": " display block ",
    "d137": " display flex ",
    "v137": " box 80 116 ",
    "m137": " bg #00ff00 ",
    "t137": " 640x18 ",
}


def say(msg):
    print("[lot137] %s" % msg, flush=True)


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
        if ident != "m137":
            refuse(line, " bg ", what)
        if ident in NEVER:
            refuse(line, NEVER[ident], what)
        refuse(line, " canvas ", what)
        say("#%s display %s box %s padding %s" % (ident, display, box, padding))
    start = g.send_command_until(monitor, "web-console %s" % PAGE, "web-console ok", proc)
    text = g.normalized_log(g.log_text()[start:])
    require(text, "web-console ok diag 0 ", "web-console")
    for refused in ("rule refused", "display refused", "float refused", "visibility refused",
                    "white space refused", "padding refused", "border edge refused", "image"):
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
        say("lot137 qemu ok in %.1fs" % (time.monotonic() - t0))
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
