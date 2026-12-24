# SPDX-License-Identifier: GPL-2.0-or-later
"""Hours of use in minutes: do the shell and the compositor grow? Not part of tools/test.
   . tools/env.sh; in_devroot python3 tests/soak.py [MINUTES]"""
import glob, os, sys, time
from pdf import make_pdf
from shellenv import ShellSession
from test_shell import RED, Speaker, controls, make_song, ready

APPS = ("clock", "notes", "calendar", "sketch", "viewer", "music", "reader")


def pids():
    names = {}
    for path in glob.glob("/proc/[0-9]*/cmdline"):
        try:
            with open(path) as f:
                names[os.path.basename(f.read().split("\0")[0])] = int(path.split("/")[2])
        except OSError:
            pass
    return {n: names[n] for n in ("elios-shell", "elios-compositor")}


def size(pid):
    with open(f"/proc/{pid}/smaps_rollup") as f:
        kb = next(int(l.split()[1]) for l in f if l.startswith("Pss_Anon"))
    return kb, len(os.listdir(f"/proc/{pid}/fd")), len(os.listdir(f"/proc/{pid}/task"))


def cycle(s, n):
    s.tap(512, 702); s.wait(lambda: s.active, "settings"); s.pump(0.3)
    for y in (170, 282, 338, 506, 114):  # pages with lists, sliders and icons
        s.tap(120, y); s.pump(0.12)
    s.swipe(500, 766, 500, 450); s.pump(0.2)
    s.tap(428, 702); s.wait(lambda: s.active, "files"); s.pump(0.3)
    s.notify("Soak", f"Note {n}", "Some text that is as long as a usual message.")
    s.pump(0.2)
    s.swipe(500, 766, 500, 450); s.pump(0.2)
    controls(s); s.tap(118, 600); s.pump(0.3)
    s.swipe(100, 1, 100, 300); s.pump(0.3); s.swipe(500, 766, 500, 450); s.pump(0.2)  # notifications
    if n % 5 == 0:
        s.tilt(0, 1000 if n % 2 else -1000); s.pump(0.3); s.tilt(-1000, 0); s.pump(0.3)
    name = f"elios-{APPS[n % len(APPS)]}"
    s.start(name, *{"elios-music": [f"{s.home}/Music/a.mp3"], "elios-reader": [f"{s.home}/Documents/a.pdf"]}.get(name, [])); s.pump(0.6)
    controls(s); s.tap(118, 600); s.pump(0.3)  # with what plays in it, if it is Music's turn
    for app in list(s.apps):
        s.ok(f"close {app['id']}")
    s.wait(lambda: not s.apps, "the apps to end"); s.pump(0.1)


minutes = float(sys.argv[1]) if len(sys.argv) > 1 else 5
with ShellSession() as s:
    Speaker(s); make_song(f"{s.home}/Music/a.mp3", 500, 60); make_pdf(f"{s.home}/Documents/a.pdf", [("One", ["text"] * 20, RED)] * 5)
    ready(s)
    p, end, n, rows = pids(), time.time() + minutes * 60, 0, []
    while time.time() < end:
        cycle(s, n)
        if n % 10 == 0:
            rows.append((n, *size(p["elios-shell"]), *size(p["elios-compositor"])))
            print("round %4d   shell %6d kB %3d files %2d threads   compositor %6d kB %3d files %2d threads" % rows[-1], flush=True)
        n += 1
    assert pids() == p, "something was restarted"
    # The first quarter is caches filling.
    a, b = rows[len(rows) // 4], rows[-1]
    print("per 100 rounds: shell %+.0f kB %+.1f files, compositor %+.0f kB %+.1f files" % tuple((b[i] - a[i]) * 100 / (b[0] - a[0]) for i in (1, 2, 4, 5)))
