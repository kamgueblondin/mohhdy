#!/usr/bin/env python3
"""QEMU contract of Lot 148: CSS-wide keywords on word-break,
tab-size, list-style-type and overflow-wrap (word-wrap is an
alias). font-variant is proven on the host: small-caps emits
a paint diagnostic, and this page keeps web-console at diag 0.

/web/lot148.html. On the base, word-break:initial and
overflow-wrap:initial / word-wrap:initial were refused so the
long word in a 40px box stayed broken (height 20), tab-size:initial
left tab_px at 128, list-style-type:revert on a ul left none,
and list-style-type:revert under an authored parent left none.
The page now (divs, one ul and one ol, no iframe):
#p148 / #q148 box 0 0 640x100
#a148 box 0 0 40x10 (word-break:initial, wb 0)
#b148p / #b148 box 0 10 40x20 (word-break inherit, wb 1)
#c148 box 0 30 40x10 (overflow-wrap:initial, ow 0)
#d148 box 0 40 640x10 (tab-size:initial, ts 64)
#e148p / #e148 box 0 50 640x10 (tab-size inherit, ts 128)
#f148 / #f148i box 0 60 640x10 (list-style-type:revert on ul, lst 1)
#g148p / #g148 box 0 70 640x10 (revert under authored parent, lst 2)
#h148 box 0 80 40x10 (word-wrap:initial, ow 0)
#i148 box 0 90 640x10 (ol UA decimal, lst 2)
#i148i box 0 90 640x10 (list-style-type:initial on li, lst 1 disc).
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot148-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot148-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot148-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot148-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot148-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot148.html"
# (tag, id, display, box, color, margin, padding, extra required fragments)
ROWS = [
    ("html", "p148", "block", "0 0 640x100", "#000000", "0 0 0 0", "0 0 0 0",
     ()),
    ("body", "q148", "block", "0 0 640x100", "#000000", "0 0 0 0", "0 0 0 0",
     ()),
    ("div", "a148", "block", "0 0 40x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" wb 0 ",)),
    ("div", "b148p", "block", "0 10 40x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" wb 1 ",)),
    ("div", "b148", "block", "0 10 40x20", "#000000", "0 0 0 0", "0 0 0 0",
     (" wb 1 ",)),
    ("div", "c148", "block", "0 30 40x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ow 0 ",)),
    ("div", "d148", "block", "0 40 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ts 64 ",)),
    ("div", "e148p", "block", "0 50 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ts 128 ",)),
    ("div", "e148", "block", "0 50 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ts 128 ",)),
    ("ul", "f148", "block", "0 60 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" lst 1 ",)),
    ("li", "f148i", "block", "0 60 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" lst 1 ",)),
    ("div", "g148p", "block", "0 70 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" lst 2 ",)),
    ("div", "g148", "block", "0 70 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" lst 2 ",)),
    ("div", "h148", "block", "0 80 40x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" ow 0 ",)),
    ("ol", "i148", "block", "0 90 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" lst 2 ",)),
    ("li", "i148i", "block", "0 90 640x10", "#000000", "0 0 0 0", "0 0 0 0",
     (" lst 1 ",)),
]
# what the base would have kept after refusing the keyword
NEVER = {
    "a148": " box 0 0 40x20 ",
    "c148": " box 0 30 40x20 ",
    "d148": " ts 128 ",
    "f148": " lst 0 ",
    "f148i": " lst 0 ",
    "g148": " lst 0 ",
    "h148": " box 0 80 40x20 ",
    "i148i": " lst 2 ",
}


def say(msg):
    print("[lot148] %s" % msg, flush=True)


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
    for refused in ("rule refused", "word break refused", "tab size refused",
                    "word wrapping refused", "list marker refused", "image"):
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
        say("lot148 qemu ok in %.1fs" % (time.monotonic() - t0))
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
