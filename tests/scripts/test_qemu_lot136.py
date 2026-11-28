#!/usr/bin/env python3
"""QEMU contract of Lot 136: HTML foster parenting of table strays.

/web/lot136.html. On the base, a div, text, form or span in an HTML table
was a 0x0 box with "table child refused" or "table cell refused" (a form
around a row also hid the cell). They are now moved in the box tree to
immediately before the table: #d136 sits at 0 10 above #u136 at 0 20;
the text "y" sits at 8 30 on the line of "X"; #h136 of a form-wrapped
row is 0 50 640x10 (before 0x0, table height 0); #n136 is a block at
0 70 above #r136 at 0 80. web-console reports no diagnostic.
"""
from __future__ import print_function

import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
LOGS = os.path.abspath(os.path.join(HERE, "..", "..", "test_logs"))
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot136-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot136-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot136-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot136-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot136-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot136.html"
# (tag, id, display, box)
ROWS = [
    ("html", "p136", "block", "0 0 640x90"),
    ("body", "q136", "block", "0 0 640x90"),
    ("div", "w136", "block", "0 0 640x30"),
    ("div", "d136", "block", "0 10 640x10"),
    ("table", "u136", "table", "0 20 640x10"),
    ("td", "c136", "cell", "0 20 640x10"),
    ("div", "x136", "block", "0 30 640x20"),
    ("table", "v136", "table", "0 40 640x10"),
    ("td", "e136", "cell", "0 40 640x10"),
    ("form", "g136", "block", "0 50 640x0"),
    ("table", "f136", "table", "0 50 640x10"),
    ("td", "h136", "cell", "0 50 640x10"),
    ("div", "s136", "block", "0 60 640x30"),
    ("span", "n136", "block", "0 70 640x10"),
    ("table", "r136", "table", "0 80 640x10"),
    ("td", "m136", "cell", "0 80 640x10"),
]
# what the base gave (strays 0x0, form hid the cell, shorter page)
NEVER = {
    "p136": " 640x60 ", "q136": " 640x60 ",
    "w136": " 640x20 ", "d136": " box 0 0 0x0 ", "u136": " box 0 10 ",
    "v136": " box 0 30 ",
    "g136": " box 0 0 0x0 ", "f136": " 640x0 ", "h136": " box 0 0 0x0 ",
    "s136": " 640x20 ", "n136": " box 0 0 0x0 ", "r136": " box 0 50 ",
}


def say(msg):
    print("[lot136] %s" % msg, flush=True)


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
    for tag, ident, display, box in ROWS:
        start = g.send_command_until(monitor, "web-inspect %s %s" % (PAGE, ident), "inspect ", proc)
        g.wait_for(proc, " lh100 ", g.CMD_TIMEOUT, start)
        line = inspect_line(g.normalized_log(g.log_text()[start:]), tag, ident)
        what = "#" + ident
        require(line, " display %s " % display, what)
        require(line, " box %s " % box, what)
        require(line, " color #000000 ", what)
        refuse(line, " bg ", what)
        require(line, " margin 0 0 0 0 ", what)
        require(line, " padding 0 0 0 0 ", what)
        require(line, " font100 1600 lh100 1000", what)
        if ident in NEVER:
            refuse(line, NEVER[ident], what)
        refuse(line, " canvas ", what)
        say("#%s display %s box %s" % (ident, display, box))
    start = g.send_command_until(monitor, "web-console %s" % PAGE, "web-console ok", proc)
    text = g.normalized_log(g.log_text()[start:])
    require(text, "web-console ok diag 0 ", "web-console")
    for refused in ("rule refused", "table child refused", "table cell refused", "image"):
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
        say("lot136 qemu ok in %.1fs" % (time.monotonic() - t0))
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
