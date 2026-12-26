# SPDX-License-Identifier: GPL-2.0-or-later
"""The browser with its real engine, driven by touch. The pages come from a small server here: no internet is needed."""
import base64, http.server, os, socket, subprocess, tempfile, threading
import office
from harness import BUILD, pixel, run_all
from shellenv import ACCENT, ShellSession, write
from test_shell import Speaker, active_app as active, controls, make_song, qml, ready

LARGE = "<!doctype html><meta name=viewport content='width=device-width'><style>body{margin:0;font:20px sans-serif}a,button,input{display:block;width:90%;height:90px;margin:10px;font-size:24px}</style>"
PAGES = {
    "/": LARGE + "<title>First</title><a href=/second>on</a><button onclick=\"fetch('/hit?button')\">b</button><input id=i oninput=\"fetch('/hit?typed='+i.value)\">",
    "/second": LARGE + "<title>Second</title><script>fetch('/hit?second')</script><a href=/new target=_blank>new</a><a href=/file.txt download>file</a>",
    "/new": LARGE + "<title>New</title><script>fetch('/hit?new')</script>",
    "/ask": LARGE + "<title>Ask</title><script>fetch('/hit?asked='+confirm('Sure?'))</script>",
    "/pick": LARGE + "<title>Pick</title><input type=file onchange=\"this.files[0].text().then(t=>fetch('/hit?file='+t.trim()))\">",
    "/may": LARGE + "<title>May</title><script>navigator.mediaDevices?.getUserMedia({audio:true}).then(()=>fetch('/hit?mic=yes'),()=>fetch('/hit?mic=no'));"
            "navigator.geolocation?.getCurrentPosition(()=>fetch('/hit?place=yes'),()=>fetch('/hit?place=no'));</script>",
    "/what": LARGE + "<title>What</title><script>const t=(c)=>+MediaSource.isTypeSupported(c);const v=document.createElement('video');"
             "fetch('/hit?h264='+t('video/mp4; codecs=\"avc1.4d401e\"')+'&aac='+t('audio/mp4; codecs=\"mp4a.40.2\"')+'&vp9='+t('video/webm; codecs=\"vp9\"')+'&touch='+(+(matchMedia('(pointer:coarse)').matches && 'ontouchstart' in window))+'&agent='+encodeURIComponent(navigator.userAgent))</script>",
}


PAGES["/word"] = LARGE + "<title>Word</title><p style='font-size:60px;margin:60px 20px'>osmosis</p>"
PAGES["/print"] = LARGE + "<title>Sheet</title><button onclick='print()'>print</button>"
PAGES["/long"] = LARGE + "<title>Week 3: beans / peas?</title><p>A bean.</p><div style='height:3000px'></div><p style='color:#fff;background:#00f;margin:0;height:300px'>The last bean</p>"


PAGES["/video"] = LARGE + """<title>Video</title><video id=v src=/film.mp4 loop autoplay muted playsinline width=640 height=360></video><script>
    v.ontimeupdate = () => { if (v.currentTime > 0.5) { v.ontimeupdate = null; const c = document.createElement('canvas'); c.width = c.height = 1;
        const g = c.getContext('2d'); g.drawImage(v, 0, 0, 1, 1); fetch('/hit?plays=' + [...g.getImageData(0, 0, 1, 1).data].map(x => x > 128 ? 1 : 0).join('')); } };
    v.onerror = () => fetch('/hit?plays=error');
    setInterval(() => { const c = v.nextSibling; if (c && c.tagName === 'CANVAS' && devicePixelRatio === 1 && c.width === v.offsetWidth) fetch('/hit?cheap'); }, 500);</script>
    <div style='position:absolute;left:100px;top:100px;width:200px;height:60px;background:#f00'></div>"""


# The engine's own controls, and full screen by the video itself: neither may be hidden by what stands in for the video.
PAGES["/controls"] = LARGE + """<title>Controls</title><video id=v src=/film.mp4 loop autoplay muted playsinline controls width=640 height=360></video><script>
    let was = ""; setInterval(() => { const now = (v.nextSibling?.tagName === 'CANVAS' ? 'canvas' : 'video') + getComputedStyle(v).opacity + (document.fullscreenElement === v ? 'full' : '');
        if (now !== was && !v.paused) { was = now; fetch('/hit?' + now); } }, 200);</script><button style='width:100%' onclick='v.requestFullscreen()'>full</button>"""


# Full screen as YouTube has it: a box of the page's, with the video in it.
PAGES["/box"] = LARGE + """<title>Box</title><div id=d style='position:relative;width:640px;height:360px'><video id=v src=/film.mp4 loop autoplay muted playsinline style='width:100%;height:100%'></video>
    <div style='position:absolute;left:0;top:0;width:50%;height:60px;background:#f00'></div></div><button onclick='d.requestFullscreen()'>full</button>
    <script>setInterval(() => { const c = v.nextSibling; if (c.tagName === 'CANVAS' && c.width === v.offsetWidth) fetch(document.fullscreenElement === d ? '/hit?full' + c.width : '/hit?small'); }, 300);</script>"""


def film():
    """Two seconds of a blue picture, as YouTube would send it to an old device."""
    path = f"{tempfile.mkdtemp()}/film.mp4"
    subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "color=blue:s=640x360:r=30:d=2", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-movflags", "+faststart", path], check=True)
    return open(path, "rb").read()


class Site:
    """Serves PAGES on this machine and writes down what was asked for."""
    def __init__(self, film=b"", port=0): self.film, self.port = film, port
    def __enter__(self):
        site = self; self.hits = []
        files = {"/file.txt": ("text/plain", b"hello from the web\n"), "/film.mp4": ("video/mp4", self.film)}
        class Answer(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                site.hits.append(self.path)
                page = PAGES.get(self.path, "" if self.path.startswith("/hit") else None)
                kind, body = files.get(self.path, ("text/html; charset=utf-8", (page or "").encode()))
                self.send_response(200 if page is not None or self.path in files else 404)
                self.send_header("Content-Type", kind)
                self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)
            def log_message(self, *args): pass
        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", self.port), Answer)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.address = f"http://127.0.0.1:{self.server.server_port}"
        return self
    def __exit__(self, *exc): self.server.shutdown()


class Web(ShellSession):
    def __init__(self, **more):
        super().__init__(**more)
        os.symlink(f"{BUILD}/shell/elios-web", f"{self.home}/bin/elios-web"); os.makedirs(f"{self.home}/Downloads")
        ready(self)
    def browse(self, address, *args):
        self.run("elios-web", *args, address)
        self.wait(lambda: any(a["app_id"].startswith("web") for a in self.apps), "browser window", 20)
    def hit(self, site, what, name=None, timeout=15):
        return self.wait(lambda: next((h for h in site.hits if h.startswith(f"/hit?{what}") or h == what), None), name or what, timeout)


# The iPad lies on its side: 1024 x 768, 28 for the status bar, 60 for the browser's. On the test pages the things to
# touch are 90 high with 10 between them.
def place(n): return 512, 88 + 10 + 45 + 100 * n


def test_a_page_by_touch():
    with Site() as site, Web() as s:
        s.browse(site.address + "/"); s.hit(site, "/"); s.pump(1.5); s.shot("web-page")
        s.tap(*place(0)); s.hit(site, "second", "the link"); s.pump(1)
        s.swipe(1, 400, 260, 400); s.pump(1.5)                                    # back, from the edge
        s.tap(*place(1)); s.hit(site, "button", "the page before")
        s.tap(*place(2)); s.pump(1.5); s.shot("web-typing")
        from test_shell import key
        key(s, 0, 0); s.hit(site, "typed=", "a letter from the keyboard on the screen")
        assert not qml(s), qml(s)


def told(s): return pixel(s.shot(), 352, 14) == ACCENT  # "1 new" in the status bar


def test_new_pages_and_downloads():
    with Site() as site, Web() as s:
        s.browse(site.address + "/second"); s.hit(site, "second"); s.pump(1.5)
        s.tap(*place(1)); s.wait(lambda: os.path.exists(f"{s.home}/Downloads/file.txt"), "download"); s.pump(0.5)
        assert open(f"{s.home}/Downloads/file.txt").read() == "hello from the web\n"
        s.pump(0.8); s.shot("web-download"); s.tap(512, 70); s.wait(lambda: active(s) == "elios-text", "a tap on the message to open it"); s.pump(0.8); s.shot("web-download-opened")
        write(f"{s.home}/Downloads/mine.txt", "from an app of EliOS\n"); s.pump(1.2); assert not told(s)  # not a download: the front app is no browser
        s.ok(f"close {s.active}"); s.wait(lambda: not active(s), "the home screen"); s.pump(1)
        for n in range(2): write(f"{s.home}/Downloads/{n}.zip", "x")
        s.wait(lambda: told(s), "two at once"); s.pump(0.4); s.shot("web-downloads"); s.tap(512, 70); s.wait(lambda: active(s) == "elios-files", "Files, to see them")
        s.ok(f"close {s.active}"); s.wait(lambda: not active(s), "the home screen"); s.ok(f"show {s.apps[0]['id']}"); s.wait(lambda: active(s) == "web", "the browser again"); s.pump(1)
        s.tap(*place(0)); s.hit(site, "new", "a page of its own"); s.pump(1)
        site.hits.clear(); s.swipe(1, 400, 260, 400); s.pump(1)                    # back closes it: the first is still there
        s.tap(*place(0)); s.hit(site, "new", "the first page after the second was closed")
        assert not qml(s), qml(s)


def test_finding_and_keeping_a_page():
    with Site() as site, Web() as s:
        s.browse(site.address + "/long"); s.hit(site, "/long"); s.pump(1.5)
        menu = lambda: (s.send("touch down 1 512 500"), s.pump(1.2), s.send("touch up 1"), s.pump(0.8))  # hold an empty place
        saved = lambda: sorted(os.listdir(f"{s.home}/Downloads")); blue = lambda: any(pixel(s.shot(), 1024, y) == (0, 0, 255) for y in range(300, 700, 40))
        menu(); s.shot("web-more"); s.tap(410, 283); s.wait(lambda: ("typing", "on") in s.events, "the field"); s.pump(0.5)
        subprocess.run(["wtype", "bean"], env=s.env, check=True); s.pump(1); s.shot("web-find"); assert not blue()
        s.tap(916, 118); s.wait(blue, "the second place, 3000 further down"); s.pump(0.3); s.shot("web-find-next")
        s.tap(862, 118); s.wait(lambda: not blue(), "back to the first"); s.tap(970, 118); s.pump(0.8); s.shot("web-found")
        # As a PDF, twice. The title is no file name.
        for n in (1, 2): menu(); s.tap(614, 283); s.wait(lambda: len(saved()) == n, "the PDF", 20); s.pump(1.5)
        assert saved() == ["Week 3 beans peas (2).pdf", "Week 3 beans peas.pdf"], saved()
        s.shot("web-saved"); s.tap(512, 70); s.wait(lambda: active(s) == "elios-reader", "a tap on the message to open it"); s.pump(2); s.shot("web-saved-opened")
        pdf = office.Helper(f"{s.home}/Downloads/{saved()[1]}"); assert 0 in pdf.find("A bean") and max(pdf.find("The last bean")) >= 2, pdf.first
        assert not qml(s), qml(s)


def test_looking_up_a_word_of_a_page():
    with Site() as site, Web() as s:
        s.browse(site.address + "/word"); s.hit(site, "/word"); s.pump(1.5); s.shot("web-word")
        s.send("touch down 1 120 200"); s.pump(1.2); s.send("touch up 1"); s.pump(0.8); s.shot("web-word-held")
        s.tap(174, 126); s.pump(0.8); s.shot("web-word-menu"); s.tap(512, 283); s.pump(1.0); assert pixel(s.shot("web-word-meaning"), 1024, 864) == ACCENT, "its button, Done"  # the engine's own menu, then ours
        assert not qml(s), qml(s)


def test_a_page_with_a_button_to_print():
    with Site() as site, Web() as s:
        s.browse(site.address + "/print"); s.hit(site, "/print"); s.pump(1.5)
        s.tap(*place(0)); s.pump(1); s.shot("web-print"); assert not os.listdir(f"{s.home}/Downloads"), "saved without being asked"
        s.tap(512, 312); s.pump(1.5); s.shot("web-print-after"); s.wait(lambda: os.listdir(f"{s.home}/Downloads") == ["Sheet.pdf"], "the PDF")
        assert not qml(s), qml(s)


def test_a_page_may_ask_but_not_listen():
    with Site() as site, Web() as s:
        s.browse(site.address + "/may"); s.hit(site, "place=")
        assert "/hit?place=no" in site.hits and "/hit?mic=yes" not in site.hits, site.hits
    with Site() as site, Web() as s:
        s.browse(site.address + "/ask"); s.pump(2.5); s.shot("web-question")
        s.swipe(1, 400, 260, 400); assert s.hit(site, "asked=") == "/hit?asked=false", "back means no"
        assert not qml(s), qml(s)


def test_a_file_for_a_page():
    with Site() as site, Web() as s:
        write(f"{s.home}/Downloads/homework.txt", "done\n")
        s.browse(site.address + "/pick"); s.hit(site, "/pick"); s.pump(1.5)
        s.tap(100, place(0)[1]); s.pump(1); s.shot("web-pick")
        s.tap(400, 28 + 128 + 25); assert s.hit(site, "file=") == "/hit?file=done"
        assert not qml(s), qml(s)


def test_videos_that_the_ipad_can_show():
    with Site() as site, Web() as s:
        s.browse(site.address + "/what"); hit = s.hit(site, "h264=")
        assert "h264=1&aac=1" in hit, hit
        assert "QtWebEngine" not in hit and "Chrome%2F" in hit and "&touch=1" in hit, hit


def test_a_video_keeps_the_screen_on():
    with Site(film()) as site, Web() as s:
        s.browse(site.address + "/video"); hit = s.hit(site, "plays=")
        assert hit == "/hit?plays=0011", hit                                      # blue, and drawn
        s.hit(site, "cheap", "half the resolution, and a canvas of just the video's size"); s.pump(1)
        s.ok("idle 1"); s.events.clear(); s.pump(2.5); shot = s.shot("web-video")
        r, g, b = pixel(shot, 800, 500); assert b > 200 and r < 60 and g < 60, "the film's blue"
        assert pixel(shot, 400, 2 * (88 + 130)) == (255, 0, 0), "what the page puts above the film, as captions, is not above it"
        assert ("idle", None) not in s.events, "the screen would go dark"
        s.ok("home"); s.wait(lambda: ("idle", None) in s.events, "idle behind the home screen", 4)
        assert not qml(s), qml(s)


def test_a_video_with_its_own_controls():
    with Site(film()) as site, Web() as s:
        s.browse(site.address + "/controls"); s.hit(site, "/hit?canvas0"); site.hits.clear()
        s.tap(320, 88 + 100); s.hit(site, "/hit?video1", "the video itself, whose controls a touch shows")
        s.hit(site, "/hit?canvas0", "the canvas once they are gone"); site.hits.clear()
        s.tap(320, 88 + 360 + 40); s.hit(site, "/hit?video1full", "the video itself on the full screen"); s.pump(1.5)
        r, g, b = pixel(s.shot("web-video-full"), 1024, 800); assert b > 200 and r < 60 and g < 60, "no film on the full screen"
        assert not qml(s), qml(s)


def test_a_box_with_a_video_on_the_full_screen():
    with Site(film()) as site, Web() as s:
        s.browse(site.address + "/box"); s.hit(site, "/hit?small")
        s.tap(320, 88 + 360 + 40); s.hit(site, "full1024", "the canvas as wide as the screen"); s.pump(1.5); shot = s.shot("web-box-full")
        r, g, b = pixel(shot, 1024, 900); assert b > 200 and r < 60 and g < 60, "no film on the full screen"
        assert pixel(shot, 200, 60 + 40) == (255, 0, 0), "nothing above it"
        site.hits.clear(); s.swipe(1, 400, 260, 400); s.hit(site, "/hit?small", "Back out of the full screen")
        assert not qml(s), qml(s)


def test_a_site_that_answers_later():
    with socket.socket() as free: free.bind(("127.0.0.1", 0)); port = free.getsockname()[1]
    with Web() as s:
        s.browse(f"http://127.0.0.1:{port}/"); s.pump(3); shot = s.shot("web-away")
        assert max(pixel(shot, 1024, 1400)) < 40, "that is not EliOS's own word that the site can't be reached"
        with Site(port=port) as site:
            s.wait(lambda: "/" in site.hits and site.hits.count("/") >= 1, "another try", 12); s.pump(1.5)
            assert pixel(s.shot("web-back"), 1024, 1400) == (255, 255, 255), "the page isn't there"
        assert not qml(s), qml(s)


def test_the_keyboard_comes_for_fields_only():
    with Site() as site, Web() as s:                                              # as YouTube: the page fills the window, no bar above
        s.run("elios-web", "--id", "web-x", "--app", "https://127.0.0.1", site.address + "/"); s.hit(site, "/"); s.pump(2)
        up = lambda: [v for e, v in s.events if e == "typing"][-1:] == ["on"]
        shot = s.shot("web-no-bar"); assert pixel(shot, 1000, 70) == (255, 255, 255), "there is a bar"
        assert not up(), "the keyboard is there with no field"
        s.tap(512, 600); s.pump(1); assert not up(), "it came for a tap on nothing"
        s.tap(512, place(2)[1] - 60); s.wait(up, "the keyboard for a field")
        s.tap(512, 28 + 55); s.wait(lambda: not up() or "/second" in site.hits, "it to go")
        assert not qml(s), qml(s)


def test_sound_of_a_page_is_steered_from_outside():
    """A lecture that is heard while something else is done: the control center pauses it, and Music and it don't play at once."""
    tune = f"{tempfile.mkdtemp()}/tune.wav"; subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "sine=600:d=60", tune], check=True)
    PAGES["/lecture"] = LARGE + "<title>The Lecture</title><iframe src=/tune width=600 height=200 allow=autoplay></iframe><script>document.addEventListener('visibilitychange', () => 0)</script>"
    PAGES["/tune"] = f"<audio autoplay loop controls src='data:audio/wav;base64,{base64.b64encode(open(tune, 'rb').read()).decode()}'></audio>"
    with Site() as site, Web() as s:
        speaker = Speaker(s); make_song(f"{s.home}/Music/a.mp3", 900, 60, title="Song", artist="Ada", album="One", track=1)
        own = f"{s.home}/.local/share/elios/apps/web/.local/share"; os.makedirs(own)
        s.run("elios-web", site.address + "/lecture", XDG_DATA_HOME=own, DBUS_SESSION_BUS_ADDRESS="disabled:")  # as in the sandbox: no bus
        s.wait(lambda: s.apps, "browser window", 20)
        speaker.plays(600, 15); s.pump(4); s.send("home"); s.pump(1.0); speaker.plays(600)
        rank = lambda: s.read(f"/proc/{next(a['pid'] for a in s.apps if a['app_id'] == 'web')}/oom_score_adj").strip(); assert rank() == "300", f"the first to go when memory is short: {rank()}"
        controls(s); s.pump(0.5); s.shot("web-sound-control")
        s.tap(978, 256); speaker.silent(); s.pump(3); assert rank() == "800", rank(); s.shot("web-sound-paused"); s.tap(978, 256); speaker.plays(600)
        s.tap(200, 700); s.pump(0.6); s.start("elios-music"); s.pump(1.5); s.tap(110, 180); s.pump(0.6); s.tap(600, 118); speaker.plays(900)  # Music begins: the page is silent
        s.pump(1); controls(s); s.pump(0.5); s.shot("web-sound-music"); s.tap(200, 700); s.pump(0.5)
        lecture = next(a["id"] for a in s.apps if a["app_id"] == "web")
        s.ok(f"show {lecture}"); s.pump(1.5); s.shot("web-sound-page"); s.tap(60, 150); speaker.plays(600, 10)  # and the other way round
        s.ok(f"close {next(a['id'] for a in s.apps if a['app_id'] == 'elios-music')}"); s.pump(1.5); s.shot("web-sound-left"); speaker.plays(600)
        assert not qml(s), qml(s)


def test_an_address_for_a_browser_that_is_open():
    """Started again, it hands the address to the one that is there: two engines must not share the cookies."""
    with Site() as site, Web() as s:
        s.browse(site.address + "/"); s.hit(site, "/"); s.pump(1)
        second = subprocess.run([f"{s.home}/bin/elios-web", site.address + "/second"], env=s.env, timeout=10); assert second.returncode == 0, second
        s.hit(site, "second", "the second address"); assert len(s.apps) == 1, s.apps
        subprocess.run([f"{s.home}/bin/elios-web", site.address + "/"], env=s.env, timeout=10); s.pump(1.5)
        assert site.hits.count("/") == 1, "the page that was open is loaded again"
        assert not qml(s), qml(s)


def test_what_was_open_comes_back():
    """Ended for want of memory, the browser has its pages again, and loads only the one in front. The address line knows what was visited."""
    PAGES["/bad"] = LARGE + "<title>Bad</title>"
    with Site() as site, Web() as s:
        pid = lambda: next(a["pid"] for a in s.apps if a["app_id"].startswith("web"))
        def end(): p = pid(); os.kill(p, 9); s.wait(lambda: not s.apps, "its end"); s.pump(0.5); site.hits.clear()
        s.browse(site.address + "/"); s.hit(site, "/"); s.pump(1); s.run("elios-web", site.address + "/long"); s.hit(site, "/long"); s.pump(2.5); end()
        s.run("elios-web"); s.hit(site, "/long", "the page that was in front"); s.pump(1.5); assert "/" not in site.hits; s.shot("web-again")
        s.tap(930, 58); s.pump(0.5); s.shot("web-again-pages"); s.tap(300, 200); s.hit(site, "/", "the other one, when it is looked at"); s.pump(1)
        # The address line.
        s.tap(400, 58); s.pump(0.5); subprocess.run(["wtype", "week"], env=s.env, check=True); s.pump(0.6); s.shot("web-suggested"); site.hits.clear(); s.tap(400, 118); s.hit(site, "/long", "what was suggested"); s.pump(1.5)
        # A page that ends the browser each time stays away after the second.
        for n in range(4):
            end(); s.run("elios-web"); s.wait(lambda: s.apps, "the browser"); s.pump(4)
            if "/long" not in site.hits: break
        assert n in (1, 2), f"it came back {n} times"; s.shot("web-first-page")
        s.tap(300, 200); s.hit(site, "/long", "from the list of those visited lately"); s.pump(1); s.ok(f"close {s.active}"); s.wait(lambda: not s.apps, "closed")
        assert not qml(s), qml(s)


def test_an_app_that_was_ended_goes_on():
    """One that was closed starts at its beginning."""
    with Web() as s:
        import glob
        start = lambda *a: (s.run("elios-web", "--id", "web-local", "--app", "https://127.0.0.1:1/", *a), s.wait(lambda: s.apps, "the app", 20), s.pump(2.5))
        kept = lambda: next((l for f in glob.glob(f"{s.home}/.config/**/*eb*.conf", recursive=True) for l in open(f) if l.startswith("open=")), "")
        start("https://127.0.0.1:1/course"); assert "1/course" in kept(), kept()
        os.kill(s.apps[0]["pid"], 9); s.wait(lambda: not s.apps, "its end"); start(); assert "1/course" in kept() and "tries" in kept(), kept()
        s.ok(f"close {s.active}"); s.wait(lambda: not s.apps, "closed"); s.pump(0.5); assert "course" not in kept(), kept()
        start(); assert "course" not in kept() and "127.0.0.1:1/" in kept(), kept()
        assert not qml(s), qml(s)


def test_dark_pages():
    """A page with a dark side shows it, since EliOS is dark; the others stay as they are until the user wants them dark."""
    PAGES["/dark"] = LARGE + "<title>Dark</title><script>fetch('/hit?dark=' + matchMedia('(prefers-color-scheme: dark)').matches)</script>"
    with Site() as site, Web() as s:
        s.browse(site.address + "/dark"); assert s.hit(site, "dark=") == "/hit?dark=true"; s.pump(1.5)
        assert min(pixel(s.shot(), 1000, 1400)) > 240, "it is dark by itself"
        s.tap(986, 58); s.pump(0.8); s.shot("web-menu"); s.tap(682, 407); s.pump(0.5); s.tap(100, 700)
        s.wait(lambda: max(pixel(s.shot("web-darkened"), 1000, 1400)) < 60, "a dark page")
        assert not qml(s), qml(s)


def test_canvas_asks_for_the_school():
    with Web() as s:
        s.run("elios-web", "--id", "web-canvas", "--app", "canvas")
        s.wait(lambda: any(a["app_id"] == "web-canvas" for a in s.apps), "Canvas", 20); s.pump(1.5); s.shot("web-canvas")
        assert not qml(s), qml(s)


if __name__ == "__main__":
    run_all([v for k, v in list(globals().items()) if k.startswith("test_")])
