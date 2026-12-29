# SPDX-License-Identifier: GPL-2.0-or-later
"""A headless session with the real shell, a private D-Bus and a pretend iPad (sysfs, iwd, BlueZ)."""
import os, shutil, subprocess, sys, tempfile
from harness import BUILD, Session

HERE = os.path.dirname(os.path.abspath(__file__))


def mix(a, b, part):
    return tuple(round(x + (y - x) * part) for x, y in zip(a, b))


# As in shell/ui/Theme.qml, for the green phosphor.
GROUND = mix((0, 0, 0), (0x4D, 0xFF, 0x88), 0.035)
ACCENT = (0x4D, 0xFF, 0x88)
SURFACE, LINE = mix(GROUND, ACCENT, 0.05), mix(GROUND, ACCENT, 0.4)


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)


class ShellSession(Session):
    def __init__(self, rotation="90", config="", services=True, battery="76", pin=None, headphones=False, home=None, size="1536x2048", scale="2", more=None):
        """home: a folder to keep (tools/try). more: environment that goes before what is set here."""
        self.kept = home is not None
        self.home = home or tempfile.mkdtemp(prefix="elios-home-")
        for old in ("ipad", "bin", "share"):
            shutil.rmtree(f"{self.home}/{old}", ignore_errors=True)
        self.root = root = f"{self.home}/ipad"
        supply, light, accel = f"{root}/sys/class/power_supply/battery", f"{root}/sys/class/backlight/apple_pmic_bl", f"{root}/sys/bus/iio/devices/iio:device0"
        for name, value in dict(type="Battery", capacity=battery, status="Discharging", voltage_now="3900000", current_now="-812000",
                                temp="291", cycle_count="412", charge_full="7100000", charge_full_design="8820000").items():
            write(f"{supply}/{name}", value + "\n")
        write(f"{light}/max_brightness", "2047\n"); write(f"{light}/brightness", "2047\n"); write(f"{light}/bl_power", "0\n")
        x, y = {"normal": (0, -1000), "90": (1000, 0), "180": (0, 1000), "270": (-1000, 0)}[rotation]  # as measured on an iPad Air
        write(f"{accel}/in_accel_scale", "0.00980665\n"); self.accel = accel; self.tilt(x, y)
        self.light = light; self.supply = supply
        for name in ("meminfo", "loadavg", "uptime", "stat", "sys/kernel/osrelease"):
            os.makedirs(os.path.dirname(f"{root}/proc/{name}"), exist_ok=True); os.symlink(f"/proc/{name}", f"{root}/proc/{name}")
        for pid in ("1", str(os.getpid())):  # two processes for the monitor to show
            os.symlink(f"/proc/{pid}", f"{root}/proc/{pid}")
        for name, khz in dict(scaling_cur_freq=600000, cpuinfo_max_freq=1392000).items():
            write(f"{root}/sys/devices/system/cpu/cpu0/cpufreq/{name}", f"{khz}\n")
        write(f"{root}/proc/device-tree/model", "Apple iPad Air (Wi-Fi)\0")
        if not os.path.exists(f"{self.home}/.config/elios/settings.conf"):
            write(f"{self.home}/.config/elios/settings.conf", f"[General]\nrotation={rotation}\n{config}")
            write(f"{self.home}/notes.txt", "Buy a Lightning cable.\n")
        for d in ("Documents", "Music", "Pictures"):
            os.makedirs(f"{self.home}/{d}", exist_ok=True)
        bindir = f"{self.home}/bin"; os.makedirs(bindir)
        for n in ("shell", "settings", "files", "monitor", "calculator", "text", "viewer", "store", "notes", "clock", "calendar", "sketch", "music", "reader", "dictionary"):
            os.symlink(f"{BUILD}/shell/elios", f"{bindir}/elios-{n}")
        os.makedirs(f"{root}/etc/elios"); self.pin = f"{root}/etc/elios/pin"
        for name in ("doas", "bwrap"):
            os.symlink(f"{HERE}/fake_{name}", f"{bindir}/{name}")
        os.symlink(f"{HERE}/fake_sound", f"{bindir}/wpctl")
        os.makedirs(f"{root}/usr/libexec/elios"); os.symlink(f"{HERE}/fake_sound", f"{root}/usr/libexec/elios/headphones")
        os.symlink(f"{BUILD}/shell/pages", f"{root}/usr/libexec/elios/pages"); [os.symlink(f"{BUILD}/shell/{h}", f"{root}/usr/libexec/elios/{h}") for h in ("pictures", "sounds", "stamp", "exchange")]
        os.makedirs(f"{root}/sys/fs/cgroup/elios/apps")
        os.makedirs(f"{root}/etc/apk"); write(f"{root}/etc/apk/world", "foot\nmpv\n")
        os.makedirs(f"{root}/usr/share/elios"); shutil.copy("/src/system/overlay/usr/share/elios/catalogue", f"{root}/usr/share/elios/")
        share = f"{self.home}/share"
        shutil.copytree("/src/shell/desktop", f"{share}/applications")
        os.makedirs(f"{share}/elios"); os.symlink("/src/shell/words", f"{share}/elios/words")
        os.makedirs(f"{share}/icons/hicolor/scalable"); shutil.copytree("/src/shell/icons", f"{share}/icons/hicolor/scalable/apps")
        shutil.copy("/usr/share/icons/hicolor/index.theme", f"{share}/icons/hicolor/")
        self.buses = []
        session_bus, system_bus = self.bus(), self.bus()
        env = dict(PATH=f"{bindir}:{os.environ['PATH']}", XDG_CONFIG_HOME=f"{self.home}/.config", ELIOS_SYSROOT=root, ELIOS_POLL_MS=os.environ.get("ELIOS_POLL_MS","150"),
                   HOME=self.home, ELIOS_HOME=self.home, PIN_TEST=f"{BUILD}/helpers/pin-test", HEADPHONES_PAIRED="1" if headphones else "0",
                   ELIOS_ALSA_CARD="none", ELIOS_CHIME_DEVICE="none", XDG_DATA_DIRS=f"{share}", DBUS_SESSION_BUS_ADDRESS=session_bus, DBUS_SYSTEM_BUS_ADDRESS=system_bus, QT_FORCE_STDERR_LOGGING="1") | (more or {})
        if pin:
            subprocess.run([f"{bindir}/doas", "-n", "/usr/libexec/elios/pin", "set"], input=f"\n{pin}\n", text=True, check=True, stdout=subprocess.DEVNULL,
                           env=dict(os.environ, ELIOS_SYSROOT=root, PIN_TEST=f"{BUILD}/helpers/pin-test"))
        self.fakes = None
        if services:
            self.fakes = subprocess.Popen([sys.executable, f"{HERE}/fake_services.py", f"{self.home}/services.log"], env=dict(os.environ, **env), stdout=subprocess.PIPE, text=True)
            assert self.fakes.stdout.readline() == "ready\n"
        super().__init__(shell="exec elios-shell", size=size, scale=scale, env=env, options=("--pin-file", self.pin, "--pin-command", "exec doas -n /usr/libexec/elios/pin check"))

    def bus(self):
        p = subprocess.Popen(["dbus-daemon", "--config-file", f"{HERE}/bus.conf", "--print-address", "--nofork"], stdout=subprocess.PIPE, text=True)
        self.buses.append(p)
        return p.stdout.readline().strip()

    def __exit__(self, *exc):
        try:
            super().__exit__(*exc)
        finally:
            for p in self.buses + ([self.fakes] if self.fakes else []):
                p.kill()
            if not self.kept:
                shutil.rmtree(self.home, ignore_errors=True)

    def tilt(self, x, y):
        write(f"{self.accel}/in_accel_x_raw", f"{x}\n"); write(f"{self.accel}/in_accel_y_raw", f"{y}\n")

    def read(self, path):
        with open(path) as f:
            return f.read().strip()

    def pid(self, name):
        """The process of this session: other tests run beside it."""
        for pid in filter(str.isdigit, os.listdir("/proc")):
            try:
                with open(f"/proc/{pid}/cmdline", "rb") as c, open(f"/proc/{pid}/environ", "rb") as e:
                    if os.path.basename(c.read().split(b"\0")[0]) == name.encode() and f"ELIOS_HOME={self.home}".encode() in e.read().split(b"\0"):
                        return pid
            except OSError:
                pass

    def start(self, name, *args):
        return self.launch(name, name, *args)

    def notify(self, app, summary, body, *more):
        subprocess.run(["gdbus", "call", "--session", "-d", "org.freedesktop.Notifications", "-o", "/org/freedesktop/Notifications",
                        "-m", "org.freedesktop.Notifications.Notify", app, "0", "", summary, body, "[]", "{}", "5000", *more], env=self.env, check=True, stdout=subprocess.PIPE, timeout=5)

    def warnings(self):
        self.log.flush()
        with open(self.log.name) as f:
            return [l for l in f.read().splitlines() if ".qml" in l or "QML" in l or "qt." in l]
