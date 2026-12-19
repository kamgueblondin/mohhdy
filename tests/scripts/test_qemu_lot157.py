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
import re
import subprocess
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

SRV_LOG = os.path.join(g.LOG_DIR, "lot157-web-server.log")
ROOT = g.ROOT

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
    # Lot 157: the full argv of a spawned Ring 3 ELF (kernel/exec_args.c,
    # start.s): every argument, a quoted one kept whole, in a pipeline too
    out = lw.run(mon, proc, "argecho one 'two words' three", "argecho end", 60)
    need(out, ["argecho argc 4", "argv[0]=<argecho>", "argv[1]=<one>", "argv[2]=<two words>",
               "argv[3]=<three>", "argecho end null"], "argv of a spawned program")
    # the serial log also shows the child's own lines before the capture,
    # so the reversed stage output is read through nl (its tab numbering)
    out = lw.run(mon, proc, "argecho alpha beta | tac | nl", "5\targecho argc 3", 90)
    need(out, ["1\targecho end null", "2\targv[2]=<beta>", "3\targv[1]=<alpha>", "4\targv[0]=<argecho>",
               "5\targecho argc 3"], "argv of a spawned pipeline stage, reversed by tac")
    # the spawn builtin hands its words to the program too (background child)
    out = lw.run(mon, proc, "spawn argecho red green blue", "argecho end", 60)
    need(out, ["spawn ok pid", "argecho argc 4", "argv[1]=<red>", "argv[2]=<green>", "argv[3]=<blue>",
               "argecho end null"], "argv of a program started by spawn")
    out = lw.run(mon, proc, "argecho", "argecho end", 60)
    need(out, ["argecho argc 1", "argv[0]=<argecho>", "argecho end null"], "argv with no arguments")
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


def server_log():
    try:
        with open(SRV_LOG, errors="replace") as fh:
            return fh.read()
    except OSError:
        return ""


def step_prompt_url(mon, proc, u):
    """Lot 157: a URL with a query typed at the prompt is a command, not a
    question for the assistant (shell_util.c shell_is_question)."""
    out = lw.run(mon, proc, "web-open %s/lot157/about.html?from=prompt" % u, "osui web page sections", 120,
                 fail=["error=", "AI (instruction)", "[AI] start"])
    refuse(out, ["ai_assistant", "[AI] start"], "a URL with ? at the prompt")
    out = lw.run(mon, proc, "web-read", "about page157", 60)
    need(out, ["about page157"], "the page of the URL typed with a query")
    say("a URL with a query at the prompt opens the page (no assistant)")


def step_browser(mon, proc, u, tag):
    """Lot 157: a search through the local engine of lot67_web_server.py:
    the search page, typing into the box, the GET and POST forms, the
    results, web-links, a click on a result (web-follow, the GUI click
    path) and web-back."""
    lw.run(mon, proc, "web-open %s/lot157/search.html" % u, "osui web page sections", 120, fail=["error="])
    out = lw.run(mon, proc, "web-forms", "osui web forms", 30)
    need(out, ["/lot157/results", "field 0 form 0 text name=q", "POST"], "web-forms of the search page")
    lw.run(mon, proc, "web-input 0 mohhdy os", "osui web input", 30)
    lw.run(mon, proc, "web-submit 0", "osui web form submit", 120, fail=["form error"])
    out = lw.run(mon, proc, "web-read", "snippet 3", 60)
    need(out, ["results157 for [mohhdy os] via GET", "result2 mohhdy os"], "results page (%s)" % tag)
    out = lw.run(mon, proc, "web-links", "osui web links", 30)
    m = re.search(r"link (\d+) result2[^\n]*-> (\S+)", out)
    if not m:
        raise RuntimeError("web-links has no result2 link (%s):\n%s" % (tag, out[-1500:]))
    if "/lot157/r/2?q=mohhdy+os" not in m.group(2):
        raise RuntimeError("result2 link href %r (%s)" % (m.group(2), tag))
    lw.run(mon, proc, "web-follow %s" % m.group(1), "osui web", 120, fail=["error="])
    out = lw.run(mon, proc, "web-read", "page157", 60)
    need(out, ["page157 number 2 for [mohhdy os]"], "followed result page (%s)" % tag)
    out = lw.run(mon, proc, "web-back", "web-history", 120)
    need(out, ["web-history http", "/lot157/results"], "web-back (%s)" % tag)
    out = lw.run(mon, proc, "web-read", "snippet 3", 60)
    need(out, ["results157 for [mohhdy os]"], "web-back to the results (%s)" % tag)
    lw.run(mon, proc, "web-open %s/lot157/search.html" % u, "osui web page sections", 120, fail=["error="])
    pq = "post one" if tag == "1x" else "post two"   # one query per boot (the boots run together)
    lw.run(mon, proc, "web-input 2 %s" % pq, "osui web input", 30)
    lw.run(mon, proc, "web-submit 2", "osui web form submit", 120, fail=["form error"])
    out = lw.run(mon, proc, "web-read", "snippet 3", 60)
    need(out, ["results157 for [%s] via POST" % pq], "POST form results (%s)" % tag)
    # Lot 157: the POST answer has the DuckDuckGo Lite shape (big form,
    # results in table rows): its links, a click on one, back to the kept
    # POST answer (not fetched again) and forward
    out = lw.run(mon, proc, "web-links", "osui web links", 30, fail=["render error"])
    m = re.search(r"link (\d+) result1 %s[^\n]*-> (\S+)" % pq, out)
    if not m or "/lot157/r/1?q=%s" % pq.replace(" ", "+") not in m.group(2):
        raise RuntimeError("web-links of the POST table results (%s):\n%s" % (tag, out[-1500:]))
    if "result3 %s" % pq not in out:
        raise RuntimeError("table links after the first (%s):\n%s" % (tag, out[-1500:]))
    lw.run(mon, proc, "web-follow %s" % m.group(1), "osui web", 120, fail=["error="])
    out = lw.run(mon, proc, "web-read", "page157", 60)
    need(out, ["page157 number 1 for [%s]" % pq], "result of the POST table (%s)" % tag)
    out = lw.run(mon, proc, "web-back", "web-history", 120)
    need(out, ["osui web form result kept", "web-history http", "/lot157/results"], "web-back to a POST answer (%s)" % tag)
    out = lw.run(mon, proc, "web-links", "osui web links", 30)
    need(out, ["result1 %s" % pq, "result2 %s" % pq], "links of the kept POST answer (%s)" % tag)
    out = lw.run(mon, proc, "web-read", "snippet 3", 60)
    need(out, ["results157 for [%s] via POST" % pq], "web-read of the kept POST answer (%s)" % tag)
    out = lw.run(mon, proc, "web-forward", "web-history", 120)
    need(out, ["web-history http", "/lot157/r/1"], "web-forward after the POST answer (%s)" % tag)
    log = server_log()
    need(log, ["LOT157 GET /lot157/results q=mohhdy os", "LOT157 GET /lot157/r/2 q=mohhdy os",
               "LOT157 POST /lot157/results q=%s" % pq, "LOT157 GET /lot157/r/1 q=%s" % pq], "server log (%s)" % tag)
    if log.count("LOT157 POST /lot157/results q=%s" % pq) != 1:
        raise RuntimeError("the POST form was sent again by web-back (%s)" % tag)
    say("browser at %s: search page, typed query, GET and POST forms, results, web-links, "
        "web-follow (GUI click path) and web-back against the local engine" % tag)

def boot_1x(hp):
    u = "http://10.0.2.2:%d" % hp
    proc, mon, qmp = l88.boot(4, hp)
    try:
        g.wait_for(proc, "net-driver stack ring3 ready", g.CMD_TIMEOUT)
        time.sleep(0.5)
        step_shell(mon, proc)
        step_prompt_url(mon, proc, u)
        step_browser(mon, proc, u, "1x")
    finally:
        l88.stop(proc, mon, qmp)
        l88.keep_log("qemu-lot157-serial-1x.log")


def boot_2x(hp):
    """the same browser steps with the shared chrome at 2x (its own QEMU,
    serial log, sockets and overlay disk: it runs beside boot_1x)"""
    u = "http://10.0.2.2:%d" % hp
    proc, mon, qmp = l88.boot(8, hp)
    try:
        g.wait_for(proc, "net-driver stack ring3 ready", g.CMD_TIMEOUT)
        time.sleep(0.5)
        step_browser(mon, proc, u, "2x")
    finally:
        l88.stop(proc, mon, qmp)
        l88.keep_log("qemu-lot157-serial-2x.log")


def start_2x(hp):
    """Lot 157: the 2x boot in a child process with its own files, so the
    two boots overlap (the job used to run them one after the other)."""
    env = dict(os.environ)
    env["OSUI_GUI_LOG"] = os.path.join(LOGS, "qemu-lot157-serial-b.log")
    env["OSUI_GUI_ERR"] = os.path.join(LOGS, "qemu-lot157-stderr-b.log")
    env["OSUI_GUI_MON_SOCK"] = "/tmp/mohhdy-lot157-mon-b-%d.sock" % os.getpid()
    env["OSUI_GUI_QMP_SOCK"] = "/tmp/mohhdy-lot157-qmp-b-%d.sock" % os.getpid()
    env["OVERLAY_DISK"] = os.path.join(LOGS, "qemu-lot157-overlay-b.img")
    return subprocess.Popen([sys.executable, os.path.abspath(__file__), "--boot-2x", str(hp)], env=env)


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--boot-2x":
        t0 = time.monotonic()
        boot_2x(int(sys.argv[2]))
        say("2x boot ok in %.1fs" % (time.monotonic() - t0))
        return 0
    if not os.path.isfile(os.path.join(lw.PKI, "test_ca.pem")):
        subprocess.run([sys.executable, os.path.join(ROOT, "scripts", "lot67_gen_pki.py"), lw.PKI], check=True)
    os.makedirs(g.LOG_DIR, exist_ok=True)
    hp = 31000 + os.getpid() % 9000
    srv_log = open(SRV_LOG, "w")
    srv = subprocess.Popen([sys.executable, os.path.join(ROOT, "scripts", "lot67_web_server.py"), lw.PKI,
                            str(hp), str(hp + 1)], stdout=srv_log, stderr=subprocess.STDOUT)
    t0 = time.monotonic()
    child = None
    try:
        time.sleep(1.0)
        child = start_2x(hp)
        boot_1x(hp)
        rc = child.wait(timeout=900)
        child = None
        if rc != 0:
            raise RuntimeError("the 2x boot failed (rc %d), see test_logs/qemu-lot157-serial-2x.log" % rc)
    finally:
        if child is not None and child.poll() is None:
            child.terminate()
            child.wait()
        srv.terminate()
        srv.wait()
        srv_log.close()
    say("lot157 qemu ok in %.1fs" % (time.monotonic() - t0))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print("[lot157] FAIL: %s" % exc, flush=True)
        sys.exit(1)
