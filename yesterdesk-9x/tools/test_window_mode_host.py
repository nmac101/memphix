#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Yesterdesk in a window (yesterdesk-session --window) on a copy of a set up machine:
the desktop comes up inside it, nobody without its cookie may draw there, and
closing the window ends the session with the settings saved.

    python3 tools/test_window_mode_host.py FOLDER

FOLDER is as for test_desktop_session_host.py. Needs Xvfb, Xephyr, xauth and xdotool.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def until(what, check, seconds=30):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if found := check():
            return found
        time.sleep(.2)
    raise AssertionError('never: ' + what)


def main():
    missing = [name for name in ('Xvfb', 'Xephyr', 'xauth', 'xdotool', 'dbus-run-session') if not shutil.which(name)]
    if missing or len(sys.argv) != 2:
        print('SKIP: needs', ', '.join(missing) or 'the folder of a set up machine')
        return 77
    with tempfile.TemporaryDirectory() as folder:
        home = Path(folder)
        subprocess.run(['cp', '-r', '--reflink=auto', sys.argv[1], home / 'm'], check=True)
        (home / 'run').mkdir(mode=0o700)
        (home / 'm/Windows98/K.REG').write_text('REGEDIT4\r\n\r\n[HKEY_CURRENT_USER\\Software\\YesterdeskKept]\r\n"a"="b"\r\n')
        reader, writer = os.pipe()
        server = subprocess.Popen(['Xvfb', '-displayfd', str(writer), '-screen', '0', '1280x960x24'], pass_fds=[writer], stderr=subprocess.DEVNULL)
        outside = ':' + os.read(reader, 9).decode().strip()
        env = dict(os.environ, HOME=folder, XDG_CONFIG_HOME=str(home / 'config'), XDG_DATA_HOME=str(home / 'data'), XDG_RUNTIME_DIR=str(home / 'run'),
                   TMPDIR=folder, DISPLAY=outside, YESTERDESK_HOST=str(ROOT / 'build/native-app/neo98-host'), SDL_AUDIODRIVER='dummy', LIBGL_ALWAYS_SOFTWARE='1')
        session = None

        def output(*command, **more):
            return subprocess.run(command, env=dict(env, **more), capture_output=True, text=True).stdout.strip()

        try:
            with (home / 'log').open('wb') as log:
                session = subprocess.Popen([ROOT / 'tools/yesterdesk/yesterdesk-session', '--window', '--drive-c', home / 'm/Windows98'],
                                           env=env, stdout=log, stderr=log)
            window = until('the window', lambda: output('xdotool', 'search', '--name', '^Yesterdesk')).split()[0]
            cookie = str(until('the cookie', lambda: next(home.glob('tmp.*/auth'), None)))
            inside = until('its display', lambda: next((':' + line.split()[0].rsplit(':', 1)[1] for line in output('xauth', '-f', cookie, 'list').splitlines()
                                                        if not line.split()[0].endswith(':0')), None))
            until('Windows in it', lambda: output('xdotool', 'search', '--class', 'explorer', DISPLAY=inside, XAUTHORITY=cookie))
            assert not output('xdotool', 'getdisplaygeometry', DISPLAY=inside, XAUTHORITY='/dev/null'), 'anybody may use the display'
            time.sleep(5)
            def inner(*command):
                return output(*command, DISPLAY=inside, XAUTHORITY=cookie)
            # The menu bar is above the screen of Windows, and stays there after a choice in it.
            assert '1024 792' == inner('xdotool', 'getdisplaygeometry'), 'no room for the menu bar'
            for _ in range(2):
                inner('xdotool', 'mousemove', '16', '12', 'click', '1', 'sleep', '.7', 'key', 'Left', 'sleep', '.3', 'key', 'Up', 'Return')
                until('About', lambda: inner('xdotool', 'search', '--name', '^About Yesterdesk$'))
                time.sleep(1)
                inner('xdotool', 'key', 'Escape') # the keyboard is its own
                until('it closed', lambda: not inner('xdotool', 'search', '--name', '^About Yesterdesk$'))
            for keys in (('key', 'super+r'), ('type', '--delay', '30', r'regedit /s C:\K.REG'), ('key', 'Return')):
                output('xdotool', *keys, DISPLAY=inside, XAUTHORITY=cookie)
                time.sleep(1.5)
            output('xdotool', 'windowkill', window)
            session.wait(20)
            assert b'YesterdeskKept' in (home / 'm/Windows98.registry').read_bytes(), 'the settings are lost'
            assert not list(home.glob('tmp.*')), 'the cookie stays behind'
        except BaseException:
            sys.stderr.write((home / 'log').read_text(errors='replace')[-2000:])
            raise
        finally:
            if session and session.poll() is None:
                session.terminate()
                session.wait(10)
            server.terminate()
            server.wait()
    print('window mode: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
