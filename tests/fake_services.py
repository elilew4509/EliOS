# SPDX-License-Identifier: GPL-2.0-or-later
"""Pretend iwd and BlueZ, with the parts of their D-Bus interfaces that EliOS uses."""
import os, sys
import dbus, dbus.service, dbus.mainloop.glib
from gi.repository import GLib

LOG = open(sys.argv[1], "a", buffering=1)
PROPS, OM = "org.freedesktop.DBus.Properties", "org.freedesktop.DBus.ObjectManager"
O = dbus.ObjectPath


class Node(dbus.service.Object):
    def __init__(self, name, path, props):
        super().__init__(name, path); self.path, self.props = path, props

    @dbus.service.method(PROPS, "ss", "v")
    def Get(self, i, p):
        if p not in self.props[i]:
            raise dbus.DBusException("no such property", name="org.freedesktop.DBus.Error.InvalidArgs")
        return self.props[i][p]

    @dbus.service.method(PROPS, "ssv")
    def Set(self, i, p, v):
        LOG.write(f"set {self.path} {p} {v}\n"); self.update(i, **{p: v})

    @dbus.service.signal(PROPS, "sa{sv}as")
    def PropertiesChanged(self, i, changed, gone): pass

    def update(self, i, gone=(), **values):
        self.props[i].update(values)
        for g in gone: self.props[i].pop(g, None)
        self.PropertiesChanged(i, values, list(gone))


class Root(dbus.service.Object):
    def __init__(self, name, nodes):
        super().__init__(name, "/"); self.nodes = nodes

    @dbus.service.method(OM, "", "a{oa{sa{sv}}}")
    def GetManagedObjects(self): return {O(n.path): {i: dbus.Dictionary(p, "sv") for i, p in n.props.items()} for n in self.nodes}

    @dbus.service.signal(OM, "oa{sa{sv}}")
    def InterfacesAdded(self, path, what): pass


IWD = "net.connman.iwd"


class AgentManager(dbus.service.Object):
    agent = None

    @dbus.service.method(IWD + ".AgentManager", "o", sender_keyword="sender")
    def RegisterAgent(self, path, sender): AgentManager.agent = (sender, path); LOG.write("iwd agent\n")


class Station(Node):
    @dbus.service.method(IWD + ".Station")
    def Scan(self): LOG.write("scan\n")

    @dbus.service.method(IWD + ".Station")
    def Disconnect(self): pass

    @dbus.service.method(IWD + ".Station", "", "a(on)")
    def GetOrderedNetworks(self): return [(O(n.path), n.signal) for n in networks]


class Network(Node):
    @dbus.service.method(IWD + ".Network", async_callbacks=("ok", "err"))
    def Connect(self, ok, err):
        props = self.props[IWD + ".Network"]

        def fail(name): err(dbus.DBusException("failed", name=IWD + name))

        def done(password=None):
            LOG.write(f"password {password}\n")
            if password is not None and password != "correct horse": return fail(".Failed")
            for n in networks:
                n.update(IWD + ".Network", Connected=dbus.Boolean(n is self))
            self.update(IWD + ".Network", KnownNetwork=O(self.path + "_known"))
            station.update(IWD + ".Station", State="connected")
            ok()
        if props["Type"] == "open" or "KnownNetwork" in props: return done()
        sender, path = AgentManager.agent
        bus.get_object(sender, path, introspect=False).RequestPassphrase(O(self.path), dbus_interface=IWD + ".Agent", reply_handler=done, error_handler=lambda e: fail(".NoAgent"))


BLUEZ = "org.bluez"


class BtAgents(dbus.service.Object):
    agent = None

    @dbus.service.method(BLUEZ + ".AgentManager1", "os", sender_keyword="sender")
    def RegisterAgent(self, path, kind, sender): BtAgents.agent = (sender, path); LOG.write("bluez agent\n")

    @dbus.service.method(BLUEZ + ".AgentManager1", "o")
    def RequestDefaultAgent(self, path): pass


class Adapter(Node):
    @dbus.service.method(BLUEZ + ".Adapter1")
    def StartDiscovery(self): LOG.write("discover\n"); self.update(BLUEZ + ".Adapter1", Discovering=True)

    @dbus.service.method(BLUEZ + ".Adapter1")
    def StopDiscovery(self): LOG.write("enough\n"); self.update(BLUEZ + ".Adapter1", Discovering=False)


class BtDevice(Node):
    @dbus.service.method(BLUEZ + ".Device1", async_callbacks=("ok", "err"))
    def Pair(self, ok, err):
        sender, path = BtAgents.agent

        def yes(): self.update(BLUEZ + ".Device1", Paired=True); ok()
        bus2.get_object(sender, path, introspect=False).RequestConfirmation(O(self.path), dbus.UInt32(4821), dbus_interface=BLUEZ + ".Agent1", reply_handler=yes,
            error_handler=lambda e: err(dbus.DBusException("no", name=BLUEZ + ".Error.AuthenticationRejected")), timeout=60)

    @dbus.service.method(BLUEZ + ".Device1")
    def Connect(self):
        self.update(BLUEZ + ".Device1", Connected=True)
        if BLUEZ + ".MediaControl1" in self.props: self.update(BLUEZ + ".MediaControl1", Connected=not os.path.exists(os.path.dirname(sys.argv[1]) + "/deaf"))

    @dbus.service.method(BLUEZ + ".Device1", "s")
    def ConnectProfile(self, uuid):
        LOG.write(f"profile {uuid[:8]}\n")
        if uuid.startswith("0000110e") and not os.path.exists(os.path.dirname(sys.argv[1]) + "/stubborn"): self.update(BLUEZ + ".MediaControl1", Connected=True)

    @dbus.service.method(BLUEZ + ".Device1")
    def Disconnect(self): self.update(BLUEZ + ".Device1", Connected=False)


dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SystemBus()
bus2 = dbus.SystemBus(private=True)  # each service has its own "/" object, so its own connection
iwd, bluez = dbus.service.BusName(IWD, bus), dbus.service.BusName(BLUEZ, bus2)
station = Station(iwd, "/net/connman/iwd/0/3", {IWD + ".Device": {"Name": "wlan0", "Powered": True, "Mode": "station"}, IWD + ".Station": {"State": "connected", "Scanning": False}})


def network(name, kind, signal, connected=False, known=False):
    path = f"/net/connman/iwd/0/3/{name.encode().hex()}_{kind}"
    p = {"Name": name, "Type": kind, "Connected": connected, "Device": O(station.path)}
    if known: p["KnownNetwork"] = O(path + "_known")
    n = Network(iwd, path, {IWD + ".Network": p}); n.signal = signal
    return n


networks = [network("Orchard House", "psk", -4900, True, True), network("Cafe Guest", "open", -6900), network("Neighbour <b>5G</b>", "psk", -7700), network("Campus", "8021x", -8800)]
Root(iwd, [station] + networks); AgentManager(iwd, "/net/connman/iwd")
adapter = Adapter(bluez, "/org/bluez/hci0", {BLUEZ + ".Adapter1": {"Powered": True, "Discovering": False, "UUIDs": dbus.Array([], "s"), "Address": "00:00:00:00:00:01"}})


paired = os.environ.get("HEADPHONES_PAIRED") == "1"  # they start a sound server, so not in every test


def device(n, name, **more):
    media = {BLUEZ + ".MediaControl1": {"Connected": False}} if "UUIDs" in more else {}
    return BtDevice(bluez, f"/org/bluez/hci0/dev_{n}", {BLUEZ + ".Device1": {"Name": name, "Alias": name, "Paired": False, "Connected": False, "Icon": "input-keyboard", **more}, **media})


transport = Node(bluez, "/org/bluez/hci0/dev_2/fd0", {BLUEZ + ".MediaTransport1": {"Volume": dbus.UInt16(51)}})
Root(bluez, [adapter, device(1, "Travel Keyboard"), device(2, "Headphones", Paired=paired, Icon="audio-headset", UUIDs=["0000110b-0000-1000-8000-00805f9b34fb", "0000110e-0000-1000-8000-00805f9b34fb"])]); BtAgents(bluez, "/org/bluez")
print("ready", flush=True)
GLib.MainLoop().run()
