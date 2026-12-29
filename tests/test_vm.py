#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The whole system on the virtual iPad (tools/vm run): real services, used by touch only.

Positions are for landscape, 1024 x 768, as in test_shell.py. Pictures go to .work/shots/vm-*.png.
The last steps switch the machine off, so each run needs a fresh disk: tools/vm disk. Arguments choose tests or parts by name.
"""
import array
import base64
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

TOP = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOP / "tools"))
from vmctl import Vm  # noqa: E402
from pdf import make_pdf  # noqa: E402

GROUND = (3, 9, 5)  # shellenv.py

vm = Vm()


class Skipped(Exception):
    """Something outside EliOS is missing. Not a failure, and not a pass."""


def ssh(command, root=False, check=False):
    if root:
        command = "doas -n /usr/bin/vm-root " + "'" + command.replace("'", "'\\''") + "'"
    r = subprocess.run([TOP / "tools/vm", "ssh", command], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    assert not check or r.returncode == 0, r.stdout
    return r.stdout.strip()


def wait(condition, name, timeout=15):
    end = time.time() + timeout
    while time.time() < end:
        if value := condition():
            return value
        time.sleep(0.4)
    vm.shot(TOP / ".work/shots/vm-failed.png")
    raise AssertionError(f"timed out waiting for {name}")


def panel(x, y):  # the panel is portrait; the session starts in landscape
    return y * 2, 2048 - x * 2


def tap(x, y, pause=0.6):
    vm.tap(*panel(x, y))
    time.sleep(pause)


APPS = ["Browser", "Calculator", "Calendar", "Canvas", "Clock", "Dictionary", "Files", "Get Apps", "Music", "Notes", "Pictures", "Reader", "Settings", "Sketch",
        "System Monitor", "Text", "Videos", "YouTube"]


def icon(name):
    """The place of an app on the home screen, also of one that a test has just added."""
    n = sorted({*APPS, name}, key=str.lower).index(name)
    return 118 + n % 6 * 157.3, 278 + n // 6 * 136


def swipe(x0, y0, x1, y1, **options):
    vm.swipe(*panel(x0, y0), *panel(x1, y1), **options)
    time.sleep(0.6)


def settled(name, timeout=30):
    """Until what a tap has opened is drawn: the picture has changed for the last time."""
    last = None

    def same():
        nonlocal last
        now = vm.shot()[2]
        before, last = last, now
        return now == before
    time.sleep(1.5)
    wait(same, name, timeout)


def opened(name="the app", timeout=60):
    """Until an app of EliOS is drawn: the line below its title goes across the whole screen. While it starts, the home screen stands still
    too, and a tap that comes too early lands there."""
    def line():
        w, _, pixels = vm.shot()
        seen = {pixels[(int(py) * w + int(px)) * 3 + 1] for px, py in (panel(x, 84) for x in range(20, 1010, 30))}
        return len(seen) == 1 and seen.pop() > 60
    wait(line, name, timeout)
    settled(name)


def drawn():
    """Until the screen shows more than one color: on a busy PC a new session stays black for longer than a few seconds."""
    wait(lambda: (lambda w, h, p: len({p[i:i + 3] for i in range(0, len(p), 3 * 997)}) > 3)(*vm.shot()), "a picture on the screen", 90)


def picture(name):
    vm.shot(TOP / f".work/shots/vm-{name}.png")


def running(name):
    return ssh(f"pidof {name}")


def services():
    bad = [line for line in ssh("rc-status default").splitlines() if "[" in line and "started" not in line]
    assert not bad, bad
    log = (TOP / f".work/vm/serial{os.environ.get('ELIOS_VM', '0').removeprefix('0')}.log").read_text(errors="replace")
    assert "ERROR" not in log and "[ !! ]" not in log, log
    assert ssh("cat /run/orchard-ready"), "not ready"
    assert "zram0" in ssh("cat /proc/swaps")


def installed():
    """Only on a disk that tests/test_install.py made: what the installer set up works after the start."""
    if "missing" in ssh("test -e /etc/orchard/boot-entry || echo missing"):
        raise Skipped("not an installed disk")
    assert "/boot vfat" in ssh("cat /proc/mounts"), "the boot partition is not mounted"
    login = subprocess.Popen([TOP / "tools/vm", "ssh", "-tt", "doas /usr/bin/id -u"], stdin=subprocess.PIPE,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    seen = b""
    while not seen.rstrip().endswith(b"password:"):  # typing before the prompt is thrown away
        byte = login.stdout.read(1)
        assert byte, seen
        seen += byte
    login.stdin.write(b"rehearsal only 4711\n")
    login.stdin.flush()  # and stays open: closing it would end the terminal before the answer
    answer = login.stdout.read().split()
    login.wait(timeout=20)
    assert answer and answer[-1] == b"0", answer  # the password works, and gives the user root
    for service in ("orchard-buttons", "orchard-keyboard"):
        assert "started" not in ssh(f"rc-service {service} status"), f"{service} would act on the same keys as EliOS"
    # A kernel update writes a new entry; the trigger must work on the running system.
    out = ssh("rm /boot/loader/entries/*.conf; /usr/lib/orchard/boot-entries sync 2>&1; ls /boot/loader/entries", root=True)
    assert "elios-4d6c1a2b-7.3.0" in out, out
    assert "CET" in ssh("date"), "time zone"


def names():
    """The DNS server a Wi-Fi network tells reaches /etc/resolv.conf, as iwd passes it on: through resolvconf."""
    servers = lambda: ssh("cat /etc/resolv.conf")
    kept = servers()
    ssh("echo nameserver 192.0.2.53 | resolvconf -a wlan7.test", root=True); assert "192.0.2.53" in servers(), servers()
    ssh("resolvconf -f -d wlan7.test", root=True); assert "192.0.2.53" not in servers()
    # An iPad set up with an image whose file was empty is put right when the screen starts.
    ssh(": > /etc/resolv.conf; . /etc/init.d/elios 2> /dev/null; checkpath() { :; }; fc-cache() { :; }; start_pre; echo nameserver 192.0.2.54 | resolvconf -a wlan7.test", root=True)
    assert "192.0.2.54" in servers(), servers()
    ssh("resolvconf -f -d wlan7.test", root=True); print(f"     {len(kept)} bytes before", end="  ")


def rights():
    assert ssh("id -u") == "1000"
    assert "required" in ssh("doas -n id") and "required" in ssh("doas -n /usr/libexec/elios/power 'poweroff now'")
    assert "required" in ssh("doas -n /usr/libexec/elios/power trial none") and "required" in ssh("doas -n /usr/libexec/elios/power trial")
    # Neither can restart fast here: a plain disk has no boot entry, and the virtual iPad's kernel can't load another.
    entry = ssh("ls /boot/loader/entries 2>/dev/null; true", root=True)
    why = "load: Function not implemented" if entry else "no boot entry"
    said = ssh("doas -n /usr/libexec/elios/power restart 2>&1; echo $?").splitlines()
    assert said == [f"No fast restart: {why}", "1"], said
    assert ssh("find / -xdev -perm -4000 -o -xdev -perm -2000 2>/dev/null", root=True) == "/usr/bin/doas"
    assert ssh("stat -c '%a %U %G' /etc/shadow", root=True) == "640 root shadow"
    owners = ssh("ps -o user,args | grep -E 'elios-(shell|compositor)' | grep -v grep")
    assert owners and "root" not in owners, owners


def memory():
    row = ssh("free -m").splitlines()[1].split()
    print(f"     home screen: {int(row[1]) - int(row[6])} MB of {row[1]} MB in use", end="  ")
    assert int(row[1]) - int(row[6]) < 350
    for name in ("elios-compositor", "elios-shell"):  # drawing is the processor's work here
        assert "libLLVM" not in ssh(f"cat /proc/$(pidof {name})/maps"), f"{name} loads the GPU's compiler"


def meters():
    """The numbers in the status bar follow the real processor."""
    def red():  # how much of the status bar is: its blocks are above 90%
        width, _, pixels = vm.shot()
        at = [panel(x / 2, 14) for x in range(1024, 2040)]
        return sum(p[0] > 200 and p[1] < 160 for p in (pixels[(round(y) * width + round(x)) * 3:][:3] for x, y in at))
    try:
        tap(*icon("System Monitor")); wait(lambda: running("elios-monitor"), "System Monitor")
        wait(lambda: red() == 0, "a quiet processor", 30)
        ssh("(for i in 1 2 3 4; do timeout 12 sh -c 'while :; do :; done' & done) > /dev/null 2>&1; true")
        wait(lambda: red() > 60, "a full bar", 12)
        picture("meters")
        wait(lambda: red() == 0, "a quiet processor again", 30)
    finally:
        swipe(512, 767, 512, 300)  # home


def join_wifi():
    ssh("modprobe mac80211_hwsim radios=2", root=True)
    wait(lambda: "wlan1" in ssh("iwctl device list"), "simulated radios")
    ssh("iwctl device wlan1 set-property Mode ap; sleep 1; iwctl ap wlan1 start EliTest qwertyuiop")
    tap(512, 702)  # Settings, in the dock; it opens at Wi-Fi
    wait(lambda: running("elios-settings"), "settings")
    wait(lambda: "EliTest" in ssh("iwctl station wlan0 get-networks"), "the network in the air", 30)
    time.sleep(2)
    picture("wifi")
    tap(500, 185, 1.5)  # the only network
    picture("wifi-password")
    for i in range(10):  # the top letter row of the on-screen keyboard
        tap((i + 0.5) * 1024 / 11, 523, 0.15)
    picture("wifi-typed")
    tap(930, 593)  # its Return
    wait(lambda: "connected" in ssh("iwctl station wlan0 show | grep -i State").replace("disconnected", ""), "a connection", 25)
    time.sleep(1)
    picture("wifi-joined")
    width, _, pixels = vm.shot()
    x, y = panel(512, 700)  # where the space bar was
    assert pixels[(y * width + x) * 3:][:3] == bytes(GROUND), "the keyboard should go with the password field"


def clock_is_set():
    """The clock never goes back at a start, and when it is set, everything follows at once."""
    now = lambda: int(ssh("date +%s"))
    def restarted(by):  # the clock set to so many seconds after what was kept, then the service as at a start
        return ssh(f"rc-service --nodeps elios-clock stop > /dev/null; kept=$(stat -c %Y /var/lib/misc/elios-time); date -s @$((kept + {by})) > /dev/null; rc-service --nodeps elios-clock start > /dev/null; echo $(($(date +%s) - kept))", root=True)
    real = now(); began = time.time()
    back = lambda: ssh(f"date -s @{int(real + time.time() - began)} > /dev/null", root=True)
    try:
        ahead = int(restarted(7200).split()[-1]); assert 7200 <= ahead < 7260, f"a right clock was changed: {ahead}"
        back(); behind = int(restarted(-7200).split()[-1]); assert 0 <= behind < 60, f"a clock that is behind stays so: {behind}"
        back(); time.sleep(1)
        conf = "~/.config/elios/settings.conf"
        end = (now() + 600) * 1000
        ssh(f"(grep -v '^timerEnd' {conf}; echo timerEnd={end}) > {conf}.new; mv {conf}.new {conf}"); time.sleep(1.5)
        def bar():
            w, _, pixels = vm.shot(); return [pixels[(int(py) * w + int(px)) * 3 + 1] > 100 for x in range(12, 60) for y in range(8, 22) for px, py in [panel(x, y)]]
        before = bar(); ssh("date -s @$(($(date +%s) + 1200)) > /dev/null", root=True)
        wait(lambda: bar() != before, "the status bar to follow", 4)
        moved = lambda: float(ssh(f"sed -n 's/^timerEnd=//p' {conf}") or 0) - end
        wait(lambda: abs(moved() - 1200000) < 3000, f"the timer to go on; {moved()}", 6)
        ssh(f"grep -v '^timerEnd' {conf} > {conf}.new; mv {conf}.new {conf}")
    finally:
        back(); time.sleep(1)
    assert "started" in ssh("rc-status -a | grep syslog"), "the log was stopped with the clock"


def report():
    """What Settings and tools/report collect as root: enough to find a fault, and nothing that is secret."""
    ssh("logger 'a device 0a:1b:2c:3d:4e:5f was seen'")
    start, text = time.time(), ssh("doas -n /usr/libexec/elios/report")
    took = time.time() - start
    print(f"{len(text.splitlines())} lines in {took:.1f} s", end="  ")
    assert took < 8 and "elios/report: line" not in text, "slow, or the helper itself has a fault"
    for part in ("Linux version", "elios-compositor", "Mem:", "virtio", "/run/elios.log", "qt6-qtbase-", "memory of the apps"):
        assert part in text, f"{part} is missing in the report"
    assert "0a:1b:2c:xx:xx:xx" in text and "3d:4e:5f" not in text, "whole hardware addresses in the report"
    for secret in "qwertyuiop", "$6$", "PRIVATE KEY", ssh("cut -d' ' -f2 ~/.ssh/authorized_keys | head -1")[:60]:
        assert secret and secret not in text, "a secret in the report"
    assert "required" in ssh("doas -n /usr/libexec/elios/report /etc/shadow"), "the helper takes arguments"


def shell_and_compositor_recover():
    first = running("elios-shell")
    ssh("kill -9 " + first)
    wait(lambda: running("elios-shell") not in ("", first), "a new shell")
    assert running("elios-settings"), "apps survive the shell"
    first = running("elios-compositor")
    ssh("kill -9 " + first)
    wait(lambda: running("elios-compositor") not in ("", first), "a new session")
    wait(lambda: running("elios-shell"), "its shell")
    time.sleep(3)
    picture("recovered")


def lock_screen_without_a_pin():
    """The screen goes dark by itself; a touch lights the pond, and only a swipe up gets past it."""
    conf = "~/.config/elios/settings.conf"
    def dark_after(seconds):
        ssh(f"mkdir -p ~/.config/elios; touch {conf}; (echo '[General]'; echo screenOffSeconds={seconds}; grep -v '^screenOffSeconds\\|^.General' {conf}) > {conf}.new; mv {conf}.new {conf}")
    dark = lambda: max(vm.shot()[2]) == 0
    dark_after(8)
    wait(dark, "the screen to go dark", 40)
    dark_after(120)
    time.sleep(1)
    tap(512, 702)
    wait(lambda: not dark(), "light")
    time.sleep(2)
    picture("pond")
    before = vm.shot()[2]
    time.sleep(2)
    assert vm.shot()[2] != before, "the fish don't move"
    tap(512, 702, 2)
    assert not running("elios-settings"), "a touch reached the home screen"
    swipe(512, 600, 512, 250)
    time.sleep(1.5)
    tap(512, 702)
    wait(lambda: running("elios-settings"), "settings after the swipe")
    ssh("kill " + running("elios-settings"))
    wait(lambda: not running("elios-settings"), "settings to end")


def lock_with_pin():
    pin = "doas -n /usr/libexec/elios/pin"
    assert ssh(f"printf '\\n2468\\n' | {pin} set") == "ok"
    for command in ("cat /etc/elios/pin", "rm -f /etc/elios/pin", "ls /var/lib/elios", "ls /var/lib/elios-update", f"echo 1111 | {pin} check", f"echo | {pin} clear",
                    f"{pin} check 2468", "/usr/libexec/elios/pin check"):
        out = ssh(command + "; echo $?")
        assert out.split()[-1] != "0" and "$6$" not in out, (command, out)
    first = running("elios-compositor")
    ssh("kill -9 " + first)  # the session starts again, locked
    wait(lambda: running("elios-compositor") not in ("", first) and running("elios-shell"), "a new session")
    drawn(); time.sleep(3)
    picture("locked")
    swipe(900, 1, 900, 400)
    tap(512, 702)
    assert not running("elios-settings"), "an app opened behind the lock"
    for x, y in ((774, 293), (676, 371), (872, 371), (774, 449), (872, 527)):  # 2 4 6 8 OK
        tap(x, y, 0.3)
    time.sleep(4)
    picture("unlocked")
    tap(512, 702)
    wait(lambda: running("elios-settings"), "settings after the right PIN")
    assert ssh(f"echo 2468 | {pin} clear") == "ok"


def music():
    """Each kind of file by touch, with the decoders built for the iPad; what the sound card gets has the song's tone."""
    ssh("modprobe snd-aloop index=0 pcm_substreams=1", root=True)
    kinds = {"mp3": 500, "m4a": 700, "flac": 900, "ogg": 1100, "opus": 1300}
    with tempfile.TemporaryDirectory(dir=TOP / ".work") as folder:
        make = " && ".join(f"ffmpeg -v error -f lavfi -i sine=frequency={hz}:duration=60:sample_rate=48000 -ac 2 -metadata title={i} -metadata artist=Ada -metadata album=Tones"
                           f" -metadata track={i} /work/{Path(folder).name}/{kind}.{kind}" for i, (kind, hz) in enumerate(kinds.items(), 1))
        subprocess.run(["bash", "-c", f". tools/env.sh; in_devroot sh -c '{make}'"], cwd=TOP, check=True)
        subprocess.run(["bash", "-c", f"tar -C {folder} -c . | tools/vm ssh 'tar -C Music -x'"], cwd=TOP, check=True)
    swipe(512, 766, 512, 300)
    tap(*icon("Music"))
    pid = wait(lambda: running("elios-music"), "Music", 30).strip()
    def lit(x0, y0, x1, y1):  # is there something bright in this place?
        w, _, pixels = vm.shot()
        return any(pixels[(int(py) * w + int(px)) * 3 + 1] > 150 for x in range(x0, x1, 3) for y in range(y0, y1, 3) for px, py in [panel(x, y)])
    opened("Music's window")  # until then the home screen is still there
    wait(lambda: lit(85, 155, 136, 210), "the album", 30)
    tap(110, 180)
    settled("the album")
    every = lambda: [pid, *running("sounds").split(), *running("pictures").split()]  # with its helpers
    ticks = lambda: sum(sum(map(int, line.rsplit(")", 1)[1].split()[11:13])) for line in ssh(f"cat {' '.join(f'/proc/{p}/stat' for p in every())}").splitlines())
    for i, (kind, hz) in enumerate(kinds.items()):
        tap(600, 118 + 60 * i, 1.5)
        wait(lambda: "pcmC0D0p" in ssh(f"ls -l /proc/{pid}/fd"), f"{kind} to play")
        ssh("arecord -q -D hw:0,1 -f S16_LE -r 48000 -c 2 -d 2 /tmp/song.wav")
        raw = subprocess.run([TOP / "tools/vm", "ssh", "cat /tmp/song.wav"], stdout=subprocess.PIPE).stdout[44:]
        sound = array.array("h", raw[:len(raw) // 4 * 4])[::2][24000:]
        heard = sum(a < 0 <= b for a, b in zip(sound, sound[1:])) * 48000 / len(sound)
        print(f"{kind} {heard:.0f}", end="  ")
        assert abs(heard - hz) < 15 and max(sound) > 1000, f"{kind}: {heard} Hz instead of {hz}, {max(sound)} loud"
    picture("music")
    print([{k: int(v) // 1024 for k, v, *_ in map(str.split, ssh(f"cat /proc/{p}/smaps_rollup", root=True).splitlines()[1:]) if k in ("Pss:", "Private_Dirty:")} for p in every()], "MB", end="  ")
    time.sleep(20)
    assert len(every()) == 2, f"helpers without work: {every()}"
    swipe(512, 766, 512, 300)  # home; it goes on
    before = ticks()
    time.sleep(10)
    assert "pcmC0D0p" in ssh(f"ls -l /proc/{pid}/fd")
    print(f"{(ticks() - before) / 10:.0f}% CPU", end="  ")
    ssh(f"kill {pid}")
    time.sleep(1)


def videos():
    """A film by touch, with the decoders in the sandbox: no network, and the user's folders only to read. Colors tell the time."""
    with tempfile.TemporaryDirectory(dir=TOP / ".work") as folder:
        colors = ("red", "lime", "blue")
        make = "ffmpeg -v error " + " ".join(f"-f lavfi -i color={c}:s=640x360:r=30:d=40" for c in colors) + \
            " -f lavfi -i sine=440:d=120 -filter_complex [0:v][1:v][2:v]concat=n=3[v] -map [v] -map 3:a -c:v libx264 -preset ultrafast -pix_fmt yuv420p"
        subprocess.run(["bash", "-c", f". tools/env.sh; in_devroot {make.replace('[', chr(92) + '[').replace(']', chr(92) + ']').replace(';', chr(92) + ';')} /work/{Path(folder).name}/Colors.mp4"], cwd=TOP, check=True)
        subprocess.run(["bash", "-c", f"tools/vm ssh 'cat > Downloads/Colors.mp4' < {folder}/Colors.mp4"], cwd=TOP, check=True)
    def color(x=512, y=384):
        w, _, p = vm.shot(); x, y = panel(x, y); at = (int(y) * w + int(x)) * 3
        return [name for name, on in (("red", (1, 0, 0)), ("lime", (0, 1, 0)), ("blue", (0, 0, 1))) if all((v > 180) == bool(o) for v, o in zip(p[at:at + 3], on))]
    swipe(512, 766, 512, 300)
    tap(*icon("Videos"))
    pid = wait(lambda: running("elios-video"), "Videos", 30).split()[0]
    def lit(x0, y0, x1, y1):
        w, _, pixels = vm.shot()
        return any(pixels[(int(py) * w + int(px)) * 3 + 1] > 150 for x in range(x0, x1, 2) for y in range(y0, y1, 2) for px, py in [panel(x, y)])
    wait(lambda: lit(32, 110, 80, 123) and not lit(200, 75, 300, 170), "its list", 60)  # the clock of the home screen is gone
    time.sleep(1); picture("videos")
    tap(400, 126)
    wait(lambda: color() == ["red"], "the film", 30)
    time.sleep(5); tap(512, 384, 0.8); tap(560, 730)  # the middle of the line
    wait(lambda: color() == ["lime"], "the middle", 20); picture("video")
    seen = ssh(f"nsenter -t {pid} -m -n sh -c 'ls /sys/class/net 2>/dev/null; grep -c : /proc/net/dev; ls /home/tablet; touch /home/tablet/Downloads/x 2>&1'; grep -E 'CapEff|NoNewPrivs' /proc/{pid}/status", root=True)
    assert "wlan" not in seen and "Documents" not in seen and "Read-only" in seen and "NoNewPrivs:\t1" in seen, seen
    ticks = lambda: sum(map(int, ssh(f"cat /proc/{pid}/stat").rsplit(")", 1)[1].split()[11:13]))
    before = ticks(); time.sleep(8); used = (ticks() - before) / 8; print(f"{used:.0f}% CPU", end="  "); picture("video-later")
    assert used > 5, "the film stands still"
    # Beside another app it goes on while that one is used.
    swipe(512, 766, 512, 300); tap(*icon("Notes")); opened("Notes")
    swipe(512, 766, 512, 450, hold=0.7); settled("the open apps"); picture("overview")
    tap(570, 172); settled("both"); picture("beside")
    assert color(250, 398) == ["lime"], "no film beside the notes"  # on the left, for Notes was in front
    tap(38, 730)  # play
    time.sleep(1); tap(768, 500)  # among the notes
    wait(lambda: color(250, 398) == ["blue"], "the film to go on", 70); picture("beside-later")
    before = ticks(); time.sleep(8); print(f"beside another app {(ticks() - before) / 8:.0f}%", end="  ")
    ssh(f"kill {pid} {running('elios-notes').strip()}; rm Downloads/Colors.mp4")


def archives():
    """A zip file by touch: bsdtar unpacks it in a sandbox that has only the file and the new folder."""
    ssh("""mkdir -p Aaa; python3 - <<'P'
import zipfile
with zipfile.ZipFile("/home/tablet/Aaa/Essay.zip", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("Essay/text.txt", "Beans want warm soil.")
    z.writestr("Essay/big.bin", bytes(300 << 20))
P""")
    swipe(512, 766, 512, 300); tap(428, 702)
    wait(lambda: "elios-files" in ssh("ps -o args"), "Files", 30); time.sleep(3); tap(300, 118); time.sleep(1.5); tap(300, 118)
    seen = ""
    def done():
        nonlocal seen
        pid = ssh("pidof bsdtar").split()
        if pid and not seen:
            seen = ssh(f"nsenter -t {pid[0]} -m -n sh -c 'ls /; ls /home /new; grep -c : /proc/net/dev' 2>&1", root=True)
        return ssh("ls Aaa/Essay 2>/dev/null")
    wait(done, "its contents", 90); picture("archives")
    assert ssh("cat Aaa/Essay/text.txt") == "Beans want warm soil." and ssh("ls -A Aaa").split() == ["Essay", "Essay.zip"], ssh("ls -A Aaa")
    assert seen and "archive" in seen and "tablet" not in seen and "etc" not in seen.split(), seen
    ssh("rm -r Aaa; pkill -f '[e]lios-files'")


def files_over_wifi():
    """Files offers a file to another device and takes one, from a sandbox that has these two things only."""
    ssh("mkdir -p Aaa; echo Beans > Aaa/a.txt; rm -f Downloads/sent*")
    swipe(512, 766, 512, 300); tap(428, 702)
    wait(lambda: "elios-files" in ssh("ps -o args"), "Files", 30); time.sleep(3); tap(300, 118); time.sleep(1.5)
    swipe(300, 118, 300, 118, hold=1.3); tap(816, 56)
    args = lambda: [r for r in ssh("ps -o pid,args").splitlines() if "/exchange " in r and "bwrap" not in r]
    pid, _, code, *_ = wait(args, "the server")[-1].split(); time.sleep(3.5); picture("over-wifi")
    address = ssh("/sbin/ip -4 -o address show scope global | sed 's/.*inet //; s,/.*,,' | head -1")
    def ask(method, path, body=""):
        return ssh(f"""python3 - <<'P'
import http.client
c = http.client.HTTPConnection("{address}", 8080, timeout=9); c.request("{method}", "{path}", "{body}"); r = c.getresponse(); print(r.status, r.read().decode())
P""")
    page, file, door = ask("GET", f"/{code}"), ask("GET", f"/{code}/get/0"), ask("GET", "/")
    assert "a.txt" in page and file == "200 Beans" and "The code" in door, (address, page, file, door)
    assert ask("PUT", f"/{code}/put/sent.txt", "warm soil").startswith("200"); wait(lambda: ssh("cat Downloads/sent.txt") == "warm soil", "what was sent")
    seen = ssh(f"nsenter -t {pid} -m sh -c 'ls /; ls -A /offered /inbox; ls /home /etc /run; echo x > /offered/a.txt' 2>&1", root=True)
    assert "a.txt" in seen and "tablet" not in seen and "resolv" not in seen and ("ead-only" in seen or "denied" in seen), seen
    swipe(1, 400, 260, 400); time.sleep(1); assert not args() and "arriving" not in ssh("ls -A Downloads"), "it goes on without its page"
    ssh("rm -r Aaa Downloads/sent.txt; pkill -f '[e]lios-files'")


def reader():
    """A PDF by touch. The program that reads it has no network and sees none of the user's files."""
    with tempfile.TemporaryDirectory() as folder:
        make_pdf(f"{folder}/Garden.pdf", [(f"Chapter {n + 1}", ["Beans want warm soil and a wall to the south."] * 36, ((1, 0, 0), (0, 0, 1))[n % 2]) for n in range(300)])
        with open(f"{folder}/Garden.pdf", "rb") as f:
            subprocess.run([TOP / "tools/vm", "ssh", "cat > Documents/Garden.pdf"], stdin=f, check=True)
    swipe(512, 766, 512, 300)
    fonts = ssh("fc-cache --system-only --verbose 2>&1")
    assert "skipping, existing cache is valid" in fonts and "caching, new cache" not in fonts, fonts
    tap(*icon("Reader")); opened("Reader")
    tap(100, 180, 4)
    picture("reader")
    pid = wait(lambda: running("pages").split(), "the program that reads it")[-1]
    confined(pid)
    times = ssh("""cat > /tmp/pace.py <<'P'
import subprocess, sys, time
f = open("/home/tablet/Documents/Garden.pdf", "rb")
import os
os.dup2(f.fileno(), 3)
p = subprocess.Popen(["/usr/libexec/elios/pages"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, pass_fds=[3])
t = time.time(); p.stdout.readline(); print("open", round((time.time() - t) * 1000))
t = time.time()
for n in range(5):
    p.stdin.write(b"render %d 1800 0 0 0 0\\n" % n); p.stdin.flush()
    w, h = map(int, p.stdout.readline().split()[1:]); p.stdout.read(w * h * 4)
print("page", round((time.time() - t) * 200), "ms")
P
python3 /tmp/pace.py""")
    assert " ms" in times, times
    print(times.replace("\n", " "), end="  ")
    app = running("elios-reader").strip()
    print("own memory", [int(line.split()[1]) // 1024 for line in ssh(f"cat /proc/{app}/smaps_rollup /proc/{pid}/smaps_rollup | grep Private_Dirty").splitlines()], "MB", end="  ")
    ssh(f"kill {app}")
    wait(lambda: not running("pages"), "its helper to end with it", 5)


def confined(pid):
    """Into a helper's own view of the system, as root: what is there at all?"""
    seen = ssh(f"nsenter -t {pid} -m -n sh -c 'ls -d /home /run /etc/passwd /sys 2>/dev/null; ls /sys/class/net /proc/net/dev; grep -c : /proc/net/dev; id'; grep -E 'CapEff|NoNewPrivs' /proc/{pid}/status", root=True)
    assert not any(w in seen for w in ("/home", "/run", "/etc/passwd", "wlan", "eth")) and "NoNewPrivs:\t1" in seen and "CapEff:\t0000000000000000" in seen, seen


def pictures():
    """WebP and a drawing, decoded by the helper in its sandbox."""
    with tempfile.TemporaryDirectory(dir=TOP / ".work") as folder:
        make = f"ffmpeg -v error -f lavfi -i color=lime:s=1600x1200 -frames:v 1 /work/{Path(folder).name}/new.webp"
        subprocess.run(["bash", "-c", f". tools/env.sh; in_devroot sh -c '{make}'"], cwd=TOP, check=True)
        (Path(folder) / "drawing.svg").write_text("<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10'><rect width='10' height='10' fill='#ff0000'/></svg>")
        subprocess.run(["bash", "-c", f"tar -C {folder} -c . | tools/vm ssh 'mkdir -p Pictures; tar -C Pictures -x; touch -d 2020-01-01 Pictures/drawing.svg'"], cwd=TOP, check=True)
    swipe(512, 766, 512, 300)
    tap(*icon("Pictures")); opened("Pictures")
    def color(x, y):
        w, _, pixels = vm.shot()
        px, py = panel(x, y)
        at = (int(py) * w + int(px)) * 3
        return tuple(pixels[at:at + 3])
    near = lambda a, b: all(abs(x - y) < 16 for x, y in zip(a, b))
    wait(lambda: near(color(111, 183), (0, 255, 0)) and near(color(311, 183), (255, 0, 0)), "both pictures", 30)
    picture("pictures")
    confined(running("pictures").split()[-1])
    ssh(f"kill {running('elios-viewer').strip()}")
    wait(lambda: not running("pictures"), "its helper to end with it", 5)


def note_to_word():
    """A note becomes a Word file, and Reader shows it."""
    ssh("mkdir -p Documents/Notes; printf 'My Garden\\n# Soil\\nBeans want **warm** soil.\\n- a spade\\n1. Dig\\n' > Documents/Notes/a.txt")
    swipe(512, 766, 512, 300)
    tap(*icon("Notes")); opened("Notes")
    settled("the note")
    tap(874, 58, 1.5)
    settled("the question")
    picture("note-to-word")
    tap(404, 422, 1.5)
    wait(lambda: ssh("ls Downloads").strip() == "My Garden.docx", "the file")
    settled("the answer")
    tap(512, 338)
    wait(lambda: running("pages"), "Reader", 30)
    time.sleep(3)
    settled("the page")
    picture("word")
    w, _, pixels = vm.shot()
    ink = sum(pixels[(int(py) * w + int(px)) * 3 + 1] > 120 for x in range(200, 820, 2) for y in range(100, 400, 2) for px, py in [panel(x, y)])
    assert ink > 200, f"an empty page? {ink}"
    ssh(f"kill {running('elios-reader').strip()} {running('elios-notes').strip()}")


def write_on_pdf():
    """A line and a text over a page, and a new PDF with both, made by another helper."""
    with tempfile.TemporaryDirectory() as folder:
        make_pdf(f"{folder}/Sheet.pdf", [("Question", ["Why do beans climb?"], (1, 0, 0))])
        with open(f"{folder}/Sheet.pdf", "rb") as f:
            subprocess.run([TOP / "tools/vm", "ssh", "mkdir -p Documents; cat > Documents/Sheet.pdf"], stdin=f, check=True)
    swipe(512, 766, 512, 300)
    tap(*icon("Reader")); opened("Reader")
    settled("the shelf")
    tap(100, 180, 3)  # the newest
    settled("the page")
    tap(818, 58, 1.5)  # the pen
    swipe(300, 400, 700, 400)
    settled("the line")
    w, _, pixels = vm.shot()
    px, py = panel(500, 400)
    lines = [max(pixels[(y * w + x) * 3:][:3]) for x, y in ((int(px) + d, int(py)) for d in range(-6, 7))]
    assert min(lines) < 90 and max(lines) > 240, f"no line: {lines}"
    picture("write")
    start = time.time()
    tap(948, 58, 0)  # Save as PDF
    wait(lambda: "Sheet (written).pdf" in ssh("ls Documents"), "the new PDF", 30)
    print(f"new PDF after {time.time() - start:.1f} s", end="  ")
    assert ssh("head -c 5 'Documents/Sheet (written).pdf'") == "%PDF-" and "Writing" in ssh("strings 'Documents/Sheet (written).pdf'"), "not on the page"
    settled("the answer")
    picture("written")
    ssh(f"kill {running('elios-reader').strip()}; rm Documents/Sheet*")


def clock_rings():
    """A timer set by touch, with the app closed: the shell rings, and the bells come out of the sound card."""
    ssh("modprobe snd-aloop index=0 pcm_substreams=1", root=True)
    swipe(512, 766, 512, 300)
    tap(*icon("Clock"), 0)
    # On the screen, not only started. The middle of the top edge is the status bar; a little below is the window.
    wait(lambda: running("elios-clock"), "the clock app")
    opened("the clock app's window")
    tap(793, 58, 1)
    tap(295, 561, 1)  # 1 min
    picture("timer")
    ssh("kill " + wait(lambda: running("elios-clock"), "the clock app"))
    assert "timerEnd" in ssh("cat ~/.config/elios/settings.conf")
    playing = lambda: "pcmC0D0p" in ssh("ls -l /proc/$(pidof elios-shell)/fd")
    assert not playing()
    wait(playing, "the ringing", 75)
    time.sleep(1)
    ssh("arecord -q -D hw:0,1 -f S16_LE -r 48000 -c 2 -d 5 /tmp/bells.wav")
    picture("ringing")
    tap(512, 612, 1.5)  # Stop, before anything here can fail and leave it on the screen
    raw = subprocess.run([TOP / "tools/vm", "ssh", "cat /tmp/bells.wav"], stdout=subprocess.PIPE).stdout[44:]
    sound = array.array("h", raw[:len(raw) // 4 * 4])[::2]

    def level(frequency):  # Goertzel, over the loudest half second
        part, best = 24000, 0
        for start in range(0, len(sound) - part, part // 2):
            w = 2 * math.pi * frequency / 48000
            re = sum(v * math.cos(w * i) for i, v in enumerate(sound[start:start + part]))
            im = sum(v * math.sin(w * i) for i, v in enumerate(sound[start:start + part]))
            best = max(best, 2 * math.hypot(re, im) / part)
        return best

    bells, other = [round(level(f)) for f in (659.3, 880, 1108.7)], round(level(760))
    print(f"     bells at {bells}, beside them {other}", end="  ")
    assert min(bells) > 1000 and other < min(bells) / 5, "not our bells"
    assert not playing() and "timerEnd" not in ssh("cat ~/.config/elios/settings.conf")
    ssh("modprobe -r snd-aloop", root=True)


def get_an_app():
    out = ssh("doas -n /usr/libexec/elios/apps install mines; echo $?").splitlines()
    assert out[-1] == "1" and "Check the Wi-Fi" in out[-2] and "mines" not in ssh("cat /etc/apk/world"), out
    subprocess.run([TOP / "tools/vm", "online"], check=True)
    if "bad address" in ssh("wget -q -T 8 -O /dev/null http://dl-cdn.alpinelinux.org/alpine/ 2>&1"):
        raise Skipped("no internet")
    helper = "doas -n /usr/libexec/elios/apps"
    for wrong in ("install bash", "install 'mines; id'", "install '#'", "install", "run mines"):
        assert ssh(f"{helper} {wrong} >/dev/null 2>&1; echo $?") == "2", wrong
    swipe(512, 766, 512, 300)
    tap(*icon("Get Apps")); opened("Get Apps")
    picture("store")
    tap(950, 488)  # Mines
    start_of_install = time.time()
    # However slow the line is; not if nothing moves for two minutes.
    moved, last = time.time(), ""
    while "gnome-mines" not in ssh("cat /etc/apk/world"):
        # What this question itself sends is little.
        now = sum(int(l.split(":")[1].split()[0]) for l in ssh("cat /proc/net/dev").splitlines() if ":" in l) // 200_000, ssh("cat /run/elios-apps.log", root=True)
        if now != last:
            moved, last = time.time(), now
        assert time.time() - moved < 120 and time.time() - start_of_install < 1500, f"the app does not install; {now[1][-300:]}"
        time.sleep(2)
    wait(lambda: not ssh("pidof apk"), "apk to end", 60)
    time.sleep(2)
    assert max(vm.shot()[2]) > 0, "the screen went dark while installing"
    picture("store-installed")
    assert ssh("find / -xdev -perm -4000 -o -xdev -perm -2000 2>/dev/null", root=True) == "/usr/bin/doas"
    swipe(512, 766, 512, 300)
    tap(*icon("Mines"))  # Mines, after Get Apps
    pid = wait(lambda: running("gnome-mines"), "the app", 30)
    time.sleep(12)
    picture("guest")
    # Look at the world through the app's eyes.
    view = f"/proc/{pid}/root"
    assert ssh(f"ls {view}/run/user/1000", root=True).split() == ["elios-sound", "wayland-0"]
    assert ssh(f"ls -A {view}/run/user/1000/elios-sound", root=True) == ""  # no headphones, no sound server
    assert "Documents" not in ssh(f"ls {view}/home/tablet", root=True)
    assert ssh(f"ls -A {view}/ | tr '\\n' ' '", root=True).split() == ["bin", "dev", "etc", "home", "lib", "proc", "run", "sbin", "tmp", "usr"]
    status = ssh(f"grep -E 'CapEff|NoNewPrivs|NSpid' /proc/{pid}/status", root=True)
    assert "CapEff:\t0000000000000000" in status and "NoNewPrivs:\t1" in status and len(status.split("NSpid:")[1].split()) >= 2, status
    ssh(f"kill {pid}")
    wait(lambda: not running("gnome-mines"), "the app to end")
    assert ssh(f"{helper} remove mines >/dev/null; echo $?") == "0"
    assert "gnome" not in ssh("ls /usr/share/applications")


def second_controller(program):
    """Two virtual Bluetooth controllers, and what the tests need to be a device on the second."""
    out = ""
    if "missing" in ssh("python3 -c 'import dbus, gi' 2>/dev/null || echo missing"):
        subprocess.run([TOP / "tools/vm", "online"], check=True)
        for _ in range(3):  # a lost download is not worth a skipped test
            out = ssh("apk add --no-cache py3-dbus py3-gobject3 && echo added", root=True)
            if "added" in out:
                break
            time.sleep(3)
    btvirt = TOP / ".work/bluez/out/btvirt"
    if not btvirt.exists() or "missing" in ssh("python3 -c 'import dbus, gi' 2>/dev/null || echo missing"):
        raise Skipped("no emulator (tools/btvirt) or no internet: " + out[-300:])
    for source, target in ((btvirt, "btvirt"), (TOP / "tests" / program, program)):
        with source.open("rb") as f:
            subprocess.run([TOP / "tools/vm", "ssh", f"cat > /tmp/{target}; chmod +x /tmp/{target}"], stdin=f, check=True)
    # Over a slow line that took so long that the screen went dark and locked: one touch wakes it, the next opens it.
    for _ in range(2):
        swipe(512, 766, 512, 300); time.sleep(1)


FOUND = "/org/bluez/hci0/dev_00_AA_01_01_00_01"
known = lambda: ssh("dbus-send --system --print-reply --dest=org.bluez / org.freedesktop.DBus.ObjectManager.GetManagedObjects")


def bluetooth_keyboard():
    """Real BlueZ, uhid, the kernel's HID driver and libinput, against a pretend keyboard on a second virtual controller."""
    second_controller("btkeyboard.py")
    said = lambda: ssh("cat /tmp/keyboard.log").splitlines()
    ssh("modprobe -a hci_vhci snd-aloop; rm -f /tmp/code /tmp/keyboard.log; (setsid /tmp/btvirt -l2 >/dev/null 2>&1 &); sleep 3; bluetoothctl power on; "
        "(setsid dbus-monitor --system \"interface='org.bluez.Agent1'\" >/tmp/agent.log 2>&1 &); "
        "(setsid python3 /tmp/btkeyboard.py /tmp/keyboard /tmp/keyboard.log >/tmp/keyboard.err 2>&1 &); sleep 2", root=True)
    wait(lambda: "advertised" in said() and "services" in said(), f"the keyboard; {said()} {ssh('cat /tmp/keyboard.err')}", 20)
    do = lambda line: ssh(f"echo '{line}' > /tmp/keyboard", root=True)  # its fifo is root's
    note = lambda: ssh("find Documents -name '*.txt' -exec cat {} +")
    swipe(512, 766, 512, 300)
    tap(512, 702)  # Settings
    wait(lambda: running("elios-settings"), "settings"); opened("Settings")
    tap(120, 170, 1)  # Bluetooth
    wait(lambda: FOUND in known(), "the keyboard to be found", 40)
    time.sleep(2)
    picture("keyboard-found")
    do("agent")
    wait(lambda: "answering" in said(), "the keyboard's own answers")
    tap(955, 186)  # Pair
    # EliOS shows a code, which is typed on the keyboard.
    code = wait(lambda: [line.split()[-1] for line in ssh("grep -A3 member=DisplayPasskey /tmp/agent.log").splitlines() if "uint32" in line], "a code", 30)[0]
    time.sleep(1)
    picture("keyboard-code")
    ssh(f"echo {code} > /tmp/code")
    wait(lambda: any(line.startswith("listened") for line in said()), f"the connection; {said()}", 40)
    wait(lambda: "Test Keyboard" in ssh("cat /proc/bus/input/devices"), "the kernel's keyboard", 20)
    time.sleep(2)
    picture("keyboard-connected")
    # From here on nothing is touched. The home screen by the Cmd key alone, Notes by its name, a note, saved by itself.
    do("key cmd"); time.sleep(1); do("text notes"); time.sleep(2); picture("keyboard-search"); do("key enter")
    wait(lambda: ssh("pgrep -f elios-notes"), "Notes"); time.sleep(5)
    do("key cmd+n"); time.sleep(1.5); do("text Beans from the keyboard, 3 rows.")
    wait(lambda: "Beans from the keyboard, 3 rows." in note(), f"the note; {note()!r}", 20)
    picture("keyboard-note")
    do("key cmd+a"); do("key cmd+c"); do("key right"); do("key cmd+v")
    wait(lambda: note().count("Beans from") == 2, f"copy and paste; {note()!r}", 15)
    # Its volume keys, as the kernel hands them on. (The virtual iPad has no speaker to turn up.)
    ssh("""(setsid timeout 60 python3 -c '
import glob, os, select, struct
files = [os.open(f"/dev/input/{os.path.basename(p)}", os.O_RDONLY) for d in glob.glob("/sys/class/input/input*") if "Test Keyboard" in open(d + "/name").read() for p in glob.glob(d + "/event*")]
print("ready", flush=True)
while True:
    for f in select.select(files, [], [])[0]:
        for *_, kind, code, value in struct.iter_unpack("llHHi", os.read(f, 2400)):
            if kind == 1: print(code, value, flush=True)
' > /tmp/codes 2>&1 &); sleep 2""", root=True)
    wait(lambda: "ready" in ssh("cat /tmp/codes"), "the listener"); do("key volume-up"); do("key volume-down")
    wait(lambda: ssh("cat /tmp/codes").splitlines() == ["ready", "115 1", "115 0", "114 1", "114 0"], f"the volume keys; {ssh('cat /tmp/codes')}", 8)
    do("battery 8"); time.sleep(2); picture("keyboard-battery")
    # It falls asleep, and is back with the next key: nobody has to open Settings.
    there = lambda: "Test Keyboard" in ssh("cat /proc/bus/input/devices")
    do("sleep")
    wait(lambda: not there(), "it to be gone", 20)
    tap(700, 300, 2); picture("keyboard-gone")  # the on-screen keyboard is back
    do("wake")
    wait(there, "it to come back by itself", 30)
    time.sleep(2); do("text Again.")
    wait(lambda: "Again." in note(), f"what it types after its sleep; {note()!r}", 15)
    picture("keyboard-again")


def headphones():
    """Real BlueZ, PipeWire and SBC, against pretend headphones on a second virtual controller."""
    second_controller("headset.py")
    assert not running("pipewire"), "the sound server runs without headphones"
    heard = lambda: ssh("cat /tmp/heard").splitlines()
    ssh("modprobe -a hci_vhci snd-aloop; rm -f /tmp/heard; (setsid /tmp/btvirt -l2 >/dev/null 2>&1 &); sleep 3; "
        "(setsid python3 /tmp/headset.py /tmp/heard >/tmp/headset.log 2>&1 &); sleep 2; bluetoothctl power on", root=True)
    wait(lambda: "ready" in heard(), "the headphones", 10)
    swipe(512, 766, 512, 300)
    tap(512, 702)  # Settings
    wait(lambda: running("elios-settings"), "settings"); opened("Settings")
    tap(120, 170, 1)  # Bluetooth
    wait(lambda: FOUND in known(), "the headphones to be found", 30)
    time.sleep(2)
    picture("headphones")
    # Headphones have no screen and no keys. (Both controllers share one BlueZ here, which gives them the tablet's.)
    ssh("(echo mgmt.select 1; sleep 0.5; echo mgmt.io-cap 3; sleep 0.5; echo quit) | bluetoothctl", root=True)
    tap(955, 186)  # Pair
    wait(lambda: any(line.startswith("configured") for line in heard()), "pairing and the connection", 40)
    wait(lambda: "pipewire" in ssh("cat ~/.config/alsa/asoundrc 2>/dev/null"), "the switch to the headphones", 20)
    picture("headphones-connected")
    sound = "export XDG_RUNTIME_DIR=/run/user/1000 PIPEWIRE_RUNTIME_DIR=/run/user/1000/elios-sound; "
    for _ in range(5):  # their own volume, full, may come late
        said = ssh(sound + "wpctl get-volume @DEFAULT_AUDIO_SINK@")
        assert "Volume: 0.40" in said, f"not quiet at first: {said[-300:]!r}; {heard()[-4:]}"
        time.sleep(1)
    ssh("""python3 -c 'import wave, math, array
w = wave.open("/tmp/tone.wav", "wb"); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
w.writeframes(array.array("h", [int(16000 * math.sin(2 * math.pi * 440 * i / 48000)) for i in range(48000 * 6) for _ in (0, 1)]).tobytes())'""")
    ssh(sound + "aplay -q /tmp/tone.wav")  # as any app does
    tones = [line.split() for line in heard() if line.startswith("heard") and len(line.split()) == 4]  # the last may be half written
    print(f"     heard {tones[2:4]}", end="  ")
    # The sound arrives whole; the headphones make it quiet themselves: they were told 40 % of 127.
    assert any(abs(float(t[3]) - 440) < 5 and abs(float(t[2]) - 0.345) < 0.01 for t in tones), tones
    volumes = lambda: [int(line.split()[1]) for line in heard() if line.startswith("volume")]
    assert volumes() and volumes()[-1] == 51, volumes()
    # The same from an app in the sandbox, started from the home screen.
    ssh("cp /tmp/tone.wav /usr/share/tone.wav; printf '[Desktop Entry]\\nType=Application\\nName=Headphone tone\\nExec=aplay /usr/share/tone.wav\\n' "
        "> /usr/share/applications/tone.desktop", root=True)
    loud = lambda: sum(line.startswith("heard") and abs(float(line.split()[2]) - 0.345) < 0.01 for line in heard())
    before = loud()
    swipe(512, 766, 512, 300)
    time.sleep(1)
    picture("headphones-home")
    tap(*icon("Headphone probe"), 5)
    wait(lambda: loud() >= before + 3, "the tone from a sandboxed app", 15)
    ssh("rm /usr/share/applications/tone.desktop /usr/share/tone.wav", root=True)
    # The sound server is in a sandbox too: apps can ask it to load things.
    view = f"/proc/{running('pipewire').split()[0]}/root"
    assert ssh(f"ls -A {view}/", root=True).split() == ["bin", "dev", "etc", "lib", "proc", "run", "sbin", "tmp", "usr"]
    assert ssh(f"ls -A {view}/run {view}/run/user/1000 | grep -v :", root=True).split() == ["dbus", "user", "elios-sound"]
    # The channel that carries the volume is lost, or never came: the shell opens it, without a loud moment.
    theirs = ssh("dbus-send --system --print-reply --dest=org.bluez / org.freedesktop.DBus.ObjectManager.GetManagedObjects | grep -o '/org/bluez/hci0/dev_[0-9A-F_]*' | head -n 1", root=True).strip()
    control = lambda: "true" in ssh(f"dbus-send --system --print-reply --dest=org.bluez {theirs} org.freedesktop.DBus.Properties.Get string:org.bluez.MediaControl1 string:Connected", root=True)
    assert control(), "no channel for the volume"
    ssh(f"dbus-send --system --print-reply --dest=org.bluez {theirs} org.bluez.Device1.DisconnectProfile string:0000110e-0000-1000-8000-00805f9b34fb", root=True)
    wait(lambda: not control(), "the channel to close", 5); wait(control, "the channel for the volume to come back", 15)
    # It crashes while the headphones are connected: they come back by themselves.
    route = lambda: "pipewire" in ssh("cat ~/.config/alsa/asoundrc 2>/dev/null")
    ssh(f"kill -9 {running('pipewire')}", root=True)
    wait(lambda: not route(), "the speakers after the crash", 10)
    wait(route, "the headphones after the crash", 40)
    before = loud()
    ssh(sound + "aplay -q /tmp/tone.wav")
    assert loud() >= before + 3, heard()[-12:]
    swipe(512, 766, 512, 300)
    tap(512, 702, 2)  # Settings, still open
    ssh(sound + "(aplay -q /tmp/tone.wav >/dev/null 2>&1 &)")  # the volume is sent only while something plays
    tap(120, 255, 1.5)  # Sound: the slider, about a quarter
    tap(450, 140, 1)
    wait(lambda: 20 < volumes()[-1] < 45, "the slider to reach the headphones", 10)
    picture("headphones-sound")
    tap(120, 170, 6)  # Bluetooth again
    rows = ssh("ps -o args").splitlines()
    assert "pipewire" in rows and "wireplumber" in rows
    tap(955, 186)  # Disconnect
    wait(lambda: "no file" in ssh("cat ~/.config/alsa/asoundrc 2>/dev/null || echo no file"), "the speakers again", 20)
    assert "Loopback" in ssh("aplay -v -D default -f cd -d 1 /dev/zero 2>&1"), "the sound card is not the default again"
    tap(955, 118)  # Bluetooth off
    wait(lambda: not running("pipewire") and not running("wireplumber"), "the sound server to end", 20)
    ssh("killall btvirt; pkill -f headset.py; apk del --no-network py3-dbus py3-gobject3; true", root=True)


def sound_limits():
    """An app in the sandbox can play, but not record, and not lift the limit that protects the speakers."""
    ssh("modprobe snd-dummy", root=True)
    wait(lambda: "Master" in ssh("amixer -c Dummy sget Master 2>/dev/null"), "the pretended sound card")
    probe = """exec > ~/out 2>&1
aplay -q -D plughw:Dummy -d 1 -f cd /dev/zero && echo played
amixer -c Dummy sget Master > /dev/null && echo mixer read
amixer -c Dummy sset Master 77 > /dev/null && echo mixer changed
arecord -q -D plughw:Dummy -d 1 -f cd /tmp/x.wav && echo recorded
ls /dev/snd
echo end"""
    out = "/home/tablet/.local/share/elios/apps/probe/out"
    # Outside the sandbox all four work, so a failure inside means something.
    ssh(f"cat > /tmp/probe.sh <<'E'\n{probe}\nE\nsh /tmp/probe.sh; mv ~/out /tmp/out")
    free = ssh("cat /tmp/out")
    assert all(word in free for word in ("played", "mixer read", "mixer changed", "recorded")), free
    ssh("amixer -q -c Dummy sset Master 20; cp /tmp/probe.sh /usr/share/probe.sh; printf '[Desktop Entry]\\nType=Application\\nName=Headphone probe\\n"
        "Exec=sh /usr/share/probe.sh\\n' > /usr/share/applications/probe.desktop", root=True)
    swipe(512, 766, 512, 300)
    time.sleep(1)
    tap(*icon("Headphone probe"))
    wait(lambda: "end" in ssh(f"cat {out} 2>/dev/null").splitlines(), "the probe", 20)
    boxed = ssh(f"cat {out}")
    ssh("rm /usr/share/applications/probe.desktop /usr/share/probe.sh", root=True)
    assert "played" in boxed and "mixer read" in boxed, boxed
    assert "mixer changed" not in boxed and "recorded" not in boxed, boxed
    assert not [n for n in boxed.split() if n.startswith("pcm") and n.endswith("c")], boxed
    assert "[20]" not in boxed and " 20 " in ssh("amixer -c Dummy sget Master"), "the control was changed"


def app_limits():
    """An app that takes all memory, or starts processes without end, hurts only itself."""
    before = running("elios-shell"), running("elios-compositor")
    home, group = "/home/tablet/.local/share/elios/apps/probe", "/sys/fs/cgroup/elios/apps/probe"

    def probe(program):
        ssh(f"rm -rf {home}/*; cat > /usr/share/probe.py <<'E'\n{program}\nE\n"
            "printf '[Desktop Entry]\\nType=Application\\nName=Headphone probe\\nExec=python3 /usr/share/probe.py\\n' > /usr/share/applications/probe.desktop", root=True)
        swipe(512, 766, 512, 300)
        time.sleep(3)  # until the home screen has made room for it
        tap(*icon("Headphone probe"))

    probe("import time\nfor i in range(200):\n    globals()[f'x{i}'] = b'x' * 10_000_000\n    open('/home/tablet/got', 'w').write(str(i))\n    time.sleep(0.02)\ntime.sleep(60)")
    wait(lambda: "oom_group_kill 1" in ssh(f"cat {group}/memory.events"), "the greedy app to be ended", 150)
    got = int(ssh(f"cat {home}/got"))
    assert 30 < got < 100, got  # of 10 MB each, in a machine with 965 MB
    probe("import subprocess, time\nn = 0\ntry:\n    while n < 1000:\n        subprocess.Popen(['sleep', '20']); n += 1\nexcept OSError:\n    pass\nopen('/home/tablet/count', 'w').write(str(n))\ntime.sleep(3)")
    count = wait(lambda: ssh(f"cat {home}/count 2>/dev/null"), "the end of new processes", 60)
    assert 200 < int(count) < 256, count
    ssh(f"echo 1 > {group}/cgroup.kill; rm /usr/share/applications/probe.desktop /usr/share/probe.py", root=True)
    print(f"     ended at {got * 10} MB, stopped at {count} processes", end="  ")
    assert before == (running("elios-shell"), running("elios-compositor")), "EliOS itself was hit"
    assert "/elios/session" in ssh(f"cat /proc/{before[0]}/cgroup")


def browser():
    """The browser's engine in both of its sandboxes, on a page from this machine: does it draw, hear a touch, and fit?"""
    page = """<!doctype html><meta name=viewport content="width=device-width"><body style="margin:0;background:#00f;height:100vh"
        onclick="document.body.style.background='#0f0';fetch('/touched');a.play()"><audio id=a loop src=/tone.wav></audio><script>fetch('/ran')</script>"""
    entry = "[Desktop Entry]\nType=Application\nName=Headphone page\nExec=elios-web --id web-probe http://127.0.0.1:8000/\n"
    ssh("mkdir -p /run/page" + "".join(f"; echo {base64.b64encode(text.encode()).decode()} | base64 -d > {place}" for text, place in (
        (page, "/run/page/index.html"), (entry, "/usr/share/applications/web-probe.desktop"))) + """; modprobe snd-dummy; python3 -c 'import wave, math, array
w = wave.open("/run/page/tone.wav", "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000)
w.writeframes(array.array("h", [int(9000 * math.sin(2 * math.pi * 440 * i / 16000)) for i in range(16000 * 4)]).tobytes())'""", root=True)
    server = subprocess.Popen([TOP / "tools/vm", "ssh", "cd /run/page && exec python3 -u -m http.server 8000 --bind 127.0.0.1 > /tmp/page.log 2>&1"])
    asked = lambda what: what in ssh("cat /tmp/page.log")
    try:
        swipe(512, 766, 512, 300); time.sleep(1); start = time.time()
        tap(*icon("Headphone page"))
        wait(lambda: asked("/ran"), "the page's script", 90); took = time.time() - start
        time.sleep(3); picture("browser")
        tap(512, 400); wait(lambda: asked("/touched"), "the touch", 20)
        group = "/sys/fs/cgroup/elios/apps/web-probe"
        used, tasks = int(ssh(f"cat {group}/memory.current")) >> 20, int(ssh(f"cat {group}/pids.current"))
        # Pages are drawn by children of the engine's "zygote", which on Alpine keep its name. Every program in EliOS's sandbox has a
        # filter for system calls already, so what counts is what a page's process has beyond the browser itself.
        rows = [l.split("|") for l in ssh(r"""for p in $(cat """ + group + """/cgroup.procs); do
            echo "$p|$(sed -n 's/^PPid:.//p' /proc/$p/status)|$(sed -n 's/^NSpid:.//p' /proc/$p/status | wc -w)|$(sed -n 's/^Seccomp_filters:.//p' /proc/$p/status)|$(readlink /proc/$p/ns/user)|$(readlink /proc/$p/ns/net)|$(tr '\\0' ' ' < /proc/$p/cmdline)"; done""", root=True).splitlines()]
        main = next(r for r in rows if r[6].startswith("elios-web"))
        inner = [r for r in rows if "--type=zygote" in r[6] and "--no-zygote-sandbox" not in r[6]]
        pages = [r for r in inner if int(r[3]) > int(main[3])]
        assert pages, f"no page's process has a filter of its own: {rows}"
        for r in pages:
            assert int(r[2]) > int(main[2]) and r[4] != main[4] and r[5] != main[5], f"a page's process sees what the browser sees: {r}, {main}"
        assert not any("--no-sandbox" in r[6] for r in rows), "the engine runs without its own sandbox"
        print(f"     first page after {took:.0f} s, {used} MB and {tasks} tasks", end="  ")
        assert not int(ssh(f"grep '^oom_kill ' {group}/memory.events").split()[1])
        # It is heard. Behind the home screen it goes on and is spared; the shell knows it, through the sandbox, and stops it.
        time.sleep(4); swipe(512, 766, 512, 300)
        rank = lambda: ssh(f"cat /proc/{main[0]}/oom_score_adj").strip()
        wait(lambda: rank() == "300", "the browser that is heard to be spared", 10)
        swipe(900, 1, 900, 300); time.sleep(1.5); picture("browser-sound")
        tap(978, 256); wait(lambda: rank() == "800", "the pause from the control center", 12)
        tap(978, 256); wait(lambda: rank() == "300", "the sound again", 12)
        tap(200, 700)
    finally:
        server.kill()
        ssh("pkill -f [h]ttp.server; for g in /sys/fs/cgroup/elios/apps/web-probe; do echo 1 > $g/cgroup.kill; done; rm -f /usr/share/applications/web-probe.desktop", root=True)


NEW = "/usr/share/elios/of-the-update"


def update_folder(name):
    work = TOP / ".work/vm" / name
    shutil.rmtree(work, ignore_errors=True)
    return work


def package(work, name, version, files, **environment):
    for path, text in files.items():
        (work / name / path).parent.mkdir(parents=True, exist_ok=True)
        (work / name / path).write_text(text)
    subprocess.run([TOP / "tools/package", "--version", version, "--extra", work / name, "--output", work / f"{name}.apk"],
                   check=True, capture_output=True, env={**os.environ, **environment})
    return (work / f"{name}.apk").read_bytes()


def send(data, command="install"):
    r = subprocess.run([TOP / "tools/vm", "ssh", f"doas -n /usr/libexec/elios/update {command}"], input=data, capture_output=True, timeout=280)
    return r.returncode, (r.stdout + r.stderr).decode()


def version():
    return ssh("cat /usr/share/elios/version")


def update():
    """Over the cable, as tools/update does it: only a newer version with EliOS's own signature, and back if its screen doesn't start."""
    work = update_folder("update")
    foreign = package(work, "foreign", "0.9.1_p202701010000", {NEW.strip("/"): "foreign"}, ELIOS_KEYS=str(work / "keys"))
    good = package(work, "good", "0.9.3_p202701010000", {NEW.strip("/"): "good", "etc/mpv/mpv.conf": "# of the update\n"})
    before, shell = version(), running("elios-shell")
    ssh("echo '# the user' >> /etc/mpv/mpv.conf", root=True)
    ssh("echo kept > ~/Documents/kept.txt")
    for what, data in ("another key", foreign), ("damaged", good[:2000000] + b"?" + good[2000001:]), ("cut off", good[:-9]), ("nothing", b""):
        status, said = send(data)
        assert status == 1 and "not an update" in said, (what, status, said)
    status, said = send((TOP / ".work/elios.apk").read_bytes())
    assert status == 3 and "Nothing to do" in said, (status, said)
    assert version() == before and running("elios-shell") == shell, "a refused update changed something"
    assert "required" in ssh("doas -n /usr/sbin/apk add mines"), "the user became root"

    status, said = send(good)
    assert status == 0 and "0.9.3_p202701010000 runs" in said, (status, said)
    assert version() == "0.9.3_p202701010000" and ssh(f"cat {NEW}") == "good" and running("elios-shell")
    assert "# the user" in ssh("cat /etc/mpv/mpv.conf"), "a changed setting was overwritten"
    assert ssh("cat ~/Documents/kept.txt") == "kept"
    assert ssh("find / -xdev -perm -4000 -o -xdev -perm -2000 2>/dev/null", root=True) == "/usr/bin/doas"
    status, said = send((TOP / ".work/elios.apk").read_bytes())
    assert status == 3, ("an older one was taken", status, said)
    status, said = send(b"", "back")
    assert status == 0, (status, said)
    wait(lambda: running("elios-shell"), "the screen after going back", 60)
    assert version() == before and "missing" in ssh(f"test -e {NEW} || echo missing")
    status, said = send(b"", "back")
    assert status == 1 and "no version" in said, (status, said)
    shutil.rmtree(work)


def update_that_fails():
    """Its session ends at once, or its shell does: the version before must come back by itself."""
    work, before = update_folder("update-fails"), version()
    broken = package(work, "broken", "0.9.2_p202701010000", {"usr/libexec/elios/session": "#!/bin/sh\nexit 3\n", NEW.strip("/"): "broken"})
    status, said = send(broken)
    assert status == 1 and before in said, (status, said)
    wait(lambda: running("elios-shell"), "the old version's screen", 60)
    assert version() == before and "missing" in ssh(f"test -e {NEW} || echo missing"), "not back at the old version"

    crashing = package(work, "crashing", "0.9.2_p202701010001", {"usr/bin/elios": "#!/bin/sh\nsleep 1\nexit 1\n"})
    status, said = send(crashing)  # its compositor runs, but nothing is ever on the screen
    assert status == 1 and before in said, (status, said)
    wait(lambda: running("elios-shell"), "the old version's screen", 60)
    shutil.rmtree(work)


def console_when_the_session_cannot_start():
    ssh("echo 'exit 3' > /etc/elios/session.env; rc-service elios restart", root=True)
    wait(lambda: "showing the console" in ssh("cat /run/elios.log", root=True), "the fallback", 40)
    time.sleep(1.5)
    picture("console")
    assert ssh("cat /sys/class/tty/tty0/active") == "tty1"
    ssh("rm /etc/elios/session.env; rc-service elios restart", root=True)
    wait(lambda: running("elios-shell"), "the session again")


def switch_off_by_touch():
    time.sleep(4)
    swipe(900, 1, 900, 400)
    settled("the control center")
    tap(992, 260)
    settled("the question")
    picture("power")
    tap(512, 481)
    end = time.time() + 40
    while time.time() < end:
        try:
            vm.command("query-status")
            time.sleep(0.5)
        except (OSError, ValueError):  # the machine has gone
            return
    vm.shot(TOP / ".work/shots/vm-failed.png")
    raise AssertionError("still running")


# Parts that don't depend on each other: tools/test runs each on a machine of its own, at the same time.
PARTS = {
    "part1": (services, installed, names, rights, memory, meters, clock_is_set, join_wifi, report, shell_and_compositor_recover, lock_screen_without_a_pin, lock_with_pin, switch_off_by_touch),
    "part2": (clock_rings, browser, get_an_app),
    "part3": (music, videos, archives, files_over_wifi, reader, pictures, note_to_word, write_on_pdf, headphones),
    "part4": (sound_limits, app_limits, bluetooth_keyboard, console_when_the_session_cannot_start),
    "part5": (update, update_that_fails),
}
chosen = [t for part, tests in PARTS.items() for t in tests if not sys.argv[1:] or part in sys.argv[1:] or t.__name__ in sys.argv[1:]]
assert chosen, "no such test"
chosen.sort(key=lambda t: t is switch_off_by_touch)  # the last one
failed = 0
# "Ready" means that the compositor runs. On a busy PC the shell needs longer to draw: until then the screen has one colour.
drawn()
time.sleep(2)
for test in chosen:
    start = time.time()
    try:
        test()
        print(f"ok   {test.__name__} ({time.time() - start:.1f} s)", flush=True)
    except Skipped as e:
        print(f"SKIP {test.__name__}: {e}", flush=True)
    except Exception as e:
        failed += 1
        try:
            (TOP / ".work/shots/vm-failed.png").replace(TOP / f".work/shots/vm-failed-{test.__name__}.png")
        except OSError:
            pass  # it failed without a picture
        print(f"FAIL {test.__name__} ({time.time() - start:.1f} s): {type(e).__name__}: {str(e)[-1500:]}", flush=True)
sys.exit(failed != 0)
