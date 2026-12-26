# SPDX-License-Identifier: GPL-2.0-or-later
"""EliOS in a window of this PC's desktop, for tools/try. The mouse is a finger, the keyboard a Bluetooth keyboard."""
import os, signal, sys, time
from harness import BUILD
from shellenv import ShellSession

home, large = "/home/tablet", "large" in sys.argv[1:]
more = {"WLR_BACKENDS": os.environ["TRY_BACKEND"]}
if more["WLR_BACKENDS"] == "wayland":
    more["WAYLAND_DISPLAY"] = "/run/host-wayland"
os.makedirs(f"{home}/Downloads", exist_ok=True)
signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
# The panel of the iPad stands upright and EliOS turns its picture. A window needs no turning: it is as wide as the iPad lying on its side.
with ShellSession(rotation="normal", home=home, size="2048x1536" if large else "1024x768", scale="2" if large else "1", more=more) as s:
    os.symlink(f"{BUILD}/shell/elios-web", f"{home}/bin/elios-web")
    print("EliOS runs in a window. Close it, or press Ctrl+C here, to end it.", flush=True)
    try:
        while s.proc.poll() is None:
            s.sock.setblocking(False)
            try:
                s.pump(0.5)
            except AssertionError:
                break
    except KeyboardInterrupt:
        pass
