#!/usr/bin/env python3
"""QEMU contract of Lot 133: stray children of a plain table, and the white
space just before a closing tag.

/web/lot133.html. Lot 132 wrapped in anonymous rows and cells (CSS Tables 3
9.1.2) only what came through a display: contents element; the stray
children of a plain table were refused and their content vanished. Now the
table-cell children of the display: table #t133 share an anonymous row
(#a133 0 0 150x10, #b133 150 0 150x10 in a 300x10 table; before: 300x0 and
no cell box). The cells written with no tr after the caption of #u133 (border
1, cellpadding 2) get a row and keep the table hints: #cp133 1 11 300x10,
#c133 1 21 150x16 and #d133 151 21 150x16 in a 302x28 table (before: 302x2,
nothing laid out). The cells written with no tr in the body #bd133 of #v133
get a row: #e133 0 38 150x10, #e2133 150 38 150x10. The text of the
display: table-row #r133 gets an anonymous cell before #f133 (150 48
150x10; before: the text was refused and #f133 took the row). The td #g133
with display: block is content of its row: an anonymous cell holds it (0 58
150x10), next to #h133 (150 58 150x10).

The white space only text just before </span> was lost: in #s133 (16 px
wide) x and y touched and fit on one line (16x10); the space now breaks the
line (16x20). The float #fl133 shrinks to x, space, y (24x10, before 16x10);
in #fl2133 the space goes before the ::after box Z (x, space, Z, y: 32x10,
before 24x10); in #fl3133 the span is an inline-block: its trailing space
stays inside it (16x10, as before).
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
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot133-serial.log"))
os.environ.setdefault("OSUI_GUI_ERR", os.path.join(LOGS, "qemu-lot133-stderr.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot133-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot133-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot133-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402

PAGE = "/web/lot133.html"
# (tag, id, display, box, padding or None)
Z = ("#000000", "0 0 0 0", "0 0 0 0", 1600, 1000)
P2 = (None, "0 0 0 0", "2 2 2 2")
ROWS = [
    ("html", "p133", "block", "0 0 640x98"), ("body", "q133", "block", "0 0 640x98"),
    ("div", "t133", "table", "0 0 300x10"), ("div", "a133", "cell", "0 0 150x10"), ("div", "b133", "cell", "150 0 150x10"),
    ("table", "u133", "table", "0 10 302x28"), ("caption", "cp133", "block", "1 11 300x10"),
    ("td", "c133", "cell", "1 21 150x16", P2), ("td", "d133", "cell", "151 21 150x16", P2),
    ("table", "v133", "table", "0 38 300x10"), ("tbody", "bd133", "inline", "0 0 0x0"),
    ("td", "e133", "cell", "0 38 150x10"), ("td", "e2133", "cell", "150 38 150x10"),
    ("div", "w133", "table", "0 48 300x10"), ("div", "r133", "row", "0 48 300x10"), ("div", "f133", "cell", "150 48 150x10"),
    ("table", "x133", "table", "0 58 300x10"), ("td", "g133", "block", "0 58 150x10"), ("td", "h133", "cell", "150 58 150x10"),
    ("div", "s133", "block", "0 68 16x20"), ("span", "sa133", "inline", "0 0 0x0"),
    ("div", "fl133", "block", "0 88 24x10"), ("div", "fl2133", "block", "24 88 32x10"), ("div", "fl3133", "block", "56 88 16x10"),
]
# what the base gave (the strays had no box, the space was lost)
NEVER = {"t133": " 300x0 ", "a133": " box 0 0 0x0 ", "b133": " box 0 0 0x0 ", "u133": " 302x2 ", "cp133": " box 0 0 0x0 ",
         "c133": " box 0 0 0x0 ", "d133": " box 0 0 0x0 ", "v133": " 300x0 ", "e133": " box 0 0 0x0 ", "e2133": " box 0 0 0x0 ",
         "f133": " 300x10 ", "g133": " box 0 0 0x0 ", "h133": " 300x10 ", "s133": " 16x10 ", "fl133": " 16x10 ", "fl2133": " 24x10 "}


def say(msg):
    print("[lot133] %s" % msg, flush=True)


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
    for row in ROWS:
        tag, ident, display, box = row[:4]
        bg, margin, padding = row[4] if len(row) > 4 else (None, Z[1], Z[2])
        start = g.send_command_until(monitor, "web-inspect %s %s" % (PAGE, ident), "inspect ", proc)
        g.wait_for(proc, " lh100 ", g.CMD_TIMEOUT, start)
        line = inspect_line(g.normalized_log(g.log_text()[start:]), tag, ident)
        what = "#" + ident
        require(line, " display %s " % display, what)
        require(line, " box %s " % box, what)
        require(line, " color %s " % Z[0], what)
        if bg:
            require(line, " bg %s " % bg, what)
        else:
            refuse(line, " bg ", what)
        require(line, " margin %s " % margin, what)
        require(line, " padding %s " % padding, what)
        require(line, " font100 %d lh100 %d" % (Z[3], Z[4]), what)
        if ident in NEVER:
            refuse(line, NEVER[ident], what)
        refuse(line, " canvas ", what)
        say("#%s display %s box %s" % (ident, display, box))
    start = g.send_command_until(monitor, "web-console %s" % PAGE, "web-console ok", proc)
    text = g.normalized_log(g.log_text()[start:])
    require(text, "web-console ok diag 0 ", "web-console")
    for refused in ("rule refused", "display refused", "table child refused", "table cell refused", "table anonymous box budget", "container query unsettled", "gradient refused", "image"):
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
        say("lot133 qemu ok in %.1fs" % (time.monotonic() - t0))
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
