# SPDX-License-Identifier: GPL-2.0-or-later
"""The compositor on its own, with real apps (foot) and no shell."""
import os, signal, socket, subprocess, sys, time
from harness import Session, pixel, run_all

RED = ["-o", "colors-dark.background=ff0000", "-o", "colors-dark.foreground=ffffff"]


def foot(s, name, *args, sh="sleep 100", **env):
    return s.launch(name, "foot", "-c", "/dev/null", "--app-id", name, *args, "sh", "-c", sh, **env)


def test_apps_fill_the_screen_and_switch():
    with Session() as s:
        assert s.apps == [] and s.active == 0
        a = foot(s, "one", *RED)
        s.pump(0.5)
        shot = s.shot()
        assert shot[:2] == (2048, 1536)
        for x, y in ((2, 2), (2045, 2), (2, 1533), (2045, 1533)):
            assert pixel(shot, x, y) == (255, 0, 0), (x, y, pixel(shot, x, y))
        b = foot(s, "two")
        assert s.active == b["id"] and [x["app_id"] for x in s.apps] == ["two", "one"]
        s.ok(f"show {a['id']}")
        s.wait(lambda: s.active == a["id"] and s.apps[0]["id"] == a["id"], "the first app", 3)
        s.ok("home")
        s.wait(lambda: s.active == 0 and len(s.apps) == 2, "the home screen", 3)
        s.pump(0.2)
        assert pixel(s.shot(), 1000, 700) != (255, 0, 0)
        s.ok(f"close {a['id']}")
        s.wait(lambda: len(s.apps) == 1, "app to close")


def test_two_apps_at_once():
    with Session() as s:
        green, yellow = (["-o", f"colors-dark.background={c}"] for c in ("00ff00", "ffff00"))
        a, b = foot(s, "one", *RED, sh="read x; printf '\\033]11;#0000ff\\007'; sleep 100"), foot(s, "two", *green)
        beside = lambda: s.beside
        at = lambda x, y: (lambda p: "red" if p == (255, 0, 0) else "green" if p == (0, 255, 0) else "gap" if p == (1, 2, 3) else "line" if p == (4, 5, 6) else p)(pixel(s.shot(), 2 * x, 2 * y))
        s.ok("divider 010203 040506"); s.ok(f"show {a['id']}"); s.ok(f"beside {b['id']}"); s.pump(0.6)
        assert s.active == b["id"] and beside() == a["id"]
        row = [at(x, 300) for x in (2, 500, 508, 516, 522, 1021)]; assert row == ["red", "red", "gap", "gap", "green", "green"], row
        assert at(512, 384) == "line"
        # The keyboard goes to the app that is touched; both stay.
        s.tap(200, 300); assert s.active == a["id"] and beside() == b["id"]; s.run("wtype", "x", "-k", "Return")
        s.wait(lambda: at(200, 700) == (0, 0, 255), "what was typed to reach the left one"); assert at(800, 700) == "green"
        # The divider follows the finger; the apps follow when it lets go.
        s.send("touch down 1 512 200"); [s.send(f"touch move 1 {x} 200") for x in range(520, 661, 20)]; s.pump(0.3)
        assert at(660, 300) == "gap" and at(700, 300) == "green" and at(560, 300) == "green", [at(x, 300) for x in (560, 660, 700)]
        s.send("touch up 1"); s.pump(0.6); assert at(620, 300) == (0, 0, 255) and at(633, 300) == "gap" and at(650, 300) == "green"
        # Back is for the app at whose edge the finger comes in.
        s.swipe(1021, 400, 800, 400); s.pump(0.2); assert s.active == b["id"]; s.swipe(2, 400, 220, 400); s.pump(0.2); assert s.active == a["id"] and beside() == b["id"]
        # Away and back, both together; upright they lie on top of each other.
        s.ok("home"); s.pump(0.3); assert s.active == 0 and beside() == 0 and at(800, 300) != "green"
        s.ok(f"show {b['id']}"); s.pump(0.5); assert beside() == a["id"] and at(100, 300) == (0, 0, 255) and at(800, 300) == "green"
        s.ok("rotate 90"); s.pump(0.8); assert at(384, 300) == (0, 0, 255) and at(384, 900) == "green", (at(384, 300), at(384, 900))
        s.ok("rotate normal"); s.pump(0.8)
        # A third one covers both. They are still a pair afterwards.
        c = foot(s, "three", *yellow); s.pump(0.4)
        assert beside() == 0 and at(100, 300) == (255, 255, 0) and at(900, 300) == (255, 255, 0)
        s.ok(f"close {c['id']}"); s.wait(lambda: len(s.apps) == 2, "the third to close"); s.ok(f"show {a['id']}"); s.pump(0.4); assert at(800, 300) == "green"
        # Pushed off to the right: the left one has it all.
        s.send("touch down 1 634 200"); [s.send(f"touch move 1 {x} 200") for x in range(640, 1000, 30)]; s.send("touch up 1"); s.pump(0.6)
        assert s.active == a["id"] and beside() == 0 and at(1000, 300) == (0, 0, 255) and len(s.apps) == 2
        # One closes: the other fills the screen. In the background, too.
        s.ok(f"beside {b['id']}"); s.pump(0.4); assert at(800, 300) == "green"
        os.kill(a["pid"], 9); s.wait(lambda: len(s.apps) == 1, "it to be gone"); s.pump(0.5); assert s.active == b["id"] and beside() == 0 and at(100, 300) == "green"
        s.fails(f"beside {b['id']}"); s.fails("beside 99")
        d = foot(s, "four", *RED); s.ok(f"beside {b['id']}"); s.ok("home"); os.kill(d["pid"], 9); s.wait(lambda: len(s.apps) == 1, "it to be gone")
        s.ok(f"show {b['id']}"); s.pump(0.4); assert at(100, 300) == "green" and at(900, 300) == "green"


def test_thumbnails():
    with Session() as s:
        a = foot(s, "one", *RED)
        s.pump(0.5); s.ok("home"); s.wait(lambda: s.apps[0]["thumbnail"], "a picture", 3)
        path = s.apps[0]["thumbnail"]
        data = open(path, "rb").read()
        assert data.startswith(b"P6\n512 384\n255\n") and data[-3:] == b"\xff\0\0", data[:20]
        s.ok(f"show {a['id']}"); s.pump(0.2); s.ok("home")
        s.wait(lambda: s.apps[0]["thumbnail"] != path and not os.path.exists(path), "a new picture in place of the old", 3)
        path = s.apps[0]["thumbnail"]
        s.ok(f"close {a['id']}"); s.wait(lambda: not s.apps, "close")
        assert not os.path.exists(path)


def test_an_app_follows_the_finger_off_the_screen():
    with Session() as s:
        a = foot(s, "one", *RED); s.pump(0.3)
        red = lambda: [pixel(shot, 1000, y) == (255, 0, 0) for shot in [s.shot()] for y in (100, 700, 1100, 1500)]
        def drag(y0, y1, ms=20):
            s.send(f"touch down 5 512 {y0}"); steps = range(y0, y1, -10 if y1 < y0 else 10)
            for y in steps: s.send(f"touch move 5 512 {y}"); s.pump(ms / 1000)
        assert red() == [True] * 4
        drag(766, 566); assert red() == [True, True, True, False] and s.active == a["id"], "it isn't lifted"
        # Back down: it stays.
        for y in range(566, 760, 20): s.send(f"touch move 5 512 {y}"); s.pump(0.01)
        s.send("touch up 5"); s.pump(0.5); assert red() == [True] * 4 and s.active == a["id"]
        # Let go: the home screen counts at once, and the app goes the rest of the way.
        drag(766, 566); s.stats(); s.send("touch up 5"); s.wait(lambda: s.active == 0, "home", 1); s.pump(0.5)
        assert red() == [False] * 4; frames = s.stats()["frames"]; assert frames >= 5, f"only {frames} pictures on the way"
        # Shown again in the middle of it, it is where it belongs.
        s.ok(f"show {a['id']}"); s.pump(0.2); drag(766, 566); s.send("touch up 5"); s.pump(0.05); s.ok(f"show {a['id']}"); s.pump(0.5)
        assert red() == [True] * 4 and s.active == a["id"]
        # A short flick, and one that is felt only above the edge.
        s.swipe(512, 748, 512, 712, seconds=0.06); s.wait(lambda: s.active == 0, "home by a flick", 1); s.pump(0.4)
        # A rest opens the overview, with the app in its place behind it.
        s.ok(f"show {a['id']}"); s.pump(0.2); s.events.clear(); drag(766, 566); s.wait(lambda: ("action", "overview") in s.events, "the overview", 2)
        s.pump(0.4); assert red() == [True] * 4; s.send("touch up 5"); s.pump(0.3); assert s.active == a["id"]
        # It ends while it is held.
        drag(766, 566); s.ok(f"close {a['id']}"); s.wait(lambda: not s.apps, "close"); s.send("touch up 5"); b = foot(s, "two", *RED); s.pump(0.3); assert red() == [True] * 4


def test_gestures():
    with Session() as s:
        a = foot(s, "one"); s.pump(0.2)
        s.swipe(500, 766, 500, 500)
        assert s.active == 0 and ("action", "home") in s.events
        s.ok(f"show {a['id']}"); s.events.clear()
        s.swipe(500, 766, 500, 500, hold=0.45)
        assert ("action", "overview") in s.events and ("action", "home") not in s.events, s.events
        assert os.path.exists(s.apps[0]["thumbnail"]) and s.active == a["id"]
        s.swipe(100, 1, 100, 300); s.swipe(900, 1, 900, 300)
        assert ("action", "notifications") in s.events and ("action", "control-center") in s.events
        s.ok("gesture bottom none"); s.ok("gesture bottom-hold none"); s.events.clear()
        s.swipe(500, 766, 500, 500)
        assert s.active == a["id"] and s.events == []


def test_a_busy_moment_makes_no_hold():
    """The compositor is stopped in mid-swipe. What the finger did meanwhile counts before the clock does."""
    with Session() as s:
        a = foot(s, "one"); s.pump(0.2)
        def held_up(first, rest):
            s.events.clear()
            for line in first: s.send(f"touch {line}")
            s.pump(0.03); s.proc.send_signal(signal.SIGSTOP)
            for line in rest: s.send(f"touch {line}")
            time.sleep(0.6); s.proc.send_signal(signal.SIGCONT); s.pump(0.3)
        for start in 660, 764:  # well on its way, and still at the edge
            s.ok(f"show {a['id']}")
            held_up(["down 1 500 766", f"move 1 500 {start}"], ["move 1 500 600", "move 1 500 500", "up 1"])
            assert s.active == 0 and ("action", "home") in s.events and ("action", "overview") not in s.events, (start, s.events)


def test_back_sends_a_key_to_the_app():
    with Session() as s:
        out = f"{s.dir}/keys"
        # foot has no use for the Back key itself, so bind it to text and see the text arrive.
        foot(s, "one", "-o", "text-bindings.\\x42=XF86Back", sh=f"stty raw; dd bs=1 count=1 of={out} 2>/dev/null; sleep 9")
        s.pump(0.3)
        s.swipe(1, 400, 200, 400)
        s.wait(lambda: os.path.exists(out) and open(out).read() == "B", "Back key")


def test_blank_swallows_the_waking_touch():
    with Session() as s:
        foot(s, "one", *RED); s.pump(0.4)
        s.ok("blank on"); s.pump(0.2)
        assert pixel(s.shot(), 1000, 700) == (0, 0, 0)
        s.events.clear()
        s.swipe(500, 766, 500, 400)
        assert ("wake", None) in s.events and ("action", "home") not in s.events, s.events
        assert s.active != 0
        s.pump(0.2)
        assert pixel(s.shot(), 1000, 700) == (255, 0, 0)


def test_idle():
    with Session() as s:
        s.ok("idle 1"); s.wait(lambda: ("idle", None) in s.events, "idle", 3)
        s.events.clear(); s.tap(500, 300); s.pump(0.6)
        assert ("idle", None) not in s.events
        s.wait(lambda: ("idle", None) in s.events, "idle again", 3)
        s.ok("idle 0"); s.tap(500, 300); s.events.clear(); s.pump(1.3)
        assert s.events == []


def test_kept_awake():
    import socket
    window = [sys.executable, f"{os.path.dirname(os.path.abspath(__file__))}/awake_window.py"]
    with Session() as s:
        s.ok("idle 1"); a = s.launch("awake", *window); s.events.clear(); s.pump(2.5)
        assert ("idle", None) not in s.events
        s.ok("home"); s.wait(lambda: ("idle", None) in s.events, "idle behind the home screen", 3)
        c = socket.socket(socket.AF_UNIX); c.connect(s.env["ELIOS_SOCKET"]); c.sendall(b"awake on\n")
        s.tap(500, 300); s.events.clear(); s.pump(2.5)
        assert ("idle", None) not in s.events
        c.close(); s.wait(lambda: ("idle", None) in s.events, "idle after the client has gone", 3)


def test_rotation():
    with Session(size="1536x2048") as s:  # the panel is portrait
        foot(s, "one", *RED); s.pump(0.4)
        assert s.shot()[:2] == (1536, 2048)
        s.ok("rotate 90"); s.pump(0.5)
        shot = s.shot()
        assert shot[:2] == (2048, 1536) and pixel(shot, 2045, 1533) == (255, 0, 0)
        s.swipe(900, 766, 900, 500)  # the bottom edge moved with it
        assert s.active == 0
        s.fails("rotate 45")


def test_typing_follows_text_fields():
    with Session() as s:
        foot(s, "one")
        s.wait(lambda: ("typing", "on") in s.events, "typing on")
        s.events.clear(); s.ok("home")
        assert ("typing", "off") in s.events, s.events


def test_background_apps_die_first():
    with Session() as s:
        a, b = foot(s, "one"), foot(s, "two")
        score = lambda x: int(open(f"/proc/{x['pid']}/oom_score_adj").read())
        assert score(a) == 800 and score(b) == 200, (score(a), score(b))
        s.ok(f"show {a['id']}")
        assert score(a) == 200 and score(b) == 800


def test_bad_clients_do_no_harm():
    import socket
    with Session() as s:
        for line in ("nonsense", "show 99", "close x", "gesture left sideways", "idle -4", "blank maybe",
                     "touch down", "touch sideways 1 2 3", "kill 0", "rotate", "unlock", "lock", "key", "touch", "gesture", "action"):
            s.fails(line)
        s.ok("home"); s.ok("")
        c = socket.socket(socket.AF_UNIX); c.connect(s.env["ELIOS_SOCKET"]); c.sendall(b"x" * 5000)
        s.pump(0.1); s.ok("home")
        # A client that never reads must not stop the screen.
        d = socket.socket(socket.AF_UNIX); d.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1); d.connect(s.env["ELIOS_SOCKET"])
        for _ in range(3000):
            s.send("action control-center"); s.pump(0)
        s.pump(0.2); s.ok("home")
        assert oct(os.stat(s.env["ELIOS_SOCKET"]).st_mode)[-3:] == "600"
        # A blanker that dies gives the screen back.
        e = socket.socket(socket.AF_UNIX); e.connect(s.env["ELIOS_SOCKET"]); e.sendall(b"blank on\n"); s.pump(0.2)
        assert pixel(s.shot(), 9, 9) == (0, 0, 0)
        e.close(); s.pump(0.2)
        assert pixel(s.shot(), 9, 9) != (0, 0, 0)


def test_shell_is_restarted():
    with Session(shell="echo x >> $XDG_RUNTIME_DIR/starts; sleep 0.1") as s:
        s.wait(lambda: os.path.exists(f"{s.dir}/starts") and len(open(f"{s.dir}/starts").read()) >= 6, "three starts")
        s.ok("home")


def locked(s, pin="2468", there=True):
    """A pretend PIN program: right for one PIN, slow enough to be raced."""
    if there:
        open(f"{s}/pin", "w").close()
    return ("--pin-file", f"{s}/pin", "--pin-command", f"read p; sleep 0.2; [ \"$p\" = {pin} ] && exit 0; echo 'wrong\"'; exit 1")


def test_lock_keeps_everything_out():
    import tempfile
    d = tempfile.mkdtemp()
    with Session(options=locked(d, there=False)) as s:
        a = foot(s, "one", *RED, sh=f"stty raw; cat > {d}/typed"); s.pump(0.4)
        s.fails("lock"); s.fails("unlock 2468")  # no PIN is set
        open(f"{d}/pin", "w").close()
        s.send("touch down 7 500 300"); s.pump(0.1)
        s.ok("lock"); assert ("locked", "on") in s.events and ("typing", "off") in s.events, s.events
        s.pump(0.2); assert pixel(s.shot(), 1000, 700) == (0, 0, 0)
        s.send("touch up 7")
        subprocess.run(["wtype", "secret"], env=s.env, timeout=5)
        for name in ("home", "overview", "control-center", "back"):
            s.ok(f"action {name}"); assert s.events == [], (name, s.events)
        s.swipe(500, 766, 500, 400); s.swipe(1, 400, 200, 400); assert s.events == [] and s.active == a["id"], s.events
        # Another app starts, wants the whole screen, and a program draws over everything.
        foot(s, "two", *RED, "--fullscreen"); s.pump(0.4)
        assert pixel(s.shot(), 1000, 700) == (0, 0, 0)
        subprocess.run(["wtype", "secret"], env=s.env, timeout=5); s.pump(0.2)
        assert open(f"{d}/typed").read() == "" and ("typing", "on") not in s.events
        s.ok("rotate 90"); s.pump(0.3); shot = s.shot()
        assert all(pixel(shot, x, y) == (0, 0, 0) for x in (2, 700, shot[0] - 3) for y in (2, 700, shot[1] - 3)); s.ok("rotate normal")
        s.ok("unlock 1111"); s.wait(lambda: ("unlock", "wrong") in s.events, "wrong"); assert pixel(s.shot(), 1000, 700) == (0, 0, 0)
        for bad in ("unlock", "unlock ", "unlock 2468; true", "unlock $(id)", "unlock 24 68", "unlock -1"):
            s.fails(bad)
        s.ok("unlock 2468"); s.fails("unlock 1111")  # one at a time
        s.wait(lambda: ("locked", "off") in s.events, "open"); s.pump(0.3)
        assert pixel(s.shot(), 1000, 700) == (255, 0, 0)
        subprocess.run(["wtype", "x"], env=s.env, timeout=5)


def test_a_cover_is_no_way_around_a_pin():
    import tempfile
    d = tempfile.mkdtemp(); black = lambda s: pixel(s.shot(), 1000, 700) == (0, 0, 0)
    with Session(options=locked(d, there=False)) as s:
        a = foot(s, "one", *RED, sh=f"stty raw; cat > {d}/typed"); s.pump(0.4)
        s.fails("open")  # nothing to open
        # Without a PIN: covered, nothing gets in, and whoever asks may open it.
        s.ok("cover"); assert ("locked", "swipe") in s.events; s.pump(0.2); assert black(s)
        subprocess.run(["wtype", "secret"], env=s.env, timeout=5); s.tap(500, 400); s.swipe(1, 400, 200, 400); s.swipe(900, 1, 900, 300); s.pump(0.2)
        assert open(f"{d}/typed").read() == "" and black(s)
        s.events.clear(); s.ok("open"); s.wait(lambda: ("locked", "off") in s.events, "open", 2); s.pump(0.2); assert not black(s) and s.active == a["id"]
        for hold in (0, 0.5):  # up from the edge, where the compositor takes the finger; it opens, and does not go home as well
            s.ok("cover"); s.events.clear(); s.swipe(500, 766, 500, 400, hold=hold); s.pump(0.5); assert ("locked", "off") in s.events and s.active == a["id"], (hold, s.events)
        s.ok("cover"); s.ok("action home"); s.pump(0.5); assert ("locked", "off") in s.events and s.active == a["id"], s.events  # the home button
        # Pushed up, it shows what is behind it, and still lets nothing in. Whoever locks while it slides away has locked.
        s.ok("cover"); s.events.clear(); s.ok("lift 300"); s.pump(0.2); assert black(s) and pixel(s.shot(), 1000, 1400) != (0, 0, 0); s.tap(500, 700); assert open(f"{d}/typed").read() == "" and s.events == []
        s.ok("lift 0"); s.pump(0.5); assert black(s) and s.events == []
        s.ok("open"); s.ok("cover"); s.pump(0.6); assert s.events == [("locked", "off"), ("locked", "swipe")] and black(s), s.events
        # A PIN that is set while it is pushed up brings it down.
        s.ok("lift 300"); open(f"{d}/pin", "w").close(); s.events.clear(); s.fails("lift 400"); assert ("locked", "on") in s.events; s.fails("lift 300"); s.pump(0.2); assert black(s) and pixel(s.shot(), 1000, 1400) == (0, 0, 0)
        s.ok("unlock 2468"); s.wait(lambda: ("locked", "off") in s.events, "open"); os.unlink(f"{d}/pin")
        # A PIN is set while it is covered: from then on only that opens it.
        s.ok("cover"); open(f"{d}/pin", "w").close(); s.events.clear()
        s.fails("open"); assert ("locked", "on") in s.events; s.fails("open"); s.ok("action home"); s.swipe(500, 766, 500, 400); s.swipe(500, 766, 500, 400, hold=0.5); s.pump(0.1); assert black(s)
        os.unlink(f"{d}/pin"); s.fails("open"); assert black(s), "a missing file must not open what a PIN has locked"
        open(f"{d}/pin", "w").close(); s.ok("unlock 2468"); s.wait(lambda: ("locked", "off") in s.events, "open")
        # With a PIN, "cover" is "lock"; and what is covered becomes locked by either.
        s.events.clear(); s.ok("cover"); assert ("locked", "on") in s.events; s.fails("open"); assert black(s)
        s.ok("unlock 2468"); s.wait(lambda: ("locked", "off") in s.events, "open again")
        os.unlink(f"{d}/pin"); s.ok("cover"); open(f"{d}/pin", "w").close(); s.events.clear(); s.ok("lock"); assert ("locked", "on") in s.events; s.fails("open"); assert black(s)


def test_lock_at_the_start_and_through_a_shell_crash():
    import tempfile
    d = tempfile.mkdtemp()
    with Session(shell="sleep 0.3", options=locked(d)) as s:
        foot(s, "one", *RED); s.pump(1.2)
        assert pixel(s.shot(), 1000, 700) == (0, 0, 0)
        import json, socket
        c = socket.socket(socket.AF_UNIX); c.connect(s.env["ELIOS_SOCKET"]); c.settimeout(2)
        text = b""
        while text.count(b"\n") < 2:
            text += c.recv(4096)
        assert json.loads(text.splitlines()[1]) == {"event": "locked", "value": "on"}  # a new shell is told
        s.ok("blank on"); s.ok("blank off"); s.pump(0.1); assert pixel(s.shot(), 1000, 700) == (0, 0, 0)
        # A program that says it is the lock screen but isn't the shell is not shown.
        fake = s.run("wvkbd-mobintl", "-L", "300"); s.pump(0.8)
        assert pixel(s.shot(), 1000, 1400) == (0, 0, 0)
        s.ok("unlock 2468"); s.wait(lambda: ("locked", "off") in s.events, "open")


def test_guests_are_kept_in():
    with Session() as s:
        a = foot(s, "host", sh=f"stty raw; cat > {s.dir}/typed"); s.pump(0.3)
        door = next(f"{s.dir}/{f}" for f in os.listdir(s.dir) if f.endswith(".guests"))
        assert oct(os.stat(door).st_mode)[-3:] == "600"
        guest = dict(s.env, WAYLAND_DISPLAY=door)
        for tool in (["grim", "-"], ["wtype", "secret"], ["wvkbd-mobintl"], ["wl-paste", "--watch", "true"]):
            r = subprocess.run(["timeout", "2", *tool], env=guest, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            assert r.returncode not in (0, 124, 127), (tool, r)  # refused, not just silent or missing
        s.pump(0.2); assert open(f"{s.dir}/typed").read() == ""
        # What an app needs, works: a window, touch, text.
        s.ok("home"); b = foot(s, "guest", *RED, WAYLAND_DISPLAY=door); s.pump(0.4)
        assert s.active == b["id"] and pixel(s.shot(), 1000, 700) == (255, 0, 0) and b["pid"] == s.children[-1].pid
        s.ok(f"close {b['id']}"); s.wait(lambda: len(s.apps) == 1, "the guest to close")
        assert subprocess.run(["grim", "-"], env=s.env, stdout=subprocess.DEVNULL).returncode == 0


def test_clean_exit():
    with Session() as s:
        foot(s, "one"); s.ok("home")
    assert s.exit == 0, s.exit
    assert not [f for f in s.leftover if f.startswith("elios-")], s.leftover


CODES = {"a": 30, "c": 46, "h": 35, "q": 16, "w": 17, "z": 44, "y": 21, "x": 45, "1": 2, "Tab": 15, "Super": 125, "Shift": 42, "Ctrl": 29, "Alt": 56, "Space": 57,
         "Left": 105, "Comma": 51, "VolumeUp": 115, "Enter": 28}


def press(s, *names):
    """Keys of a real keyboard, all but the last held."""
    for n in names:
        s.send(f"keyboard {CODES[n]} 1")
    for n in reversed(names):
        s.send(f"keyboard {CODES[n]} 0")
    s.pump(0.08)


def typed(s, name="one"):
    """An app that writes down every byte it gets."""
    out = f"{s.dir}/keys-{name}"
    foot(s, name, sh=f"stty raw -echo; cat > {out}")
    s.wait(lambda: os.path.exists(out), "the app"); s.pump(0.3)
    return lambda: open(out).read()


def test_a_real_keyboard():
    with Session() as s:
        got = typed(s); s.ok("keyboard on")
        assert ("keyboard", "on") in s.events
        press(s, "a"); press(s, "Shift", "a"); press(s, "Ctrl", "a"); press(s, "1")
        s.wait(lambda: got() == "aA\x011", f"plain keys, not {got()!r}")
        # The command key is Ctrl to apps, and its own letters never reach them.
        press(s, "Super", "a"); press(s, "Super", "x"); s.wait(lambda: got() == "aA\x011\x01\x18", f"as Ctrl, not {got()!r}")
        s.events.clear(); press(s, "Super", "Space"); press(s, "Super", "Comma"); press(s, "VolumeUp")
        assert [v for e, v in s.events if e == "key"] == ["search", "settings", "volume-up"], s.events
        press(s, "a"); s.wait(lambda: got().endswith("\x18a"), "nothing left over")
        # Another layout: Z and Y change places.
        s.ok("layout de -"); press(s, "z"); s.wait(lambda: got().endswith("y"), "a German keyboard")
        s.ok("layout us dvorak"); press(s, "a"); press(s, "c"); s.wait(lambda: got().endswith("aj"), "Dvorak")
        s.ok("layout us - caps:escape"); s.fails("layout nowhere -"); press(s, "z"); s.wait(lambda: got().endswith("z"), "the last good one")
        # The first key in the dark only makes light.
        s.ok("blank on"); before = got(); press(s, "a"); assert ("wake", None) in s.events; s.pump(0.2); assert got() == before
        press(s, "a"); s.wait(lambda: got() == before + "a", "the second")
        press(s, "Super"); assert s.active == 0, "the command key alone goes home"
        s.events.clear(); press(s, "Shift", "c"); press(s, "a"); press(s, "Ctrl", "a"); press(s, "Enter")
        assert [v for e, v in s.events if e == "text"] == ["C", "a", "\r"], s.events
        s.ok("keyboard off"); assert ("keyboard", "off") in s.events


def test_switching_apps_with_keys():
    with Session() as s:
        ids = {n: foot(s, n)["id"] for n in ("one", "two", "three")}
        name = lambda: next((n for n, i in ids.items() if i == s.active), None)
        s.ok("keyboard on")
        press(s, "Super", "Tab"); assert name() == "two"
        press(s, "Super", "Tab"); assert name() == "three", "the last two, back and forth"
        s.send("keyboard 125 1"); seen = []
        for _ in range(3):
            press(s, "Tab"); seen.append(name())
        s.send("keyboard 125 0"); s.pump(0.1)
        assert seen == ["two", "one", "three"], seen
        assert s.active, "that was not the command key alone"
        press(s, "Alt", "Tab"); assert name() == "one"
        press(s, "Super", "h"); assert s.active == 0
        press(s, "Super", "Tab"); assert name() == "one", "from the home screen, the last one"
        press(s, "Super", "w"); s.wait(lambda: len(s.apps) == 2 and s.active == 0, "the app to close")


def test_copied_text_outlives_its_app():
    with Session() as s:
        paste = lambda: subprocess.run(["timeout", "3", "wl-paste", "-n"], env=s.env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout
        long = ("Zwölf Boxkämpfer. " * 20000).encode()
        for text in b"short", long:
            open(f"{s.dir}/text", "wb").write(text)
            p = s.run("sh", "-c", f"exec wl-copy --foreground < {s.dir}/text"); s.pump(0.5)
            assert paste() == text, "from the app itself"
            p.kill(); p.wait(); s.pump(0.3)
            assert paste() == text and paste() == text, "after its end"
        # Nothing old comes back once the clipboard was emptied, or for something that isn't text.
        subprocess.run(["wl-copy", "--clear"], env=s.env, check=True); s.pump(0.3); assert paste() == b""
        s.run("wl-copy", "one"); s.pump(0.4)
        p = s.run("wl-copy", "--foreground", "-t", "image/png", "two"); s.pump(0.4); p.kill(); p.wait(); s.pump(0.3)
        assert paste() == b""


def test_a_client_that_hangs_up_at_once():
    """Its command still runs, and tells everyone, it included, while its end of the socket is already closed."""
    with Session() as s:
        ids = [foot(s, n)["id"] for n in ("one", "two")]
        for i in range(60):
            c = socket.socket(socket.AF_UNIX); c.connect(s.env["ELIOS_SOCKET"]); s.pump(0.02); c.recv(65536)
            c.sendall(f"show {ids[i % 2]}\nblank on\nblank off\nhome\nshow {ids[i % 2]}\n".encode()); c.close(); s.pump(0.01)
        s.wait(lambda: s.active == ids[1], "its last words"); s.ok("home"); assert s.active == 0 and len(s.apps) == 2


def test_a_name_that_is_no_text():
    with Session() as s:
        s.run("foot", "-c", "/dev/null", "--app-id", b"caf\xc3\xa9 \xff \xe2\x82 \xed\xa0\x80 \xc0\xaf \xf0\x9f\x8c\xb1!", "tail", "-f", "/dev/null")
        s.wait(lambda: s.apps, "the app in spite of its name")
        assert s.apps[0]["app_id"] == "caf\u00e9 ? ?? ??? ?? \U0001f331!", s.apps
        s.ok(f"close {s.apps[0]['id']}"); s.wait(lambda: not s.apps, "its end")


run_all([v for k, v in list(globals().items()) if k.startswith("test_")])
