# SPDX-License-Identifier: GPL-2.0-or-later
"""Measures EliOS from inside, as its user, and writes JSON; with files as arguments it shows them beside each other. See tools/bench."""
import glob
import json
import os
import signal
import socket
import subprocess
import sys
import time

APPS = "calculator clock calendar files text notes reader music viewer sketch monitor store settings video web".split()


def table(files):
    runs = [json.load(open(f)) for f in files]
    names = list(dict.fromkeys(k for r in runs for k in r))
    print("| | " + " | ".join(r.get("version", "?") for r in runs) + " |\n|---|" + "---|" * len(runs))
    for name in names:
        if name != "version":
            print(f"| {name} | " + " | ".join(str(r.get(name, "")) for r in runs) + " |")


class Session:
    def __init__(self):
        path = glob.glob(f"/run/user/{os.getuid()}/elios-*.sock")[0]
        self.env = dict(os.environ, XDG_RUNTIME_DIR=os.path.dirname(path), WAYLAND_DISPLAY=os.path.basename(path)[6:-5],
                        DBUS_SESSION_BUS_ADDRESS=f"unix:path={os.path.dirname(path)}/bus", XDG_CURRENT_DESKTOP="EliOS")
        self.socket = socket.socket(socket.AF_UNIX)
        self.socket.connect(path)
        self.rest, self.apps, self.locked = b"", [], False

    def send(self, line):
        self.socket.sendall(line.encode() + b"\n")

    def until(self, wanted, timeout):
        """Reads events until one of them is wanted. None: too late."""
        end = time.monotonic() + timeout
        while True:
            while b"\n" in self.rest:
                line, self.rest = self.rest.split(b"\n", 1)
                event = json.loads(line)
                if event["event"] == "apps":
                    self.apps = event["apps"]
                elif event["event"] == "locked":
                    self.locked = event["value"] != "off"
                if wanted(event):
                    return event
            left = end - time.monotonic()
            if left <= 0:
                return None
            self.socket.settimeout(left)
            try:
                data = self.socket.recv(65536)
            except TimeoutError:
                return None
            if not data:
                sys.exit("The session has ended.")
            self.rest += data

    def wait(self, seconds):
        self.until(lambda e: False, seconds)

    def stats(self):
        self.send("stats")
        return self.until(lambda e: e["event"] == "stats", 5)


def meminfo():
    m = {l.split(":")[0]: int(l.split()[1]) / 1024 for l in open("/proc/meminfo")}
    return m["MemTotal"] - m["MemAvailable"], m["SwapTotal"] - m["SwapFree"], m["MemTotal"]


def pids(name):
    out = []
    for p in filter(str.isdigit, os.listdir("/proc")):
        try:
            if open(f"/proc/{p}/comm").read().strip() == name[:15]:
                out.append(int(p))
        except OSError:
            pass  # it has just ended
    return out


def family(pid):
    """The process and all that it has started, sandboxes and helpers."""
    parents = {}
    for p in filter(str.isdigit, os.listdir("/proc")):
        try:
            parents[int(p)] = int(open(f"/proc/{p}/stat").read().rsplit(")", 1)[1].split()[1])
        except OSError:
            pass
    all_of_it, new = {pid}, {pid}
    while new:
        new = {p for p, q in parents.items() if q in new} - all_of_it
        all_of_it |= new
    return all_of_it


def seconds(processes):
    total = 0
    for p in processes:
        try:
            f = open(f"/proc/{p}/stat").read().rsplit(")", 1)[1].split()
            total += int(f[11]) + int(f[12])
        except OSError:
            pass
    return total / os.sysconf("SC_CLK_TCK")


def memory(processes):
    total = 0
    for p in processes:
        try:
            total += sum(int(l.split()[1]) for l in open(f"/proc/{p}/smaps_rollup") if l.startswith("Pss:"))
        except OSError:
            pass
    return total / 1024


def busy():
    f = list(map(int, open("/proc/stat").readline().split()[1:9]))
    return sum(f) - f[3] - f[4], sum(f)


def battery():
    """Watts out of the battery now, or None."""
    for d in glob.glob("/sys/class/power_supply/*/"):
        read = lambda n: open(d + n).read().strip()
        try:
            if read("type") == "Battery" and read("status") == "Discharging":
                return abs(int(read("current_now")) * int(read("voltage_now"))) / 1e12
        except (OSError, ValueError):
            pass
    return None


def main():
    r = {}
    package = [l for l in subprocess.run(["/sbin/apk", "info", "-v"], capture_output=True, text=True).stdout.splitlines() if l.startswith("elios-")]
    r["version"] = min(package, key=len, default="?")
    s = Session()
    s.wait(1)
    if s.locked:
        sys.exit("The iPad is locked: unlock it first.")
    s.send("awake on")
    s.send("home")
    r["seconds from the kernel to the first picture"] = s.stats()["started"]

    s.wait(5)
    b, power = busy(), []
    for _ in range(20):
        s.wait(1)
        power.append(battery())
    c = busy()
    r["home screen, processor %"] = round(100 * (c[0] - b[0]) / max(1, c[1] - b[1]), 1)
    used, _, total = meminfo()
    r["home screen, memory in use MB"] = f"{used:.0f} of {total:.0f}"
    for name in ("compositor", "shell"):
        r[f"{name}, memory MB"] = round(memory(pids("elios-" + name)))
    if None not in power:
        r["home screen, watts"] = round(sum(power) / len(power), 2)
    s.stats()
    s.wait(10)
    r["home screen, pictures a second"] = round(s.stats()["frames"] / 10, 1)
    f = os.statvfs("/")
    r["storage in use MB"] = round((f.f_blocks - f.f_bfree) * f.f_frsize / 1e6)

    for app in APPS:
        took, mb = [], 0
        for _ in range(2):
            before, start = {a["id"] for a in s.apps}, time.monotonic()
            command = [f"elios-{app}"] + (["about:blank"] if app == "web" else [])
            try:
                p = subprocess.Popen(command, env=s.env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
            except OSError:
                break
            if not s.until(lambda e: any(a["id"] not in before for a in s.apps), 60):
                took.append(float("nan"))
            else:
                took.append(time.monotonic() - start)
                s.wait(2)
                mb = memory(family(p.pid))
            for a in [a for a in s.apps if a["id"] not in before]:
                s.send(f"close {a['id']}")
            s.until(lambda e: all(a["id"] in before for a in s.apps), 8)
            try:
                p.wait(5)
            except subprocess.TimeoutExpired:
                os.killpg(p.pid, signal.SIGKILL)  # only what was started here
                p.wait()
        if took:
            r[f"{app}: first start s, second, memory MB"] = ", ".join(f"{t:.2f}" for t in took) + f", {mb:.0f}"

    # Moving text, as while scrolling.
    before = {a["id"] for a in s.apps}
    p = subprocess.Popen(["elios-settings", "developer", "moving"], env=s.env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
    if s.until(lambda e: any(a["id"] not in before for a in s.apps), 60):
        s.wait(3)
        s.stats()
        mine, them, b, start = seconds(family(p.pid)), seconds(pids("elios-compositor")), busy(), time.monotonic()
        s.wait(10)
        t, c, stats = time.monotonic() - start, busy(), s.stats()
        n = max(1, stats["frames"])
        r["moving text, pictures a second"] = round(stats["frames"] / t, 1)
        r["moving text, ms for each: the app, the compositor, its longest"] = f"{(seconds(family(p.pid)) - mine) * 1e3 / n:.1f}, {(seconds(pids('elios-compositor')) - them) * 1e3 / n:.1f}, {stats['max_ms']:.1f}"
        r["moving text, processor %"] = round(100 * (c[0] - b[0]) / max(1, c[1] - b[1]), 1)
    os.killpg(p.pid, signal.SIGTERM)
    s.send("home")
    json.dump(r, sys.stdout, indent=1)


table(sys.argv[1:]) if len(sys.argv) > 1 else main()
