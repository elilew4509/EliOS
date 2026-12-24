#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Touch and look at the running virtual iPad through QEMU's control socket.

vmctl.py shot FILE.png | tap X Y | swipe X0 Y0 X1 Y1 [HOLD]      (panel pixels, 1536 x 2048, portrait)
"""
import json
import os
from pathlib import Path
import socket
import struct
import sys
import time
import zlib

WORK = Path(__file__).resolve().parent.parent / ".work/vm"
WIDTH, HEIGHT = 1536, 2048


class Vm:
    def __init__(self):
        self.socket = socket.socket(socket.AF_UNIX)
        self.socket.connect(str(WORK / f"qmp{os.environ.get('ELIOS_VM', '0').removeprefix('0')}.sock"))
        self.stream = self.socket.makefile("rw")
        json.loads(self.stream.readline())
        self.command("qmp_capabilities")

    def command(self, name, **arguments):
        self.stream.write(json.dumps({"execute": name, "arguments": arguments}) + "\n")
        self.stream.flush()
        while True:
            answer = json.loads(self.stream.readline())
            if "error" in answer:
                raise RuntimeError(answer["error"])
            if "return" in answer:
                return answer["return"]

    def _touch(self, kind, slot, x=None, y=None):
        events = [{"type": "mtt", "data": {"type": kind, "slot": slot, "tracking-id": slot if kind != "end" else -1,
                                           "axis": "x", "value": 0}}]
        if x is not None:
            for axis, value, size in (("x", x, WIDTH), ("y", y, HEIGHT)):
                events.append({"type": "mtt", "data": {"type": "data", "slot": slot, "tracking-id": slot, "axis": axis,
                                                       "value": max(0, min(32767, round(value * 32767 / size)))}})
        self.command("input-send-event", events=events)

    def swipe(self, x0, y0, x1, y1, duration=0.35, hold=0.0, slot=0):
        self._touch("begin", slot, x0, y0)
        steps = max(1, round(duration / 0.02))
        for i in range(1, steps + 1):
            time.sleep(0.02)
            self._touch("update", slot, x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps)
        time.sleep(hold)
        self._touch("end", slot)

    def tap(self, x, y):
        self._touch("begin", 0, x, y)
        time.sleep(0.08)
        self._touch("end", 0)

    def shot(self, path=None):
        """The screen as (width, height, RGB bytes); written as PNG if a path is given."""
        name = f"shot{os.environ.get('ELIOS_VM', '')}.ppm"  # several may run at once
        self.command("screendump", filename=f"/work/vm/{name}")
        data = (WORK / name).read_bytes()
        _, size, _, pixels = data.split(b"\n", 3)
        width, height = map(int, size.split())
        if path:
            rows = b"".join(b"\0" + pixels[y * width * 3:(y + 1) * width * 3] for y in range(height))
            chunk = lambda kind, body: struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
            Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                                   + chunk(b"IDAT", zlib.compress(rows, 1)) + chunk(b"IEND", b""))
        return width, height, pixels


if __name__ == "__main__":
    vm, (what, *rest) = Vm(), sys.argv[1:] or [""]
    if what == "shot":
        print(vm.shot(rest[0])[:2])
    elif what == "tap":
        vm.tap(*map(float, rest))
    elif what == "swipe":
        vm.swipe(*map(float, rest[:4]), hold=float(rest[4]) if len(rest) > 4 else 0)
    elif what == "quit":
        vm.command("quit")
    else:
        sys.exit(__doc__)
