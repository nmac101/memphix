#!/usr/bin/env python3
"""Check session/xsettings.c, the session's XSETTINGS manager (cursor theme, font, controls).

xvfb-run -a python3 tests/xsettings.py

The settings are read back from the selection owner's _XSETTINGS_SETTINGS
and decoded as the XSETTINGS specification lays them out; a second manager
leaves the first one alone. With GTK 3's Python bindings, GTK must take the
cursor theme from XSETTINGS over a settings.ini that names another one (the
reason for the manager).
"""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tests'))
from c_build import build  # noqa: E402
import ctypes  # noqa: E402
from Xlib import X, display  # noqa: E402

lib = build(['xsettings.c'], ('glib-2.0', 'xcb'))
if isinstance(lib, str):
    raise unittest.SkipTest(f'session/xsettings.c needs {lib} to build')
xcb = ctypes.CDLL('libxcb.so.1')
xcb.xcb_connect.restype = ctypes.c_void_p
xcb.xcb_connect.argtypes = [ctypes.c_char_p, ctypes.POINTER(ctypes.c_int)]
xcb.xcb_disconnect.argtypes = [ctypes.c_void_p]
xcb.xcb_poll_for_event.restype = ctypes.c_void_p
xcb.xcb_poll_for_event.argtypes = [ctypes.c_void_p]
lib.xsettings_event.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
lib.xsettings_serve.restype = ctypes.c_uint32
lib.xsettings_look.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_char_p]
lib.xsettings_serve.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p]


class xsettings:
    """session/xsettings.c with a connection of its own (it lasts as long as the test)."""
    connections = []

    @classmethod
    def serve(cls, settings):
        screen = ctypes.c_int()
        connection = xcb.xcb_connect(None, ctypes.byref(screen))
        cls.connections.append(connection)
        return lib.xsettings_serve(connection, screen.value, settings['Gtk/CursorThemeName'].encode(),
                                   settings.get('Gtk/CursorThemeSize', -1),
                                   settings['Gtk/FontName'].encode() if 'Gtk/FontName' in settings else None) or None

    @classmethod
    def pump(cls):
        while event := xcb.xcb_poll_for_event(cls.connections[0]):
            lib.xsettings_event(cls.connections[0], event)

    @classmethod
    def close(cls):
        for connection in cls.connections:
            xcb.xcb_disconnect(connection)
        cls.connections.clear()


def decode(data):
    """The settings in an _XSETTINGS_SETTINGS value: {name: int or str}."""
    order = '<' if data[0] == 0 else '>'
    _, count = struct.unpack_from(order + 'II', data, 4)
    at, settings = 12, {}
    for _ in range(count):
        kind, length = struct.unpack_from(order + 'BxH', data, at)
        name = data[at + 4:at + 4 + length].decode()
        at += 4 + length + (-length % 4) + 4
        if kind == 0:
            settings[name] = struct.unpack_from(order + 'i', data, at)[0]
            at += 4
        else:
            size = struct.unpack_from(order + 'I', data, at)[0]
            settings[name] = data[at + 4:at + 4 + size].decode()
            at += 4 + size + (-size % 4)
    return settings


class XSettings(unittest.TestCase):
    def setUp(self):
        self.d = display.Display()
        self.addCleanup(self.d.close)
        self.addCleanup(xsettings.close)

    def test_settings(self):
        wanted = {'Gtk/CursorThemeName': 'yesterdesk-nt-xp', 'Gtk/FontName': 'Tahoma, 8.25', 'Gtk/CursorThemeSize': 32}
        window = xsettings.serve(wanted)
        self.assertIsNotNone(window)
        other = display.Display()
        self.addCleanup(other.close)
        owner = other.get_selection_owner(other.intern_atom(f'_XSETTINGS_S{other.get_default_screen()}'))
        self.assertEqual(owner.id, window)
        prop = owner.get_full_property(other.intern_atom('_XSETTINGS_SETTINGS'), X.AnyPropertyType)
        self.assertEqual(decode(bytes(prop.value)), {**wanted, 'Net/SoundThemeName': 'Yesterdesk-NT'})
        # The theme of Windows' controls comes later, and changes.
        lib.xsettings_look(xsettings.connections[0], b'Yesterdesk-01234567', b'Tahoma, 9')
        prop = owner.get_full_property(other.intern_atom('_XSETTINGS_SETTINGS'), X.AnyPropertyType)
        now = decode(bytes(prop.value))
        self.assertEqual((now['Net/ThemeName'], now['Gtk/FontName'], now['Gtk/EnableAnimations']), ('Yesterdesk-01234567', 'Tahoma, 9', 0))
        self.assertNotIn('Net/DoubleClickTime', now)
        # As session/look-theme.cpp tells: theme, font, double-click and caret.
        text = other.intern_atom('_YESTERDESK_NT_LOOK')
        for caret, blinks in ((530, {'Net/CursorBlink': 1, 'Net/CursorBlinkTime': 1060}), (0, {'Net/CursorBlink': 0})):
            owner.change_property(text, other.intern_atom('UTF8_STRING'), 8, f'Yesterdesk-01234567\nTahoma, 9\n400\n{caret}'.encode())
            other.sync()
            for _ in range(50):
                xsettings.pump()
                prop = owner.get_full_property(other.intern_atom('_XSETTINGS_SETTINGS'), X.AnyPropertyType)
                now = decode(bytes(prop.value))
                if now.get('Net/CursorBlink') == blinks['Net/CursorBlink']: break
                time.sleep(0.02)
            self.assertEqual({k: v for k, v in now.items() if k.startswith(('Net/Double', 'Net/Cursor'))}, {'Net/DoubleClickTime': 400, **blinks})
        # Another manager (the user's own) keeps the selection.
        self.assertIsNone(xsettings.serve({'Gtk/CursorThemeName': 'other'}))

    def test_gtk(self):
        probe = ('import gi; gi.require_version("Gtk", "3.0"); from gi.repository import Gtk; '
                 'print(Gtk.Settings.get_default().props.gtk_cursor_theme_name)')
        if subprocess.run([sys.executable, '-c', probe], capture_output=True).returncode:
            self.skipTest('no GTK 3 bindings')
        xsettings.serve({'Gtk/CursorThemeName': 'yesterdesk-nt-xp'})
        with tempfile.TemporaryDirectory() as config:
            (Path(config) / 'gtk-3.0').mkdir()
            (Path(config) / 'gtk-3.0/settings.ini').write_text('[Settings]\ngtk-cursor-theme-name=breeze_cursors\n')
            done = subprocess.run([sys.executable, '-c', probe], capture_output=True, text=True,
                                  env=dict(os.environ, XDG_CONFIG_HOME=config, GDK_BACKEND='x11'))
        self.assertEqual(done.stdout.strip(), 'yesterdesk-nt-xp', done.stderr)


if __name__ == '__main__':
    unittest.main()
