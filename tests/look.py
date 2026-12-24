# SPDX-License-Identifier: GPL-2.0-or-later
"""Walk through the shell by touch and save screenshots to .work/shots. For eyes, not for CI."""
import os, sys
from shellenv import ShellSession

which = sys.argv[1] if len(sys.argv) > 1 else "landscape"
with ShellSession(rotation="90" if which == "landscape" else "normal") as s:
    W, H = (1024, 768) if which == "landscape" else (768, 1024)
    s.pump(1.5); s.shot(f"{which}-home")
    s.swipe(W - 100, 1, W - 100, 300); s.pump(0.6); s.shot(f"{which}-controls")
    s.tap(100, H - 200); s.pump(0.3)
    s.notify("Messages", "Dinner on Friday?", "Are you free around seven? The new place by the river has a table."); s.pump(0.6); s.shot(f"{which}-banner")
    s.notify("Calendar", "Dentist", "Tomorrow, 09:30"); s.swipe(100, 1, 100, 300); s.pump(0.6); s.shot(f"{which}-notifications")
    s.tap(W - 60, H - 200); s.pump(0.3)
    for app in ("settings", "calculator", "monitor", "files"):
        s.start(f"elios-{app}"); s.pump(1.2); s.shot(f"{which}-{app}"); s.ok("home"); s.pump(0.3)
    s.swipe(W / 2, H - 2, W / 2, H - 300, hold=0.5); s.pump(0.8); s.shot(f"{which}-overview")
    print("\n".join(s.warnings()))
