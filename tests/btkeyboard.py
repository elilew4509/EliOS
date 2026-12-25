#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A pretend Bluetooth keyboard, on the virtual iPad's second Bluetooth controller (tests/test_vm.py).

A Bluetooth LE keyboard as today's are: "HID over GATT". Radio protocol, pairing with a code, encryption, the kernel's
driver and libinput are the real ones. It wants its code typed, as keyboards do. Commands arrive as lines in the FIFO
named as first argument: "text WORDS", "key NAME[+NAME...]", "battery 15", "sleep", "wake", "agent"; what happens is written to the second.
Needs py3-dbus and py3-gobject3. Runs as root.
"""
import os, sys
import dbus, dbus.mainloop.glib, dbus.service
from gi.repository import GLib

dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SystemBus()
PROPS, OM = "org.freedesktop.DBus.Properties", "org.freedesktop.DBus.ObjectManager"
SERVICE, CHARACTERISTIC, DESCRIPTOR = ("org.bluez.Gatt" + n + "1" for n in ("Service", "Characteristic", "Descriptor"))
ADAPTER = "/org/bluez/hci1"

# Modifiers, a reserved byte, six keys: the keyboard every BIOS knows; and the volume keys as report 2.
REPORTS = bytes.fromhex("0501 0906 a101 8501  0507 19e0 29e7 1500 2501 7501 9508 8102  9501 7508 8101"
                        "9506 7508 1500 2565 0507 1900 2965 8100 c0"
                        "050c 0901 a101 8502 1500 2501 7501 9502 09e9 09ea 8102 9506 8101 c0")
MODIFIERS = {"ctrl": 1, "shift": 2, "alt": 4, "cmd": 8}
KEYS = {"enter": 40, "esc": 41, "backspace": 42, "tab": 43, " ": 44, "space": 44, "-": 45, ",": 54, ".": 55, "right": 79, "left": 80, "down": 81, "up": 82}
KEYS |= {c: 4 + i for i, c in enumerate("abcdefghijklmnopqrstuvwxyz")} | {c: 30 + i for i, c in enumerate("1234567890")}


def say(text):
    with open(sys.argv[2], "a") as f:
        f.write(text + "\n")


class Thing(dbus.service.Object):
    """A service, characteristic or descriptor: only its properties differ."""

    def __init__(self, path, interface, value=b"", **properties):
        super().__init__(bus, path)
        self.path, self.interface, self.value, self.properties, self.listened = path, interface, value, properties, False
        things.append(self)

    def all(self):
        return {k: dbus.ObjectPath(v) if k in ("Service", "Characteristic") else dbus.Array(v, "s") if isinstance(v, list) else v for k, v in self.properties.items()}

    @dbus.service.method(PROPS, "s", "a{sv}")
    def GetAll(self, interface): return self.all()

    @dbus.service.method(CHARACTERISTIC, "a{sv}", "ay", byte_arrays=True)
    def ReadValue(self, options): return dbus.ByteArray(self.value)

    @dbus.service.method(CHARACTERISTIC, "aya{sv}", byte_arrays=True)
    def WriteValue(self, value, options): self.value = bytes(value)

    @dbus.service.method(CHARACTERISTIC)
    def StartNotify(self): self.listened = True; say(f"listened {self.path[-1]}")

    @dbus.service.method(CHARACTERISTIC)
    def StopNotify(self): self.listened = False

    @dbus.service.signal(PROPS, "sa{sv}as")
    def PropertiesChanged(self, interface, changed, gone): pass

    def tell(self, value):
        self.value = bytes(value)
        self.PropertiesChanged(self.interface, {"Value": dbus.ByteArray(self.value)}, [])


class Descriptor(Thing):
    @dbus.service.method(DESCRIPTOR, "a{sv}", "ay", byte_arrays=True)
    def ReadValue(self, options): return dbus.ByteArray(self.value)


class App(dbus.service.Object):
    @dbus.service.method(OM, out_signature="a{oa{sa{sv}}}")
    def GetManagedObjects(self): return {t.path: {t.interface: t.all()} for t in things}


class Advert(dbus.service.Object):
    @dbus.service.method(PROPS, "s", "a{sv}")
    def GetAll(self, interface):
        return {"Type": "peripheral", "ServiceUUIDs": dbus.Array(["1812"], "s"), "LocalName": "Test Keyboard", "Appearance": dbus.UInt16(0x03C1), "Discoverable": True}

    @dbus.service.method("org.bluez.LEAdvertisement1")
    def Release(self): say("advert released")


class Agent(dbus.service.Object):
    """Someone who types the code that the tablet shows. It is read off the tablet: from the file CODE."""

    @dbus.service.method("org.bluez.Agent1", "o", "u", async_callbacks=("ok", "error"))
    def RequestPasskey(self, device, ok, error):
        say("asked for the code")

        def look():
            if not os.path.exists("/tmp/code"):
                return True
            ok(dbus.UInt32(int(open("/tmp/code").read()))); say("typed the code")
            return False
        GLib.timeout_add(300, look)

    @dbus.service.method("org.bluez.Agent1", "o")
    def RequestAuthorization(self, device): say("authorized without a code")

    @dbus.service.method("org.bluez.Agent1", "os")
    def AuthorizeService(self, device, uuid): pass

    @dbus.service.method("org.bluez.Agent1")
    def Cancel(self): say("cancelled")

    @dbus.service.method("org.bluez.Agent1")
    def Release(self): pass


things = []
R = "/keyboard"
SAFE = ["encrypt-read"]
hid = Thing(f"{R}/s0", SERVICE, UUID="1812", Primary=True)
Thing(f"{R}/s0/c0", CHARACTERISTIC, bytes([0x11, 0x01, 0, 2]), UUID="2a4a", Service=hid.path, Flags=SAFE)
Thing(f"{R}/s0/c1", CHARACTERISTIC, REPORTS, UUID="2a4b", Service=hid.path, Flags=SAFE)
Thing(f"{R}/s0/c2", CHARACTERISTIC, b"\0", UUID="2a4c", Service=hid.path, Flags=["write-without-response"])
Thing(f"{R}/s0/c3", CHARACTERISTIC, b"\1", UUID="2a4e", Service=hid.path, Flags=["read", "write-without-response"])
keys = Thing(f"{R}/s0/c4", CHARACTERISTIC, bytes(8), UUID="2a4d", Service=hid.path, Flags=SAFE + ["notify"])
Descriptor(f"{R}/s0/c4/d0", DESCRIPTOR, bytes([1, 1]), UUID="2908", Characteristic=keys.path, Flags=["read"])
media = Thing(f"{R}/s0/c5", CHARACTERISTIC, b"\0", UUID="2a4d", Service=hid.path, Flags=SAFE + ["notify"])
Descriptor(f"{R}/s0/c5/d0", DESCRIPTOR, bytes([2, 1]), UUID="2908", Characteristic=media.path, Flags=["read"])
power = Thing(f"{R}/s1", SERVICE, UUID="180f", Primary=True)
level = Thing(f"{R}/s1/c0", CHARACTERISTIC, bytes([80]), UUID="2a19", Service=power.path, Flags=["read", "notify"])

queue = []


def press(names):
    report = bytearray(8)
    for n in names:
        if n in ("volume-up", "volume-down"):
            queue.extend([(media, bytes([1 if n == "volume-up" else 2])), (media, b"\0")])
            return
        if n in MODIFIERS:
            report[0] |= MODIFIERS[n]
        else:
            report[2] = KEYS[n]
    queue.extend([(keys, bytes(report)), (keys, bytes(8))])


def work():
    if queue:
        thing, value = queue.pop(0)
        thing.tell(value)
    return True


def command(source, condition):
    global rest
    rest += os.read(source, 4096).decode()
    *lines, rest = rest.split("\n")
    for line in lines:
        kind, _, what = line.partition(" ")
        if kind == "text":
            for c in what:
                press(["shift", c.lower()] if c.isupper() else [c])
        elif kind == "key":
            press(what.split("+"))
        elif kind == "agent":  # both sides share one BlueZ here, and Settings has just become the one who answers
            manager.RequestDefaultAgent("/keyboardagent"); say("answering")
        elif kind == "sleep":  # keyboards do, to save their battery
            adverts.UnregisterAdvertisement("/advert")
            dbus.Interface(bus.get_object("org.bluez", f"{ADAPTER}/dev_00_AA_01_00_00_00"), "org.bluez.Device1").Disconnect(**done("asleep"))
        elif kind == "wake":
            adverts.RegisterAdvertisement("/advert", {}, **done("awake"))
        elif kind == "battery":
            level.tell(bytes([int(what)]))
    return True


rest = ""
for path in sys.argv[1:3]:
    if os.path.exists(path):
        os.remove(path)
os.mkfifo(sys.argv[1]); os.chmod(sys.argv[1], 0o666)
GLib.io_add_watch(os.open(sys.argv[1], os.O_RDWR), GLib.IO_IN, command)
GLib.timeout_add(25, work)

app, advert, agent = App(bus, R), Advert(bus, "/advert"), Agent(bus, "/keyboardagent")
adapter = bus.get_object("org.bluez", ADAPTER)
for name, value in dict(Powered=True, Alias="Test Keyboard", Discoverable=False, Pairable=True).items():
    dbus.Interface(adapter, PROPS).Set("org.bluez.Adapter1", name, value)
# For what comes in. The tablet's own agent stays the one for what the tablet starts.
manager = dbus.Interface(bus.get_object("org.bluez", "/org/bluez"), "org.bluez.AgentManager1")
manager.RegisterAgent("/keyboardagent", "KeyboardOnly")
done = lambda what: dict(reply_handler=lambda: say(what), error_handler=lambda e: say(f"{what} failed: {e}"))
dbus.Interface(adapter, "org.bluez.GattManager1").RegisterApplication(R, {}, **done("services"))
adverts = dbus.Interface(adapter, "org.bluez.LEAdvertisingManager1")
adverts.RegisterAdvertisement("/advert", {}, **done("advertised"))
GLib.MainLoop().run()
