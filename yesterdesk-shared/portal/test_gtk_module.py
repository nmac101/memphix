#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""gtk_module.c in a program of GTK 3, and of GTK 2 where its headers are (test_gtk_module.c),
and gtk4_module.c where Python has GTK 4.
Needs a C compiler, xvfb-run, xprop, xwininfo and dbus-run-session:
    python3 yesterdesk-shared/portal/test_gtk_module.py"""
import os, subprocess, tempfile
from pathlib import Path

HERE = Path(__file__).parent
MENU = """
import gi, subprocess
gi.require_version('Gtk', '4.0'); gi.require_version('GdkX11', '4.0')
from gi.repository import GdkX11, GLib, Gtk
Gtk.init()
window, button, loop = Gtk.Window(default_width=2000, default_height=1500), Gtk.Button(label='Menu'), GLib.MainLoop()
menu, asked = Gtk.PopoverMenu(), Gtk.Popover(has_arrow=True)
assert not menu.get_has_arrow() and asked.get_has_arrow(), 'the arrow'
window.set_child(button); menu.set_parent(button); window.present()
GLib.timeout_add(500, menu.popup); GLib.timeout_add(1000, loop.quit); loop.run()
kind = subprocess.check_output(['xprop', '-id', str(menu.get_surface().get_xid()), '_NET_WM_WINDOW_TYPE'], text=True)
assert 'TYPE_POPUP_MENU' in kind, kind
menu.popdown(); button.set_tooltip_text('A tip')   # the pointer is on the button
GLib.timeout_add(300, button.trigger_tooltip_query); GLib.timeout_add(2000, loop.quit); loop.run()
windows = [line.split()[0] for line in subprocess.check_output(['xwininfo', '-root', '-children'], text=True).splitlines() if line.startswith('     0x')]
kinds = [subprocess.check_output(['xprop', '-id', w, '_NET_WM_WINDOW_TYPE'], text=True) for w in windows]
assert any('TYPE_TOOLTIP' in kind for kind in kinds), kinds
"""
with tempfile.TemporaryDirectory() as name:
    subprocess.run(['sh', HERE / 'gtk_module.sh', name + '/gtk'], check=True)
    for version in (3, 2):
        if not (Path(name) / 'gtk' / {3: '3.0.0', 2: '2.10.0'}[version]).is_dir():
            continue
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', f'gtk+-{version}.0', 'gio-2.0'], text=True).split()
        subprocess.run(['cc', '-std=gnu11', '-g', '-Wall', '-Wextra', '-Wno-deprecated-declarations', HERE / 'test_gtk_module.c', '-o', name + '/test', *flags], check=True)
        # What GTK or GLib find wrong ends it.
        env = dict(os.environ, HOME=name, GTK_PATH=name + '/gtk', GTK_MODULES='yesterdesk', G_DEBUG='fatal-criticals', NO_AT_BRIDGE='1', GDK_BACKEND='x11')
        subprocess.run([*os.environ.get('UNDER', '').split(), 'xvfb-run', '-a', 'dbus-run-session', '--', name + '/test'], env=env, check=True, timeout=300)
        print(f'file dialogs of GTK {version} programs: ok')
    if subprocess.run(['python3', '-c', "import gi; gi.require_version('Gtk', '4.0'); gi.require_version('GdkX11', '4.0')"], stderr=subprocess.DEVNULL).returncode == 0:
        env = dict(os.environ, HOME=name, GTK_PATH=name + '/gtk', G_DEBUG='fatal-criticals', GTK_A11Y='none', GDK_BACKEND='x11', GSK_RENDERER='cairo')
        subprocess.run(['xvfb-run', '-a', 'dbus-run-session', '--', 'python3', '-c', MENU], env=env, check=True, timeout=60)
        print('menus of GTK 4 programs: ok')
