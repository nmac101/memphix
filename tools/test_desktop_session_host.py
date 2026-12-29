#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The desktop session (docs/DESKTOP-SESSION.md) on a copy of an installed Windows 98.

A Linux program appears in the Start menu and leaves it when it is
uninstalled; Win+R started from its window reaches Windows, whose Run box
starts it through MEMPHIX.EXE with an environment without NEO98_*; Win+M
minimizes it; Windows comes back after a crash and the program lives on; and
Log Off ends the session with 0.

    python3 tools/test_desktop_session_host.py [MACHINES_FOLDER]

MACHINES_FOLDER holds Windows98 (default ~/.local/share/neo98/Machines); it is
only read. Needs Xvfb, openbox, xterm, xdotool, wmctrl, xprop
and a built neo98-host.
"""
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'build/native-app/neo98-host'
TITLE = 'memphix-test'


def main():
    machines = Path(sys.argv[1] if len(sys.argv) > 1 else Path.home() / '.local/share/neo98/Machines')
    missing = [name for name in ('Xvfb', 'openbox', 'xterm', 'xdotool', 'wmctrl', 'xprop', 'dbus-run-session') if not shutil.which(name)]
    missing += [str(path) for path in (HOST, machines / 'Windows98') if not path.exists()]
    if missing:
        print('desktop session: skipped, missing ' + ', '.join(missing))
        return
    with tempfile.TemporaryDirectory(prefix='memphix-test-') as folder:
        run(Path(folder), machines)
    print('desktop session: ok')


def run(home, machines):
    subprocess.run(['cp', '-r', '--reflink=auto', machines, home / 'm'], check=True)
    applications = home / 'data/applications'
    applications.mkdir(parents=True)
    (home / 'run').mkdir(mode=0o700)
    entry = applications / 'memphix-test.desktop'
    entry.write_text(f'[Desktop Entry]\nType=Application\nName=Memphix Test\nCategories=Audio;\n'
                     f'Exec=sh -c "env > {home}/environment; exec xterm -T {TITLE}"\n')
    reader, writer = os.pipe()
    server = subprocess.Popen(['Xvfb', '-displayfd', str(writer), '-screen', '0', '1024x768x24'],
                              pass_fds=[writer], stderr=subprocess.DEVNULL)
    env = dict(os.environ, HOME=str(home), XDG_DATA_HOME=str(home / 'data'), XDG_CONFIG_HOME=str(home / 'config'),
               XDG_RUNTIME_DIR=str(home / 'run'), DISPLAY=':' + os.read(reader, 9).decode().strip(),
               MEMPHIX_HOST=str(HOST), SDL_AUDIODRIVER='dummy', LIBGL_ALWAYS_SOFTWARE='1')
    env.pop('DBUS_SESSION_BUS_ADDRESS', None)
    log = open(home / 'log', 'wb')
    session = subprocess.Popen([ROOT / 'tools/memphix/memphix-session', '--drive-c', home / 'm/Windows98'],
                               env=env, stdout=log, stderr=log, start_new_session=True)

    def output(*command):
        return subprocess.run(command, env=env, capture_output=True, text=True).stdout

    def key(name):
        output('xdotool', 'key', name)

    def window(title):
        """The id the window manager has for it, minimized or not."""
        return next((line.split()[0] for line in output('wmctrl', '-l').splitlines()
                     if line.split(None, 3)[3:] == [title]), None)

    def until(what, check, seconds=40):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if check():
                return
            time.sleep(.2)
        sys.stderr.write((home / 'log').read_text(errors='replace')[-3000:])
        raise AssertionError('never: ' + what)

    def hosts():
        """The host of this session, by its drive C:."""
        return [int(p.name) for p in Path('/proc').iterdir() if p.name.isdigit()
                and (command := read(p / 'cmdline')).startswith(str(HOST).encode()) and str(home).encode() in command]

    def link():
        return any((home / 'm').rglob('Memphix Test.lnk'))

    def minimized():
        return 'HIDDEN' in output('xprop', '-id', window(TITLE), '_NET_WM_STATE')

    try:
        until('the Start menu entry', link)
        time.sleep(3)
        key('super+r')
        until('the Run box', lambda: window('Run'))
        time.sleep(1)
        output('xdotool', 'type', '--delay', '60', 'memphix memphix-test.desktop')
        key('Return')
        until('the Linux window', lambda: window(TITLE))
        assert 'NEO98_' not in (home / 'environment').read_text()
        time.sleep(2)
        key('super+m')
        until('Win+M minimizes it', minimized)
        entry.unlink()
        until('the entry goes', lambda: not link())
        first = hosts()
        assert len(first) == 1, first
        os.kill(first[0], signal.SIGKILL)
        until('Windows comes back', lambda: hosts() and hosts() != first)
        assert window(TITLE), 'the Linux program died with Windows'
        output('wmctrl', '-c', TITLE)
        time.sleep(8)
        key('super')
        time.sleep(2)
        key('l')
        time.sleep(2)
        key('Return')
        assert session.wait(30) == 0
    finally:
        if session.poll() is None:
            session.terminate()
            session.wait(20)
        server.terminate()
        server.wait()


def read(path):
    try:
        return path.read_bytes()
    except OSError:
        return b''


if __name__ == '__main__':
    main()
