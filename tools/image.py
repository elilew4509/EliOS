#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pack .work/rootfs, system/overlay and the arm64 build into one root archive, without root rights.

apk installed the packages as an ordinary user, so the files on disk have the wrong owners. apk's
own database has the right ones; they go straight into the archive. Install scripts did not run:
what they would do is done here, in the open.
"""
import argparse
import gzip
import hashlib
import io
import json
import os
from pathlib import Path
import posixpath
import struct
import subprocess
import tarfile

TOP = Path(__file__).resolve().parent.parent
MERGED = ("bin", "sbin", "lib")  # links into /usr, as Orchard expects
SETUID = {"usr/bin/doas"}  # every other setuid or setgid bit is dropped
SKIP = ("usr/lib/modules/", "usr/include/", "usr/share/man/", "usr/share/doc/", "etc/rc.local.d/")
EMPTY = ("dev", "proc", "sys", "run", "tmp", "boot")
# name: (gid, members)
GROUPS = {"shadow": 42, "klogd": 990, "messagebus": 991, "seat": 992}
USERS = {"klogd": 990, "messagebus": 991}
TABLET_GROUPS = ("wheel", "audio", "video", "netdev", "seat")


def merged(name):
    first, _, rest = name.partition("/")
    return f"usr/{first}/{rest}" if first in MERGED and rest else name


class Root:
    def __init__(self, date):
        self.date = date
        self.entries = {}  # name: (TarInfo, data or path)

    def put(self, name, kind, mode, data=b"", link="", uid=0, gid=0):
        if name in self.entries and not (kind == tarfile.DIRTYPE and self.entries[name][0].isdir()):
            del self.entries[name]
        info = tarfile.TarInfo(name)
        info.type, info.mode, info.linkname, info.uid, info.gid, info.mtime = kind, mode, link, uid, gid, self.date
        if kind == tarfile.REGTYPE:
            info.size = data.stat().st_size if isinstance(data, Path) else len(data)
        self.entries[name] = (info, data)

    def file(self, name, data, mode=0o644, uid=0, gid=0):
        self.put(name, tarfile.REGTYPE, mode, data.encode() if isinstance(data, str) else data, uid=uid, gid=gid)

    def link(self, name, target):
        self.put(name, tarfile.SYMTYPE, 0o777, link=target)

    def directory(self, name, mode=0o755, uid=0, gid=0):
        self.put(name, tarfile.DIRTYPE, mode, uid=uid, gid=gid)

    def text(self, name):
        data = self.entries[name][1]
        return (data.read_bytes() if isinstance(data, Path) else data).decode()

    def resolve(self, name):
        """The entry a path leads to through links, or None."""
        for _ in range(20):
            parts, at = name.split("/"), ""
            for i, part in enumerate(parts):
                at = posixpath.join(at, part)
                entry = self.entries.get(at)
                if entry and entry[0].issym():
                    target = entry[0].linkname
                    base = target.lstrip("/") if target.startswith("/") else posixpath.join(posixpath.dirname(at), target)
                    name = posixpath.normpath(posixpath.join(base, *parts[i + 1:]))
                    break
            else:
                return name if name in self.entries else None
        return None

    def write(self, path):
        for name in list(self.entries):  # every parent exists and comes first
            while name := posixpath.dirname(name):
                if name not in self.entries:
                    self.directory(name)
                elif not self.entries[name][0].isdir():
                    raise SystemExit(f"not a directory: {name}")
        with path.open("wb") as raw, gzip.GzipFile(fileobj=raw, mode="wb", filename="", mtime=0, compresslevel=3) as z, \
                tarfile.open(fileobj=z, mode="w|", format=tarfile.PAX_FORMAT) as tar:
            for _, (info, data) in sorted(self.entries.items(), key=lambda e: e[0].split("/")):
                if isinstance(data, Path):
                    with data.open("rb") as f:
                        tar.addfile(info, f)
                else:
                    tar.addfile(info, io.BytesIO(data) if info.isreg() else None)


def owners(database):
    """{path: (uid, gid, mode)} and the package list, from apk's database."""
    result, packages, folder, last = {}, [], "", ""
    for line in database.read_text().splitlines():
        key, value = line[:1], line[2:]
        if key == "P":
            name = value
        elif key == "V":
            packages.append(f"{name}-{value}")
        elif key == "F":
            folder = last = value
        elif key == "R":
            last = posixpath.join(folder, value)
        elif key in "Ma" and key:
            uid, gid, mode = value.split(":")[:3]
            result[last] = (int(uid), int(gid), int(mode, 8))
    return result, sorted(packages)


def add_packages(root, base):
    known, packages = owners(base / "lib/apk/db/installed")
    for folder, folders, files in os.walk(base):
        here = os.path.relpath(folder, base)
        here = "" if here == "." else here
        for item in sorted(folders + files):
            source, path = Path(folder, item), posixpath.join(here, item)
            name = merged(path)
            if (name + "/").startswith(SKIP) or path.split("/")[0] in EMPTY or path in MERGED:
                continue
            uid, gid, mode = known.get(path, (0, 0, source.lstat().st_mode & 0o755 if not source.is_symlink() else 0o777))
            if source.is_symlink():
                target = os.readlink(source)
                if path != name and not target.startswith("/"):  # a relative link in a moved folder
                    target = "/" + posixpath.normpath(posixpath.join(posixpath.dirname(path), target))
                if name in root.entries:
                    if merged(target.lstrip("/")) == name:
                        continue  # /sbin/x -> /usr/sbin/x is x itself now
                    raise SystemExit(f"two packages own {name}")
                if merged(target.lstrip("/")) != name:
                    root.link(name, target)
            elif source.is_dir():
                root.directory(name, mode, uid, gid)
            else:
                if name in root.entries and not root.entries[name][0].issym():
                    raise SystemExit(f"two packages own {name}")
                root.put(name, tarfile.REGTYPE, mode if name in SETUID else mode & 0o777, source, uid=uid, gid=gid)
    return packages


def add_accounts(root):
    group, passwd, shadow = (root.text(f"etc/{f}").splitlines() for f in ("group", "passwd", "shadow"))
    have = {line.split(":")[0] for line in group}
    group += [f"{name}:x:{gid}:" for name, gid in GROUPS.items() if name not in have]
    group = [line + ("," if not line.endswith(":") else "") + "tablet" if line.split(":")[0] in TABLET_GROUPS else line
             for line in group] + ["tablet:x:1000:"]
    passwd += [f"{name}:x:{uid}:{uid}:{name}:/dev/null:/sbin/nologin" for name, uid in USERS.items()]
    passwd += ["tablet:x:1000:1000:EliOS:/home/tablet:/bin/ash"]
    # Nobody has a password until Orchard's installer gives "tablet" one.
    shadow += [f"{name}:!::0:::::" for name in USERS] + ["tablet:!:0:0:99999:7:::"]
    shadow = [":".join(["root", "!", *line.split(":")[2:]]) if line.startswith("root:") else line for line in shadow]
    root.file("etc/group", "\n".join(group) + "\n")
    root.file("etc/passwd", "\n".join(passwd) + "\n")
    root.file("etc/shadow", "\n".join(shadow) + "\n", 0o640, 0, GROUPS["shadow"])
    root.directory("home/tablet", 0o700, 1000, 1000)
    for name in ("Documents", "Music", "Pictures", "Downloads"):
        root.directory(f"home/tablet/{name}", 0o755, 1000, 1000)


def add_busybox(root, base, run):
    for program in ("bin/busybox", "bin/busybox-extras"):
        for name in subprocess.run([*run, str(base / program), "--list-full"], check=True, capture_output=True,
                                   text=True).stdout.split():
            if root.resolve(merged(name)) is None:
                root.link(merged(name), "/" + program)


def check_services(root):
    """The links are in EliOS's package (tools/package.py). A name that leads nowhere would be a service that never starts."""
    for line in (TOP / "system/runlevels").read_text().splitlines():
        if line and not line.startswith("#"):
            level, services = line.split(":")
            for service in services.split():
                if f"etc/init.d/{service}" not in root.entries:
                    raise SystemExit(f"no such service: {service}")
                if f"etc/runlevels/{level}/{service}" not in root.entries:
                    raise SystemExit(f"not started: {service}")


def splash(size=360):
    """The EliOS mark, three bars, in Orchard's format: OSPL, width, height, then b g r 0 per pixel."""
    bars = [(0.10, 0.08, 0.90), (0.40, 0.08, 0.66), (0.70, 0.08, 0.90)]  # top, left, right
    thick, ink = 0.20, (0x4F, 0x8A, 0xE0)
    pixels = bytearray()
    for y in range(size):
        for x in range(size):
            cover = 0.0
            for top, left, right in bars:  # distance to a bar with round ends, one pixel of smoothing
                r = thick / 2 * size
                cx = min(max(x + .5, left * size + r), right * size - r)
                d = ((x + .5 - cx) ** 2 + (y + .5 - top * size - r) ** 2) ** .5
                cover = max(cover, min(1.0, max(0.0, r - d + .5)))
            pixels += bytes(round(c * cover) for c in ink) + b"\0"
    return struct.pack("<4sII", b"OSPL", size, size) + bytes(pixels)


def check(root):
    dangling = [name for name, (info, _) in root.entries.items() if info.issym() and root.resolve(name) is None
                and not info.linkname.startswith(("/proc", "/run", "../run", "../proc", "/usr/lib/orchard", "/dev"))]
    for name in ("usr/sbin/init", "usr/bin/doas", "usr/sbin/resize2fs", "usr/sbin/chpasswd",
                 "usr/bin/python3", "usr/libexec/elios/pin", "usr/libexec/elios/pages", "usr/libexec/elios/pictures", "usr/libexec/elios/sounds", "usr/libexec/elios/stamp", "usr/libexec/elios/apps", "usr/libexec/elios/update", "usr/libexec/elios/report", "usr/bin/bwrap", "usr/libexec/elios/headphones", "usr/bin/pipewire", "usr/bin/wpctl",
                 "usr/bin/elios-shell", "usr/bin/elios-compositor", "usr/sbin/apk", "usr/libexec/elios/session"):
        if root.resolve(name) is None:
            raise SystemExit(f"missing: {name}")
    return dangling


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    p.add_argument("--rootfs", type=Path, required=True)
    p.add_argument("--package", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--version", required=True)
    p.add_argument("--date", type=int, required=True, help="when the packages were installed")
    p.add_argument("--run", default="", help="command that runs an arm64 program")
    a = p.parse_args()
    # One date for all files: when the packages were fetched, or EliOS changed. The clock starts from it on the first boot.
    root = Root(max(a.date, int((a.rootfs / "usr/share/elios/version").stat().st_mtime)))
    packages = add_packages(root, a.rootfs)
    for name in MERGED:
        root.link(name, f"usr/{name}")
    for name in EMPTY:
        root.directory(name, 0o1777 if name == "tmp" else 0o755)
    for name in ("etc/machine-id", "etc/motd", "var/log/apk.log"):
        root.entries.pop(name, None)
    add_busybox(root, a.rootfs, a.run.split())
    add_accounts(root)
    check_services(root)
    # Kept, so that the first update can be taken back (usr/libexec/elios/update).
    root.directory("var/lib/elios-update", 0o700)  # not in var/lib/elios, which is the PIN's
    root.file("var/lib/elios-update/current.apk", a.package.read_bytes())
    root.file("etc/apk/repositories", root.text("etc/apk/repositories")
              + "https://github.com/OrchardLinux/packages/releases/download\n")
    for key in sorted((TOP / "system/overlay/etc/apk/keys").glob("orchardlinux-packages-*.pub")):
        root.file(f"etc/apk/keys/{key.name}", key.read_bytes())  # belongs to no package until the kernel's is installed
    # resolvconf writes only into a file that begins like one of its own.
    root.file("etc/resolv.conf", "# Generated by resolvconf\n")
    # Orchard's installer adds the kernel package's name to this record; its splash is what the boot
    # loader paints before the kernel starts.
    root.file("etc/orchard/release.json", json.dumps({"protocol": 1, "release": a.version}) + "\n")
    root.file("usr/share/orchard/splash", splash())
    root.file("etc/elios/packages", "\n".join(packages) + "\n")
    dangling = check(root)
    a.output.parent.mkdir(parents=True, exist_ok=True)
    root.write(a.output)
    size = sum(info.size for info, _ in root.entries.values())
    print(f"{a.output.name}: {len(root.entries)} entries, {size / 1e6:.0f} MB, archive {a.output.stat().st_size / 1e6:.0f} MB, "
          f"sha256 {hashlib.sha256(a.output.read_bytes()).hexdigest()}")
    if dangling:
        print("links to nothing:", *dangling[:20])


if __name__ == "__main__":
    main()
