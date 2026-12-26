#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The work of tools/package: lay out the files as they will lie on the iPad, and have apk pack and sign them."""
import argparse
import calendar
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import time

TOP = Path(__file__).resolve().parent.parent
MERGED = ("bin", "sbin", "lib")  # links into /usr, as Orchard expects
# Packages that also have one of our files. apk lets ours stand, now and when they are updated.
REPLACES = ("alpine-baselayout", "alpine-baselayout-data", "alpine-release", "busybox", "openrc", "iwd", "iwd-openrc", "bluez", "bluez-openrc", "foot")


def lay_out(staging, elios, extra, number, full):
    def add(source, name):
        first, _, rest = name.partition("/")
        target = staging / (f"usr/{first}/{rest}" if first in MERGED and rest else name)
        target.parent.mkdir(parents=True, exist_ok=True)
        if source.is_symlink():
            target.unlink(missing_ok=True); target.symlink_to(os.readlink(source))
            return
        data = source.read_bytes()
        if name == "etc/os-release":
            data = data.replace(b"@VERSION@", number.encode())
        target.unlink(missing_ok=True); target.write_bytes(data)
        program = data[:2] == b"#!" or data[:4] == b"\x7fELF"
        target.chmod(0o755 if program else 0o640 if name.startswith("etc/doas.d/") else 0o644)

    for base in filter(None, (elios, TOP / "system/overlay", extra)):
        for source in sorted(base.rglob("*")):
            if source.name.startswith("orchardlinux-packages-"):
                continue  # the kernel package brings this key, too, and can't be installed over ours; tools/image.py puts it there
            if source.is_symlink() or source.is_file():
                add(source, source.relative_to(base).as_posix())

    def link(name, target):
        path = staging / name
        path.parent.mkdir(parents=True, exist_ok=True); path.unlink(missing_ok=True); path.symlink_to(target)
    for name in ("orchard-buttons", "orchard-keyboard"):  # the kernel package brings them
        link(f"etc/init.d/{name}", f"/usr/lib/orchard/openrc/{name}")
    for line in (TOP / "system/runlevels").read_text().splitlines():
        if line and not line.startswith("#"):
            level, services = line.split(":")
            for service in services.split():
                link(f"etc/runlevels/{level}/{service}", f"/etc/init.d/{service}")
    (staging / "usr/share/elios").mkdir(parents=True, exist_ok=True)
    (staging / "usr/share/elios/version").write_text(full + "\n")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("--elios", "--staging", "--key", "--public", "--output"):
        p.add_argument(name, type=Path, required=True)
    p.add_argument("--extra", type=Path)
    p.add_argument("--version", required=True)
    a = p.parse_args()
    os.umask(0o022)
    number = a.version.split("_")[0]
    shutil.rmtree(a.staging, ignore_errors=True)
    lay_out(a.staging, a.elios, a.extra, number, a.version)
    # Its own public key: for apk, and apart from Alpine's keys for libexec/elios/update, which takes no other.
    public = a.public.read_bytes()
    name = f"elios-{hashlib.sha256(public).hexdigest()[:8]}.rsa.pub"
    for folder in ("etc/apk/keys", "usr/share/elios/keys"):
        (a.staging / folder).mkdir(parents=True, exist_ok=True)
        (a.staging / folder / name).write_bytes(public)
    needs = [w for line in (TOP / "system/packages").read_text().splitlines() for w in line.split("#")[0].split()]
    # Reader's helper uses parts of Qt that change without notice; QML compiled ahead of time wants its own Qt, too.
    qt = subprocess.run(["apk", "info", "--root", "/work/sysroot", "-v", "qt6-qtbase"], capture_output=True, text=True).stdout
    qt = re.search(r"qt6-qtbase-(\d+\.\d+\.\d+)-r", qt) or re.search(r"\nP:qt6-qtbase\nV:(\d+\.\d+\.\d+)-r", "\n" + Path("/work/sysroot/lib/apk/db/installed").read_text())
    needs.append(f"qt6-qtbase~{qt[1]}")
    # The same time for all, so that two builds are equal: the version's.
    when = calendar.timegm(time.strptime(a.version.split("_p")[1], "%Y%m%d%H%M"))
    for path in [a.staging, *a.staging.rglob("*")]:
        os.utime(path, (when, when), follow_symlinks=False)
    a.output.unlink(missing_ok=True)
    # Named like the public key: that is how apk finds the one to check with.
    key = Path("/tmp") / name.removesuffix(".pub"); key.symlink_to(a.key)
    info = {"name": "elios", "version": a.version, "arch": "aarch64", "license": "GPL-2.0-or-later", "url": "none", "origin": "elios",
            "description": "EliOS: its shell, apps and settings", "depends": " ".join(needs), "replaces": " ".join(REPLACES), "replaces-priority": "100"}
    subprocess.run(["apk", "mkpkg", "--files", a.staging, "--output", a.output, "--sign-key", key,
                    *(x for k, v in info.items() for x in ("--info", f"{k}:{v}"))], check=True)
    subprocess.run(["apk", "verify", "--keys-dir", a.staging / "usr/share/elios/keys", a.output], check=True, stdout=subprocess.DEVNULL)
    print(f"elios {a.version}: {a.output.stat().st_size / 1e6:.1f} MB, sha256 {hashlib.sha256(a.output.read_bytes()).hexdigest()}")


if __name__ == "__main__":
    main()
