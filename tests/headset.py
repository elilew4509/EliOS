#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pretend Bluetooth headphones, on the virtual iPad's second Bluetooth controller (tests/test_vm.py).

An A2DP sink for real: BlueZ and the kernel do everything between it and EliOS. It decodes the SBC it hears with
libsbc and writes what that was, once a second, to the file named as argument: seconds, loudness, pitch in Hz.
Needs py3-dbus and py3-gobject3. Runs as root.
"""
import array, ctypes, math, os, sys, time
import dbus, dbus.mainloop.glib, dbus.service
from gi.repository import GLib

dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SystemBus()
PROPS = "org.freedesktop.DBus.Properties"
A2DP_SINK = "0000110b-0000-1000-8000-00805f9b34fb"
OUT = sys.argv[1]
sbc = ctypes.CDLL("libsbc.so.1")
sbc.sbc_decode.restype = ctypes.c_ssize_t
state = ctypes.create_string_buffer(1024)  # sbc_t, larger than it is
sbc.sbc_init(state, ctypes.c_ulong(0))
heard, told = array.array("h"), 0


def say(text):
    with open(OUT, "a") as f:
        f.write(text + "\n")


def decode(packet):
    global heard, told
    data = packet[13:]  # after the RTP header and the frame count
    pcm, written = ctypes.create_string_buffer(8192), ctypes.c_size_t()
    while len(data) > 4:
        used = sbc.sbc_decode(state, data, ctypes.c_size_t(len(data)), pcm, ctypes.c_size_t(8192), ctypes.byref(written))
        if used <= 0:
            return
        heard.frombytes(pcm.raw[:written.value]); data = data[used:]
    if len(heard) >= 2 * 44100:
        left = heard[::2]; heard = array.array("h"); told += 1
        level = math.sqrt(sum(s * s for s in left) / len(left)) / 32768
        crossings = sum(1 for a, b in zip(left, left[1:]) if a < 0 <= b)
        say(f"heard {told} {level:.4f} {crossings * RATE / len(left):.0f}")


RATE = 48000


class Endpoint(dbus.service.Object):
    fd = None

    @dbus.service.method("org.bluez.MediaEndpoint1", "ay", "ay")
    def SelectConfiguration(self, caps): return dbus.ByteArray(bytes([0x11, 0x15, 2, 53]))

    @dbus.service.method("org.bluez.MediaEndpoint1", "oa{sv}")
    def SetConfiguration(self, transport, properties):
        global RATE
        RATE = {0x10: 48000, 0x20: 44100, 0x40: 32000, 0x80: 16000}[int(properties["Configuration"][0]) & 0xF0]
        say(f"configured {RATE}")
        bus.add_signal_receiver(self.changed, "PropertiesChanged", PROPS, path=transport)
        self.transport = transport

    def changed(self, interface, values, gone):
        if "Volume" in values:
            say(f"volume {int(values['Volume'])}")
        if values.get("State") == "pending":
            taken = dbus.Interface(bus.get_object("org.bluez", self.transport), "org.bluez.MediaTransport1").Acquire()
            self.fd, mtu = taken[0].take(), int(taken[1])
            say("playing")
            GLib.io_add_watch(self.fd, GLib.IO_IN | GLib.IO_HUP | GLib.IO_ERR, self.readable, mtu)

    def readable(self, fd, condition, mtu):
        try:
            data = os.read(fd, mtu) if condition & GLib.IO_IN else b""
        except OSError:
            data = b""
        if not data:
            os.close(fd); say("stopped")
            return False
        decode(data)
        return True

    @dbus.service.method("org.bluez.MediaEndpoint1", "o")
    def ClearConfiguration(self, transport): say("cleared")

    @dbus.service.method("org.bluez.MediaEndpoint1")
    def Release(self): pass


def trust(path, interfaces):
    """Let the tablet in, as headphones do. BlueZ would ask the tablet's own agent: here both share one BlueZ."""
    if path.startswith("/org/bluez/hci1/dev_") and "org.bluez.Device1" in interfaces:
        dbus.Interface(bus.get_object("org.bluez", path), PROPS).Set("org.bluez.Device1", "Trusted", True)


bus.add_signal_receiver(trust, "InterfacesAdded", "org.freedesktop.DBus.ObjectManager", "org.bluez")
adapter = bus.get_object("org.bluez", "/org/bluez/hci1")
props = dbus.Interface(adapter, PROPS)
endpoint = Endpoint(bus, "/headset")
dbus.Interface(adapter, "org.bluez.Media1").RegisterEndpoint("/headset", {
    "UUID": A2DP_SINK, "Codec": dbus.Byte(0), "DelayReporting": dbus.Boolean(False),
    "Capabilities": dbus.ByteArray(bytes([0xFF, 0xFF, 2, 53]))})
for name, value in dict(Powered=True, Alias="Test Headphones", DiscoverableTimeout=dbus.UInt32(0), Discoverable=True, Pairable=True).items():
    props.Set("org.bluez.Adapter1", name, value)
say("ready")
GLib.MainLoop().run()
