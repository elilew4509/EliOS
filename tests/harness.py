# SPDX-License-Identifier: GPL-2.0-or-later
"""Run EliOS headless at the iPad's resolution with the CPU renderer, and drive it by touch."""
import json, os, shutil, signal, socket, subprocess, tempfile, time

BUILD = os.environ.get("ELIOS_BUILD", "/work/build-pc")
OUT = os.environ.get("ELIOS_SHOTS", "/work/shots")


class Session:
    def __init__(self, shell=None, size="2048x1536", transform="normal", env=None, scale="2", options=()):
        self.dir = tempfile.mkdtemp(prefix="elios-")
        os.chmod(self.dir, 0o700)
        self.env = dict(os.environ, XDG_RUNTIME_DIR=self.dir, HOME=self.dir, WLR_BACKENDS="headless",
                        WLR_RENDERER="pixman", WLR_LIBINPUT_NO_DEVICES="1", ELIOS_TEST="1") | (env or {})
        cmd = [f"{BUILD}/compositor/elios-compositor", "--size", size, "--transform", transform, "--scale", scale, *options]
        if shell:
            cmd += ["--shell", shell]
        self.log = open(f"{self.dir}/log", "w+", errors="replace")
        self.children = []
        self.proc = subprocess.Popen(cmd, env=self.env, stdout=self.log, stderr=self.log)
        path = self.wait(lambda: next((f"{self.dir}/{f}" for f in os.listdir(self.dir) if f.startswith("elios-wayland") and f.endswith(".sock")), None), "socket")
        self.env["ELIOS_SOCKET"] = path
        self.env["WAYLAND_DISPLAY"] = os.path.basename(path)[6:-5]
        self.env["ELIOS_GUEST_DISPLAY"] = f"{self.dir}/elios-{self.env['WAYLAND_DISPLAY']}.guests"
        self.sock = socket.socket(socket.AF_UNIX)
        self.sock.connect(path)
        self.sock.setblocking(False)
        self.buf = b""
        self.events, self.apps, self.active = [], [], 0
        self.pump(0.1)

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        if exc[0]:
            self.log.flush(); self.log.seek(0); print("--- session log\n" + self.log.read()[-3000:])
        for c in self.children:
            c.kill()
        self.proc.terminate()
        try:
            self.exit = self.proc.wait(5)
        except subprocess.TimeoutExpired:
            self.proc.kill(); raise AssertionError("compositor did not end")
        self.leftover = sorted(os.listdir(self.dir))
        shutil.rmtree(self.dir, ignore_errors=True)

    def pump(self, seconds=0.05):
        end = time.monotonic() + seconds
        while True:
            try:
                data = self.sock.recv(65536)
                if not data:
                    raise AssertionError("compositor closed the connection")
                self.buf += data
                while b"\n" in self.buf:
                    line, self.buf = self.buf.split(b"\n", 1)
                    e = json.loads(line)
                    if e["event"] == "apps":
                        self.apps, self.active, self.beside = e["apps"], e["active"], e["beside"]
                    else:
                        self.events.append((e["event"], e.get("value")))
                        self.last = e
                continue
            except BlockingIOError:
                pass
            if time.monotonic() >= end:
                return
            time.sleep(0.005)

    def wait(self, what, name, timeout=10):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if self.proc.poll() is not None:
                self.log.flush(); self.log.seek(0)
                raise AssertionError(f"compositor ended ({self.proc.returncode}): {self.log.read()[-2000:]}")
            if hasattr(self, "sock"):
                self.pump(0)
            r = what()
            if r:
                return r
            time.sleep(0.02)
        raise AssertionError(f"timed out waiting for {name}; apps={getattr(self, 'apps', None)} events={getattr(self, 'events', None)}")

    def send(self, line):
        data = line.encode() + b"\n"
        while data:
            try:
                data = data[self.sock.send(data):]
            except BlockingIOError:
                self.pump(0.005)

    def ok(self, line):
        """Send a command that must succeed."""
        self.events.clear(); self.send(line); self.pump(0.05)
        assert ("error", None) not in self.events, line

    def fails(self, line):
        self.events.clear(); self.send(line); self.pump(0.05)
        assert ("error", None) in self.events, f"accepted: {line}"

    def run(self, *cmd, **kw):
        p = subprocess.Popen(cmd, env=dict(self.env, **kw), stdout=self.log, stderr=self.log)
        self.children.append(p)
        return p

    def launch(self, app_id, *cmd, **kw):
        have = {a["id"] for a in self.apps}
        self.run(*cmd, **kw)
        return self.wait(lambda: next((a for a in self.apps if a["id"] not in have and a["app_id"] == app_id), None), app_id)

    def tap(self, x, y, hold=0.04):
        self.send(f"touch down 1 {x} {y}"); self.pump(hold); self.send("touch up 1"); self.pump(0.05)

    def swipe(self, x0, y0, x1, y1, seconds=0.15, hold=0, steps=12):
        self.send(f"touch down 1 {x0} {y0}")
        for i in range(1, steps + 1):
            self.pump(seconds / steps)
            self.send(f"touch move 1 {x0 + (x1 - x0) * i / steps} {y0 + (y1 - y0) * i / steps}")
        self.pump(hold)
        self.send("touch up 1"); self.pump(0.08)

    def stats(self):
        self.send("stats"); self.events.clear()
        self.wait(lambda: any(e[0] == "stats" for e in self.events), "stats")
        return self.last

    def shot(self, name=None):
        """Screenshot as (width, height, rgb bytes); saved as PNG too when named."""
        if name:
            os.makedirs(OUT, exist_ok=True)
            subprocess.run(["grim", f"{OUT}/{name}.png"], env=self.env, check=True, timeout=20)
        ppm = subprocess.run(["grim", "-t", "ppm", "-"], env=self.env, check=True, stdout=subprocess.PIPE, timeout=20).stdout
        head = ppm.split(b"\n", 3)
        w, h = map(int, head[1].split())
        return w, h, head[3]


def pixel(shot, x, y):
    w, _, data = shot
    i = (int(y) * w + int(x)) * 3
    return tuple(data[i:i + 3])


def run_all(tests):
    """Run each test in a process of its own, a few at a time. Names as arguments choose tests."""
    import concurrent.futures, sys
    if len(sys.argv) == 3 and sys.argv[1] == "--one":
        next(t for t in tests if t.__name__ == sys.argv[2])()
        sys.exit(0)
    names = [t.__name__ for t in tests if not sys.argv[1:] or t.__name__ in sys.argv[1:]]

    def one(name):
        start = time.monotonic()
        try:
            p = subprocess.run([sys.executable, sys.argv[0], "--one", name], stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True, timeout=100)
            return name, p.returncode, p.stdout, time.monotonic() - start
        except subprocess.TimeoutExpired as e:
            return name, 1, f"timed out: {e.stdout}", time.monotonic() - start

    failed = 0
    # Four at a time leaves the timing-sensitive gestures enough CPU on an ordinary PC.
    with concurrent.futures.ThreadPoolExecutor(min(4, os.cpu_count() or 1)) as pool:
        for name, code, out, seconds in pool.map(one, names):
            failed += code != 0
            print(f"{'FAIL' if code else 'ok  '} {name} ({seconds:.1f} s)" + (f"\n{out}" if code else ""), flush=True)
    print(f"{len(names) - failed} passed, {failed} failed")
    sys.exit(failed != 0)
