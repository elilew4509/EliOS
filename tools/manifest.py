#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""release.toml and index.toml for Orchard's installer (its docs/distribution-contract.md).

manifest.py RELEASE_DIRECTORY ROOT_ARCHIVE
"""
import hashlib
import json
from pathlib import Path
import re
import sys
import tarfile

GIB, STEP = 1 << 30, 500_000_000


def receipt(path):
    return {"file": path.name, "bytes": path.stat().st_size, "sha256": hashlib.sha256(path.read_bytes()).hexdigest()}


def table(name, row):
    return f"\n[{name}]\n" + "".join(f"{k} = {json.dumps(v)}\n" for k, v in row.items())


def main():
    out, archive = Path(sys.argv[1]), Path(sys.argv[2])
    with tarfile.open(archive) as tar:
        version = json.load(tar.extractfile("etc/orchard/release.json"))["release"]
        (out / "logo.bin").write_bytes(tar.extractfile("usr/share/orchard/splash").read())
    if not re.fullmatch(r"[0-9]+(\.[0-9]+)+([-+.][0-9A-Za-z.]+)?", version):
        sys.exit(f"not a version: {version!r}")
    root = json.loads((out / "root-image.json").read_text())
    image = json.loads((out / root["map"]["file"]).read_text())
    # What it restores and room for updates, at least the file system itself, rounded up.
    minimum = -(-max(image["restored_bytes"] + GIB, image["blocks"] * image["block_size"]) // STEP) * STEP
    text = "".join(f"{k} = {json.dumps(v)}\n" for k, v in dict(
        schema=2, kind="orchard.install", distro="elios", name="EliOS", version=version, architecture="aarch64").items())
    text += table("install", {"default_root": "/elios", "base": "apk", "ready": "/run/orchard-ready",
                              "minimum_bytes": minimum, "recommended_bytes": max(8_000_000_000, minimum)})
    text += table("install.account", {"user": "tablet", "password": True, "pin": False, "passwordless_sudo": False})
    text += table("root", {k: v for k, v in root.items() if k != "map"}) + table("root.map", root["map"])
    text += table("logo", receipt(out / "logo.bin"))
    (out / "release.toml").write_text(text)
    (out / "index.toml").write_text('schema = 2\nkind = "orchard.index"\ndistro = "elios"\n'
                                    + table("release", receipt(out / "release.toml")))
    print(f"EliOS {version}: needs {minimum / 1e9:.1f} GB, download {root['bytes'] / 1e6:.0f} MB")


main()
