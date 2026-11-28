#!/usr/bin/env python3
"""QEMU contract of Lot 135: CSS-wide keywords on color and margin.

/web/lot135.html. inherit, initial, unset, revert and revert-layer were
ignored on color and on the margin longhands, and margin:revert became 0
through box4. Now: #a135 goes back from layer theme's green to layer
base's red; #b135 {color:red;color:revert} on an <a> is the user-agent
link colour #0645ad (before #ff0000); #c135 {color:initial} is black
(before red); #i135 inherits #0000ff from #d135 (before red); #e135
{margin:0;margin:revert} on a <p> is the user-agent 8 0 8 0, box
8 56 624x10 (before 8 48 and margin 0); #f135 goes back from 40px to
layer base's 20px, box 28 74 604x10 (before 48 58 584x10); the important
revert-layer of layer theme on #w135 drops the theme rules and the
unlayered red between its two levels: layer base's #00aa00 (before
#0000ff); in the style attribute of #g135 it goes back to the rule's
#00aa00 (before red); #h135 {color:revert} drops the font color hint
(black, before red); #j135 {color:revert-layer} keeps the hint (red);
#n135 {margin-left:unset} is 0 (before 30px, box 38 108).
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot135-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot135-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot135-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot135-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot135-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot135.html"
# (tag, id, display, box, color, margin)
ROWS = [
    ("html", "p135", "block", "0 0 640x142", "#000000", "0 0 0 0"),
    ("body", "q135", "block", "8 8 624x126", "#000000", "8 8 8 8"),
    ("div", "a135", "block", "8 8 624x10", "#ff0000", "0 0 0 0"),
    ("a", "b135", "block", "8 18 624x10", "#0645ad", "0 0 0 0"),
    ("div", "c135", "block", "8 28 624x10", "#000000", "0 0 0 0"),
    ("div", "d135", "block", "8 38 624x10", "#0000ff", "0 0 0 0"),
    ("div", "i135", "block", "8 38 624x10", "#0000ff", "0 0 0 0"),
    ("p", "e135", "block", "8 56 624x10", "#000000", "8 0 8 0"),
    ("div", "f135", "block", "28 74 604x10", "#000000", "0 0 0 20"),
    ("div", "w135", "block", "8 84 624x10", "#00aa00", "0 0 0 0"),
    ("div", "g135", "block", "8 94 624x10", "#00aa00", "0 0 0 0"),
    ("font", "h135", "block", "8 104 624x10", "#000000", "0 0 0 0"),
    ("font", "j135", "block", "8 114 624x10", "#ff0000", "0 0 0 0"),
    ("div", "n135", "block", "8 124 624x10", "#000000", "0 0 0 0"),
]
# what the base gave (keyword ignored, or margin:revert became 0)
NEVER = {
    "a135": " color #00ff00 ", "b135": " color #ff0000 ",
    "c135": " color #ff0000 ", "i135": " color #ff0000 ",
    "e135": " box 8 48 ", "f135": " box 48 58 ",
    "w135": " color #0000ff ", "g135": " color #ff0000 ",
    "h135": " color #ff0000 ", "n135": " box 38 108 ",
    "p135": " 640x126 ", "j135": " box 8 98 ",
}


def say(msg):
    print("[lot135] %s" % msg, flush=True)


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
    for tag, ident, display, box, color, margin in ROWS:
        start = g.send_command_until(monitor, "web-inspect %s %s" % (PAGE, ident), "inspect ", proc)
        g.wait_for(proc, " lh100 ", g.CMD_TIMEOUT, start)
        line = inspect_line(g.normalized_log(g.log_text()[start:]), tag, ident)
        what = "#" + ident
        require(line, " display %s " % display, what)
        require(line, " box %s " % box, what)
        require(line, " color %s " % color, what)
        refuse(line, " bg ", what)
        require(line, " margin %s " % margin, what)
        require(line, " padding 0 0 0 0 ", what)
        require(line, " font100 1600 lh100 1000", what)
        if ident in NEVER:
            refuse(line, NEVER[ident], what)
        refuse(line, " canvas ", what)
        say("#%s display %s box %s color %s margin %s" % (ident, display, box, color, margin))
    start = g.send_command_until(monitor, "web-console %s" % PAGE, "web-console ok", proc)
    text = g.normalized_log(g.log_text()[start:])
    require(text, "web-console ok diag 0 ", "web-console")
    for refused in ("rule refused", "color refused", "margin refused", "image"):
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
        say("lot135 qemu ok in %.1fs" % (time.monotonic() - t0))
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
