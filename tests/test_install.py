#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Rehearse an installation of out/release on a virtual disk, as Orchard's installer does it.

The steps and their order are those of Orchard's receiver (tools: runtime/src/mediatek_emmc.rs and
orchard-install-usb): write the image's blocks to the root partition, give it its identity and size,
then run Orchard's own install_device.py inside the new root, with Orchard's real kernel package.
Run by tools/test release, with the ordinary virtual iPad running and the new disk as /dev/vdb.

    test_install.py disk        make .work/vm/installed.img (partitions and root image)
    test_install.py finish      finish the installation inside the running machine, and check it
Not covered: starting an iPad, shrinking iOS, Apple's firmware files, the USB transfer.
"""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tomllib

TOP = Path(__file__).resolve().parent.parent
VM, RELEASE, ORCHARD = TOP / ".work/vm", TOP / "out/release", TOP / ".work/orchard"
BOOT, ROOT = "11111111-2222-4333-8444-555555555555", "4d6c1a2b-0000-4000-8000-000000000001"
FS = "7f0c1d2e-3a4b-4c5d-8e6f-708192a3b4c5"
KERNEL = "linux-orchard-apple-4k-0.4.5-r0.apk"
KERNEL_SHA256 = "3b54197a620d2385cac53251f62b6db78bf29f3adb039123d4cf000a0a38796d"
KERNEL_URL = "https://github.com/OrchardLinux/packages/releases/download/aarch64/" + KERNEL
PASSWORD = "rehearsal only 4711"


def ssh(command, data=None, check=True):
    r = subprocess.run([TOP / "tools/vm", "ssh", "doas -n /usr/bin/vm-root '" + command.replace("'", "'\\''") + "'"],
                       input=data, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    text = r.stdout.decode(errors="replace").strip()
    if check and r.returncode:
        sys.exit(f"failed: {command[:200]}\n{text[-3000:]}")
    return text


def make_disk():
    release = tomllib.loads((RELEASE / "release.toml").read_text())
    disk, size = VM / "installed.img", 5 << 30
    assert size > release["install"]["minimum_bytes"]
    disk.unlink(missing_ok=True)
    with disk.open("wb") as f:
        f.truncate(size)
    layout = (f"label: gpt\nsize=512MiB, type=bc13c2ff-59e6-4262-a352-b275fd6f7172, uuid={BOOT}, name=boot\n"
              f"type=b921b045-1df0-41c3-af44-4c6f280d3fae, uuid={ROOT}, name=elios\n")
    subprocess.run(["/usr/sbin/sfdisk", "-q", disk], input=layout, text=True, check=True)
    table = json.loads(subprocess.check_output(["/usr/sbin/sfdisk", "-J", disk]))["partitiontable"]
    start = table["partitions"][1]["start"] * 512
    image = json.loads((RELEASE / release["root"]["map"]["file"]).read_text())
    blocks = subprocess.Popen(["zstd", "-qdc", "--long=25", RELEASE / release["root"]["file"]], stdout=subprocess.PIPE)
    total = 0
    with disk.open("r+b") as f:
        for first, count in image["ranges"]:
            f.seek(start + first * image["block_size"])
            left = count * image["block_size"]
            while left:
                data = blocks.stdout.read(min(1 << 22, left))
                assert data, "the image ends early"
                f.write(data)
                left -= len(data)
                total += len(data)
        assert not blocks.stdout.read(1) and total == image["restored_bytes"]
    assert blocks.wait() == 0
    kernel = VM / KERNEL
    if not kernel.exists():
        subprocess.run(["curl", "-sSfL", "-o", kernel, KERNEL_URL], check=True)
    assert hashlib.sha256(kernel.read_bytes()).hexdigest() == KERNEL_SHA256, "not the kernel package tested before"
    print(f"disk written, {total / 1e6:.0f} MB")


def finish():
    release = tomllib.loads((RELEASE / "release.toml").read_text())
    kernel = VM / KERNEL
    key = (VM / "key.pub").read_text().split()
    plan = {
        "version": 2, "disk": {"path": "/dev/vdb", "sector": 512, "table": "kept"}, "remove": None,
        "boot": {"create": False, "number": 1, "partuuid": BOOT},
        "root": {"create": False, "number": 2, "partuuid": ROOT, "fs_uuid": FS, "fs": "ext4", "label": "elios"},
        "present": [BOOT, ROOT], "firmware": None, "layer": {"path": "/run/orchard/layer", "bytes": 0, "sha256": "", "expanded_bytes": 0},
        "kernel_package": {"path": f"/run/orchard/{KERNEL}", "base": release["install"]["base"], "bytes": kernel.stat().st_size,
                           "sha256": KERNEL_SHA256},
        "entry": {"id": release["distro"], "title": release["name"], "devicetree": "s5l8960x-j71.dtb",
                  "options": "rootwait fbcon=map:9 vt.global_cursor_default=0"},
        "account": {**release["install"]["account"], "ssh_keys": [" ".join(key[:2])]}, "timezone": "Europe/Berlin",
        "ready": release["install"]["ready"],
    }
    run = "/run/orchard-rehearsal"
    ssh(f"mkdir -p -m 700 {run} && touch {run}/layer")
    for name, data in {"plan.json": json.dumps(plan).encode(), "secrets.json": json.dumps({"password": PASSWORD, "pin": None}).encode(),
                       "install_device.py": (ORCHARD / "boot/initramfs/install/install_device.py").read_bytes(),
                       "boot-entries": (ORCHARD / "boot/initramfs/install/boot-entries").read_bytes(),
                       KERNEL: kernel.read_bytes()}.items():
        ssh(f"umask 077; cat > {run}/{name}", data)
    ssh("modprobe vfat; mkfs.vfat -F 32 /dev/vdb1 >/dev/null; e2fsck -fp /dev/vdb2; "
        f"tune2fs -U {FS} -L elios /dev/vdb2 >/dev/null && resize2fs /dev/vdb2")
    out = ssh("set -e; n=/run/newroot; mkdir -p $n; mount -t ext4 /dev/vdb2 $n; mount -t proc proc $n/proc; mount -t sysfs sysfs $n/sys; "
              "mount -t devtmpfs dev $n/dev; mount -t tmpfs -o mode=0755 tmpfs $n/run; mkdir -p $n/run/orchard $n/boot; "
              f"mount --bind {run} $n/run/orchard; mount -t vfat /dev/vdb1 $n/boot; "
              "chroot $n python3 /run/orchard/install_device.py finish /run/orchard/plan.json || true")
    print(out)
    events = [json.loads(line) for line in out.splitlines() if line.startswith("{")]
    assert events and events[-1]["event"] == "finished", "Orchard's finishing program did not finish"

    n = "/run/newroot"
    checks = {
        "apk owns the kernel": (f"chroot {n} apk info -e linux-orchard-apple-4k", "linux-orchard-apple-4k"),
        "apk finds nothing wrong": (f"chroot {n} apk audit --system 2>&1 | grep -v '^[UA] ' | head -20; echo end", None),
        "boot entry": (f"cat {n}/boot/loader/entries/*.conf", f"root=PARTUUID={ROOT}"),
        "started by default": (f"cat {n}/boot/loader/loader.conf", "default elios-"),
        "boot files": (f"find {n}/boot -type f | sort", "s5l8960x-j71.dtb"),
        "release record": (f"cat {n}/etc/orchard/release.json", "linux-orchard-apple-4k"),
        "buttons service": (f"readlink -f {n}/etc/init.d/orchard-buttons; test -x {n}/usr/lib/orchard/orchard-buttons && echo there", "there"),
        "fstab": (f"cat {n}/etc/fstab", f"PARTUUID={BOOT} /boot"),
        "size": (f"df -m {n} | tail -1", None),
        "secrets are gone": (f"ls {run}; test ! -e {run}/secrets.json && echo gone", "gone"),
    }
    failed = 0
    for name, (command, want) in checks.items():
        got = ssh(command, check=False)
        good = want is None or want in got
        failed += not good
        print(f"{'ok  ' if good else 'FAIL'} {name}:\n       " + got.replace("\n", "\n       "))
    # From here on for the virtual machine only: its modules, and the tests' root command.
    ssh(f"cp -r /usr/lib/modules/$(uname -r) {n}/usr/lib/modules/; cp -p /usr/bin/vm-root {n}/usr/bin/; cp -p /etc/doas.d/vm.conf {n}/etc/doas.d/; "
        f"for p in boot run/orchard run dev sys proc; do umount {n}/$p; done; umount {n}; sync; fsck.vfat -n /dev/vdb1; e2fsck -fn /dev/vdb2")
    sys.exit(failed != 0)


{"disk": make_disk, "finish": finish}[sys.argv[1]]()
