# SPDX-License-Identifier: GPL-2.0-or-later
"""A window that asks for the screen to stay on, as video players do. Speaks Wayland by hand: needs no toolkit."""
import array, os, socket, struct, sys

c = socket.socket(socket.AF_UNIX)
display = os.environ["WAYLAND_DISPLAY"]
c.connect(display if display.startswith("/") else f"{os.environ['XDG_RUNTIME_DIR']}/{display}")


def string(text):
    data = text.encode() + b"\0"
    return struct.pack("=I", len(data)) + data + b"\0" * (-len(data) % 4)


def send(obj, opcode, *args, fd=None):
    body = b"".join(a if isinstance(a, bytes) else struct.pack("=i", a) for a in args)
    c.sendmsg([struct.pack("=II", obj, (len(body) + 8) << 16 | opcode) + body],
              [(socket.SOL_SOCKET, socket.SCM_RIGHTS, array.array("i", [fd]))] if fd is not None else [])


REGISTRY, SYNC, COMPOSITOR, SHM, BASE, INHIBIT, SURFACE, XDG, TOP, POOL, BUFFER, HOLD = range(2, 14)
send(1, 1, REGISTRY); send(1, 0, SYNC)
globals_, data, size, shown = {}, b"", (0, 0), False
while True:
    part = c.recv(65536)
    if not part:
        sys.exit(1)
    data += part
    while len(data) >= 8 and len(data) >= (length := struct.unpack_from("=I", data, 4)[0] >> 16):
        obj, opcode, body = struct.unpack_from("=I", data)[0], struct.unpack_from("=I", data, 4)[0] & 0xFFFF, data[8:length]
        data = data[length:]
        if (obj, opcode) == (1, 0):
            sys.exit(repr(body))  # a protocol error
        elif (obj, opcode) == (REGISTRY, 0):
            number, n = struct.unpack_from("=II", body)
            globals_[body[8:8 + n - 1].decode()] = number
        elif obj == SYNC:
            for name, new in (("wl_compositor", COMPOSITOR), ("wl_shm", SHM), ("xdg_wm_base", BASE), ("zwp_idle_inhibit_manager_v1", INHIBIT)):
                send(REGISTRY, 0, globals_[name], string(name), 1, new)
            send(COMPOSITOR, 0, SURFACE); send(BASE, 2, XDG, SURFACE); send(XDG, 1, TOP); send(TOP, 3, string("awake")); send(SURFACE, 6)
        elif (obj, opcode) == (BASE, 0):
            send(BASE, 3, body)  # pong
        elif (obj, opcode) == (TOP, 0):
            size = struct.unpack_from("=ii", body)
        elif (obj, opcode) == (XDG, 0):
            send(XDG, 4, body)
            if not shown:
                shown, (w, h) = True, size
                fd = os.memfd_create("picture"); os.ftruncate(fd, w * h * 4)
                send(SHM, 0, POOL, w * h * 4, fd=fd); send(POOL, 0, BUFFER, 0, w, h, w * 4, 1)
                send(SURFACE, 1, BUFFER, 0, 0); send(INHIBIT, 1, HOLD, SURFACE)
            send(SURFACE, 6)
