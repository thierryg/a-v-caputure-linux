#!/usr/bin/python3
# SPDX-License-Identifier: MIT
"""A scripted org.freedesktop.portal.Desktop for answers that a real portal cannot be made to give.

Usage: mock-portal.py COMMAND [ARG...]   (inside private-session.sh; owns the portal name)
MOCK_MODE: allow (default), deny (the user refuses), silent (never answers).
Exit code 77: python3-dbus or PyGObject is missing.
"""
import os
import subprocess
import sys
import tempfile

try:
    import dbus
    import dbus.mainloop.glib
    import dbus.service
    from gi.repository import GLib
except ImportError as error:
    print(f"SKIP: {error}", file=sys.stderr)
    sys.exit(77)

PATH = "/org/freedesktop/portal/desktop"
PORTAL = "org.freedesktop.portal."
VERSIONS = {"Screenshot": 2, "ScreenCast": 4, "GlobalShortcuts": 1}
# A 4x2 PNG: left half red, right half blue.
PNG = bytes.fromhex(
    "89504e470d0a1a0a0000000d4948445200000004000000020802000000f0caea340000001549444154789c63f8cfc0f09f81"
    "014cfc6740e6000067b207f9da75863a0000000049454e44ae426082")


class Closable(dbus.service.Object):
    @dbus.service.method(PORTAL + "Session")
    def Close(self):
        print("mock: session closed", flush=True)
        self.remove_from_connection()


class Request(dbus.service.Object):
    @dbus.service.signal(PORTAL + "Request", signature="ua{sv}")
    def Response(self, code, results):
        pass

    @dbus.service.method(PORTAL + "Request")
    def Close(self):
        print("mock: request closed", flush=True)


class Portal(dbus.service.Object):
    def __init__(self, bus, mode):
        super().__init__(bus, PATH)
        self.bus, self.mode = bus, mode

    @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="ss", out_signature="v")
    def Get(self, interface, name):
        short = interface.replace(PORTAL, "")
        if name == "version" and short in VERSIONS:
            return dbus.UInt32(VERSIONS[short])
        if short == "ScreenCast":
            return dbus.UInt32({"AvailableSourceTypes": 1, "AvailableCursorModes": 3}[str(name)])
        raise dbus.exceptions.DBusException("no such property", name="org.freedesktop.DBus.Error.InvalidArgs")

    def reply(self, sender, options, results, deniable=False):
        token = str(options.get("handle_token", "t"))
        path = f"{PATH}/request/{sender[1:].replace('.', '_')}/{token}"
        request = Request(self.bus, path)
        if self.mode != "silent":
            code = 1 if deniable and self.mode == "deny" else 0
            GLib.timeout_add(20, lambda: request.Response(dbus.UInt32(code), dbus.Dictionary(results if code == 0 else {}, signature="sv")))
        return dbus.ObjectPath(path)

    @dbus.service.method(PORTAL + "Screenshot", in_signature="sa{sv}", out_signature="o", sender_keyword="sender")
    def Screenshot(self, _parent, options, sender=None):
        with tempfile.NamedTemporaryFile(prefix="mock-shot-", suffix=".png", dir=os.environ["HOME"], delete=False) as file:
            file.write(PNG)
        return self.reply(sender, options, {"uri": "file://" + file.name}, deniable=True)

    def create_session(self, options, sender):
        path = f"{PATH}/session/{sender[1:].replace('.', '_')}/{options['session_handle_token']}"
        Closable(self.bus, path)
        self.session = dbus.ObjectPath(path)
        return self.reply(sender, options, {"session_handle": path})

    @dbus.service.method(PORTAL + "ScreenCast", in_signature="a{sv}", out_signature="o", sender_keyword="sender")
    def CreateSession(self, options, sender=None):
        return self.create_session(options, sender)

    @dbus.service.method(PORTAL + "ScreenCast", in_signature="oa{sv}", out_signature="o", sender_keyword="sender")
    def SelectSources(self, _session, options, sender=None):
        return self.reply(sender, options, {})

    @dbus.service.method(PORTAL + "ScreenCast", in_signature="osa{sv}", out_signature="o", sender_keyword="sender")
    def Start(self, _session, _parent, options, sender=None):
        return self.reply(sender, options, {}, deniable=True)

    @dbus.service.method(PORTAL + "GlobalShortcuts", in_signature="oa(sa{sv})sa{sv}", out_signature="o", sender_keyword="sender")
    def BindShortcuts(self, session, shortcuts, _parent, options, sender=None):
        first = shortcuts[0]
        print("mock: bound", first[0], first[1]["preferred_trigger"], flush=True)
        GLib.timeout_add(200, lambda: self.Activated(session, first[0], dbus.UInt64(1), dbus.Dictionary({}, signature="sv")))
        return self.reply(sender, options, {})

    @dbus.service.signal(PORTAL + "GlobalShortcuts", signature="osta{sv}")
    def Activated(self, session, shortcut, timestamp, options):
        pass


class ShortcutPortal(Portal):
    """dbus-python resolves a method name once per class, and both interfaces have CreateSession."""

    @dbus.service.method(PORTAL + "GlobalShortcuts", in_signature="a{sv}", out_signature="o", sender_keyword="sender")
    def CreateSession(self, options, sender=None):
        return self.create_session(options, sender)


dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
session_bus = dbus.SessionBus()
name = dbus.service.BusName(PORTAL + "Desktop", session_bus, do_not_queue=True)
mode = os.environ.get("MOCK_MODE", "allow")
portal = (ShortcutPortal if mode == "shortcuts" else Portal)(session_bus, mode)
loop = GLib.MainLoop()
child = subprocess.Popen(sys.argv[1:])


def finished(_pid, status):
    global result
    result = os.waitstatus_to_exitcode(status) if hasattr(os, "waitstatus_to_exitcode") else status >> 8
    loop.quit()


result = 1
GLib.child_watch_add(GLib.PRIORITY_DEFAULT, child.pid, finished)
loop.run()
sys.exit(result if result >= 0 else 1)
