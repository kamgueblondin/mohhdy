#!/usr/bin/env python3
"""QEMU contract of Lot 157, one boot at scale 4 (1x).

Spawned Ring 3 ELF programs in shell pipelines and in awk, on the one
shared shell path (userspace/shell.c shell_stage_begin): pipeupper and
pipecount (test initrd only, userspace/pipeupper.c, pipecount.c) read the
stage input through SYS_STDIN_READ and SYS_GETS (kernel/out_capture.c)
and print into the kernel capture, which becomes the next stage's input.
Also the coreutils paste, fold, nl, uniq and tac folded in from the
post-merge work of Lot 156.
"""
from __future__ import print_function

import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "..", "scripts"))
LOGS = os.path.join(HERE, "..", "..", "test_logs")
os.environ.setdefault("OSUI_GUI_LOG", os.path.join(LOGS, "qemu-lot157-serial.log"))
os.environ.setdefault("OSUI_GUI_MON_SOCK", "/tmp/mohhdy-lot157-mon.sock")
os.environ.setdefault("OSUI_GUI_QMP_SOCK", "/tmp/mohhdy-lot157-qmp.sock")
os.environ.setdefault("OVERLAY_DISK", os.path.join(LOGS, "qemu-lot157-overlay.img"))
import test_qemu_osui_gui as g  # noqa: E402
import test_qemu_lot67_web as lw  # noqa: E402
import test_qemu_lot88 as l88  # noqa: E402
import test_qemu_lot156 as l156  # noqa: E402  (in_order)

need, refuse, in_order = l88.need, l88.refuse, l156.in_order


def say(msg):
    print("[lot157] %s" % msg, flush=True)


def step_shell(mon, proc):
    t0 = time.monotonic()
    lw.run(mon, proc, "mkdir /x157", "", 20)
    lw.run(mon, proc, "write /x157/t.txt alpha one", "", 20)
    lw.run(mon, proc, "append /x157/t.txt beta two", "", 20)
    out = lw.run(mon, proc, "pipeupper", "piped input", 60)
    need(out, ["pipeupper: no piped input"], "a spawned reader typed alone")
    out = lw.run(mon, proc, "printf 'ab\\ncd\\n' | pipeupper | tac", "AB", 90)
    in_order(out, ["pipeupper 6 bytes", "CD", "AB"], "printf | ELF | tac (captured ELF output)")
    out = lw.run(mon, proc, "printf 'one\\ntwo\\nthree\\n' | pipecount", "first one", 90)
    need(out, ["pipecount lines 3 bytes 14 longest 5 first one"], "ELF last stage reads lines (SYS_GETS)")
    out = lw.run(mon, proc, "cat /x157/t.txt | pipeupper | pipecount", "first ALPHA", 90)
    need(out, ["pipecount lines 3 bytes 38 longest 18 first ALPHA ONE"], "ELF | ELF")
    # one awk program per word of 128 bytes (the shell argument bound)
    out = lw.run(mon, proc, "awk 'BEGIN { print \"x y\" | \"pipeupper\"; close(\"pipeupper\"); print \"n1\" }'", "n1", 120)
    in_order(out, ["X Y", "pipeupper 4 bytes", "n1"], "awk print | ELF and close()")
    out = lw.run(mon, proc, "awk 'BEGIN { \"printf q | pipeupper\" | getline; print \"v=\" $0 }'", "v=", 120)
    need(out, ["v=Q"], "awk cmd | getline from a pipeline ending in an ELF")
    out = lw.run(mon, proc, "awk 'BEGIN { r = system(\"pipecount\"); print \"rc \" r }'", "rc ", 120)
    in_order(out, ["pipecount lines 0 bytes 0", "rc 0"], "awk system() of an ELF (empty input)")
    out = lw.run(mon, proc, "printf 'a\\nb c\\n' | xargs -n 1 echo got", "got c", 60)
    in_order(out, ["got a", "got b", "got c"], "xargs -n 1 on the shared path")
    out = lw.run(mon, proc, "printf 'p1\\np2\\n' | xargs -I X echo X | pipeupper", "pipeupper", 60)
    in_order(out, ["P1", "P2", "pipeupper 22 bytes"], "xargs -I then an ELF (the historical echo adds its echo ok line)")
    out = lw.run(mon, proc, "printf '1\\n2\\n3\\n4\\n' | paste -d, - - | tac | nl -n rz -w 3 -s :", "001:", 60)
    in_order(out, ["001:3,4", "002:1,2"], "paste - - | tac | nl")
    out = lw.run(mon, proc, "printf 'a 1\\nb 1\\nc 2\\n' | uniq -c -f 1 | fold -w 6", "1 c 2", 60)
    in_order(out, ["2 a 1", "1 c 2"], "uniq -f | fold")
    # Lot 157: shell variables, ${...} forms and command lists
    lw.run(mon, proc, "N=5; M='a b'", "", 20)
    out = lw.run(mon, proc, "printf '%s|%s|%s|%s\\n' $N \"$M\" ${U:-dflt} ${#M}", "5|a b|", 60)
    need(out, ["5|a b|dflt|3"], "variables and ${U:-w} ${#M}")
    out = lw.run(mon, proc, "false && printf 'no\\n' || printf 'yes %s\\n' $?", "yes ", 60)
    need(out, ["yes 1"], "false && ... || ... with $?")
    refuse(out, ["no\n"], "false && ... || ...")
    out = lw.run(mon, proc, "unset N; printf '[%s]\\n' \"${N:-gone}\"; true && printf 'T\\n'", "T", 60)
    in_order(out, ["[gone]", "T"], "unset, ; and true &&")
    # Lot 157: POSIX tools (shell_posix.c), also in pipelines
    out = lw.run(mon, proc, "printf 'hi' | basenc --base32hex", "D1KG", 60)
    need(out, ["D1KG===="], "basenc --base32hex in a pipeline")
    out = lw.run(mon, proc, "cat /x157/t.txt | sum", "     1", 60)
    need(out, ["     1"], "sum in a pipeline")
    out = lw.run(mon, proc, "printf 'Hi!' | hexdump -C", "00000003", 60)
    need(out, ["00000000  48 69 21", "|Hi!|"], "hexdump -C")
    out = lw.run(mon, proc, "yes ok | head -n 2 | pipeupper", "pipeupper", 60)
    need(out, ["OK\nOK\npipeupper 6 bytes"], "yes | head | ELF (no status line inside a pipeline)")
    # Lot 157: POSIX grep, sort, head, tail and wc (shell_lines.c)
    out = lw.run(mon, proc, "printf 'b 2\\na 10\\nc 1\\n' | sort -k2 -n | head -n 2", "a 10", 60)
    in_order(out, ["c 1", "b 2"], "sort -k2 -n | head")
    refuse(out, ["head ok"], "head in a pipeline")
    out = lw.run(mon, proc, "printf 'Ab\\nab\\ncd\\n' | grep -i -n -c ab", "2", 60)
    need(out, ["\n2\n"], "grep -i -c")
    out = lw.run(mon, proc, "printf 'x1 y22\\n' | grep -o -E [0-9]+ | wc -l", "2", 60)
    need(out, ["\n2\n"], "grep -o -E | wc -l")
    out = lw.run(mon, proc, "seq 1 500 | tail -n 1", "500", 60)
    need(out, ["\n500\n"], "tail of 500 lines (historical bound was 32)")
    out = lw.run(mon, proc, "printf 'hello world' | dd bs=4 skip=1 count=2 conv=ucase", "records out", 60)
    need(out, ["O WORLD", "1+1 records in"], "dd skip count conv=ucase")
    out = lw.run(mon, proc, "printf 'a b c d e f\\n' | fmt -w 6", "e f", 60)
    in_order(out, ["a b c", "d e f"], "fmt -w")
    out = lw.run(mon, proc, "shuf -i 1-3 --seed 4 | sort", "2\n3\n", 60)
    need(out, ["\n1\n2\n3\n"], "shuf -i | sort (whole lines: the typed line also holds 1 and 3)")
    # Lot 157: ed, csplit, pr and patch (shell_edit.c)
    lw.run(mon, proc, "mkdir /x157", "", 20)
    lw.run(mon, proc, "write /x157/e.txt Alpha 10", "", 20)
    lw.run(mon, proc, "append /x157/e.txt Beta 20", "", 20)
    lw.run(mon, proc, "append /x157/e.txt Gamma 30", "", 20)
    out = lw.run(mon, proc, "printf '2d\\nw\\nq\\n' | ed /x157/e.txt", "18", 60)
    need(out, ["\n26\n18\n"], "printf | ed FILE (2d, w)")
    out = lw.run(mon, proc, "pr -t -n /x157/e.txt", "Gamma 30", 60)
    need(out, ["    1\tAlpha 10\n    2\tGamma 30\n"], "pr -t -n")
    out = lw.run(mon, proc, "csplit -f /x157/p /x157/e.txt /Gamma/", "\n9\n9\n", 60)
    out = lw.run(mon, proc, "cat /x157/p01", "Gamma", 60)
    need(out, ["Gamma 30"], "csplit piece")
    out = lw.run(mon, proc, "printf '%s\\n' '--- e.txt' '+++ e.txt' '@@ -1,2 +1,2 @@' '-Alpha 10' '+ALPHA 10' ' Gamma 30' | patch /x157/e.txt",
                 "patching file", 60)
    out = lw.run(mon, proc, "cat /x157/e.txt", "Gamma 30", 60)
    need(out, ["ALPHA 10\nGamma 30"], "cmd | patch FILE")
    with open(os.environ["OSUI_GUI_LOG"], errors="replace") as fh:
        log = fh.read()
    if "[EXEC] starting child" not in log:
        raise RuntimeError("serial log shows no spawned child")
    say("spawned ELF readers in pipelines and awk, paste/fold/nl/uniq/tac in %.1fs" % (time.monotonic() - t0))


def boot():
    proc, mon, qmp = l88.boot(4, 0)
    try:
        g.wait_for(proc, "net-driver stack ring3 ready", g.CMD_TIMEOUT)
        time.sleep(0.5)
        step_shell(mon, proc)
    finally:
        l88.stop(proc, mon, qmp)
        l88.keep_log("qemu-lot157-serial-1x.log")


def main():
    os.makedirs(g.LOG_DIR, exist_ok=True)
    t0 = time.monotonic()
    boot()
    say("lot157 qemu ok in %.1fs" % (time.monotonic() - t0))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print("[lot157] FAIL: %s" % exc, flush=True)
        sys.exit(1)
