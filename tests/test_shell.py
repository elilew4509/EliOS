# SPDX-License-Identifier: GPL-2.0-or-later
"""The shell and apps, used by touch on a pretend iPad. Positions are for landscape, 1024 x 768."""
import concurrent.futures, glob, io, json
import os
import random, re, shutil, signal, struct, subprocess, tarfile, tempfile, time, zipfile
from harness import BUILD, pixel, run_all
from epub import make_epub
import office
from pdf import make_pdf
from shellenv import ACCENT, GROUND, LINE, SURFACE, mix, ShellSession, write


def near(a, b, by=4):
    return all(abs(x - y) <= by for x, y in zip(a, b))


def ready(s):
    """Wait until the home screen is drawn: its dock is an opaque strip near the bottom."""
    s.wait(lambda: near(pixel(s.shot(), 760, 1400), SURFACE), "home screen", 15)
    s.pump(0.3)


def until_pixel(s, x, y, colour, name, timeout=6):
    s.wait(lambda: near(pixel(s.shot(), x * 2, y * 2), colour), f"{name}; pixel is {pixel(s.shot(), x * 2, y * 2)}", timeout)


def active_app(s):
    return next((a["app_id"] for a in s.apps if a["id"] == s.active), None)


def controls(s):
    s.swipe(900, 1, 900, 300)
    until_pixel(s, 760, 45, SURFACE, "control center")


def test_tap_opens_an_app_once_and_again_resumes_it():
    with ShellSession() as s:
        ready(s)
        s.tap(512, 702); s.tap(512, 702)  # Settings, in the dock, by an impatient finger
        s.wait(lambda: active_app(s) == "elios-settings", "settings"); s.pump(0.8)
        assert len(s.apps) == 1, s.apps
        first = s.active
        s.swipe(500, 766, 500, 450); assert s.active == 0
        s.pump(0.3); s.tap(512, 702)
        s.wait(lambda: s.active == first, "the same window"); assert len(s.apps) == 1


def test_the_terminal_looks_like_the_rest():
    for name, ink in ("green", ACCENT), ("amber", (0xFF, 0xB0, 0x2E)), ("violet", (0xB9, 0xA0, 0xFF)), ("#ff7a4d", (0xFF, 0x7A, 0x4D)):
        with ShellSession(config=f"phosphor={name}\n") as s:
            until_pixel(s, 380, 700, mix(mix((0, 0, 0), ink, 0.035), ink, 0.05), "the dock", 15); s.pump(0.3)
            s.tap(596, 702); s.wait(lambda: active_app(s) == "foot", "the terminal"); s.pump(1.2)
            shot = s.shot(f"test-terminal-{name}")
            ground = mix((0, 0, 0), ink, 0.035)
            assert near(pixel(shot, 1500, 300), ground, 2), (pixel(shot, 1500, 300), ground)
            assert any(near(pixel(shot, x, y), ink, 8) for x in range(20, 400, 4) for y in range(60, 130, 4)), "no cursor"


def test_every_glow():
    """Theme.qml and look.h name the same ones, and each can be chosen."""
    names = lambda path: dict(re.findall(r'"?([a-z]+)"?[:,] "(#[0-9a-f]{6})"', next(l for l in open(path) if "lime" in l)))
    top = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); ours = names(f"{top}/shell/ui/Theme.qml"); assert len(ours) == 7
    assert ours == names(f"{top}/shell/src/look.h") | {"green": "#4dff88"}
    with ShellSession() as s:
        ready(s); s.start("elios-settings"); s.pump(1.2); s.tap(120, 303); s.pump(0.5)
        for i, name in enumerate(("green", "amber", "white", "ice", "violet", "rose", "lime")):
            s.tap(330 + i * 101, 166); ink = tuple(bytes.fromhex(ours[name][1:]))
            s.wait(lambda: near(pixel(s.shot(), 40, 620), ink, 4), f"{name}; {pixel(s.shot(), 40, 620)}", 4)
        s.shot("test-glows"); assert not qml(s), qml(s)
        # Any other colour: while the finger is down only the sample changes, then everything.
        own = lambda: next((l[9:] for l in s.read(f"{s.home}/.config/elios/settings.conf").split("\n") if l.startswith("phosphor=")), "").strip('"')
        s.send("touch down 4 450 232"); s.pump(0.1)
        for x in range(460, 741, 20): s.send(f"touch move 4 {x} 232"); s.pump(0.03)
        s.pump(0.3); assert own() == "lime"; s.shot("test-glow-sliding"); s.send("touch up 4")
        s.wait(lambda: own().startswith("#"), "a colour of one's own"); ink = tuple(bytes.fromhex(own()[1:]))
        s.wait(lambda: near(pixel(s.shot(), 40, 620), ink, 4), f"{own()}; {pixel(s.shot(), 40, 620)}", 4); s.pump(0.5); s.shot("test-glow-own")
        # However it is chosen, it can be read on black.
        linear = lambda v: v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
        for x in range(425, 830, 37):
            for y in 232, 288:
                s.tap(x, y); s.pump(0.15); r, g, b = (linear(v / 255) for v in bytes.fromhex(own()[1:]))
                assert (0.2126 * r + 0.7152 * g + 0.0722 * b + 0.05) / 0.053 > 7, (x, y, own())
        s.tap(330, 166); s.wait(lambda: own() in ("", "green"), "green again")


def test_chosen_things_can_be_read():
    for dark, dock in ("true", SURFACE), ("false", (192, 244, 209)):
        with ShellSession(config=f"darkTheme={dark}\n") as s:
            until_pixel(s, 380, 700, dock, "the dock", 15); s.pump(0.3); s.swipe(900, 1, 900, 300); s.pump(1.0); shot = s.shot(f"test-control-{dark}")
            tile = [pixel(shot, x, y) for x in range(1330, 1620, 2) for y in range(90, 210, 2)]  # Wi-Fi, which is on
            full = max(set(tile), key=tile.count)
            assert sum(max(abs(a - b) for a, b in zip(p, full)) > 150 for p in tile) > 100, f"no words on {full}, dark={dark}"


def test_control_center():
    with ShellSession() as s:
        ready(s); controls(s)
        # Brightness: the slider's far right, then its far left, as the panel's level.
        s.tap(990, 248); s.wait(lambda: s.read(f"{s.light}/brightness") == "2047" or int(s.read(f"{s.light}/brightness")) > 1900, "bright")
        s.tap(692, 248); s.wait(lambda: 40 < int(s.read(f"{s.light}/brightness")) < 90, "dim but lit")
        s.tap(760, 90)  # Wi-Fi off
        s.wait(lambda: "Powered 0" in s.read(f"{s.home}/services.log"), "wifi off")
        # A touch beside the panel closes it and does nothing else.
        s.tap(118, 278); s.pump(0.5)
        assert s.apps == [] and not near(pixel(s.shot(), 1400, 100), SURFACE)
        assert "brightness=" in open(f"{s.home}/.config/elios/settings.conf").read()


def test_meters():
    with ShellSession() as s:
        stat = f"{s.root}/proc/stat"; os.unlink(stat); ticks = [0, 0]
        def busy(part, rounds=8):  # what the kernel would count
            for _ in range(rounds):
                ticks[0] += round(100 * part); ticks[1] += round(100 * (1 - part))
                write(stat + ".new", "".join(f"{c} {ticks[0]} 0 0 {ticks[1]} 0 0 0 0 0 0\n" for c in ("cpu ", "cpu0", "cpu1"))); os.rename(stat + ".new", stat); s.pump(0.15)
        def lit():  # of the status bar's blocks
            shot = s.shot(); return sum(near(pixel(shot, x, 28), ACCENT) for x in range(1300, 1960))
        busy(0); ready(s); busy(0); low = lit()
        busy(0.8); high = lit()
        assert high > low + 40, (low, high)
        controls(s); busy(0.5, 4)
        s.tap(800, 420); s.wait(lambda: active_app(s) == "elios-monitor", "the monitor opens from the control center")
        busy(0.5); busy(0.8); s.shot("test-meters")
        s.start("elios-settings"); s.pump(1); s.tap(120, 303); s.pump(0.6); s.tap(962, 610)  # Appearance, the switch
        busy(0.8); assert "showMeters=false" in s.read(f"{s.home}/.config/elios/settings.conf")
        assert lit() < low + 40


def test_wifi_password():
    with ShellSession() as s:
        ready(s); s.start("elios-settings"); s.pump(1.2)
        s.tap(500, 321); s.pump(0.4)  # the protected neighbour
        s.wait(lambda: ("typing", "on") in s.events, "password field")
        log = lambda: s.read(f"{s.home}/services.log")
        subprocess.run(["wtype", "wrong password"], env=s.env, check=True); s.pump(0.3)
        subprocess.run(["wtype", "-k", "Return"], env=s.env, check=True)
        s.wait(lambda: "password wrong password" in log(), "first try")
        assert "correct horse" not in open(f"{s.home}/.config/elios/settings.conf").read()
        s.pump(0.6); s.shot("test-wifi-error"); s.tap(500, 321); s.pump(0.4)
        subprocess.run(["wtype", "correct horse"], env=s.env, check=True); s.pump(0.3)
        subprocess.run(["wtype", "-k", "Return"], env=s.env, check=True)
        s.wait(lambda: "password correct horse" in log(), "second try")
        s.wait(lambda: s.events[-1] == ("typing", "off"), "the keyboard to go with the field")


def test_rotation_follows_gravity():
    with ShellSession() as s:
        ready(s); assert s.shot()[:2] == (2048, 1536)
        s.tilt(0, -1000)
        s.wait(lambda: s.shot()[:2] == (1536, 2048), "portrait", 6)
        s.tilt(10, 20); s.pump(1.8)  # flat on the table: stays
        assert s.shot()[:2] == (1536, 2048)


def test_power_button():
    with ShellSession() as s:
        ready(s); power = lambda: s.read(f"{s.light}/bl_power")
        s.send("key power"); s.wait(lambda: power() == "4", "screen off"); s.pump(0.2)
        assert pixel(s.shot(), 1000, 700) == (0, 0, 0)
        s.send("key power"); s.wait(lambda: power() == "0", "screen on"); s.pump(0.2)
        assert pixel(s.shot(), 1000, 700) != (0, 0, 0)
        s.send("key power"); s.wait(lambda: power() == "4", "off again"); s.pump(0.2)
        s.tap(512, 702); s.wait(lambda: power() == "0", "touch wakes"); s.pump(0.6)
        assert s.apps == [], "the waking touch must not open an app"


def test_shell_crash_keeps_apps_and_light():
    with ShellSession() as s:
        ready(s); a = s.start("elios-calculator")
        s.send("key power"); s.wait(lambda: s.read(f"{s.light}/bl_power") == "4", "screen off")
        subprocess.run(["pkill", "-9", "-P", str(s.proc.pid)], check=True)  # its own shell only
        s.wait(lambda: s.read(f"{s.light}/bl_power") == "0", "light back", 8)
        assert [x["id"] for x in s.apps] == [a["id"]]


def test_files_over_wifi():
    """Another device takes what is offered and sends some: the page, the code, names of strangers, and what is broken off."""
    import http.client, socket, urllib.parse
    with ShellSession() as s:
        long = os.urandom(3_000_000); d = f"{s.home}/Documents"; got = f"{s.home}/Downloads"; row = lambda n: 115 + 60 * n
        write(f"{d}/an essay ü.txt", "Sharks.\n"); os.makedirs(f"{d}/A folder"); open(f"{d}/long.bin", "wb").write(long)
        write(f"{got}/.elios-arriving-old/1", "half")
        ready(s); s.start("elios-files", d); s.pump(0.8)
        s.send(f"touch down 1 300 {row(1)}"); s.pump(1.1); s.send("touch up 1"); s.pump(0.3); s.tap(300, row(0)); s.tap(300, row(2)); s.pump(0.2); s.shot("test-air-chosen")
        s.tap(816, 56); s.pump(1.2); s.shot("test-air")
        args = s.read(f"{s.home}/bwrap.log").split("/exchange ")[-1].split(); code = args[0]; assert len(code) == 8 and args[1] == "/inbox", args
        assert "folder" not in " ".join(args)
        port = next(p for p in (int(x.split()[1].split(":")[1], 16) for x in open("/proc/net/tcp6").readlines()[1:] if x.split()[3] == "0A") if p >= 1024)
        def ask(method, path, body=None, **fields):
            c = http.client.HTTPConnection("127.0.0.1", port, timeout=10); c.request(method, path, body, fields); r = c.getresponse(); return r.status, r.read(), r
        put = lambda name, body, **f: ask("PUT", f"/{code}/put/{urllib.parse.quote(name, safe='')}", body, **f)[:2]
        door, page = ask("GET", "/")[1], ask("GET", f"/{code}")[1].decode()
        assert b"The code" in door and "an essay ü.txt" in page and "3.0 MB" in page and "A folder" not in page, page
        for path in ("/", "/aaaaaaaa", "/aaaaaaaa/get/0"): assert ask("GET", path)[1] == door
        status, body, r = ask("GET", f"/{code}/get/1"); assert body == long and r.getheader("Content-Disposition") == "attachment; filename*=UTF-8''long.bin"
        c = socket.create_connection(("127.0.0.1", port)); c.sendall(f"GET /{code}/get/1 HTTP/1.1\r\n\r\n".encode() + b"more" * 999); s.pump(0.3); c.sendall(b"y" * 999)
        whole = b""
        while part := c.recv(1 << 20): whole += part
        assert whole.endswith(long), "what comes after a request shortens the answer"; c.close()
        assert ask("GET", f"/{code}/get/0")[1] == b"Sharks.\n" and [ask("GET", f"/{code}/get/{n}")[0] for n in ("2", "-1", "x", "../0")] == [404] * 4
        # What arrives: names are only names, and nothing is written over.
        for name in ("homework.pdf", "homework.pdf", "../../.bashrc", "a\nb\u202etxt.exe", "", "C:\\Users\\me\\x.doc", "ü" * 300 + ".tar.gz"): assert put(name, b"%PDF" + name.encode()[:3]) == (200, b"Thank you."), name
        assert put("long", long) == (200, b"Thank you.") and put("empty", b"")[0] == 200; s.pump(0.4)
        there = sorted(n for n in os.listdir(got) if not n.startswith(".")); assert there == sorted(["homework.pdf", "homework (2).pdf", "bashrc", "a btxt.exe", "file", "x.doc", next(n for n in there if n.endswith("ü.tar.gz")), "long", "empty"]), there
        assert open(f"{got}/long", "rb").read() == long and all(len(n.encode()) < 215 for n in there); s.shot("test-air-arrived")
        # Broken off, too large, no length, and more than one visitor at a time.
        c = socket.create_connection(("127.0.0.1", port)); c.sendall(f"PUT /{code}/put/half HTTP/1.1\r\nContent-Length: 1000\r\n\r\nabc".encode()); s.pump(0.3)
        assert put("beside", b"x")[0] == 200; c.close(); s.pump(0.4)
        assert ask("PUT", f"/{code}/put/huge", None, **{"Content-Length": str(1 << 50)})[0] == 507
        c = socket.create_connection(("127.0.0.1", port)); c.sendall(b"x" * 20000); assert b"431" in c.recv(100); c.close()
        c = socket.create_connection(("127.0.0.1", port)); c.sendall(f"PUT /{code}/put/chunks HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n".encode()); assert b"411" in c.recv(100); c.close()
        assert not {"half", "huge", "chunks"} & set(os.listdir(got))
        # Somebody guesses.
        for n in range(40):
            try: ask("GET", f"/guess{n}")
            except (OSError, http.client.HTTPException): break
        s.pump(0.5); s.shot("test-air-guessed")
        try: ask("GET", "/"); raise AssertionError("still open after many wrong codes")
        except OSError: pass
        s.key("Esc") if hasattr(s, "key") else s.swipe(1, 400, 260, 400); s.pump(0.5)
        assert not [n for n in os.listdir(got) if n.startswith(".")], "the folder for what arrives is still there"
        s.tap(816, 56); s.wait(lambda: s.read(f"{s.home}/bwrap.log").split("/exchange ")[-1].split()[0] != code, "a new code"); s.pump(0.5); assert ask("GET", "/")[0] == 200
        s.ok(f"close {s.active}"); s.pump(1); assert not [n for n in os.listdir(got) if n.startswith(".")]


def test_calculator():
    with ShellSession() as s:
        ready(s); s.start("elios-calculator"); s.pump(0.6)
        def after(keys, *taps):
            """What the large line shows then."""
            if keys: subprocess.run(["wtype", keys], env=s.env, check=True)
            for t in taps: s.tap(*t); s.pump(0.1)
            s.pump(0.4); w, _, data = s.shot("test-calculator"); return [data[(y * w + 1500) * 3:(y * w + 2020) * 3] for y in range(340, 430)]
        four, five, equals = (512, 512), (654, 512), (938, 704)
        typed = after("s30)*8="); assert after("C", four) == typed, "sin(30°) × 8 is not 4"  # as 4 looks from its key
        assert after("C") != typed and after("", (900, 137)) == typed, "the last result, from the list"
        half = after("C", (86, 320), (796, 608), (512, 704), equals)  # sin 30 =
        assert after("C0.5") == half and after("", five) != half


def test_notifications():
    with ShellSession() as s:
        ready(s)
        s.notify("Mail", "<b>Hi</b>" + "x" * 5000, "<img src='file:///etc/passwd'>" + "y" * 100000)
        until_pixel(s, 300, 52, LINE, "the frame of a banner")
        s.swipe(100, 1, 100, 300); until_pixel(s, 30, 60, SURFACE, "notification center")
        s.tap(390, 76); s.pump(0.5)  # Clear
        s.swipe(900, 1, 900, 300); s.pump(0.5); s.tap(910, 170); s.wait(lambda: setting(s, "doNotDisturb") == "true", "Quiet"); s.tap(100, 600); s.pump(0.4)
        s.notify("Mail", "Second", "..."); s.pump(0.5)
        assert not near(pixel(s.shot(), 600, 104), LINE), "a banner in quiet mode"


def test_overview_closes_and_opens():
    with ShellSession() as s:
        ready(s); a = s.start("elios-calculator"); s.pump(0.5); b = s.start("elios-files"); s.pump(0.5)
        s.swipe(512, 766, 512, 450, hold=0.45); s.pump(0.9); s.shot("test-overview")
        s.swipe(300, 500, 300, 250); s.wait(lambda: [x["id"] for x in s.apps] == [a["id"]], "files closed by a flick")
        s.pump(0.5); s.tap(300, 420); s.wait(lambda: s.active == a["id"], "calculator")


def test_two_apps_beside_each_other():
    with ShellSession() as s:
        ready(s); calc = s.start("elios-calculator"); s.pump(0.5); notes = s.start("elios-notes"); s.pump(0.8)
        overview = lambda name=None: (s.swipe(512, 766, 512, 450, hold=0.45), s.pump(0.9), s.shot(name))
        # The button of the app in front takes the one used before it along.
        overview("test-beside-overview"); s.tap(570, 172); s.wait(lambda: (s.active, s.beside) == (notes["id"], calc["id"]), "both on screen"); s.pump(0.8); s.shot("test-beside")
        s.tap(252, 700); s.wait(lambda: s.active == calc["id"], "the keyboard for the calculator"); assert s.beside == notes["id"]
        s.ok("home"); s.pump(0.4); assert s.beside == 0
        s.ok(f"show {notes['id']}"); s.pump(0.6); assert s.beside == calc["id"]
        # The same button parts them.
        overview("test-beside-paired"); s.tap(570, 172); s.wait(lambda: s.active and not s.beside, "one alone"); assert s.active == notes["id"]
        bad = [w for w in s.warnings() if "textinput" not in w]; assert not bad, bad  # Qt says that whenever a window with a field closes


def test_search_and_keyboard():
    with ShellSession() as s:
        ready(s); s.tap(860, 180)
        s.wait(lambda: ("typing", "on") in s.events, "search field")
        s.pump(0.8); s.shot("test-search")
        subprocess.run(["wtype", "calc"], env=s.env, check=True); s.pump(0.4)
        subprocess.run(["wtype", "-k", "Return"], env=s.env, check=True)
        s.wait(lambda: active_app(s) == "elios-calculator", "calculator")


def test_search_finds_more_than_apps():
    """Settings, notes by their text, appointments, files and sums; a running app is told what to show."""
    with ShellSession() as s:
        import datetime
        day = datetime.date.today() + datetime.timedelta(days=9)
        write(f"{s.home}/Documents/Notes/a.txt", "Biology\nBeans climb because of light.\n"); write(f"{s.home}/Documents/Notes/b.txt", "Shopping\nmilk\n")
        write(f"{s.home}/Documents/Calendar.ics", f"BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\nUID:1\r\nSUMMARY:Beans essay due\r\nDTSTART:{day:%Y%m%d}T140000\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n")
        write(f"{s.home}/Downloads/School/beans report.txt", "Everything about them"); write(f"{s.home}/.cache/beans.txt", "hidden")
        ready(s)
        def look(text, *keys):
            if active_app(s): s.send("home"); s.pump(0.8)
            s.events.clear(); s.tap(860, 180); s.wait(lambda: ("typing", "on") in s.events, "search field"); s.pump(0.3); type_text(s, text, *keys); s.pump(0.9)
        look("beans"); s.shot("test-search-more")
        row = lambda n: 72 + 56 + 8 + 30 + n * 64
        s.tap(400, row(1)); s.wait(lambda: active_app(s) == "elios-notes", "the note"); s.pump(1.2); s.shot("test-search-note")
        look("beans", "-k Return"); s.wait(lambda: active_app(s) == "elios-calendar", "the appointment"); s.pump(1.2); s.shot("test-search-day")
        look("12*7", "-k Return"); s.wait(lambda: active_app(s) == "elios-calculator", "the sum"); s.pump(1.0); s.shot("test-search-sum")
        look("5 mi in km"); s.shot("test-search-measure"); type_text(s, "-k Return"); s.wait(lambda: active_app(s) == "elios-calculator", "the measure"); s.pump(0.8); s.shot("test-search-measure-open")
        look("wallpaper", "-k Return"); s.wait(lambda: active_app(s) == "elios-settings", "the setting"); s.pump(1.0); s.shot("test-search-page")
        look("shopping", "-k Return"); s.wait(lambda: active_app(s) == "elios-notes", "the other note, in the app that is open"); s.pump(1.0); s.shot("test-search-note-2")
        assert len([a for a in s.apps if a["app_id"] == "elios-notes"]) == 1, s.apps
        look("nothing is called this", "-k Return"); assert not active_app(s), "the web is not searched by itself"; s.shot("test-search-none")
        type_text(s, "-k Escape"); s.pump(0.5); look("beans report", "-k Return"); s.wait(lambda: active_app(s) == "elios-text", "the file"); s.pump(0.8); s.shot("test-search-file")
        assert not qml(s), qml(s)


def test_dictionary():
    """What a word means: typed, by a tap on another word and back, from the search; kept as a study card."""
    with ShellSession() as s:
        ready(s); s.start("elios-dictionary"); s.pump(1.0); s.shot("test-dictionary-empty")
        s.tap(160, 118); s.wait(lambda: ("typing", "on") in s.events, "the field"); type_text(s, "osmos"); s.pump(0.5); s.shot("test-dictionary-list")
        type_text(s, "is", "-k Return"); s.pump(0.8); s.shot("test-dictionary")
        s.tap(986, 170); s.pump(0.5); s.shot("test-dictionary-kept")
        words = open(f"{s.home}/Documents/Notes/Words.txt").read(); assert words.startswith("Words\nosmosis – (biology, chemistry) diffusion of molecules"), words
        s.tap(160, 118); s.pump(0.3); type_text(s, *["-k BackSpace"] * 7, "car", "-k Return"); s.pump(0.8); car = s.shot("test-dictionary-car")[2]
        s.tap(463, 240); s.pump(0.6); assert s.shot("test-dictionary-link")[2] != car, "the word that means the same"
        s.tap(34, 58); s.pump(0.6); back = s.shot("test-dictionary-back"); assert near(pixel(back, 300, 390), ACCENT), "back at car, which is marked in the list"
        s.send("home"); s.pump(0.8); s.events.clear(); s.tap(860, 180); s.wait(lambda: ("typing", "on") in s.events, "search field"); s.pump(0.3)
        type_text(s, "define mice"); s.pump(0.9); s.shot("test-dictionary-search"); type_text(s, "-k Return")
        s.wait(lambda: active_app(s) == "elios-dictionary", "the word"); s.pump(0.8); s.shot("test-dictionary-found")
        # The note is open in Notes: a second card gets into it, and typing there loses neither.
        s.start("elios-notes"); s.pump(1.2); s.start("elios-dictionary", "mouse"); s.pump(1.0); s.tap(986, 170); s.pump(0.5)
        note = f"{s.home}/Documents/Notes/Words.txt"; two = open(note).read(); assert "\nmouse – any of numerous" in two, two
        s.ok(f"show {next(a['id'] for a in s.apps if a['app_id'] == 'elios-notes')}"); s.wait(lambda: active_app(s) == "elios-notes", "Notes"); s.pump(0.6)
        s.tap(700, 400); s.pump(0.4); type_text(s, "x"); s.pump(1.5); s.shot("test-dictionary-note")
        after = open(note).read(); assert "osmosis – " in after and "mouse – any" in after and len(after) == len(two) + 1, after
        assert not qml(s), qml(s)


def test_look_up_a_word():
    """Hold a word: in a PDF, in a book and in a text that can be changed."""
    import office
    with ShellSession() as s:
        docs = f"{s.home}/Documents"; os.makedirs(docs, exist_ok=True)
        make_pdf(f"{docs}/a.pdf", [("Osmosis", ["Osmosis moves water. Carbon dioxide, too."] * 14, BLUE)])
        make_epub(f"{docs}/b.epub", "Garden", [("Soil", "<p>photosynthesis photosynthesis photosynthesis photosynthesis photosynthesis</p>" * 30)])
        h = office.Helper(f"{docs}/a.pdf"); x, y, w, hh = h.find("Carbon dioxide")[0][0][:4]
        h.ask(f"word 0 {x + w / 5} {y + hh / 2}"); assert h.line() == 'word ["Carbon dioxide","Carbon"]'
        h.ask(f"word 0 {x + w * 0.9} {y + hh / 2}"); assert h.line() == 'word ["dioxide"]', "a comma parts words"
        h.ask("word 0 0.99 0.99"); assert h.line() == "word []"; h.ask("word 7 0.5 0.5"); assert h.line() == "word []"; h.ask("word x"); assert h.line() == "word []"; h.end()
        white = lambda shot, px, py: near(pixel(shot, 2 * px, 2 * py), (255, 255, 255))
        ready(s); s.start("elios-reader", f"{docs}/a.pdf"); s.pump(1.5); assert white(s.shot("test-look-up-page"), 512, 700)
        s.tap(62 + (x + w / 5) * 900, 88 + (y + hh / 2) * 900 * h.info["shapes"][0], 0.9); s.pump(0.8)
        assert not white(s.shot("test-look-up-pdf"), 512, 700), "nothing came"
        s.tap(686, 330); s.pump(0.5); assert "carbon dioxide – a heavy" in open(f"{docs}/Notes/Words.txt").read()
        type_text(s, "-k Escape"); s.pump(0.5); assert white(s.shot("test-look-up-closed"), 512, 700), "back at the page"
        s.ok(f"close {s.active}"); s.pump(0.8); 
        h = office.Helper(f"{docs}/b.epub"); (page, places), = list(h.find("photosynthesis").items())[:1]; bx, by, bw, bh = places[1][:4]
        h.ask(f"word {page} {bx + bw / 2} {by + bh / 2}"); assert h.line() == 'word ["photosynthesis photosynthesis","photosynthesis"]'
        h.ask(f"word {page} 0.99 0.001"); assert h.line() == "word []"; h.end()
        write(f"{s.home}/notes.txt", "osmosis\n"); s.start("elios-text", f"{s.home}/notes.txt"); s.pump(1.0)
        s.tap(40, 116, 0.6); s.pump(0.5); s.shot("test-look-up-menu"); s.tap(320, 69); s.pump(0.7); s.shot("test-look-up-text")
        s.tap(686, 310); s.pump(0.5); assert "osmosis – (biology" in open(f"{docs}/Notes/Words.txt").read()
        assert not qml(s), qml(s)


def test_misspelled_words():
    """Notes underlines them, not the one that is being written; a held finger offers others."""
    with ShellSession() as s:
        note = f"{s.home}/Documents/Notes/a.txt"; write(note, "Essay\nWe recieve teh letter with zorblax inside.\n"); os.utime(note, (1, 1))
        ready(s); s.start("elios-notes"); s.pump(1.4); s.shot("test-spelling")
        assert os.stat(note).st_mtime == 1, "looking changed the file"
        text = lambda: open(note).read()
        lines = lambda name: [sum(not near(pixel(shot, x, 311), pixel(shot, 1900, 311), 6) for x in range(a, b, 4)) for shot in (s.shot(f"test-spelling-{name}"),) for a, b in ((776, 914), (936, 994), (1256, 1394), (1580, 1674))]
        assert min(lines("marks")[:3]) > 12, "three words are underlined"
        s.tap(422, 150, 0.6); s.pump(0.6); s.shot("test-spelling-menu")
        s.tap(232, 100); s.wait(lambda: "We receive teh letter" in text(), f"the first of the others; {text()!r}")
        s.tap(662, 150, 0.6); s.pump(0.6); s.shot("test-spelling-unknown"); s.tap(636, 100); s.pump(0.6)
        assert open(f"{s.home}/.local/share/elios/spelling").read() == "zorblax\n"
        type_text(s, "-k End", " xqzvt"); s.pump(0.5); now = lines("typing"); assert now[1] > 12 and now[0] == now[2] == now[3] == 0, now
        type_text(s, " "); s.pump(0.5); now = lines("typed"); assert now[3] > 15, f"the word is finished; {now}"
        assert not qml(s), qml(s)


def test_bluetooth_pairing():
    with ShellSession(headphones=True) as s:
        ready(s); s.start("elios-settings"); s.pump(0.8); s.tap(120, 170); s.pump(0.9); s.shot("test-bluetooth")
        assert "discover" in open(f"{s.home}/services.log").read()
        s.tap(970, 250); s.pump(0.8); s.shot("test-bluetooth-prompt")
        s.tap(970, 194); s.pump(0.8)
        out = subprocess.run(["gdbus", "call", "--system", "-d", "org.bluez", "-o", "/org/bluez/hci0/dev_1", "-m", "org.freedesktop.DBus.Properties.Get", "org.bluez.Device1", "Connected"], env=s.env, stdout=subprocess.PIPE, text=True).stdout
        assert "true" in out, out


def test_headphones():
    def bluez(s, path, method, *args):
        subprocess.run(["gdbus", "call", "--system", "-d", "org.bluez", "-o", f"/org/bluez/hci0{path}", "-m", method, *args], env=s.env, check=True, stdout=subprocess.DEVNULL)
    with ShellSession(headphones=True) as s:
        log = lambda: open(f"{s.home}/sound.log").read().split("\n")[:-1] if os.path.exists(f"{s.home}/sound.log") else []
        settings = lambda: open(f"{s.home}/.config/elios/settings.conf").read()
        route = f"{s.home}/.config/alsa/asoundrc"
        ready(s); s.wait(lambda: log() == ["server on"], "the sound server")  # as soon as they are paired
        assert not os.path.exists(route)
        s.start("elios-settings"); s.pump(0.8); s.tap(120, 170); s.pump(0.9); s.shot("test-headphones")
        write(f"{s.home}/announce", ""); volume = lambda: float(s.read(f"{s.home}/device-volume"))
        write(f"{s.home}/deaf", "")  # and the channel that carries the volume does not come by itself
        asked = lambda: s.read(f"{s.home}/services.log").count("profile 0000110e")
        s.tap(955, 186); s.wait(lambda: os.path.exists(route), "the switch to them", 12)
        s.wait(lambda: log()[1:] == ["set-volume 0.400"] * 2, "both volumes"); assert volume() == 0.4 and "type pipewire" in open(route).read()  # quiet at first
        assert asked() == 1; os.remove(f"{s.home}/deaf")  # and until it was there, nothing played to them
        # The slider in Settings, and the buttons on the headphones.
        s.tap(120, 255); s.pump(0.8); s.shot("test-headphones-sound")
        s.tap(700, 150); s.wait(lambda: log()[-1] != "set-volume 0.400", "a new volume"); s.pump(0.5)
        assert 0.4 < float(log()[-1].split()[1]) < 0.9 and "headphoneVolume" in settings(), log()
        def device(value):
            write(f"{s.home}/device-volume", value)
            bluez(s, "/dev_2/fd0", "org.freedesktop.DBus.Properties.Set", "org.bluez.MediaTransport1", "Volume", "<uint16 28>")
        s.pump(4); device("0.22"); s.wait(lambda: "headphoneVolume=0.22" in settings(), "their buttons to count")
        device("1.00"); s.wait(lambda: volume() == 0.22, "a leap to full volume to be undone")
        # The server crashes while they are connected: another one, and the headphones again.
        os.kill(int(s.read(f"{s.home}/server")), 9)
        s.wait(lambda: not os.path.exists(route), "the speakers meanwhile")
        s.wait(lambda: log().count("server on") == 2 and os.path.exists(route), "the headphones after a crash", 15)
        # The same as BlueZ does it if they are used for nothing but music: the connection ends too.
        uuids = lambda value: bluez(s, "", "org.freedesktop.DBus.Properties.Set", "org.bluez.Adapter1", "UUIDs", value)
        s.pump(6)  # longer than the time in which a lost connection counts
        bluez(s, "/dev_2", "org.bluez.Device1.Disconnect"); os.kill(int(s.read(f"{s.home}/server")), 9); uuids("<@as []>")
        s.wait(lambda: not os.path.exists(route), "the speakers meanwhile")
        s.wait(lambda: log().count("server on") == 3 and os.path.exists(route), "the headphones connected again", 15)
        s.pump(5); assert asked() == 1, "asked for a channel that is there"
        # Some never open that channel. They play all the same, a little later.
        bluez(s, "/dev_2", "org.bluez.Device1.Disconnect"); s.wait(lambda: not os.path.exists(route), "the speakers")
        write(f"{s.home}/deaf", ""); write(f"{s.home}/stubborn", ""); bluez(s, "/dev_2", "org.bluez.Device1.Connect")
        s.pump(6); assert not os.path.exists(route); s.wait(lambda: os.path.exists(route), "the headphones without that channel", 12); s.pump(5); assert asked() == 3, asked()
        # Gone: the speakers again. Forgotten: no server.
        bluez(s, "/dev_2", "org.bluez.Device1.Disconnect"); s.wait(lambda: not os.path.exists(route), "the speakers")
        bluez(s, "", "org.freedesktop.DBus.Properties.Set", "org.bluez.Adapter1", "Powered", "<false>")
        s.wait(lambda: log()[-1] == "server off", "the server to end")


def test_headphones_with_a_slow_sound_server():
    """As on a busy iPad: the first command hangs, then the server isn't ready for long."""
    with ShellSession(headphones=True) as s:
        route = f"{s.home}/.config/alsa/asoundrc"; hang, busy = f"{s.home}/hang", f"{s.home}/busy"
        ready(s); s.start("elios-settings"); s.pump(0.8); s.tap(120, 170); s.pump(0.9)
        write(hang, ""); write(busy, ""); s.tap(955, 186)
        s.wait(lambda: not os.path.exists(hang), "the first command"); s.pump(22)
        assert not os.path.exists(route); os.remove(busy)
        s.wait(lambda: os.path.exists(route), "the switch to them, however late", 12)
        # Only now do they announce their own volume. That is no wish of the user's, even long after the connection.
        volume = lambda: float(s.read(f"{s.home}/device-volume")); s.pump(0.3); write(f"{s.home}/device-volume", "0.62")
        subprocess.run(["gdbus", "call", "--system", "-d", "org.bluez", "-o", "/org/bluez/hci0/dev_2/fd0", "-m", "org.freedesktop.DBus.Properties.Set",
                        "org.bluez.MediaTransport1", "Volume", "<uint16 79>"], env=s.env, check=True, stdout=subprocess.DEVNULL)
        s.pump(2.5); assert volume() == 0.4 and "headphoneVolume" not in open(f"{s.home}/.config/elios/settings.conf").read(), volume()


def test_power_menu_asks_first():
    with ShellSession() as s:
        ready(s); controls(s); s.tap(992, 308); s.pump(0.7); s.shot("test-power")
        assert not os.path.exists(f"{s.home}/doas.log")
        # Sleep: dark first, so that the button that wakes it lights it. Whatever else wakes it, it goes back to sleep.
        light = lambda: s.read(f"{s.light}/bl_power"); asked = lambda: s.read(f"{s.home}/doas.log") if os.path.exists(f"{s.home}/doas.log") else ""
        s.tap(512, 321); s.wait(lambda: "power suspend" in asked(), "sleep", 3); assert light() == "4", "it sleeps with the light on"
        s.send("key power"); s.wait(lambda: light() == "0", "light with the first press")
        # Restart comes back to EliOS; where that can't be, everything goes on, and it says so.
        s.pump(0.5); s.swipe(512, 760, 512, 200); s.wait(lambda: ("locked", "off") in s.events, "open"); s.pump(0.5)
        controls(s); s.tap(992, 308); s.pump(0.7); s.tap(512, 381); s.wait(lambda: "power restart" in asked(), "restart", 3); s.pump(0.8); s.shot("test-no-restart")
        assert "reboot" not in asked() and light() == "0"


def pin_tap(s, digits):
    """The pad of the lock screen: three columns of 84 by 64 with gaps of 14, OK at the lower right."""
    keys = {d: ((int(d) - 1) % 3, (int(d) - 1) // 3) for d in "123456789"} | {"0": (1, 3), "k": (2, 3)}
    for d in digits:
        c, r = keys[d]
        s.tap(PAD[0] + c * 98, PAD[1] + r * 78)


PAD = (676, 293)


def test_lock_screen():
    with ShellSession(pin="2468") as s:
        s.wait(lambda: near(pixel(s.shot(), 2 * PAD[0] - 60, 2 * PAD[1]), SURFACE), "PIN pad", 15); s.pump(0.3)
        s.shot("test-lock")
        s.tap(512, 702); s.swipe(500, 766, 500, 450); s.swipe(900, 1, 900, 300); s.pump(0.6)
        assert s.apps == [] and near(pixel(s.shot(), 2 * PAD[0] - 60, 2 * PAD[1]), SURFACE)
        pin_tap(s, "1111k"); s.wait(lambda: ("unlock", "wrong") in s.events, "wrong"); s.pump(0.3); s.shot("test-lock-wrong")
        pin_tap(s, "2468k"); s.wait(lambda: ("locked", "off") in s.events, "open"); ready(s)
        # The power button locks; the shell's crash does not unlock.
        s.events.clear(); s.send("key power"); s.wait(lambda: ("locked", "on") in s.events, "locked again")
        s.send("key power"); s.pump(0.5)
        subprocess.run(["pkill", "-9", "-P", str(s.proc.pid)], check=True); s.pump(0.2)
        assert pixel(s.shot(), 760, 1400) == (0, 0, 0)
        s.wait(lambda: near(pixel(s.shot(), 2 * PAD[0] - 60, 2 * PAD[1]), SURFACE), "PIN pad after the crash", 10); s.pump(0.5)
        for _ in range(5):
            pin_tap(s, "1111k"); s.pump(0.5)
        s.wait(lambda: any(e[0] == "unlock" and e[1].startswith("wait") for e in s.events), "a pause"); s.pump(0.4); shot = s.shot("test-lock-wait")
        words = lambda shot: sum(pixel(shot, x, 428)[1] > 150 for x in range(1262, 1822))
        assert words(shot) > 20, "nothing says how long to wait"
        s.events.clear(); pin_tap(s, "2468k"); s.pump(0.5); assert ("locked", "off") not in s.events


def koi(p):
    """White, red or gold: all with much red in them, unlike the phosphor of the tests."""
    return p[0] > 200


def test_fish_on_the_lock_screen():
    """They swim down the pond, stop with the light, dim behind what is to be read, and can be sent away."""
    def bright(shot, box):  # characters of fish, outside the clock and the pad
        x0, y0, x1, y1 = box
        return {(x // 12, y // 24) for y in range(y0, y1, 3) for x in range(x0, x1, 3) if koi(pixel(shot, x, y))}
    open_water = (840, 130, 1240, 1536)  # between the clock and the pad
    for turn in ("90", "normal"):
        with ShellSession(pin="2468", rotation=turn, config="showMeters=false\n") as s:
            box = open_water if turn == "90" else (120, 1660, 1400, 2040)
            s.wait(lambda: bright(s.shot(), box), "a fish", 30)
            s.stats(); s.pump(1); frames = s.stats()["frames"]; assert 6 <= frames <= 12, frames
            if turn == "normal": s.shot("test-pond-upright"); continue
            # Downward: in a second the fish's lower end comes lower.
            seen = [bright(s.shot(f"test-pond-{i}"), (0, 0, 2048, 1536)) - bright(s.shot(), (120, 520, 820, 860)) for i in range(2) if not s.pump(i * 1.0)]
            assert seen[0] != seen[1], "nothing moves"
            s.send("key power"); s.pump(1); s.stats(); s.pump(1); assert s.stats()["frames"] == 0, "it swims in the dark"
            s.send("key power"); s.pump(0.8); s.stats(); s.pump(1); assert s.stats()["frames"] >= 6, "it stands still in the light"
            pin_tap(s, "2468k"); s.wait(lambda: ("locked", "off") in s.events, "open")
            s.pump(1.5); s.stats(); s.pump(1); frames = s.stats()["frames"]; assert frames <= 2, f"{frames} pictures: it swims behind the home screen"
    with ShellSession(pin="2468", config="lockPond=false\nshowMeters=false\n") as s:
        s.pump(2.5); s.stats(); s.pump(1); assert s.stats()["frames"] <= 1 and not bright(s.shot(), open_water)


def test_lock_screen_without_a_pin():
    with ShellSession(config="showMeters=false\n") as s:
        ready(s); a = s.start("elios-calculator"); s.pump(0.3)
        def cover():
            s.events.clear(); s.send("key power"); s.wait(lambda: ("locked", "swipe") in s.events, "covered"); s.pump(0.2)
            s.send("key power"); s.pump(0.8); s.events.clear()
        is_open = lambda: ("locked", "off") in s.events
        def edge(rows): shot = s.shot(); return any(all(near(pixel(shot, x, y), ACCENT) for x in (300, 700, 1100, 1500, 1900)) for y in rows)  # a line, not a fish
        cover(); s.shot("test-swipe-lock")
        s.tap(512, 400); s.swipe(512, 600, 512, 560); s.swipe(300, 400, 700, 400); s.swipe(512, 200, 512, 600); s.pump(0.3); assert not is_open(), "only a swipe up opens it"
        s.send("touch down 3 512 600"); [s.send(f"touch move 3 512 {y}") for y in range(590, 470, -10)]; s.pump(0.4); s.shot("test-swipe-half")
        assert edge(range(1270, 1330)), "the edge of the lifted lock screen"
        s.send("touch move 3 512 590"); s.send("touch up 3"); s.pump(0.6); assert not is_open(), "whoever goes back doesn't want to"
        assert not edge(range(1200, 1536)), "it did not fall back"
        # From the very edge the compositor follows the finger itself; and it takes its way up, not a jump.
        s.send("touch down 3 512 767"); [s.send(f"touch move 3 512 {y}") for y in range(750, 600, -10)]; s.pump(0.3); s.shot("test-swipe-edge")
        s.stats(); s.send("touch up 3"); s.pump(0.05); assert not is_open(), "open before it is gone"; s.wait(is_open, "open from the edge"); frames = s.stats()["frames"]; assert frames >= 4, f"only {frames} pictures on the way"
        cover()
        s.swipe(512, 700, 512, 400); s.wait(is_open, "open by a swipe"); assert s.active == a["id"]
        cover(); subprocess.run(["wtype", " "], env=s.env, check=True); s.wait(is_open, "open by a key")
        cover(); s.ok("action home"); s.wait(is_open, "open by the home button")
        # The shell dies: still covered, and it can still be opened.
        cover(); subprocess.run(["pkill", "-9", "-P", str(s.proc.pid)], check=True); s.pump(3); assert not is_open()
        s.swipe(512, 700, 512, 400); s.wait(is_open, "open after the crash")
        # A PIN set meanwhile: the swipe only brings up the pad.
        cover(); write(s.pin, "x"); s.pump(0.3); s.swipe(512, 700, 512, 400); s.pump(0.6); s.shot("test-swipe-pin"); assert not is_open()
        assert near(pixel(s.shot(), 2 * PAD[0] - 60, 2 * PAD[1]), SURFACE), "no PIN pad"
    with ShellSession(config="lockWithoutPin=false\n") as s:
        ready(s); s.send("key power"); s.pump(0.5); s.send("key power"); s.pump(0.5); assert not any(e == "locked" for e, _ in s.events)


def test_fish_shy_away_from_a_finger():
    with ShellSession(config="showMeters=false\n") as s:
        ready(s); s.send("key power"); s.pump(0.3); s.send("key power"); s.pump(1)
        def fish(shot):  # rows and columns of bright characters, without the clock and the water lily
            return {(x // 24, y // 24) for y in range(1000, 1440, 6) for x in range(60, 1640, 6) if koi(pixel(shot, x, y))}
        s.wait(lambda: len(fish(s.shot())) > 6, "a fish", 30)
        a = s.shot("test-fright-0"); s.pump(0.5); b = s.shot(); calm = len(fish(a) ^ fish(b)) / len(fish(a) | fish(b))
        x = sum(c for c, _ in fish(b)) / len(fish(b)) * 12; y = sum(r for _, r in fish(b)) / len(fish(b)) * 12
        s.tap(x, y); s.pump(0.25); s.shot("test-fright-1"); s.pump(0.6); s.shot("test-fright-2"); after = fish(s.shot())
        near_finger = lambda f: sum(abs(c * 12 - x) < 60 and abs(r * 12 - y) < 60 for c, r in f)
        s.pump(0.5); assert near_finger(fish(s.shot())) <= near_finger(fish(b)) / 2 or near_finger(fish(b)) < 4, (near_finger(fish(b)), near_finger(after), calm)
        assert not any(v == "off" for e, v in s.events if e == "locked"), "a tap must not open it"


def test_fish_settings():
    """Each choice is saved, seen in the piece of pond above, and taken over by the lock screen."""
    red = lambda shot, x0, y0, x1, y1: sum(p[0] > 200 and p[2] < 90 and p[1] < 200 for y in range(y0, y1, 3) for x in range(x0, x1, 3) for p in [pixel(shot, x, y)])
    types = lambda s: (setting(s, "fishTypes") or "").replace('"', "").split(", ")
    with ShellSession(config="showMeters=false\nfishTypes=ogon, goldfish\nfishCount=5\n") as s:
        ready(s); s.start("elios-settings", "fish"); s.pump(1.5); a = s.shot("test-fish-page"); water = (560, 330, 2000, 800)
        assert red(a, *water) > 20, "no red fish in the page"
        s.pump(1); assert s.shot()[2] != a[2], "they stand still"
        for y, key, most in ((452, "fishSize", "1.8"), (508, "fishSpeed", "2.5"), (563, "fishCount", "12")):
            s.tap(906, y); s.wait(lambda: setting(s, key) == most, key, 3)
        s.shot("test-fish-most"); s.tap(480, 672); s.wait(lambda: setting(s, "fishColors") == "theme", "the theme's color", 3); s.pump(0.6)
        shot = s.shot("test-fish-theme"); assert red(shot, *water) == 0 and any(near(pixel(shot, x, y), ACCENT) for y in range(330, 800, 3) for x in range(560, 1700, 3)), "not in the theme's color"
        s.send("key power"); s.pump(0.5); s.send("key power"); s.pump(1.5); shot = s.shot("test-fish-lock"); assert red(shot, 0, 0, 2048, 1536) == 0 and sum(near(pixel(shot, x, y), ACCENT) for y in range(900, 1500, 6) for x in range(0, 2048, 6)) > 100, "the lock screen has other fish"
        s.swipe(512, 700, 512, 300); s.wait(lambda: ("locked", "off") in s.events, "open"); s.pump(0.6)
        s.tap(619, 672); s.wait(lambda: "#" in (setting(s, "fishColors") or ""), "a color of one's own", 3)
        s.swipe(650, 700, 650, 200, seconds=0.4); s.pump(1.2); s.shot("test-fish-types")
        s.tap(456, 425); s.wait(lambda: types(s) == ["ogon"], "no goldfish", 3); s.tap(771, 369); s.pump(0.6); assert types(s) == ["ogon"], "none left"
        s.tap(570, 425); s.wait(lambda: types(s) == ["ogon", "minnow"], "minnows", 3)
        s.tap(964, 502); s.wait(lambda: setting(s, "fishShy") == "false", "brave fish", 3)
        s.tap(953, 706); s.wait(lambda: not any(setting(s, k) for k in ("fishTypes", "fishColors", "fishSize", "fishSpeed", "fishCount", "fishShy")), "all as at first", 3)
        s.swipe(650, 200, 650, 700, seconds=0.4); s.pump(1.2); s.tap(964, 118); s.wait(lambda: setting(s, "lockPond") == "false", "no fish", 3); s.pump(0.4); s.shot("test-fish-none"); assert not qml(s), qml(s)


def test_setting_a_pin():
    with ShellSession() as s:
        ready(s); s.start("elios-settings"); s.pump(0.8)
        s.tap(120, 28 + 60 + 8 * 48 + 23); s.pump(0.8); s.shot("test-pin-page")
        s.events.clear(); s.tap(940, 118); s.pump(0.5); s.shot("test-pin-new"); assert ("typing", "on") not in s.events
        for text in ("2468", "2469", "2468", "2468"):  # new, not the same, new, the same
            subprocess.run(["wtype", text], env=s.env, check=True); s.pump(0.1)
            subprocess.run(["wtype", "-k", "Return"], env=s.env, check=True); s.pump(0.3)
        s.wait(lambda: os.path.exists(s.pin), "the PIN"); s.pump(0.4); s.shot("test-pin-set")
        s.events.clear(); s.send("key power"); s.wait(lambda: ("locked", "on") in s.events, "locked")
        assert "2468" not in open(s.pin).read()


def test_get_apps():
    with ShellSession() as s:
        ready(s); s.start("elios-store"); s.pump(0.8); s.shot("test-store")
        world = lambda: open(f"{s.root}/etc/apk/world").read()
        row = lambda n: 152 + n * 84
        s.tap(950, row(4)); s.pump(0.4); s.shot("test-store-busy"); s.wait(lambda: "gnome-mines" in world(), "mines")
        s.pump(0.5); s.tap(950, row(5)); s.pump(1.2); s.shot("test-store-error")
        s.tap(950, row(4) + 32); s.wait(lambda: "gnome-mines" not in world(), "mines removed")
        # The list stays where the finger left it while apps are installed: it is longer than the screen.
        s.swipe(500, 700, 500, 100); s.pump(1.2); before = s.shot("test-store-end")
        s.tap(950, 270); s.wait(lambda: "gnome-mines" in world(), "mines again"); s.pump(1); after = s.shot("test-store-end-2")
        assert all(pixel(before, x, y) == pixel(after, x, y) for x in range(40, 1600, 7) for y in range(880, 1500, 7)), "the list has moved"
        assert not qml(s), qml(s)


def test_a_website_as_an_app():
    with ShellSession() as s:
        ready(s); s.start("elios-store"); s.pump(0.8)
        s.tap(100, 672); s.pump(0.5); type_text(s, "nonsense", "-k Return", "Mine", "-k Return"); s.pump(0.4); s.shot("test-website-wrong")
        folder = f"{s.home}/.local/share/applications"
        assert not os.path.exists(f"{folder}/web-nonsense.desktop")
        type_text(s, "-k Escape"); s.pump(0.3); s.tap(100, 672); s.pump(0.5)
        type_text(s, "docs.example.com/a", "-k Return", "My docs", "-k Return")
        s.wait(lambda: os.path.exists(f"{folder}/web-docs-example-com.desktop"), "the new app")
        entry = open(f"{folder}/web-docs-example-com.desktop").read()
        assert "Name=My docs\n" in entry and '--app "https://docs.example.com/a"' in entry, entry
        s.pump(0.6); s.shot("test-website")
        s.swipe(500, 700, 500, 100); s.pump(0.8); s.swipe(500, 700, 500, 100); s.pump(1.2); s.shot("test-websites-known")
        for x in (90, 270, 600, 90): s.tap(x, 558); s.pump(0.8)  # three of the common ones, and the first away again
        s.shot("test-websites-known"); assert sorted(os.listdir(folder)) == ["web-classroom-google-com.desktop", "web-docs-example-com.desktop", "web-mail-google-com.desktop"], os.listdir(folder)
        s.send("home"); s.pump(1); assert pixel(s.shot("test-websites-home"), 1008, 1276) == ACCENT, "no second page: they are not on the home screen"
        assert not qml(s), qml(s)


def test_other_apps_run_in_the_sandbox():
    with ShellSession() as s:
        ready(s)
        # Installed while the shell runs, like by apk.
        write(f"{s.home}/share/applications/org.test.Guest.desktop", "[Desktop Entry]\nType=Application\nName=Zguest\nExec=foot -c /dev/null --app-id org.test.Guest\n")
        s.pump(1.2); s.tap(860, 180); s.wait(lambda: ("typing", "on") in s.events, "search field")
        subprocess.run(["wtype", "zguest"], env=s.env, check=True); s.pump(0.4)
        subprocess.run(["wtype", "-k", "Return"], env=s.env, check=True)
        s.wait(lambda: active_app(s) == "org.test.Guest", "the guest")
        call = open(f"{s.home}/bwrap.log").read()
        assert f"{s.home}/.local/share/elios/apps/org.test.Guest {s.home} " in call and "Documents" not in call and "--unshare-net" not in call, call
        group = f"{s.root}/sys/fs/cgroup/elios/apps/org.test.Guest"
        total = int(open("/proc/meminfo").readline().split()[1]) * 1024
        assert s.read(f"{group}/cgroup.procs").isdigit() and int(s.read(f"{group}/memory.max")) == total // 2 and s.read(f"{group}/pids.max") == "256"
        s.ok(f"close {s.active}"); s.start("elios-settings"); s.pump(0.8)
        s.tap(120, 28 + 60 + 10 * 48 + 23); s.pump(0.8); s.tap(600, 350); s.pump(0.5); s.shot("test-settings-apps")  # below Browser, Canvas and YouTube
        s.tap(964, 412); s.pump(0.4); s.tap(964, 474); s.pump(0.6)  # no network, but the files
        s.ok(f"close {s.active}"); s.pump(0.5); os.remove(f"{s.home}/bwrap.log")
        s.tap(860, 180); s.pump(0.5); subprocess.run(["wtype", "zguest"], env=s.env); s.pump(0.4)
        subprocess.run(["wtype", "-k", "Return"], env=s.env)
        s.wait(lambda: active_app(s) == "org.test.Guest", "the guest again")
        call = open(f"{s.home}/bwrap.log").read()
        assert "--unshare-net" in call and f"--bind-try {s.home}/Documents {s.home}/Documents " in call, call


def type_text(s, *what):
    for w in what:
        subprocess.run(["wtype", *w.split(" ", 1)] if w.startswith("-k ") else ["wtype", w], env=s.env, check=True); s.pump(0.15)


def setting(s, name):
    """A saved setting, or None. Settings are written a moment after they change."""
    return next((l.split("=", 1)[1] for l in open(f"{s.home}/.config/elios/settings.conf").read().splitlines() if l.startswith(name + "=")), None)


def test_notes():
    with ShellSession() as s:
        folder = f"{s.home}/Documents/Notes"
        files = lambda: sorted(os.listdir(folder)) if os.path.isdir(folder) else []
        ready(s); s.start("elios-notes"); s.pump(0.6); s.tap(986, 58)  # +
        s.wait(lambda: ("typing", "on") in s.events, "the new note"); assert files() == []
        type_text(s, "Shopping", "-k Return"); s.tap(818, 58); s.pump(0.2)  # a list
        type_text(s, "Milk", "-k Return", "Bread", "-k Return", "-k Return", "Before six")
        body = lambda: open(f"{folder}/{files()[0]}").read() if files() else ""
        s.wait(lambda: body() == "Shopping\n☐ Milk\n☐ Bread\nBefore six", f"the file; {files()} {body()!r}")
        s.shot("test-notes-typing")
        s.tap(368, 163); s.wait(lambda: "☑ Milk" in body(), f"a tick; {body()!r}"); s.shot("test-notes")
        s.tap(368, 163); s.wait(lambda: "☐ Milk" in body(), "no tick")
        # A second one, left at once: no empty file. Closing keeps the last letters.
        s.tap(986, 58); s.pump(0.3); s.tap(150, 190); s.pump(1.2); assert len(files()) == 1, files()
        s.tap(700, 350); s.pump(0.3); type_text(s, "!"); s.ok(f"close {s.active}"); s.wait(lambda: body().endswith("!"), f"the last letter; {body()!r}")


def test_over_wifi_from_the_apps():
    """Pictures, Reader and Notes offer what they show, too."""
    import http.client
    def offered(place, name):
        """After a tap there, does another device get this file? Then the server ends with the page."""
        s.pump(0.5); s.tap(*place); s.pump(1.2); s.shot(f"test-air-from-{s.active}")
        code = s.read(f"{s.home}/bwrap.log").split("/exchange ")[-1].split()[0]
        ports = {int(x.split()[1].split(":")[1], 16) for x in open("/proc/net/tcp6").readlines()[1:] if x.split()[3] == "0A"}
        def page(port):
            c = http.client.HTTPConnection("127.0.0.1", port, timeout=5); c.request("GET", f"/{code}"); return c.getresponse().read().decode()
        found = [p for p in ports if p >= 1024 and name in page(p)]; assert found, (name, ports)
        type_text(s, "-k Escape"); s.pump(0.6)
        try: page(found[0]); assert False, "it goes on after the page is closed"
        except OSError: pass
    with ShellSession() as s:
        write(f"{s.home}/Documents/Notes/a.txt", "An essay\nWater.\n"); os.makedirs(f"{s.home}/Pictures", exist_ok=True)
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "color=red:s=400x200", "-frames:v", "1", f"{s.home}/Pictures/sunset.png"], check=True)
        make_pdf(f"{s.home}/Documents/plain.pdf", [("One", ["Words"], BLUE)])
        ready(s); s.start("elios-viewer", f"{s.home}/Pictures/sunset.png"); s.pump(1.0); offered((930, 58), "sunset.png")
        s.start("elios-reader", f"{s.home}/Documents/plain.pdf"); s.pump(1.5); s.tap(986, 58); offered((830, 720), "plain.pdf")
        s.start("elios-notes"); s.pump(1.0); s.tap(874, 58); s.pump(0.6); s.tap(666, 422); s.pump(1.5); s.shot("test-air-notes-made"); offered((512, 383), "An essay.pdf")
        assert not qml(s), qml(s)


def test_pictures_become_a_pdf():
    """Photos of written work as one PDF: a page each, in the order of the taps. One that can't be read is said, not left out."""
    with ShellSession(config="timeZone=America/Chicago\n") as s:
        d = f"{s.home}/Pictures/Homework"; os.makedirs(d); row = lambda n: 115 + 60 * n
        for n, (color, size) in enumerate((("red", "3000x4000"), ("blue", "4000x3000"), ("lime", "300x200"))):
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", f"color={color}:s={size}", "-frames:v", "1", f"{d}/{n}.png"], check=True)
        write(f"{d}/3.png", "no picture"); write(f"{d}/4.txt", "text")
        listed = lambda: sorted(n for n in os.listdir(d) if not n[0].isdigit())
        def several(first, *more): s.send(f"touch down 1 300 {row(first)}"); s.pump(1.1); s.send("touch up 1"); s.pump(0.3); [s.tap(300, row(n)) for n in more]; s.pump(0.3)
        ready(s); s.start("elios-files", d); s.pump(0.8); several(1, 0, 2); s.shot("test-bind")
        s.tap(730, 734); s.wait(lambda: listed() == ["Homework.pdf"], "the PDF", 20)
        pdf = office.Helper(f"{d}/Homework.pdf"); assert [round(v, 2) for v in pdf.info["shapes"]] == [0.77, 1.29, 0.77], pdf.info
        for page, color in enumerate(((255, 0, 0), (0, 0, 255), (0, 255, 0))):  # blue, red, lime as BGR
            w, h, data = pdf.draw(page); at = (h // 2 * w + w // 2) * 4; assert near(tuple(data[at:at + 3]), color, 12) and near(tuple(data[:3]), (255, 255, 255)), (page, data[at:at + 3], data[:3])
        s.pump(0.5); several(0, 3); s.tap(730, 734); s.pump(1.5); s.shot("test-bind-broken"); assert listed() == ["Homework.pdf"], listed()
        s.tap(986, 58); s.pump(0.3); s.start("elios-files", d); s.pump(0.8); s.tap(985, row(0)); s.pump(0.6); s.shot("test-bind-one")
        assert not qml(s), qml(s)


def test_study_cards():
    """A note with lines like "word – meaning" is a pile of cards: by touch, then with keys."""
    def lit(name, *places):
        """Which of these places are in the color of the likeliest choice?"""
        s.pump(0.4); shot = s.shot(f"test-cards-{name}"); return [near(pixel(shot, 2 * x, 2 * y), ACCENT) for x, y in places]
    left, right, first = (200, 700), (900, 700), (340, 386)  # turn or answer; the choices at the end
    with ShellSession() as s:
        write(f"{s.home}/Documents/Notes/bio.txt", "Biology\nmitosis – division of a cell\nosmosis – water through a membrane\nATP: what cells spend\n")
        ready(s); s.start("elios-notes"); s.pump(1.0); s.tap(762, 58); assert lit("front", left, right) == [True, True]
        s.tap(512, 714); assert lit("back", left, right) == [False, True]                      # turned
        s.tap(260, 714); assert lit("next", left, right) == [True, True]                       # not yet
        for _ in range(2): s.tap(512, 400); s.pump(0.3); s.tap(760, 714); s.pump(0.3)             # the card itself turns it, too
        assert lit("last", left, right) == [True, True], "what wasn't known did not come back"
        type_text(s, "-k space", "-k Right"); assert lit("done", left, first) == [False, True]
        s.tap(512, 398); assert lit("again", left, right) == [True, True]                      # that one again
        type_text(s, "-k space", "-k space"); assert lit("all", left, first) == [False, False]
        s.tap(512, 434)                                                                       # now all three
        for _ in range(2): type_text(s, "-k space", "-k space")
        assert lit("third", left, right) == [True, True], "all again was not all"
        type_text(s, "-k Escape"); s.pump(0.4); assert lit("back-in-note", left, (970, 45)) == [False, True]
        assert open(f"{s.home}/Documents/Notes/bio.txt").read().endswith("spend\n") and not qml(s), qml(s)


def test_a_note_becomes_a_file_to_hand_in():
    essay = ("My *Garden* & I\n\n# Soil\nBeans want **warm** soil; 2 * 3 * 4 stays. \\*So* does this.\n" + "Water comes in the evening, and the wall keeps the day's warmth for the beans. " * 9 + "\n- a spade\n- a *small* fork\n"
             "1. Dig\n2. Sow\nThen wait.\n1. Eat\n## Tools <b>\n☐ Buy seeds\n" + "\n".join(f"Row {n} of the beans." for n in range(1, 60)))
    with ShellSession(config="timeZone=America/Chicago\n") as s:
        down = f"{s.home}/Downloads"; os.makedirs(f"{s.home}/Documents/Notes"); write(f"{s.home}/Documents/Notes/a.txt", essay)
        ready(s); s.start("elios-notes"); s.pump(1.0); s.shot("test-paper-note")
        listed = lambda: sorted(os.listdir(down)) if os.path.isdir(down) else []
        s.tap(874, 58); s.pump(0.6); s.shot("test-paper"); s.tap(404, 422); s.wait(lambda: listed() == ["My Garden & I.docx"], f"the Word file; {listed()}"); s.pump(0.5); s.shot("test-paper-made")
        s.tap(512, 447); s.pump(0.4); s.tap(874, 58); s.pump(0.6); s.tap(666, 353); s.pump(0.3); s.tap(620, 422); s.wait(lambda: len(listed()) == 2, "the PDF"); assert setting(s, "doubleSpaced") == "true"
        for name in listed(): shutil.copy(f"{down}/{name}", "/work/shots/")
        word, pdf = office.Helper(f"{down}/My Garden & I.docx"), office.Helper(f"{down}/My Garden & I.pdf")
        assert [(e["level"], e["title"]) for e in word.info["outline"]] == [(0, "Soil"), (1, "Tools <b>")], word.info
        for text in ("My Garden & I", "warm soil; 2 * 3 * 4 stays. *So* does this.", "Row 59 of the beans."):
            assert word.find(text) and pdf.find(text), text
        assert word.find("2.\u00a0\u00a0Sow") and len(word.find("1.\u00a0\u00a0Eat")) == 1, "the second list goes on counting"
        # An inch of margin; a list is moved in by less than half an inch; the heading stands close below the title.
        place = lambda text: next(iter(pdf.find(text).values()))[0]
        assert abs(place("Then wait")[0] - 1 / 8.5) < 0.002 and 0.02 < place("a spade")[0] - 1 / 8.5 < 0.06 and place("Soil")[1] < 0.17, (place("a spade"), place("Soil"))
        assert abs(pdf.info["shapes"][0] - 11 / 8.5) < 0.01 and len(pdf.info["shapes"]) in (3, 4), pdf.info["shapes"]  # Letter; double spaced
        assert not qml(s), qml(s)


def test_clock_alarm_rings():
    with ShellSession(config="timeZone=Asia/Tokyo\n") as s:
        ready(s); s.start("elios-clock"); s.pump(0.6); s.shot("test-clock-empty"); s.tap(986, 58); s.pump(0.4)
        s.tap(431, 218); s.pump(0.4); s.tap(593, 218); s.pump(0.4); s.tap(272, 288); s.pump(0.2); s.shot("test-clock-edit")  # 08:01 on Mondays
        s.tap(972, 58); s.wait(lambda: setting(s, "alarms") == "1|08:01|1|on|", f"the alarm; {setting(s, 'alarms')}")
        # One for the next minute, written by hand as the app would.
        now = time.time() + 9 * 3600; soon = time.strftime("%H:%M", time.gmtime(now - now % 60 + 60))
        s.ok(f"close {s.active}"); s.pump(0.4); path = f"{s.home}/.config/elios/settings.conf"
        text = open(path).read().replace("alarms=1|08:01|1|on|", f"alarms=1|08:01|1|on|, 2|{soon}||on|Tea"); open(path + ".new", "w").write(text); os.rename(path + ".new", path)
        s.pump(0.3); s.send("key power"); s.wait(lambda: s.read(f"{s.light}/bl_power") == "4", "screen off")
        s.wait(lambda: s.read(f"{s.light}/bl_power") == "0", "the alarm to light the screen", 70); s.pump(0.8); s.shot("test-ringing")
        assert "2|" + soon + "||off|Tea" in setting(s, "alarms"), setting(s, "alarms")
        s.tap(512, 702); s.swipe(500, 766, 500, 450); s.pump(0.3); assert s.apps == []  # nothing below can be reached
        s.tap(640, 612); s.pump(0.6); s.shot("test-ringing-stopped"); s.swipe(512, 700, 512, 400); ready(s)


def test_timer_rings_over_the_lock():
    with ShellSession(pin="2468", config=f"timerEnd={(time.time() + 5) * 1000:.0f}\n") as s:
        s.wait(lambda: near(pixel(s.shot(), 2 * PAD[0] - 60, 2 * PAD[1]), SURFACE), "PIN pad", 15)
        s.wait(lambda: near(pixel(s.shot(), 1024, 1224), ACCENT), "Stop on the lock screen", 10); s.shot("test-ringing-locked")
        s.tap(512, 612); s.pump(0.6)
        assert near(pixel(s.shot(), 2 * PAD[0] - 60, 2 * PAD[1]), SURFACE) and ("locked", "off") not in s.events, "stopping must not unlock"


def test_timer_and_stopwatch():
    with ShellSession() as s:
        ready(s); s.start("elios-clock"); s.pump(0.6); s.tap(793, 58); s.pump(0.5); s.shot("test-timer-set")
        s.tap(512, 482); s.wait(lambda: float(setting(s, "timerEnd") or 0) > time.time() * 1000 + 290000, "five minutes"); s.pump(0.6); s.shot("test-timer")
        s.tap(512, 642); s.wait(lambda: float(setting(s, "timerLeft") or 0) > 290000 and setting(s, "timerEnd") is None, "paused")
        s.tap(372, 642); s.wait(lambda: setting(s, "timerLeft") is None, "cancelled")
        s.tap(950, 58); s.pump(0.4); s.tap(592, 642); s.pump(1.2); s.tap(432, 642); s.wait(lambda: setting(s, "stopwatchLaps"), "a lap"); s.pump(0.4); s.shot("test-stopwatch")
        assert 900 < float(setting(s, "stopwatchLaps")) < 4000, setting(s, "stopwatchLaps")


def test_calendar():
    with ShellSession() as s:
        path = f"{s.home}/Documents/Calendar.ics"; text = lambda: open(path).read() if os.path.exists(path) else ""
        ready(s); s.start("elios-calendar"); s.pump(0.8); s.tap(986, 58)
        s.wait(lambda: ("typing", "on") in s.events, "the title"); type_text(s, "Dentist", "-k Return"); s.pump(0.6); s.shot("test-calendar-edit")
        s.tap(50, 200); s.pump(0.3)  # the first Monday's cell: another day
        s.tap(972, 58); s.wait(lambda: "SUMMARY:Dentist" in text(), "the event"); s.pump(0.4); s.shot("test-calendar")
        t = time.localtime(); assert f"DTSTART:{t.tm_year}{t.tm_mon:02}" not in text() or t.tm_mday < 8 or f"DTSTART:{time.strftime('%Y%m%d')}" not in text(), text()
        s.tap(780, 170); s.pump(0.5); s.swipe(800, 700, 800, 150); s.swipe(800, 700, 800, 150); s.pump(0.9); s.shot("test-calendar-delete")
        s.tap(790, 712); s.wait(lambda: "Dentist" not in text(), "it to go")


def test_a_calendar_that_is_followed():
    """By its address: fetched, shown read-only, fetched again only if it changed, and kept when the site is away."""
    import http.server, json, threading
    asked = []; now = time.localtime(); day = time.strftime("%Y%m%d"); title = ["Essay"]
    class Answer(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            asked.append((self.path, self.headers["If-None-Match"], self.headers["User-Agent"]))
            tag = f'"{title[0]}"'
            if self.path != "/feeds/calendars/user_x.ics": self.send_response(404); self.end_headers(); return
            if self.headers["If-None-Match"] == tag: self.send_response(304); self.end_headers(); return
            body = (f"BEGIN:VCALENDAR\r\nX-WR-CALNAME:School\r\nBEGIN:VEVENT\r\nUID:1\r\nDTSTART;VALUE=DATE;VALUE=DATE:{day}\r\nSUMMARY:{title[0]}\r\n"
                    f"DESCRIPTION:Two pages\\, by hand\r\nURL:https://127.0.0.1/calendar?include_contexts=course_5&month=1#assignment_7\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n").encode()
            self.send_response(200); self.send_header("ETag", tag); self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)
        def log_message(self, *a): pass
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Answer); threading.Thread(target=server.serve_forever, daemon=True).start()
    address = f"http://127.0.0.1:{server.server_port}/feeds/calendars/user_x.ics"
    with ShellSession() as s:
        folder = f"{s.home}/.local/share/elios/calendars"
        state = lambda: next(iter(json.load(open(f"{folder}/state.json")).values()), {}) if os.path.exists(f"{folder}/state.json") else {}
        ready(s); s.start("elios-calendar"); s.pump(0.8); s.tap(914, 58); s.pump(0.5); s.shot("test-calendars")
        s.tap(780, 240); s.wait(lambda: ("typing", "on") in s.events, "the address"); s.pump(0.5); s.shot("test-calendar-follow")
        type_text(s, address)
        s.pump(0.4); s.shot("test-calendar-address"); s.tap(972, 58)
        s.wait(lambda: state().get("got"), "the calendar", 10); s.pump(0.8); s.shot("test-calendar-followed")
        assert state()["title"] == "School" and asked[0][1:] == (None, "EliOS-Calendar"), (state(), asked)
        assert os.stat(folder).st_mode & 0o77 == 0, "others can read the address"
        title[0] = "Longer essay"; s.tap(780, 312); s.wait(lambda: len(asked) >= 2, "a second time"); s.pump(0.8)
        s.tap(780, 312); s.wait(lambda: len(asked) >= 3, "a third time"); assert asked[2][1] == '"Longer essay"', asked
        s.tap(34, 58); s.pump(0.5); s.shot("test-calendar-others"); s.tap(780, 170); s.pump(0.5); s.shot("test-calendar-read")
        s.tap(780, 224); log = f"{s.home}/bwrap.log"; s.wait(lambda: os.path.exists(log) and "elios-web" in open(log).read(), "its page")
        assert "--id web-canvas --app canvas https://127.0.0.1/courses/5/assignments/7" in open(log).read(), open(log).read()[-400:]
        assert not os.path.exists(f"{s.home}/Documents/Calendar.ics"), "it got into the user's own calendar"
        assert not qml(s), qml(s)
    server.shutdown()


def test_sketch_and_pictures():
    with ShellSession() as s:
        folder = f"{s.home}/Pictures/Sketches"; files = lambda: os.listdir(folder) if os.path.isdir(folder) else []
        ready(s); s.start("elios-sketch"); s.pump(0.6); s.tap(986, 58); s.pump(0.6)
        s.swipe(200, 500, 500, 200); s.swipe(500, 200, 800, 500); s.pump(0.2); s.shot("test-sketch")
        ink = lambda x, y: pixel(s.shot(), 2 * x, 2 * y)
        assert max(ink(350, 350)) < 80 and min(ink(350, 450)) > 240, (ink(350, 350), ink(350, 450))
        s.tap(872, 58); s.pump(0.3); assert min(ink(650, 350)) > 240, "undo"  # the second stroke
        s.tap(929, 58); s.pump(0.3); assert max(ink(650, 350)) < 80, "redo"
        s.tap(34, 58); s.wait(files, "the file"); s.pump(0.8); s.shot("test-sketches"); s.ok(f"close {s.active}")
        s.start("elios-viewer"); s.pump(1.0); s.shot("test-pictures"); s.tap(110, 180); s.pump(0.8); s.shot("test-picture")
        s.tap(986, 58); s.pump(0.4); s.shot("test-picture-trash"); s.tap(512, 320); s.wait(lambda: files() == [], "the trash")


def test_pictures_are_decoded_elsewhere():
    """In the sandbox: photos turned as the camera was, WebP, drawings; what is damaged or ends the decoder takes nothing else with it."""
    with ShellSession() as s:
        d = f"{s.home}/Pictures"; os.makedirs(d, exist_ok=True); made = []
        def add(name, data=None, *how):  # the newest comes first
            path = f"{d}/{name}"
            if data is None: subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", how[0], "-frames:v", "1", *how[1:], path], check=True)
            else: open(path, "wb").write(data)
            os.utime(path, (1e9 - len(made),) * 2); made.append(name)
        two = "color=red:s=400x200,drawbox=x=200:w=200:h=200:color=blue:t=fill"
        add("turned.jpg", None, two, "-q:v", "2")
        exif = b"Exif\0\0MM\0*\0\0\0\x08\0\x01\x01\x12\0\x03\0\0\0\x01\0\x06\0\0\0\0\0\0"  # "turn it by 90 degrees to the right"
        jpg = open(f"{d}/turned.jpg", "rb").read(); made.clear(); add("turned.jpg", jpg[:2] + b"\xff\xe1" + struct.pack(">H", len(exif) + 2) + exif + jpg[2:])
        add("broken.jpg", jpg[:300] + bytes(range(256)) * 9)
        add("web.webp", None, "color=lime:s=3000x3000")
        add("empty.png", b"")
        add("drawing.svg", b"<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10'><rect width='10' height='10' fill='#ffff00'/></svg>")
        ready(s); s.start("elios-viewer"); s.pump(1.6); shot = s.shot("test-pictures-kinds")
        at = lambda column, dx=0, dy=0: pixel(shot, 2 * (16 + 200 * column + 95) + dx, 2 * (88 + 95) + dy)
        assert near(at(0, 0, -100), (254, 0, 0), 12) and near(at(0, 0, 100), (0, 0, 254), 12), ("turned", at(0, 0, -100), at(0, 0, 100))
        assert near(at(2), (0, 255, 0), 12) and near(at(4), (255, 255, 0)), (at(2), at(4))
        calls = [l for l in open(f"{s.home}/bwrap.log") if l.rstrip().endswith("elios/pictures")]
        assert len(calls) == 1 and "--unshare-net" in calls[0] and s.home not in calls[0].split(" -- ")[0], calls
        # Whatever ends it, the next picture gets a new one.
        subprocess.run(["pkill", "-f", "elios/pictures$"], check=True); s.tap(511, 183); s.pump(1.5); shot = s.shot("test-pictures-after")
        assert near(pixel(shot, 1024, 800), (0, 255, 0), 12), pixel(shot, 1024, 800)
        assert all("can't be shown" in w for w in qml(s)), qml(s)


def make_song(path, tone, seconds, **tags):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", f"sine=frequency={tone}:duration={seconds}:sample_rate=44100", "-ac", "2",
                    *(x for k, v in tags.items() for x in ("-metadata", f"{k}={v}")), path], check=True)


class Speaker:
    """What comes out of the pretend iPad's speakers."""
    def __init__(self, s):
        self.s, self.log = s, f"{s.home}/speaker.log"
        with open(f"{s.home}/.asoundrc", "w") as f:
            f.write('pcm.!default { type plug slave { pcm { type file format raw slave.pcm null file "| python3 /src/tests/fake_speaker.py %s" } rate 44100 format S16_LE channels 2 } }\n' % self.log)

    def tones(self):
        lines = open(self.log).read().splitlines() if os.path.exists(self.log) else []
        return [int(l.split()[2]) for l in lines if l[0].isdigit() and int(l.split()[1]) > 1000]

    def plays(self, hz, timeout=6):  # the tone says which song it is
        new = len(self.tones())
        try:
            self.s.wait(lambda: len(self.tones()) > new + 2 and all(abs(t - hz) <= 20 for t in self.tones()[-2:]), f"{hz} Hz", timeout)
        except AssertionError:
            self.s.shot(f"failed-{hz}-hz"); print(f"now {time.time():.2f}, heard:", open(self.log).read().splitlines()[-60:])
            raise

    def silent(self):
        self.s.pump(2.2); n = len(self.tones()); self.s.pump(0.6)  # the pipe holds over a second
        assert len(self.tones()) == n, "it still plays"


def test_music():
    with ShellSession() as s:
        speaker = Speaker(s); music = f"{s.home}/Music"
        make_song(f"{music}/One/01.mp3", 500, 30, title="First", artist="Ada", album="One", track=1)
        make_song(f"{music}/One/02.m4a", 700, 3, title="Second", artist="Ada", album="One", track=2)
        make_song(f"{music}/One/50% #3?.flac", 900, 30, title="Third", artist="Ada", album="One", track=3)
        make_song(f"{music}/Two/a.ogg", 1100, 30, title="Alone", artist="Bo", album="Two", track=1)
        write(f"{music}/broken.mp3", "not a song")
        # Pictures: one inside a song, one beside it. White, so that in dots they are full.
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "color=white:s=300x300", "-frames:v", "1", f"{music}/Two/cover.png"], check=True)
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", f"{music}/One/01.mp3", "-i", f"{music}/Two/cover.png", "-map", "0", "-map", "1", "-c:a", "copy", "-c:v", "mjpeg", "-disposition:v", "attached_pic",
                        "-metadata:s:v", "comment=Cover (front)", f"{music}/new.mp3"], check=True); os.replace(f"{music}/new.mp3", f"{music}/One/01.mp3")
        ready(s); s.start("elios-music"); s.pump(1.5); shot = s.shot("test-music")
        s.tap(110, 180); s.pump(0.6); s.shot("test-music-album")
        s.tap(600, 118); speaker.plays(500)                          # its first song
        s.tap(400, 724); s.pump(0.8); s.shot("test-music-large")     # the bar
        pid = s.pid("elios-music")
        s.swipe(500, 766, 500, 450); s.pump(0.5); speaker.plays(500)  # goes on in the background
        assert s.read(f"/proc/{pid}/oom_score_adj") == "300", "the first to go when memory is short"
        controls(s); s.pump(0.3); s.shot("test-music-control")
        s.tap(978, 256); speaker.plays(700); speaker.plays(900, 8)   # next; and from there by itself
        s.tap(930, 256); speaker.silent()
        assert s.read(f"/proc/{pid}/oom_score_adj") == "800"
        s.tap(930, 256); speaker.plays(900)
        # An alarm has the speakers for itself, and then the music goes on.
        path = f"{s.home}/.config/elios/settings.conf"; text = open(path).read()
        with open(path + ".new", "w") as f:
            f.write(text + f"timerEnd={int(time.time() + 2) * 1000}\n")
        os.rename(path + ".new", path)
        s.pump(3); speaker.silent(); s.tap(512, 612); speaker.plays(900)
        assert not [w for w in s.warnings() if ".qml" in w], s.warnings()


def test_songs_are_decoded_elsewhere():
    """In the sandbox, not in Music itself, which outlives the decoder and goes on with the next song."""
    with ShellSession() as s:
        speaker = Speaker(s)
        for n, tone in enumerate((500, 700, 900)): make_song(f"{s.home}/Downloads/{n}.{('mp3', 'm4a', 'flac')[n]}", tone, 40)
        ready(s); s.start("elios-music", f"{s.home}/Downloads/0.mp3"); speaker.plays(500); pid = s.pid("elios-music")
        calls = [l for l in open(f"{s.home}/bwrap.log") if "elios/sounds" in l]
        assert len(calls) == 2 and all("--unshare-net" in l and s.home not in l.split(" -- ")[0] for l in calls), calls  # one for tags, one that plays
        assert not re.search("sndfile|faad|libtag|libmp3", s.read(f"/proc/{pid}/maps")), "a decoder in Music"
        def at_work(what="elios/(sounds|pictures)"):
            """The helpers of this Music, not those of the tests beside it."""
            parent, line = {}, {}
            for p in filter(str.isdigit, os.listdir("/proc")):
                try: parent[p] = open(f"/proc/{p}/stat").read().rsplit(")", 1)[1].split()[1]; line[p] = open(f"/proc/{p}/cmdline").read().replace("\0", " ").strip()
                except OSError: pass  # it has just ended
            def ours(p):
                while p in parent and p != str(pid): p = parent[p]
                return p == str(pid)
            return [int(p) for p in line if p != str(pid) and re.search(what, line[p]) and ours(p)]
        s.wait(lambda: len(at_work()) == 1, "those without work to end", 25)
        for tone in (700, 900): [os.kill(p, 15) for p in at_work("elios/sounds playing$") or [1 / 0]]; speaker.plays(tone, 8)


def test_searches_end_and_low_battery_is_told():
    with ShellSession(battery="12") as s:
        log = lambda: open(f"{s.home}/services.log").read()
        ready(s); s.start("elios-settings"); s.pump(0.8); s.tap(120, 170); s.wait(lambda: "discover" in log(), "the search")
        settings = s.active; assert "enough" not in log()
        s.ok("home"); s.wait(lambda: "enough" in log(), "its end in the background")
        s.ok(f"show {settings}"); s.wait(lambda: log().count("discover") == 2, "the next search")
        s.ok("home"); s.pump(0.5)
        write(f"{s.supply}/capacity", "9\n")  # it never was at 10
        until_pixel(s, 300, 52, LINE, "the warning's frame")


def test_a_song_without_sound():
    """It can be opened, but nothing is in it. On repeat that must not keep the processor busy."""
    with ShellSession() as s:
        Speaker(s); make_song(f"{s.home}/Music/empty.wav", 500, 1)
        with open(f"{s.home}/Music/empty.wav", "r+b") as f:
            data = f.read(); at = data.index(b"data"); f.seek(at + 4); f.write(bytes(4)); f.truncate(at + 8)
        ready(s); s.start("elios-music", f"{s.home}/Music/empty.wav"); s.pump(1.5)
        s.tap(400, 724); s.pump(0.8); s.tap(905, 354); s.tap(905, 354); s.tap(752, 354); s.pump(0.5)  # large; repeat this one; play
        pid = s.pid("elios-music"); used = lambda: sum(int(x) for x in open(f"/proc/{pid}/stat").read().rsplit(")", 1)[1].split()[11:13])
        s.shot("test-music-empty"); before = used(); s.pump(2)
        assert used() - before < 20, f"{used() - before} hundredths of a second in two"


def test_pasting_into_the_terminal():
    with ShellSession() as s:
        ready(s); s.run("wl-copy", "echo Grüße"); s.pump(0.6)
        s.start("foot", "-c", "/dev/null", "sh", "-c", f"cat > {s.home}/pasted"); s.pump(0.8); s.tap(400, 200); s.wait(lambda: keyboard_up(s), "the keyboard")
        s.tap(4.5 * 1024 / 12, 768 - 350 + 35); s.pump(0.4); key(s, 1, 10.2); s.shot("test-terminal-paste")
        s.wait(lambda: s.read(f"{s.home}/pasted") == "echo Grüße", f"the text; {s.read(f'{s.home}/pasted')!r}", 3)


def test_music_from_files():
    with ShellSession(config="screenOffSeconds=600\nsleepSeconds=5\n") as s:
        speaker = Speaker(s)
        make_song(f"{s.home}/Downloads/a.opus", 500, 60); make_song(f"{s.home}/Downloads/b.wav", 800, 4)
        ready(s); s.start("elios-music", f"{s.home}/Downloads/a.opus"); speaker.plays(500); s.pump(0.6); s.shot("test-music-file")
        # Headphones: it goes over to them, and stops when they are taken off.
        route = f"{s.home}/.config/alsa/asoundrc"
        opened = lambda: open(speaker.log).read().count("open")
        write(route, "# test\n"); s.wait(lambda: opened() == 2, "the new device"); speaker.plays(500)
        os.remove(route); speaker.silent()
        subprocess.run(["gdbus", "call", "--session", "-d", "org.mpris.MediaPlayer2.elios", "-o", "/org/mpris/MediaPlayer2", "-m",
                        "org.mpris.MediaPlayer2.Player.SetPosition", "/x", "58000000"], env=s.env, check=True, stdout=subprocess.PIPE)
        subprocess.run(["gdbus", "call", "--session", "-d", "org.mpris.MediaPlayer2.elios", "-o", "/org/mpris/MediaPlayer2", "-m",
                        "org.mpris.MediaPlayer2.Player.Play"], env=s.env, check=True, stdout=subprocess.PIPE)
        speaker.plays(500); speaker.plays(800, 8); s.pump(4); speaker.silent()  # and after the last song it ends


RED, GREEN, BLUE = (1, 0, 0), (0, 0.6, 0), (0, 0, 1)


def test_reader():
    with ShellSession() as s:
        docs = f"{s.home}/Documents"; colours = (RED, GREEN, BLUE)
        make_pdf(f"{docs}/Garden 100% #1.pdf", [(f"Chapter {n + 1}", [f"This is page {n + 1}."] + ["Beans want warm soil and a wall to the south."] * 12 + (["A hedgehog lives here."] if n == 40 else []), colours[n % 3]) for n in range(60)],
                 outline=[("Beginnings", 0), ("Middle", 30), ("End", 59)], links=[(0, 7)])
        make_pdf(f"{docs}/plain.pdf", [("Secret", ["Hidden words"], BLUE)])
        subprocess.run(["qpdf", "--encrypt", "open sesame", "owner", "256", "--", f"{docs}/plain.pdf", f"{docs}/locked.pdf"], check=True); os.remove(f"{docs}/plain.pdf")
        with open(f"{docs}/broken.pdf", "wb") as f:
            f.write(b"%PDF-1.7\nnothing here")
        stamp = time.time()
        for i, n in enumerate(("Garden 100% #1", "locked", "broken")):
            os.utime(f"{docs}/{n}.pdf", (stamp - i * 100,) * 2)
        bar = lambda: pixel(s.shot(), 1024, 200)  # the coloured bar at the top of a page, when a page starts at the top
        page = lambda c, name: s.wait(lambda: near(bar(), tuple(round(v * 255) for v in c), 12), f"{name}, not {bar()}", 8)
        kept = lambda: s.read(f"{s.home}/.local/share/elios/reader.json") if os.path.exists(f"{s.home}/.local/share/elios/reader.json") else ""
        ready(s); s.start("elios-reader"); s.pump(2.0); s.shot("test-reader-shelf")
        s.tap(100, 180); page(RED, "page 1"); s.shot("test-reader")
        args = [l for l in open(f"{s.home}/bwrap.log").read().splitlines() if "/usr/libexec/elios/pages --size" in l]
        assert args and "--unshare-net" in args[0] and "--clearenv" in args[0] and s.home not in args[0].split(" -- ")[0], args
        s.tap(929, 58); s.wait(lambda: near(pixel(s.shot(), 1024, 700), GROUND), "the paper in the screen's colour"); s.shot("test-reader-night"); s.tap(929, 58); page(RED, "its own colours")
        s.tap(250, 88 + 235); page(GREEN, "the link to page 8")          # 7 % 3 = 1
        s.tap(986, 58); s.pump(0.5); s.shot("test-reader-contents")
        s.tap(800, 88 + 72 + 24 + 48); page(RED, "the chapter on page 31")
        # Search goes on through the pages by itself.
        s.tap(872, 58); s.wait(lambda: ("typing", "on") in s.events, "the search"); type_text(s, "hedgehog"); s.pump(0.3)
        subprocess.run(["wtype", "-k", "Return"], env=s.env, check=True)
        s.wait(lambda: '"page":40' in kept(), "page 41 to be remembered", 10); s.shot("test-reader-found")
        s.tap(34, 58); s.pump(0.3)
        # The program that reads the file dies: the next page is there all the same.
        os.kill(int(s.pid("pages")), 9); s.pump(0.3)
        s.swipe(512, 600, 512, 200); s.pump(1.5); shot = s.shot("test-reader-again")
        column = [max(pixel(shot, 1024, y)) > 200 for y in range(180, 1530, 30)]; assert sum(column) > 38, f"no page after the crash: {column}"  # a line of text or two may lie on it
        s.tap(512, 400); s.pump(0.05); s.tap(512, 400); s.pump(1.5); s.shot("test-reader-zoomed")
        s.tap(34, 58); s.pump(1.0); s.shot("test-reader-shelf-2"); s.tap(270, 180); s.pump(1.0)
        s.tap(512, 88 + 60 + 65); s.wait(lambda: ("typing", "on") in s.events, "the password field"); type_text(s, "open", "-k Return"); s.pump(0.8); s.shot("test-reader-locked")
        type_text(s, "open sesame", "-k Return"); page(BLUE, "the locked document"); s.shot("test-reader-unlocked")
        s.tap(34, 58); s.pump(0.8); s.tap(440, 180); s.pump(1.0); s.shot("test-reader-broken")
        assert not [w for w in s.warnings() if ".qml" in w], s.warnings()


def test_writing_on_a_pdf():
    """A worksheet: written on by touch, kept beside it, and handed in as a new PDF with the writing in its pages."""
    with ShellSession() as s:
        docs = f"{s.home}/Documents"; sheet = f"{docs}/Worksheet.pdf"; kept = f"{s.home}/.local/share/elios/marks"
        make_pdf(sheet, [(f"Question {n + 1}", ["Why do beans climb?"], c) for n, c in enumerate((RED, GREEN, BLUE))]); before = open(sheet, "rb").read()
        ready(s); s.start("elios-reader", sheet); s.pump(2.0); s.shot("test-write-before")
        s.tap(818, 58); s.pump(0.6); s.shot("test-write-tools")
        at = lambda x, y: pixel(s.shot(), 2 * x, 2 * y)
        def draw(*points):
            s.send(f"touch down 1 {points[0][0]} {points[0][1]}")
            for x, y in points[1:]: s.send(f"touch move 1 {x} {y}"); s.pump(0.02)
            s.send("touch up 1"); s.pump(0.2)
        draw(*[(300 + 4 * i, 400) for i in range(100)]); s.pump(0.5); assert max(at(500, 400)) < 90, f"no line {s.warnings()}"
        draw(*[(300 + 4 * i, 500) for i in range(100)]); s.shot("test-write-lines")
        s.tap(798, 58); s.pump(0.3); assert min(at(500, 500)) > 240, "undo"
        s.tap(854, 58); s.pump(0.3); assert max(at(500, 500)) < 90, "redo"
        s.tap(363, 734); draw((500, 470), (500, 485), (500, 500), (500, 520)); assert min(at(400, 500)) > 240, "the eraser"; assert max(at(500, 400)) < 90
        s.tap(309, 734); s.pump(0.2); s.tap(300, 600); s.wait(lambda: ("typing", "on") in s.events, "the place for text"); type_text(s, "They want light", "-k Return"); s.pump(0.6); s.shot("test-write-text")
        # Two fingers move the pages, and write nothing.
        marks = lambda: json.load(open(f"{kept}/{os.listdir(kept)[0]}"))["marks"]
        s.pump(1.3); assert [m["kind"] for m in marks()] == ["pen", "text"], marks()
        s.send("touch down 1 400 600"); s.send("touch down 2 600 600")
        for i in range(1, 21): s.send(f"touch move 1 400 {600 - 10 * i}"); s.send(f"touch move 2 600 {600 - 10 * i}"); s.pump(0.02)
        s.send("touch up 1"); s.send("touch up 2"); s.pump(1.5); s.shot("test-write-moved"); assert max(at(500, 200)) < 90, "the line went along"
        assert len(marks()) == 2, "two fingers wrote"
        s.tap(948, 58); made = f"{docs}/Worksheet (written).pdf"; s.pump(2); s.shot("test-write-saving"); s.wait(lambda: os.path.exists(made), "the new PDF", 4); s.pump(0.5); s.shot("test-write-saved")
        assert open(sheet, "rb").read() == before, "the original has changed"
        calls = [l for l in open(f"{s.home}/bwrap.log") if "elios/stamp" in l]; assert calls and "--unshare-net" in calls[0] and s.home not in calls[0].split(" -- ")[0], calls
        pdf = office.Helper(made); assert list(pdf.find("They want light")) == [0] and list(pdf.find("Question 3")) == [2], pdf.first
        # The line stands where it was drawn: the paper is 900 wide, at 62, 88.
        w, h, page = pdf.draw(0, 900); dark = lambda x, y: max(page[(y * w + x) * 4:][:3]) < 90; assert dark(500 - 62, 400 - 88) and not dark(500 - 62, 400 - 88 - 8) and not dark(200 - 62, 400 - 88), "the line's place"
        s.tap(512, 360); s.pump(0.3); s.tap(34, 58); s.pump(1.2); s.shot("test-write-read")
        assert max(at(500, 200)) < 90, "it is not shown while reading"
        # The file moves, and the writing is found again.
        s.ok(f"close {s.active}"); s.pump(0.8); os.makedirs(f"{s.home}/Downloads", exist_ok=True); os.rename(sheet, f"{s.home}/Downloads/Other name.pdf"); s.start("elios-reader", f"{s.home}/Downloads/Other name.pdf"); s.pump(2.0); s.shot("test-write-again"); assert max(at(500, 400)) < 90, "it is lost with the name"
        assert not [w for w in s.warnings() if ".qml" in w], s.warnings()


def test_writing_on_difficult_pages():
    """Turned, cropped, with a field over the place, with contents that never tidy up; and 200 damaged files."""
    def pdf(pages):
        parts = ["<</Type/Catalog/Pages 2 0 R>>", "<</Type/Pages/Count %d/Resources<<>>/MediaBox[0 0 600 800]/Kids[%s]>>" % (len(pages), " ".join(f"{3 + 2 * i} 0 R" for i in range(len(pages))))]
        for i, (keys, body) in enumerate(pages): parts += [f"<</Type/Page/Parent 2 0 R/Contents {4 + 2 * i} 0 R{keys}>>", f"<</Length {len(body)}>>stream\n{body}\nendstream"]
        return parts
    def join(parts):
        out, at = b"%PDF-1.7\n", []
        for i, o in enumerate(parts, 1): at.append(len(out)); out += f"{i} 0 obj\n{o}\nendobj\n".encode()
        return out + f"xref\n0 {len(parts) + 1}\n0000000000 65535 f \n".encode() + b"".join(b"%010d 00000 n \n" % a for a in at) + f"trailer<</Size {len(parts) + 1}/Root 1 0 R>>\nstartxref\n{len(out)}\n%%EOF\n".encode()
    pages = [("", ""), ("/Rotate 90", ""), ("/Rotate 180/CropBox[100 200 400 700]", ""), ("/Rotate 270/MediaBox[-50 -70 550 730]", ""), ("", "0.1 0 0 0.1 300 300 cm q q 1 0 0 RG"), ("/CropBox[-100 -100 900 900]/Annots[15 0 R]", "")]
    whole = pdf(pages)
    # The field covers the whole page in white.
    whole += ["<</Type/Annot/Subtype/Widget/FT/Tx/T(a)/F 4/P 13 0 R/Rect[0 0 600 800]/AP<</N 16 0 R>>>>", "<</Type/XObject/Subtype/Form/BBox[0 0 600 800]/Length 26>>stream\n1 1 1 rg 0 0 600 800 re f\nendstream"]
    whole[0] = "<</Type/Catalog/Pages 2 0 R/AcroForm<</Fields[15 0 R]>>>>"
    shapes = [800 / 600, 600 / 800, 500 / 300, 600 / 800, 800 / 600, 800 / 600]
    # The writing: a black square in the upper left corner of each page, 100 to 200 thousandths of its width.
    def sheet(shape): w, h = 600, 600 * shape; return (f"/MediaBox[0 0 {w} {h:.3f}]", f"0 g {w * .1:.2f} {h - w * .2:.2f} {w * .1:.2f} {w * .1:.2f} re f")
    over = join(pdf([sheet(x) for x in shapes]))
    folder = tempfile.mkdtemp(); path = f"{folder}/a.pdf"
    def stamp(data, numbers):
        with open(path, "wb") as f: f.write(data)
        with open(path, "rb") as f:
            return subprocess.run([f"{BUILD}/shell/stamp", numbers], input=over, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=20, close_fds=False, preexec_fn=lambda: (os.dup2(f.fileno(), 3), os.set_inheritable(3, True)))
    good = join(whole); r = stamp(good, "0,1,2,3,4,5"); assert r.returncode == 0 and r.stdout.startswith(b"%PDF-"), (r.returncode, r.stderr)
    with open(f"{folder}/out.pdf", "wb") as f: f.write(r.stdout)
    pdf_ = office.Helper(f"{folder}/out.pdf")
    for i, shape in enumerate(shapes):
        w, h, data = pdf_.draw(i, 400); assert abs(h / w - shape) < 0.01, (i, w, h)
        black = lambda x, y: data[(int(y * 400) * w + int(x * 400)) * 4 + 1] < 60
        assert black(.15, .15) and black(.11, .11) and black(.19, .19) and not any(black(*p) for p in ((.08, .15), (.22, .15), (.15, .08), (.15, .22), (.6, .6))), f"page {i + 1}"
    chance = random.Random(5); codes = {}
    for _ in range(200):
        data = bytearray(good)
        for _ in range(chance.choice((1, 5, 40))): data[chance.randrange(len(data))] = chance.randrange(256)
        code = stamp(bytes(data[:chance.choice((len(data), chance.randrange(len(data))))]), "0,1,2,3,4,5").returncode; codes[code] = codes.get(code, 0) + 1
    assert all(c >= 0 for c in codes), codes; print(codes)
    shutil.rmtree(folder)


def test_books():
    with ShellSession() as s:
        docs = f"{s.home}/Documents"; os.makedirs(docs, exist_ok=True)
        lines = "".join(f"<p>Beans want warm soil, <i>and</i> a wall to the south; row {n}.</p>" for n in range(120))
        make_epub(f"{docs}/x-0042.epub", "The Kitchen Garden", [("Soil", '<p class="loud">See <a href="chapter%202.xhtml#hut">the hut</a>.</p>' + lines), ("Water", lines + '<p id="hut">A caf\u00e9 in the hut.</p>')])
        make_epub(f"{docs}/old.epub", "Old", [("One", "<p>Text.</p>")], ncx=True, cover=(255, 0, 0)); make_epub(f"{docs}/shop.epub", "Shop", [("One", "<p>x</p>")], locked=True, cover=(0, 160, 0))
        write(f"{docs}/torn.epub", "PK\3\4 and nothing")
        stamp = time.time()
        for i, n in enumerate(("x-0042", "old", "shop", "torn")):
            os.utime(f"{docs}/{n}.epub", (stamp - i * 100,) * 2)
        record = f"{s.home}/.local/share/elios/reader.json"
        kept = lambda: json.loads(s.read(record))[f"{docs}/x-0042.epub"] if os.path.exists(record) else {"page": 0, "pages": 0}
        at = lambda: kept()["page"]
        ready(s); s.start("elios-reader"); s.pump(2.5); s.shot("test-books-shelf")
        s.tap(100, 180); s.pump(1.0); s.shot("test-books-cover")
        assert near(pixel(s.shot(), 1024, 700), (0, 0, 255), 12), "the cover"
        real(s, "Right"); s.wait(lambda: at() == 1, "the first page to be remembered", 8); before = kept()["pages"]; s.shot("test-books-page")
        assert kept()["title"] == "The Kitchen Garden"
        # The link is on the second line, under the heading.
        s.tap(196, 251); s.wait(lambda: at() > before / 2, f"the link; {kept()}", 8); page = at()
        # Larger: more pages, and the same text.
        s.tap(815, 58); s.wait(lambda: kept()["pages"] > before, f"larger text; {kept()}", 8); assert at() >= page; s.shot("test-books-larger")
        # What was found has its new place after the program that reads it died.
        s.tap(872, 58); s.wait(lambda: ("typing", "on") in s.events, "the search"); type_text(s, "cafe IN"); s.pump(0.2)
        os.kill(int(s.pid("pages")), 9); s.pump(1.0); subprocess.run(["wtype", "-k", "Return"], env=s.env, check=True); s.pump(1.0); s.shot("test-books-found")
        s.tap(34, 58); s.pump(0.2); s.tap(34, 58); s.pump(1.0); s.shot("test-books-shelf-2")
        s.tap(270, 180); s.pump(0.8); assert near(pixel(s.shot(), 1024, 700), (255, 0, 0), 12), "the second book"; s.tap(34, 58); s.pump(0.8)
        s.tap(440, 180); s.pump(1.0); s.shot("test-books-locked"); s.tap(34, 58); s.pump(0.8); s.tap(610, 180); s.pump(1.0); s.shot("test-books-torn")
        assert "bookSize=120" in open(f"{s.home}/.config/elios/settings.conf").read()
        assert not qml(s), qml(s)


def test_word_and_powerpoint():
    """What is in them is there, in its order; and of hundreds of damaged ones none ends the helper."""
    import random, tempfile
    o = office; row = lambda *cells: "<w:tr>" + "".join(f"<w:tc>{o.p(c)}</w:tc>" for c in cells) + "</w:tr>"
    math = "<w:p><m:oMath><m:sSup><m:e><m:r><m:t>x</m:t></m:r></m:e><m:sup><m:r><m:t>2</m:t></m:r></m:sup></m:sSup><m:f><m:num><m:r><m:t>a+b</m:t></m:r></m:num><m:den><m:r><m:t>c</m:t></m:r></m:den></m:f></m:oMath></w:p>"
    body = (o.p("The Garden", "T") + o.p("Soil &amp; sand", "H1") + o.item("Dig") + o.item("a spade", 1) + o.item("a fork", 1) + o.item("Water") + o.p("Beds", "Mine") + "<w:tbl>" + row("Bed", "Beans") + "</w:tbl>" + math +
            '<w:p><w:del><w:r><w:delText>gone</w:delText></w:r></w:del><w:ins><w:r><w:t>kept</w:t></w:r></w:ins><w:r><w:rPr><w:vanish/></w:rPr><w:t>hidden</w:t></w:r><w:r><w:footnoteReference w:id="2"/></w:r></w:p>' +
            '<w:p><w:r><w:br w:type="page"/></w:r></w:p>' + o.p("On a new page", "H1") + '<w:p><w:r><w:drawing><a:blip r:embed="r4"/></w:drawing></w:r></w:p>')
    with tempfile.TemporaryDirectory() as d:
        word, slides = o.word_parts(body, "a note below"), o.slide_parts([("First & last".replace("&", "&amp;"), [(0, "One"), (1, "Deeper")], "Say hello"), ("", [(0, "No title here")], "")])
        o.save(f"{d}/a.docx", word); o.save(f"{d}/b.pptx", slides)
        h = o.Helper(f"{d}/a.docx"); assert h.info, h.first
        assert [(e["level"], e["title"], e["page"]) for e in h.info["outline"]] == [(0, "Soil & sand", 0), (1, "Beds", 0), (0, "On a new page", 1)], h.info
        top = lambda text: h.find(text)[0][0][1]
        order = [top(t) for t in ("The Garden", "Soil & sand", "1.\u00a0\u00a0Dig", "1.a)\u00a0\u00a0a spade", "1.b)\u00a0\u00a0a fork", "2.\u00a0\u00a0Water", "Beds", "Beans", "x2(a+b)/c", "kept[1]")]
        assert order == sorted(order) and len(set(order)) == len(order), order
        assert not h.find("gone") and not h.find("hidden") and list(h.find("a note below")) == [1] and list(h.find("[1]")) == [0, 1]
        w, _, pixels = h.draw(1); assert any(tuple(pixels[i:i + 3]) == (255, 0, 0) for i in range(0, len(pixels), 4)), "no picture"  # blue comes first
        assert h.end() == 0
        h = o.Helper(f"{d}/b.pptx"); assert [e["title"] for e in h.info["outline"]] == ["1  First & last", "2"], h.info
        assert list(h.find("say hello")) == [0] and list(h.find("no title")) == [1] and h.find("Deeper")[0][0][0] > h.find("One")[0][0][0]; assert h.end() == 0
        table = o.sheet_parts([("Beds &amp; costs", [["Bed", "Paid", "On", "Share", "At", "Hours"], ["Beans", (1234.5, 0), (46382, 1), (0.125, 2), (46382.75, 3), (1.5, 4)], ["Peas", (-3, 0), None, True, "<c r='E3' t='inlineStr'><is><t>inside</t></is></c>", 0.1 + 0.2]], ""),
                               ("Secret", [["not to be seen"]], 'state="hidden"'), ("Wide", [[f"{c} " + "wide " * 3 for c in "ABCDEF"], ["row"] + list(range(101, 106))], ""), ("Long", [[f"line {n}"] for n in range(2100)], "")],
                              ("&quot;$&quot;#,##0.00", "d/m/yyyy", "0.0%", "h:mm", "[h]:mm")); o.save(f"{d}/c.xlsx", table)
        h = o.Helper(f"{d}/c.xlsx"); assert [e["title"] for e in h.info["outline"]] == ["Beds & costs", "Wide", "Long"], h.info
        for text in ("$1,234.50", "−$3.00", "26 Dec 2026", "12.5%", "18:00", "36:00", "TRUE", "inside", "A–D", "E–F", "And 100 more rows."): assert h.find(text), text
        assert not h.find("not to be seen") and h.find("0.3") and not h.find("0.30") and len(sum(h.find("A wide").values(), [])) == 2, "the first column again"
        assert h.find("−$3.00")[0][0][0] > h.find("Paid")[0][0][0], "numbers stand at the right"; assert h.end() == 0
        dice = random.Random(11); answers = {}
        for n in range(360):
            parts = dict((word, slides, table)[n % 3]); name = dice.choice([k for k in parts if k.endswith((".xml", ".rels"))]); data = bytearray(parts[name].encode() if isinstance(parts[name], str) else parts[name])
            for _ in range(dice.choice((1, 3, 12))):
                at = dice.randrange(len(data) + 1); kind = dice.randrange(4)
                if kind == 0: data[at:at + dice.randrange(1, 60)] = b""
                elif kind == 1: data[at:at] = data[dice.randrange(len(data) + 1):][:dice.randrange(1, 200)]
                elif kind == 2: data[at:at + 1] = dice.randbytes(1)
                else: data[at:at] = dice.choice((b'"-1"', b"99999999999", b"&lt;", b"<w:p>" * 300, b"%9"))
            parts[name] = bytes(data); o.save(f"{d}/bad{n}", parts)
        def look(n):
            h = o.Helper(f"{d}/bad{n}")
            if h.info:
                for page in range(min(3, len(h.info["shapes"]))): assert h.draw(page), (n, page)
                h.ask("links 0"); assert h.line().startswith("links"); h.find("a")
            assert h.end() == 0, f"file {n} ended the helper"
            return h.first.split(" ")[0]
        with concurrent.futures.ThreadPoolExecutor(4) as four:
            for answer in four.map(look, range(360)): answers[answer] = answers.get(answer, 0) + 1
        assert set(answers) <= {"info", "broken"} and answers["info"] > 40, answers
    with ShellSession() as s:
        docs = f"{s.home}/Documents"; o.save(f"{docs}/Garden.docx", word); o.save(f"{docs}/Talk.pptx", slides)
        ready(s); s.start("elios-reader"); s.pump(2.5); s.shot("test-office-shelf"); s.tap(100, 180); s.pump(1.0); s.shot("test-office"); assert not qml(s), qml(s)


def carry(s, x0, y0, *way):
    """Hold a finger on something until it is picked up, take it along, and let go."""
    s.send(f"touch down 1 {x0} {y0}"); s.pump(1.0)
    for x, y in way:
        for i in range(1, 9):
            s.send(f"touch move 1 {x0 + (x - x0) * i / 8} {y0 + (y - y0) * i / 8}"); s.pump(0.03)
        x0, y0 = x, y; s.pump(0.15)


def test_what_is_next_on_the_home_screen():
    """The appointments of today and tomorrow and the next alarm; changes in the calendar's file arrive."""
    import datetime
    now = datetime.datetime.now(); day = lambda n: f"{now + datetime.timedelta(days=n):%Y%m%d}"
    event = lambda n, when, title: f"BEGIN:VEVENT\r\nUID:{title}\r\nDTSTART{when}\r\nSUMMARY:{title}\r\nEND:VEVENT\r\n"
    # All day, so that the test doesn't depend on the hour it runs at.
    ics = lambda *events: "BEGIN:VCALENDAR\r\nVERSION:2.0\r\n" + "".join(events) + "END:VCALENDAR\r\n"
    lit = lambda s: sum(sum(pixel(s.last, x, y)) > 250 for x in range(1160, 1920, 2) for y in range(160, 290, 2))
    soon = now + datetime.timedelta(hours=2)
    with ShellSession(config=f"clock24h=true\nalarms=1|{soon:%H:%M}||on|Tea\n") as s:
        ready(s); s.last = s.shot("test-next-alarm"); one = lit(s); assert one > 20, one
        write = lambda text: open(f"{s.home}/Documents/Calendar.ics", "w", newline="").write(text)
        write(ics(event(0, f";VALUE=DATE:{day(0)}", "Holiday"), event(1, f":{day(1)}T093000", "Dentist, bring the forms"), event(0, f";VALUE=DATE:{day(-2)}", "Long gone")))
        s.tap(512, 702); s.wait(lambda: active_app(s) == "elios-settings", "Settings"); s.pump(0.5)
        s.swipe(512, 767, 512, 300); s.wait(lambda: not active_app(s), "home"); s.pump(0.6)
        s.last = s.shot("test-next"); assert lit(s) > one * 2, (one, lit(s))
        s.tap(800, 110); s.wait(lambda: active_app(s) == "elios-calendar", "the calendar")
        s.swipe(512, 767, 512, 300); s.wait(lambda: not active_app(s), "home"); s.pump(0.3)
        path = f"{s.home}/.config/elios/settings.conf"; text = open(path).read()
        open(path + ".new", "w").write(text + "homeToday=false\n"); os.rename(path + ".new", path); s.pump(0.8)
        s.last = s.shot("test-next-off"); assert lit(s) < 5, lit(s)
    with ShellSession(rotation="normal", config=f"clock24h=false\nalarms=1|{soon:%H:%M}||on|Tea\n") as s:
        s.wait(lambda: s.shot()[:2] == (1536, 2048), "portrait"); s.pump(2.0); s.shot("test-next-portrait")


def test_arranging_the_home_screen():
    place = lambda n: (118 + n % 6 * 157.3, 278 + n // 6 * 136)
    ids = lambda key: (setting(s, key) or "elios-files, elios-settings, foot").split(", ")  # the dock's default isn't written
    with ShellSession() as s:
        ready(s); plain = s.shot()
        # Calculator, the second, to the fourth place; those between move up.
        carry(s, *place(1), place(3)); s.shot("test-carry"); s.send("touch up 1"); s.wait(lambda: setting(s, "homeOrder"), "the new order"); s.pump(0.5)
        assert ids("homeOrder")[3] == "elios-calculator" and ids("homeOrder")[:2] == ["web", "elios-calendar"], ids("homeOrder")
        s.tap(*place(3)); s.wait(lambda: active_app(s) == "elios-calculator", "what lies there now")
        s.swipe(512, 767, 512, 300); s.wait(lambda: not active_app(s), "home"); s.pump(0.3)
        # Into the dock, as the second of four; out of it again.
        carry(s, *place(3), (512, 702)); s.shot("test-carry-dock"); s.send("touch up 1"); s.wait(lambda: "elios-calculator" in ids("dock"), "it in the dock"); s.pump(0.5)
        assert ids("dock").index("elios-calculator") in (1, 2) and len(ids("dock")) == 4, ids("dock")
        x = 512 + (ids("dock").index("elios-calculator") - 1.5) * 84
        carry(s, x, 702, place(8)); s.send("touch up 1"); s.wait(lambda: "elios-calculator" not in ids("dock"), "it out of the dock"); s.pump(0.4)
        assert len(ids("dock")) == 3 and ids("homeOrder")[3] == "elios-calculator", "leaving the dock moved it on the pages"
        # Let go where it was: the menu. Hidden, the app is only in the search and in Settings.
        s.tap(*place(3), hold=1.0); s.pump(0.4); s.shot("test-app-menu"); assert not active_app(s), "holding it opened it"
        s.tap(512, 345); s.wait(lambda: setting(s, "homeHidden") == "foot, elios-calculator", "it to be hidden"); s.pump(0.4); s.shot("test-hidden")
        s.tap(*place(3)); s.wait(lambda: active_app(s), "the one that moved up"); assert active_app(s) != "elios-calculator"
        assert plain != s.shot()
    with ShellSession() as s:  # more apps than one page holds: wait at the edge and the page turns
        for i in range(8):
            open(f"{s.home}/share/applications/zed{i}.desktop", "w").write(f"[Desktop Entry]\nType=Application\nName=Zed {i}\nExec=true\n")
        ready(s); s.pump(1.0)
        carry(s, *place(2), (1010, 400)); s.pump(1.0)
        for x, y in ((700, 350), place(0)):
            s.send(f"touch move 1 {x} {y}"); s.pump(0.3)
        s.shot("test-carry-page"); s.send("touch up 1"); s.wait(lambda: setting(s, "homeOrder"), "the new order")
        order = setting(s, "homeOrder").split(", "); assert order.index("elios-calendar") == 18 and len(order) == 26, order


def test_settings_reach_the_shell():
    """The Settings app is another program; what it changes has to take effect in the shell at once."""
    with ShellSession(config="screenOffSeconds=600\ngestureLeft=back\n") as s:
        ready(s); path = f"{s.home}/.config/elios/settings.conf"
        text = open(path).read().replace("screenOffSeconds=600", "screenOffSeconds=2").replace("rotation=90", "rotation=normal\nautoRotate=false")
        open(path + ".new", "w").write(text); os.rename(path + ".new", path)
        s.wait(lambda: s.shot()[:2] == (1536, 2048), "portrait", 3); s.wait(lambda: s.read(f"{s.light}/bl_power") == "4", "the screen to go off after two seconds", 6)


def test_storage():
    """What takes the room, emptying the trash and an app's data, each only at the second tap."""
    gone = lambda path: not os.path.exists(path)
    with ShellSession() as s:
        share = f"{s.home}/.local/share"; keep = f"{s.home}/Documents/keep.bin"
        for path, size in ((keep, 3 << 20), (f"{share}/Trash/files/old.bin", 2 << 20), (f"{share}/Trash/info/old.bin.trashinfo", 100), (f"{share}/elios/apps/org.old.Game/save", 1 << 20)):
            os.makedirs(os.path.dirname(path), exist_ok=True); open(path, "wb").write(b"x" * size)
        ready(s); s.start("elios-settings"); s.pump(0.8); s.tap(120, 28 + 60 + 12 * 48 + 23); s.pump(1.2); s.shot("test-storage")
        trash = f"{share}/Trash/files/old.bin"
        s.tap(960, 636); s.pump(0.1); s.tap(960, 636); s.pump(0.8); assert not gone(trash), "a double tap was enough"
        s.shot("test-storage-ask"); s.pump(4.2); s.tap(960, 636); s.pump(0.6); assert not gone(trash), "the question did not end"
        s.pump(0.4); s.tap(960, 636); s.wait(lambda: gone(trash), "the trash to be empty"); s.pump(0.6); assert gone(f"{share}/Trash/info/old.bin.trashinfo")
        s.swipe(650, 600, 650, 200, seconds=0.4); s.pump(1.0); s.shot("test-storage-more")
        assert os.path.getsize(keep) == 3 << 20 and not gone(f"{share}/elios/apps/org.old.Game/save")


def test_backup():
    """Everything of one's own into a file, all of it lost, and back."""
    import zipfile
    def down(): s.swipe(650, 600, 650, 250, seconds=0.4); s.pump(1.0)
    with ShellSession(config="bookSize=140\nclock24h=false\n") as s:
        share, docs, made = f"{s.home}/.local/share", f"{s.home}/Documents", lambda: sorted(n for n in os.listdir(f"{s.home}/Downloads") if n.endswith(".zip")) if os.path.isdir(f"{s.home}/Downloads") else []
        own = {f"{docs}/Notes/ä note.txt": "A note\n", f"{docs}/plan.txt": "old\n", f"{docs}/Calendar.ics": "BEGIN:VCALENDAR\r\nEND:VCALENDAR\r\n"}
        for path, text in own.items(): write(path, text)
        write(f"{share}/elios/reader.json", '{"/x.pdf":{"page":3}}'); write(f"{share}/elios/apps/web/cookies", "secret"); os.symlink("/etc/passwd", f"{docs}/link")
        ready(s); s.start("elios-settings"); s.pump(0.8); s.tap(120, 28 + 60 + 12 * 48 + 23); s.pump(1.2); down()
        s.tap(945, 598); s.wait(lambda: made(), "the backup"); s.pump(0.6); names = zipfile.ZipFile(f"{s.home}/Downloads/{made()[0]}").namelist()
        assert "Documents/Notes/ä note.txt" in names and "EliOS/settings.json" in names and not any("cookies" in n or "apps" in n for n in names), names
        for path in own: os.remove(path)
        os.remove(f"{share}/elios/reader.json"); write(f"{docs}/plan.txt", "new\n")
        down(); s.shot("test-backup"); s.tap(945, 566); s.wait(lambda: os.path.exists(f"{docs}/plan (2).txt"), "the files to come back"); s.pump(0.8); down(); s.shot("test-backup-back")
        assert s.read(f"{docs}/plan.txt") == "new" and s.read(f"{docs}/plan (2).txt") == "old" and all(open(p, "rb").read() == t.encode() for p, t in own.items() if "plan" not in p)
        assert '"page":3' in s.read(f"{share}/elios/reader.json") and setting(s, "bookSize") == "140" and not [n for n in os.listdir(s.home) if n.startswith(".elios-")]
        assert os.path.realpath(f"{docs}/link") == "/etc/passwd" and not qml(s), qml(s)


def test_developer():
    """Measure, feel fingers, save a report."""
    import glob
    with ShellSession() as s:
        ready(s); s.start("elios-settings"); s.pump(0.8); s.tap(120, 28 + 60 + 13 * 48 + 23); s.pump(0.6); s.shot("test-about")
        s.tap(600, 570); s.pump(0.6); s.shot("test-developer")
        s.tap(940, 130); s.pump(3.8); s.shot("test-measured")
        s.tap(600, 340); s.pump(0.5)
        for n, (x, y) in enumerate(((300, 300), (500, 400), (700, 300)), 1): s.send(f"touch down {n} {x} {y}"); s.pump(0.05)
        for i in range(20): s.send(f"touch move 1 {300 + i * 10} {300 + i * 15}"); s.pump(0.02)
        s.shot("test-touch")
        for n in (1, 2, 3): s.send(f"touch up {n}")
        s.pump(0.3); s.tap(512, 704); s.pump(0.5)
        s.tap(360, 510); s.wait(lambda: glob.glob(f"{s.home}/Documents/EliOS report *.txt"), "the report"); s.pump(0.4); s.shot("test-report")
        assert "kernel messages" in open(glob.glob(f"{s.home}/Documents/EliOS report *.txt")[0]).read()


def test_time_zone():
    with ShellSession(config="clock24h=true\n") as s:
        ready(s); s.start("elios-settings"); s.pump(0.8); s.tap(120, 28 + 60 + 5 * 48 + 23); s.pump(0.8)
        before = s.shot(); s.tap(600, 247); s.wait(lambda: ("typing", "on") in s.events, "the search"); type_text(s, "tokyo"); s.pump(0.6); s.shot("test-time-zone")
        s.tap(600, 310); s.wait(lambda: setting(s, "timeZone") == "Asia/Tokyo", "Tokyo"); s.pump(1.0); after = s.shot("test-time-zone-set")
        clock = lambda shot: [pixel(shot, x, y) for x in range(30, 130) for y in range(14, 44)]
        assert clock(before) != clock(after), "the clock did not change"


def key(s, row, column, hold=0.04, rows=4):
    """A key of the on-screen keyboard, by its row from the top and its middle in elevenths of the width."""
    s.tap(column * 1024 / 11, 768 - 70 * rows + 70 * row + 35, hold)


def test_on_screen_keyboard():
    with ShellSession() as s:
        ready(s)
        typed = f"{s.home}/typed"
        got = lambda: open(typed, "rb").read() if os.path.exists(typed) else b""
        s.start("foot", "-c", "/dev/null", "sh", "-c", f"stty raw -echo; exec dd bs=1 of={typed} 2>/dev/null")
        s.wait(lambda: ("typing", "on") in s.events, "the terminal's text field"); s.pump(0.8); s.shot("test-keys-terminal")
        press = lambda row, column, hold=0.04: (key(s, row, column, hold, 5), s.pump(0.05))
        press(1, 0.5); press(1, 1.5)                        # q w
        press(3, 0.5); press(1, 2.5); press(1, 2.5)         # Shift, one E, then e
        press(3, 0.5); press(3, 0.5); press(2, 0.5); press(2, 1.5); press(3, 0.5); press(2, 0.5)  # capitals until Shift again: A S a
        press(4, 0.7); press(1, 0.5); press(2, 0.5); press(4, 0.7)  # 123: 1 @, back to the letters
        press(4, 5); press(1, 10.5); press(2, 10)           # space, backspace, return
        press(0, 2.5); press(3, 3.5)                        # Ctrl and c: one byte
        press(3, 3.5); press(0, 0.5); press(0, 7.5)         # c alone, Esc, left
        s.wait(lambda: got() == b"qwEeASa1@ \x7f\r\x03c\x1b\x1b[D", f"the keys; {got()}")
        # Holding a key: its first other letter, or by sliding another one.
        press(1, 2.5, 0.7); s.wait(lambda: got().endswith(b"3"), f"the digit; {got()}")
        press(2, 0.5, 0.7); s.wait(lambda: got().endswith("à".encode()), f"the accent; {got()}")
        # Two thumbs: the second finger lands before the first one has left, and leaves after it.
        n, u = len(got()), 1024 / 11
        s.send(f"touch down 1 {1.5 * u} 523"); s.pump(0.03); s.send(f"touch down 2 {2.5 * u} 523"); s.pump(0.03)
        s.send("touch up 1"); s.pump(0.03); s.send(f"touch down 1 {3.5 * u} 523"); s.pump(0.03); s.send("touch up 2"); s.pump(0.03); s.send("touch up 1")
        s.wait(lambda: got()[n:] == b"wer", f"rolling fingers; {got()[n:]}")
        # Sliding to another accent; the picture shows the choice.
        s.send(f"touch down 1 {2.5 * u} 523"); s.pump(0.6); s.send(f"touch move 1 {3.6 * u} 500"); s.pump(0.3); s.shot("test-keys-choice"); s.send("touch up 1")
        s.wait(lambda: got().endswith("è".encode()), f"the second choice; {got()}")
        press(4, 0.7); s.shot("test-keys-digits"); press(3, 0.5); s.shot("test-keys-signs"); press(4, 0.7)
        # Away with it, and back with a tap on the app.
        press(4, 10.5); s.pump(0.6); s.shot("test-keys-hidden")
        n = len(got()); s.tap(512, 600); s.pump(0.8); press(1, 0.5); s.wait(lambda: got()[n:] == b"q", f"the keyboard again; {got()[n:]}")


def test_keyboard_in_portrait_and_german():
    with ShellSession(rotation="normal", config="keyboardLayout=qwertz\ndarkTheme=false\n") as s:
        s.pump(1.5); s.start("elios-text", f"{s.home}/notes.txt"); s.pump(1.0); s.tap(384, 300); s.pump(0.8); s.shot("test-keys-portrait")
        s.wait(lambda: ("typing", "on") in s.events, "the editor")
        # Portrait: 768 wide, keys 64 high.
        s.tap(5.5 * 768 / 11, 1024 - 4 * 64 + 32); s.pump(0.5); s.shot("test-keys-portrait-z")


def test_an_app_that_ends_is_explained():
    with ShellSession() as s:
        ready(s)
        # An app that never shows a window. The test plays the kernel's part in its control group.
        group = f"{s.root}/sys/fs/cgroup/elios/apps/org.test.Dead"
        write(f"{group}/cgroup.events", "populated 0\n"); write(f"{group}/memory.events", "oom_kill 2\n")
        write(f"{s.home}/share/applications/org.test.Dead.desktop", f"[Desktop Entry]\nType=Application\nName=Zdead\nExec=sh {s.home}/dead.sh\n")
        write(f"{s.home}/dead.sh", f"echo start >> {s.home}/starts\n")
        starts = lambda: len(open(f"{s.home}/starts").readlines()) if os.path.exists(f"{s.home}/starts") else 0

        def open_it():
            s.tap(860, 180); s.pump(0.5); subprocess.run(["wtype", "zdead"], env=s.env, check=True); s.pump(0.4)
            subprocess.run(["wtype", "-k", "Return"], env=s.env, check=True)
        s.pump(1.2); open_it(); s.wait(lambda: starts() == 1, "the first start")
        write(f"{group}/cgroup.events", "populated 1\n"); s.pump(0.2); write(f"{group}/cgroup.events", "populated 0\n")
        s.pump(0.8); s.shot("test-app-did-not-open")
        open_it(); s.wait(lambda: starts() == 2, "a second start without a wait", 3)
        write(f"{group}/memory.events", "oom_kill 3\n"); write(f"{group}/cgroup.events", "populated 0\n")
        s.pump(0.8); s.shot("test-app-out-of-memory")


def test_copy_move_and_archives():
    """Files by touch: copy, move, pack, unpack; and archives that mean harm."""
    with ShellSession() as s:
        home = s.home; os.makedirs(f"{home}/Aaa/Inner"); write(f"{home}/Aaa/Inner/deep.txt", "deep"); write(f"{home}/Aaa/report.v2.txt", "report")
        ready(s); s.start("elios-files"); s.pump(0.8)
        row = lambda n: 85 + 60 * n + 30
        more = lambda n: (s.tap(974, row(n)), s.pump(0.5))
        listed = lambda f: sorted(os.listdir(f))
        # Aaa is the first. Copy it beside itself: a name of its own.
        more(0); s.shot("test-files-menu"); s.tap(406, 239); s.pump(0.4); s.shot("test-files-carry")
        s.tap(862, 734); s.wait(lambda: os.path.exists(f"{home}/Aaa (2)/Inner/deep.txt"), "the copy"); assert ".elios-part" not in listed(home)
        # Into itself: refused, and nothing changes.
        more(0); s.tap(406, 239); s.pump(0.3); s.tap(300, row(0)); s.pump(0.4); s.tap(862, 734); s.pump(0.6); s.shot("test-files-itself")
        assert listed(f"{home}/Aaa") == ["Inner", "report.v2.txt"], listed(f"{home}/Aaa")
        # Back at home the copy moves into the first folder.
        s.tap(984, 56); s.pump(0.4); more(1); s.tap(618, 239); s.pump(0.3); s.tap(300, row(0)); s.pump(0.4); s.tap(862, 734)
        s.wait(lambda: os.path.exists(f"{home}/Aaa/Aaa (2)/report.v2.txt") and not os.path.exists(f"{home}/Aaa (2)"), "the move")
        # Pack it, unpack it.
        s.tap(984, 56); s.pump(0.4); more(0); s.tap(512, 303); s.wait(lambda: os.path.exists(f"{home}/Aaa.zip"), "the zip file")
        names = subprocess.run(["bsdtar", "-tf", f"{home}/Aaa.zip"], stdout=subprocess.PIPE, text=True, check=True).stdout.split("\n")
        assert any(n.endswith("Aaa/Inner/deep.txt") for n in names), names
        os.rename(f"{home}/Aaa", f"{home}/Zzz"); os.makedirs(f"{home}/Aaa"); shutil.move(f"{home}/Aaa.zip", f"{home}/Aaa/Aaa.zip")
        s.pump(0.3); s.tap(984, 56); s.pump(0.3); s.tap(300, row(0)); s.pump(0.6); s.tap(300, row(0)); s.pump(1.0); s.shot("test-files-unpacking")
        s.wait(lambda: os.path.exists(f"{home}/Aaa/Aaa/Inner/deep.txt"), "its contents, without a folder too many"); s.pump(0.6); s.shot("test-files-unpacked")
        assert open(f"{home}/Aaa/Aaa/report.v2.txt").read() == "report"
    with ShellSession() as s:
        home = s.home; os.makedirs(f"{home}/Aaa"); victim = f"{home}/notes.txt"; before = open(victim).read()
        with zipfile.ZipFile(f"{home}/Aaa/a.zip", "w") as z:
            z.writestr("good.txt", "good"); z.writestr("../../notes.txt", "bad"); z.writestr("../escaped", "bad"); z.writestr(home + "/absolute", "bad")
        with tarfile.open(f"{home}/Aaa/b.tar.gz", "w:gz") as t:
            for name, to in (("away", home), ("near", "good.txt")):
                link = tarfile.TarInfo(name); link.type = tarfile.SYMTYPE; link.linkname = to; t.addfile(link)
            f = tarfile.TarInfo("good.txt"); f.size = 3; f.mode = 0o4777; t.addfile(f, io.BytesIO(b"bad"))
        with tarfile.open(f"{home}/Aaa/d.tar", "w") as t:  # a link, and then a file through it
            link = tarfile.TarInfo("away"); link.type = tarfile.SYMTYPE; link.linkname = home; t.addfile(link)
            f = tarfile.TarInfo("away/through"); f.size = 3; t.addfile(f, io.BytesIO(b"bad"))
        write(f"{home}/Aaa/c.zip", "PK\3\4 this is none")
        ready(s); s.start("elios-files"); s.pump(0.8); row = lambda n: 85 + 60 * n + 30
        for n in (0, 1, 2, 3):
            s.tap(984, 56); s.pump(0.4); s.tap(300, row(0)); s.pump(0.5); s.tap(300, row(len([f for f in os.listdir(f"{home}/Aaa") if os.path.isdir(f"{home}/Aaa/{f}")]) + n)); s.pump(1.2)
            s.shot(f"test-files-harm-{n}")
        seen = sorted(os.path.relpath(os.path.join(d, f), home) for d, ds, fs in os.walk(f"{home}/Aaa") for f in ds + fs)
        assert open(victim).read() == before and not any(os.path.lexists(f"{home}/{f}") for f in ("escaped", "through", "Aaa/escaped", "absolute")), seen
        assert {"Aaa/b/good.txt", "Aaa/b/near"} <= set(seen), seen
        assert not os.path.lexists(f"{home}/Aaa/b/away") and not any("part" in f for f in seen), seen
        assert not os.path.exists(f"{home}/Aaa/c"), "a damaged file left something"
        assert not any(os.stat(f"{home}/{f}").st_mode & 0o4000 for f in seen if os.path.exists(f"{home}/{f}")), "a program with someone else's rights"
        print(seen)


def test_several_files():
    """Hold one, tap others; then pack, copy, move and throw away all of them."""
    with ShellSession() as s:
        home = s.home; d = f"{home}/Aaa"; os.makedirs(f"{d}/In"); listed = lambda f=d: sorted(os.listdir(f)); row = lambda n: 85 + 60 * n + 30
        for n in "bcdef": write(f"{d}/{n}.txt", n)
        ready(s); s.start("elios-files", d); s.pump(0.8)
        def choose(*rows):
            s.send(f"touch down 1 300 {row(rows[0])}"); s.pump(1.1); s.send("touch up 1"); s.pump(0.3)
            for n in rows[1:]: s.tap(300, row(n)); s.pump(0.2)
        choose(1, 3, 4, 2, 4); s.shot("test-files-several"); s.tap(800, 734); s.wait(lambda: "Aaa.zip" in listed(), "the zip file")
        assert sorted(zipfile.ZipFile(f"{d}/Aaa.zip").namelist()) == ["./b.txt", "./c.txt", "./d.txt"], zipfile.ZipFile(f"{d}/Aaa.zip").namelist()
        os.remove(f"{d}/Aaa.zip"); write(f"{d}/In/c.txt", "mine"); s.pump(0.3); s.tap(984, 56); s.pump(0.3); s.tap(300, row(0)); s.pump(0.5)
        choose(1, 2); s.tap(648, 734); s.pump(0.3); s.tap(300, row(0)); s.pump(0.4); s.tap(862, 734); s.wait(lambda: len(listed(f"{d}/In")) == 3, "the copies"); s.pump(0.5); s.shot("test-files-copied")
        assert listed(f"{d}/In") == ["b.txt", "c (2).txt", "c.txt"] and open(f"{d}/In/c.txt").read() == "mine", listed(f"{d}/In")
        s.swipe(1, 400, 260, 400); s.pump(0.5); choose(3, 4, 5); s.tap(726, 734); s.pump(0.3); s.tap(300, row(0)); s.pump(0.4); s.tap(862, 734)
        s.wait(lambda: listed() == ["In", "b.txt", "c.txt"], "the move"); assert {"d.txt", "e.txt", "f.txt"} <= set(listed(f"{d}/In"))
        s.pump(0.4); s.swipe(1, 400, 260, 400); s.pump(0.5); choose(1); s.swipe(1, 400, 260, 400); s.pump(0.4); choose(2, 1); s.tap(878, 734); s.pump(0.4); s.shot("test-files-trash"); s.tap(512, 316)
        s.wait(lambda: listed() == ["In"], "the trash"); assert not qml(s), qml(s)


def test_screenshots():
    """From the buttons, a keyboard and the control center: a picture of what is on the screen, and nothing of EliOS over it."""
    with ShellSession() as s:
        ready(s); s.start("elios-calculator"); s.pump(1.0); before = s.shot("test-screenshot-before")
        made = lambda: sorted(glob.glob(f"{s.home}/Pictures/Screenshots/*.png"))
        s.ok("keyboard on"); s.send("keyboard 114 1"); s.send("keyboard 116 1"); s.send("keyboard 116 0"); s.send("keyboard 114 0")
        s.wait(lambda: len(made()) == 1 and os.path.getsize(made()[0]), "the picture"); s.pump(0.5); s.shot("test-screenshot")
        assert ("key", "power") not in s.events, "the screen went dark"
        size = lambda f: struct.unpack(">II", open(f, "rb").read(24)[16:])
        assert size(made()[0]) == (2048, 1536), size(made()[0])
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", made()[0], "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], stdout=subprocess.PIPE, check=True).stdout
        w, _, seen = before; below = w * 3 * 60  # under the bar with the clock
        assert raw[below:] == bytes(seen)[-len(raw):][below:], "not what was on the screen"
        s.tap(512, 70); s.wait(lambda: active_app(s) == "elios-viewer", "a tap on the message to show it"); s.pump(0.8); s.shot("test-screenshot-opened")
        s.pump(5); s.send("keyboard 99 1"); s.send("keyboard 99 0"); s.wait(lambda: len(made()) == 2, "a second")


def test_an_opening_app_stays_lit():
    """From the tap until there is a window, or until it is clear that there will be none."""
    with ShellSession() as s:
        group = f"{s.root}/sys/fs/cgroup/elios/apps/org.test.Slow"
        write(f"{group}/cgroup.events", "populated 0\n")
        write(f"{s.home}/share/applications/org.test.Slow.desktop", f"[Desktop Entry]\nType=Application\nName=Aslow\nExec=sh {s.home}/slow.sh\n"); write(f"{s.home}/slow.sh", "sleep 5\n")
        ready(s); s.pump(1.2); lit = lambda x, y: near(pixel(s.shot(), x * 2, y * 2), ACCENT)
        slow = 118 - 40, 238  # the corners of their fields
        settings = 512 - 34, 702 - 34
        s.shot("test-opening-before"); assert not lit(*slow) and not lit(*settings)
        s.tap(118, 273); s.pump(1.0); s.shot("test-opening"); assert lit(*slow) and not lit(*settings), "only the app that opens"
        write(f"{group}/cgroup.events", "populated 1\n"); s.pump(0.3); assert lit(*slow)
        write(f"{group}/cgroup.events", "populated 0\n"); s.wait(lambda: not lit(*slow), "an end when the app ended", 3)
        s.tap(512, 702); s.wait(lambda: active_app(s) == "elios-settings", "settings"); s.pump(0.5)
        s.swipe(500, 766, 500, 450); s.wait(lambda: s.active == 0, "the home screen"); s.pump(0.5); assert not lit(*settings), "still lit with its window there"


def test_a_file_goes_to_one_sandboxed_app():
    with ShellSession() as s:
        write(f"{s.home}/share/applications/org.test.Reader.desktop", "[Desktop Entry]\nType=Application\nName=Reader\n"
              "Exec=foot -c /dev/null --app-id org.test.Reader tail -f /dev/null %f\n")
        # Its plugin says what it opens, like Zathura's.
        write(f"{s.home}/share/applications/org.test.Reader-pdf.desktop", "[Desktop Entry]\nType=Application\nName=Hidden\nNoDisplay=true\n"
              "MimeType=image/vnd.djvu;\nExec=foot %f\n")
        write(f"{s.home}/Documents/my paper.djvu", "AT&TFORM"); write(f"{s.home}/Documents/odd.zzz", "\0\1\2")
        ready(s); s.start("elios-files"); s.pump(0.6)
        s.tap(300, 178); s.pump(0.5); s.tap(300, 178); s.pump(0.6); s.shot("test-files-no-app")
        assert active_app(s) == "elios-files"
        s.tap(300, 154); s.wait(lambda: active_app(s) == "org.test.Reader", "the reader")
        call = open(f"{s.home}/bwrap.log").read()
        assert f"--ro-bind {s.home}/Documents/my paper.djvu /run/opened/my paper.djvu " in call and call.rstrip().endswith("/dev/null /run/opened/my paper.djvu"), call
        # With two apps for it, the last one chosen by "Open with" stays the first.
        write(f"{s.home}/share/applications/org.test.Aaa.desktop", "[Desktop Entry]\nType=Application\nName=Aaa\nMimeType=image/vnd.djvu;\n"
              "Exec=foot -c /dev/null --app-id org.test.Aaa tail -f /dev/null %f\n")
        s.ok(f"close {s.active}"); s.pump(1.2); s.ok(f"show {s.apps[0]['id']}"); s.pump(0.6)
        s.tap(970, 118); s.pump(0.6); s.shot("test-open-with")
        assert "openWith" not in open(f"{s.home}/.config/elios/settings.conf").read()
        s.tap(512, 284); s.wait(lambda: active_app(s) == "org.test.Reader", "the second choice"); s.pump(0.5)
        assert "openWith=image/vnd.djvu=org.test.Reader" in open(f"{s.home}/.config/elios/settings.conf").read().replace('"', "")


CODES = {c: i for first, row in ((2, "1234567890-="), (16, "qwertyuiop"), (30, "asdfghjkl"), (44, "zxcvbnm,.")) for i, c in enumerate(row, first)} | {
    " ": 57, "Backspace": 14, "Esc": 1, "Tab": 15, "Enter": 28, "Ctrl": 29, "Shift": 42, "Alt": 56, "Super": 125, "Left": 105, "Right": 106, "Down": 108, "Up": 103, "BrightUp": 225, "BrightDown": 224}


def real(s, *names):
    """Keys of a real keyboard, all but the last held."""
    if not getattr(s, "real", False):
        s.send("keyboard on"); s.real = True; s.pump(0.1)  # refused if it is there already
    for n in names:
        s.send(f"keyboard {CODES[n]} 1")
    for n in reversed(names):
        s.send(f"keyboard {CODES[n]} 0")
    s.pump(0.08)


def letters(s, text, strip=True):
    """On the on-screen keyboard, small letters and the space bar."""
    rows = "qwertyuiop", "asdfghjkl", " zxcvbnm,."
    for c in text:
        row, column = (3, 5) if c == " " else next((r, row.index(c) + 0.5) for r, row in enumerate(rows) if c in row)
        key(s, row, column); s.pump(0.03)


def keyboard_up(s):
    """The space bar, and the gap above it."""
    shot = s.shot(); return near(pixel(shot, 600, 1500), SURFACE) and near(pixel(shot, 600, 1396), GROUND)


def note(s):
    folder = f"{s.home}/Documents"
    return "".join(open(f"{d}/{f}").read() for d, _, files in os.walk(folder) for f in files if f.endswith(".txt"))


def qml(s):
    return [w for w in s.warnings() if ".qml" in w]


def marked(shot):
    """Lit dots in a piece of the first line of the editor."""
    return sum(near(pixel(shot, x, y), ACCENT) for x in range(120, 200) for y in range(216, 246))


def test_a_real_keyboard_takes_over():
    with ShellSession() as s:
        ready(s); s.start("elios-notes"); s.pump(0.8); s.tap(970, 58); s.wait(lambda: keyboard_up(s), "the on-screen keyboard")
        s.ok("keyboard on"); s.wait(lambda: not keyboard_up(s), "it to make room for the real one")
        for c in "Beans in may":
            real(s, "Shift", c.lower()) if c.isupper() else real(s, c)
        s.wait(lambda: note(s) == "Beans in may", f"the note; {note(s)!r}", 4)
        real(s, "Super", "a"); real(s, "Super", "c"); real(s, "Right"); real(s, "Super", "v"); s.wait(lambda: note(s) == "Beans in may" * 2, f"copy and paste; {note(s)!r}", 4)
        real(s, "Super", "z"); s.wait(lambda: note(s) == "Beans in may", "undo", 4)
        # Gone, its battery for instance: the other one is back, for the field is still open.
        s.ok("keyboard off"); s.wait(lambda: keyboard_up(s), "the on-screen keyboard again")
        s.ok("keyboard on"); s.wait(lambda: not keyboard_up(s), "away again")
        # From anywhere: another app by its name.
        real(s, "Super"); assert s.active == 0
        for c in "calc":
            real(s, c)
        s.pump(0.4); s.shot("test-keyboard-search"); real(s, "Enter"); s.wait(lambda: active_app(s) == "elios-calculator", "the calculator"); s.pump(0.5)
        real(s, "Super", ","); s.wait(lambda: active_app(s) == "elios-settings", "settings"); s.pump(0.8)
        real(s, "Tab"); real(s, "Tab"); real(s, "Tab"); s.pump(0.2); s.shot("test-keyboard-focus"); real(s, " "); s.pump(0.5); s.shot("test-keyboard-pressed")
        real(s, "Super", " "); s.pump(0.4); assert s.active == 0; real(s, "Esc"); s.pump(0.3)
        level = lambda: int(s.read(f"{s.light}/brightness")); before = level(); real(s, "BrightDown"); s.wait(lambda: level() < before, "less light")
        s.pump(0.2); s.shot("test-keyboard-brightness"); real(s, "BrightUp"); s.wait(lambda: level() == before, "as before")
        # Panels go with Esc.
        controls(s); real(s, "Esc"); s.wait(lambda: not near(pixel(s.shot(), 1520, 90), SURFACE), "the panel to close")
        assert not qml(s), qml(s)


def test_typing_faster_than_the_search_opens():
    """On a busy iPad the keys are ahead of the search field. None of them may get lost."""
    with ShellSession() as s:
        ready(s); s.ok("keyboard on"); shell = int(s.pid("elios-shell"))
        def while_busy(*keys):
            os.kill(shell, signal.SIGSTOP)
            for k in keys: real(s, k)
            os.kill(shell, signal.SIGCONT); s.pump(0.5)
        while_busy("Enter", " ", "Backspace"); s.pump(0.3); assert not s.apps  # nothing to search for
        until_pixel(s, 118, 250, pixel(s.shot(), 236, 500), "the icons still")
        while_busy(*"calx", "Backspace", "c", "Enter")
        s.wait(lambda: active_app(s) == "elios-calculator", "the calculator")
        real(s, "Super"); while_busy(*"system m", "Enter"); s.wait(lambda: active_app(s) == "elios-monitor", "an app with a space in its name")
        real(s, "Super"); while_busy(*"calc", "Esc", "Enter"); assert s.active == 0


def test_the_layout_of_a_real_keyboard():
    with ShellSession(config="hardwareLayout=de -\ncapsLock=caps:escape\n") as s:
        ready(s); s.ok("keyboard on"); s.start("elios-notes"); s.pump(0.8); s.tap(970, 58); s.pump(0.5)
        for c in "zy-":
            real(s, c)
        s.wait(lambda: note(s) == "yzß", f"German keys; {note(s)!r}", 4)


def test_word_suggestions():
    with ShellSession() as s:
        ready(s); s.start("elios-notes"); s.pump(0.8); s.tap(970, 58); s.wait(lambda: keyboard_up(s), "the keyboard"); s.pump(0.3)
        letters(s, "i like tomor"); s.pump(0.4); strip = s.shot("test-words"); first = 170, 768 - 280 - 23
        assert not any(near(pixel(strip, x, 2 * first[1]), SURFACE, 3) for x in range(1300, 1900, 100)), "the check below would not see a strip"
        s.tap(*first); s.pump(0.3); letters(s, "."); letters(s, " and teh"); s.pump(0.3); s.tap(*first); s.pump(0.2); letters(s, "end")
        s.wait(lambda: note(s) == "I like tomorrow. And the end", f"the words; {note(s)!r}", 4)
        # A word of the user's own is there after the second time.
        letters(s, " blorp blorp blo"); s.pump(0.4); s.shot("test-words-own"); s.tap(*first); s.wait(lambda: note(s).endswith("the end blorp blorp blorp "), f"the own word; {note(s)!r}", 4)
        # The cursor goes with a finger along the space bar.
        s.swipe(500, 733, 440, 733, 0.3); s.shot("test-words-slide"); letters(s, "x"); s.wait(lambda: note(s).endswith("blorp bxlorp "), f"the cursor; {note(s)!r}", 4)
        # Nothing of a password.
        s.start("elios-settings"); s.pump(1.2); s.tap(500, 321); s.wait(lambda: keyboard_up(s), "the password's keyboard"); s.pump(0.4)
        letters(s, "blo"); s.pump(0.3); shot = s.shot("test-words-password")
        # The strip of suggestions would lie over the row of a network, whose ground is lighter than its own.
        assert all(near(pixel(shot, x, 2 * first[1]), SURFACE, 3) for x in range(1300, 1900, 100)), "a suggestion for a password"
        assert not qml(s), qml(s)


def test_selecting_text_by_touch():
    with ShellSession() as s:
        write(f"{s.home}/notes.txt", "The quick brown fox jumps.\nSecond line.\n"); text = lambda: open(f"{s.home}/notes.txt").read()
        ready(s); s.start("elios-text", f"{s.home}/notes.txt"); s.pump(1.0)
        save = lambda: (s.tap(966, 58), s.pump(0.4))
        s.tap(120, 116, 0.6); s.pump(0.5); shot = s.shot("test-select")            # brown
        assert near(pixel(shot, 204, 220), ACCENT) and near(pixel(shot, 60, 220), GROUND), "a word is marked"
        s.tap(40, 70); s.pump(0.3); assert text().startswith("The quick brown"); save()  # Cut
        s.wait(lambda: text().startswith("The quick  fox"), f"cut; {text()!r}")
        s.tap(200, 400, 0.6); s.pump(0.4); s.shot("test-select-paste"); s.tap(52, 116); s.pump(0.3); save()  # below the text: Paste, at the end
        s.wait(lambda: text().endswith("Second line.\nbrown"), f"pasted; {text()!r}")
        # The first word, and its end pulled over the line. Then everything.
        s.tap(34, 116, 0.6); s.pump(0.3); s.swipe(46, 146, 150, 146, 0.4); s.pump(0.3); shot = s.shot("test-select-more")
        assert marked(shot) > 1000, "more is marked"
        s.tap(500, 300); s.pump(0.3); assert marked(s.shot()) < 700, "a tap ends it"
        assert not qml(s), qml(s)


def test_apps_paint_no_more_than_needed():
    """Each picture of a window is 12 MB. One or two at the start; none while nothing changes, or when a panel opens; and no program loads the GPU's libraries."""
    with ShellSession() as s:
        ready(s)
        for app in ("elios-calculator", "elios-files", "elios-store"):
            path = f"{s.home}/{app}.log"
            with open(path, "w") as log: s.children.append(subprocess.Popen([app], env=dict(s.env, WAYLAND_DEBUG="1"), stderr=log))
            s.wait(lambda: s.apps, app); s.pump(1.5); count = lambda what: sum(what in line for line in open(path))
            pictures, told = count("attach("), count("xdg_toplevel#") and count(".configure(")
            assert 1 <= pictures <= 3, f"{app}: {pictures} pictures at the start"
            s.swipe(900, 1, 900, 400); s.pump(0.8); s.swipe(512, 700, 512, 100); s.pump(0.8)  # the control center, and away with it
            assert count("attach(") == pictures and count(".configure(") == told, f"{app}: painted again for a panel: {count('attach(') - pictures}, {count('.configure(') - told}"
            maps = open(f"/proc/{s.children[-1].pid}/maps").read(); assert "libLLVM" not in maps and "libgallium" not in maps and "nogpu/libEGL" in maps
            s.ok(f"close {s.active}"); s.wait(lambda: not s.apps, "it to close")
        maps = open(f"/proc/{s.proc.pid}/maps").read(); assert "libLLVM" not in maps, "the compositor"


def test_no_qml_warnings():
    with ShellSession() as s:
        ready(s)
        for n in ("settings", "files", "monitor", "calculator", "text", "viewer", "store", "notes", "clock", "calendar", "sketch", "music", "reader", "dictionary"):
            s.start(f"elios-{n}"); s.pump(0.5)
        controls(s); s.tap(100, 600); s.swipe(100, 1, 100, 300); s.pump(0.4)
        bad = [w for w in s.warnings() if ".qml" in w]
        assert not bad, "\n".join(bad)


if __name__ == "__main__":
    run_all([v for k, v in list(globals().items()) if k.startswith("test_")])
