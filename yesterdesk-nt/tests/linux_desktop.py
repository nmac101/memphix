#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""session/linux-desktop.cpp (.local/bridge/linux-desktop) as Linux programs see it: file
dialogs and what a program adds to them, a message box, screen sharing that is cancelled, the
sound theme, a key, a film that keeps the screen saver away and the programs of a login. A program in Wine's place notes what it is asked
and answers. Needs Xvfb, dbus-daemon, xdotool, libXss and PyGObject:
    python3 tests/linux_desktop.py"""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

PROGRAM = Path(__file__).resolve().parents[1] / '.local/bridge/linux-desktop'
WINE = '''#!/usr/bin/env python3
import json, sys
asked = [text.decode() for text in sys.stdin.buffer.read().split(b'\\0')[:-1]] if sys.argv[2] == '--dialog' else sys.argv[3:]
with open({log!r}, 'a') as log:
    log.write(json.dumps(asked) + '\\n')
answers = {{'several': ['1', '/tmp/a b.txt', '/tmp/c.txt'], 'save': [], 'open': ['1', '1', '0', '/tmp/c.txt'], 'message': ['6'], 'pick': [], 'PlayPause': ['1'],
           'sounds': [{wave!r}] + [''] * (len(asked) - 5)}}
sys.stdout.write(''.join(text + '\\0' for text in answers.get(asked[0], [])))
'''
# XScreenSaverQueryInfo: how long there was no input.
IDLE = '''
from ctypes import *
class Info(Structure):
    _fields_ = [('window', c_ulong), ('state', c_int), ('kind', c_int), ('since', c_ulong), ('idle', c_ulong), ('mask', c_ulong)]
x, saver, info = CDLL('libX11.so.6'), CDLL('libXss.so.1'), Info()
x.XOpenDisplay.restype = c_void_p
x.XDefaultRootWindow.argtypes, x.XDefaultRootWindow.restype = [c_void_p], c_ulong
saver.XScreenSaverQueryInfo.argtypes = [c_void_p, c_ulong, POINTER(Info)]
display = x.XOpenDisplay(None)
saver.XScreenSaverQueryInfo(display, x.XDefaultRootWindow(display), byref(info))
print(info.idle)
'''
NAME, PATH = 'org.freedesktop.impl.portal.desktop.yesterdesk', '/org/freedesktop/portal/desktop'


def main():
    from gi.repository import Gio, GLib
    with tempfile.TemporaryDirectory() as name:
        home = Path(name)
        log, wave = home / 'log', home / 'ding.wav'
        wave.write_bytes(b'RIFF')
        (home / 'wine').write_text(WINE.format(log=str(log), wave=str(wave)))
        (home / 'wine').chmod(0o755)
        for file, command in (('a', 'touch started'), ('nm-applet', 'touch network'), ('hidden', 'touch hidden')):
            entry = home / f'.config/autostart/{file}.desktop'
            entry.parent.mkdir(parents=True, exist_ok=True)
            entry.write_text(f'[Desktop Entry]\nType=Application\nName={file}\nPath={home}\nExec={command}\n' + 'Hidden=true\n' * (file == 'hidden'))
        reader, writer = os.pipe()
        started = [subprocess.Popen(['Xvfb', '-displayfd', str(writer)], pass_fds=[writer], stderr=subprocess.DEVNULL)]
        env = dict(os.environ, HOME=name, DISPLAY=':' + os.read(reader, 9).decode().strip(), XDG_CONFIG_DIRS=name + '/none',
                   XDG_CONFIG_HOME=name + '/.config', XDG_DATA_HOME=name + '/data', DBUS_SESSION_BUS_ADDRESS=f'unix:path={name}/bus')
        try:
            started.append(subprocess.Popen(['dbus-daemon', '--session', '--nofork', f'--address=unix:path={name}/bus'], stderr=subprocess.DEVNULL))

            def until(check):
                for _ in range(100):
                    if check():
                        return
                    time.sleep(.1)
                raise AssertionError('never: ' + (log.read_text() if log.exists() else 'nothing asked'))
            until((home / 'bus').exists)
            started.append(subprocess.Popen([PROGRAM, home / 'wine', 'xp'], env=env))
            bus = Gio.DBusConnection.new_for_address_sync(env['DBUS_SESSION_BUS_ADDRESS'], Gio.DBusConnectionFlags(9), None, None)

            def call(interface, method, arguments):
                return bus.call_sync(NAME, PATH, interface, method, arguments, None, 0, 10000).unpack()
            until(lambda: bus.call_sync('org.freedesktop.DBus', '/', 'org.freedesktop.DBus', 'NameHasOwner', GLib.Variant('(s)', (NAME,)), None, 0, 5000).unpack()[0])

            def file(method, **options):
                return call('org.freedesktop.impl.portal.FileChooser', method, GLib.Variant('(osssa{sv})', ('/a', 'x', 'x11:2a', 'Abrir ação', options)))
            filters = GLib.Variant('a(sa(us))', [('All', [(0, '*')]), ('Pictures', [(0, '*.[pP][nN][gG]'), (0, '*.gif')])])
            code, results = file('OpenFile', multiple=GLib.Variant('b', True), filters=filters, current_folder=GLib.Variant('ay', b'/tmp\0'))
            assert code == 0 and results['uris'] == ['file:///tmp/a%20b.txt', 'file:///tmp/c.txt'], results
            assert results['current_filter'][0] == 'Pictures'
            code, results = file('SaveFile', current_name=GLib.Variant('s', 'new.txt'))
            assert code == 1 and results['uris'] == []
            choices = GLib.Variant('a(ssa(ss)s)', [('e', 'Encoding', [('u', 'UTF-8'), ('l', 'Latin')], 'u'), ('r', 'Read only', [], 'true')])
            code, results = file('OpenFile', choices=choices)
            assert code == 0 and results['uris'] == ['file:///tmp/c.txt'] and results['choices'] == [('e', 'l'), ('r', 'false')], results
            assert call('org.yesterdesk.MessageBox', 'Show', GLib.Variant('(ssuu)', ('Título', '日本', 0x24, 42))) == (6,)
            share = 'org.freedesktop.impl.portal.ScreenCast'
            assert call(share, 'CreateSession', GLib.Variant('(oosa{sv})', ('/a', '/s', 'x', {})))[0] == 0
            assert call(share, 'Start', GLib.Variant('(oossa{sv})', ('/a', '/s', 'x', '', {})))[0] == 1
            code = next(line.split()[1] for line in subprocess.run(['xmodmap', '-pke'], env=env, capture_output=True, text=True, check=True).stdout.splitlines()
                        if line.split()[3:4] == ['XF86AudioPlay'])
            subprocess.run(['xdotool', 'key', code], env=env, check=True)
            until(lambda: '"PlayPause"' in log.read_text())
            asked = {line[0]: line for line in map(json.loads, log.read_text().splitlines())}
            assert asked['several'] == ['several', '42', '0', 'Abrir ação', '/tmp', '', '0', 'All', '*.*', 'Pictures', '*.png;*.gif'], asked
            assert asked['save'][4:] == ['/tmp', 'new.txt', '0'], asked
            assert asked['open'][5:] == ['', '2', '0', 'Encoding', 'list', 'UTF-8', 'Latin', '', '1', 'Read only', 'check'], asked
            assert asked['message'] == ['message', '42', '36', 'Título', '日本'], asked
            assert asked['pick'][4:] == ['Entire screen'], asked
            # A film is input to the screen saver, and ends with its program.
            def idle():
                return int(subprocess.run([sys.executable, '-c', IDLE], env=env, capture_output=True, text=True, check=True).stdout)
            film = Gio.DBusConnection.new_for_address_sync(env['DBUS_SESSION_BUS_ADDRESS'], Gio.DBusConnectionFlags(9), None, None)
            time.sleep(2)
            assert idle() > 1500
            cookie, = film.call_sync('org.freedesktop.ScreenSaver', '/ScreenSaver', 'org.freedesktop.ScreenSaver', 'Inhibit',
                                     GLib.Variant('(ss)', ('test', 'film')), None, 0, 5000).unpack()
            assert cookie and idle() < 1000
            sounds = home / 'data/sounds/YesterDesk-NT/stereo'
            until((sounds / 'bell.wav').exists)
            assert (sounds / 'dialog-error.disabled').exists()
            assert (home / 'started').exists() and not (home / 'network').exists() and not (home / 'hidden').exists()
        finally:
            for process in reversed(started):
                process.kill()
                process.wait()
    print('linux desktop: ok')


if __name__ == '__main__':
    sys.exit(main())
