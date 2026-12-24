# SPDX-License-Identifier: GPL-2.0-or-later
"""Drawing cost and memory on this PC, on a panel like the iPad's (1536 x 2048), upright and turned.

The numbers are this PC's: only the ratios say something about the iPad. python3 tests/bench.py
"""
import os, sys, time
from shellenv import ShellSession


def cpu(pid):
    f = open(f"/proc/{pid}/stat").read().rsplit(")", 1)[1].split()
    return (int(f[11]) + int(f[12])) / os.sysconf("SC_CLK_TCK")


def pss(pid):
    return sum(int(l.split()[1]) for l in open(f"/proc/{pid}/smaps_rollup") if l.startswith("Pss:")) / 1024


def measure(turn):
    with ShellSession(rotation=turn) as s:
        s.pump(2)
        for i in range(200):
            open(f"{s.home}/file-{i:03}.txt", "w").write("x")
        app = s.start("elios-files"); s.pump(1.5)
        w, h = (768, 1024) if turn == "normal" else (1024, 768)
        shell = next(int(p) for p in os.listdir("/proc") if p.isdigit() and os.path.exists(f"/proc/{p}/comm")
                     and open(f"/proc/{p}/comm").read() == "elios-shell\n" and str(s.proc.pid) == open(f"/proc/{p}/stat").read().rsplit(")", 1)[1].split()[1])
        for name, act in (("scroll a list", lambda: s.swipe(w / 2, h * .8, w / 2, h * .25, seconds=1.0, steps=60)),
                          ("turn overview", lambda: s.swipe(w * .7, h / 2, w * .3, h / 2, seconds=1.0, steps=60))):
            if name == "turn overview":
                s.start("elios-calculator"); s.pump(1)
                s.swipe(w / 2, h - 2, w / 2, h * .6, hold=.45); s.pump(1)
            s.stats(); c0, a0, l0, t = cpu(s.proc.pid), cpu(app["pid"]), cpu(shell), time.time()
            act(); s.pump(1)
            r = s.stats(); n = max(1, r["frames"])
            print(f"{turn:7} {name:14} {n:4} frames  compose {r['ms'] / n:5.2f} ms (max {r['max_ms']:5.2f})  "
                  f"cpu: compositor {(cpu(s.proc.pid) - c0) * 1e3 / n:5.2f}, app {(cpu(app['pid']) - a0) * 1e3 / n:5.2f}, shell {(cpu(shell) - l0) * 1e3 / n:5.2f} ms/frame", flush=True)
        print(f"{turn:7} memory (PSS): compositor {pss(s.proc.pid):.0f} MB, shell {pss(shell):.0f} MB, files {pss(app['pid']):.0f} MB", flush=True)


for turn in sys.argv[1:] or ("normal", "90"):
    measure(turn)
