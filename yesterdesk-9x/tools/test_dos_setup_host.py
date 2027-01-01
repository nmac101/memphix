#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The setup of the desktop session (tools/host_setup_dos_linux.h), by keyboard.

With a stand-in for tools/linux_setup.py: the CD image is found in the list, a
short key is not accepted, a key that does nothing beeps, a refused one is asked for again, the installer gets
the image, the folder and the key, and F3 stops it and ends the session with 0.

    python3 tools/test_dos_setup_host.py

Needs Xvfb, xdotool, dbus-run-session and a built neo98-host.
"""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'build/native-app/neo98-host'
INSTALLER = '''import json, os, sys, time
key = sys.stdin.readline().strip()
with open(os.environ['HOME'] + '/calls', 'a') as calls:
    calls.write(json.dumps([sys.argv[1], sys.argv[2], sys.argv[4], key]) + chr(10))
if key.startswith('WRONG'):
    print('setup: ERROR: refused', flush=True)
    sys.exit(3)
print('setup: checking the ISO', flush=True)
time.sleep(60)
'''


def main():
    missing = [name for name in ('Xvfb', 'xdotool', 'dbus-run-session') if not shutil.which(name)]
    missing += [str(HOST)] * (not HOST.exists())
    if missing:
        print('DOS setup: skipped, missing ' + ', '.join(missing))
        return
    with tempfile.TemporaryDirectory(prefix='yesterdesk-test-') as folder:
        run(Path(folder))
    print('DOS setup: ok')


def run(home):
    (home / 'installer.py').write_text(INSTALLER)
    (home / 'Folder').mkdir()
    image = home / 'Folder/Win98.ISO'
    image.write_bytes(b'')
    (home / 'run').mkdir(mode=0o700)
    reader, writer = os.pipe()
    server = subprocess.Popen(['Xvfb', '-displayfd', str(writer), '-screen', '0', '1280x800x24'],
                              pass_fds=[writer], stderr=subprocess.DEVNULL)
    env = dict(os.environ, HOME=str(home), XDG_DATA_HOME=str(home / 'data'), XDG_CONFIG_HOME=str(home / 'config'),
               XDG_RUNTIME_DIR=str(home / 'run'), DISPLAY=':' + os.read(reader, 9).decode().strip(), NEO98_APP_MODE='1',
               NEO98_SETUP_SCRIPT=str(home / 'installer.py'), YESTERDESK_HOST=str(HOST), SDL_AUDIODRIVER='disk', SDL_DISKAUDIOFILE=str(home / 'sound'))
    for name in ('DBUS_SESSION_BUS_ADDRESS', 'NEO98_WIN98_ROOT', 'NEO98_SETTINGS_DIR'):
        env.pop(name, None)
    session = subprocess.Popen([ROOT / 'tools/yesterdesk/yesterdesk-session'], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def keys(*names):
        for name in names:
            subprocess.run(['xdotool', 'key', name], env=env, check=True)
            time.sleep(.2)

    def calls(count):
        end = time.monotonic() + 10
        while time.monotonic() < end:
            lines = (home / 'calls').read_text().splitlines() if (home / 'calls').exists() else []
            if len(lines) >= count:
                break
            time.sleep(.1)
        assert len(lines) == count, lines
        return json.loads(lines[-1])

    # A PC speaker this user may sound gets the beeps instead.
    speaker = [name for name in Path('/sys/class/input').glob('event*')
               if (name / 'device/name').read_text().strip() == 'PC Speaker' and os.access(Path('/dev/input', name.name), os.W_OK)]

    def beeps(act):
        def sound():
            return sum(map(bool, (home / 'sound').read_bytes())) if (home / 'sound').exists() else 0
        time.sleep(.5)
        before = sound()
        act()
        time.sleep(.7)
        return bool(speaker) or sound() > before

    try:
        time.sleep(3)
        assert speaker or not beeps(lambda: keys('shift')), 'Shift beeps'
        assert beeps(lambda: keys('x')), 'a key that does nothing is silent'
        keys('Return', 'F2', 'f', 'Return', 'w', 'Return')
        for key in ('WRONG', 'RIGHT'):
            subprocess.run(['xdotool', 'type', key], env=env, check=True)
            keys('Return')  # five letters: stays on the page
            subprocess.run(['xdotool', 'type', '--', '-'.join([''] + ['ab1cd'] * 4)], env=env, check=True)
            keys('Return', 'Return')
            assert calls(1 if key == 'WRONG' else 2) == ['auto', str(image), str(home / '.yesterdesk/Windows98'), key + 'AB1CD' * 4]
            if key == 'WRONG':
                time.sleep(1)
                keys('Return', *['BackSpace'] * 25)
        keys('F3', 'Return')
        assert session.poll() is None
        keys('F3', 'F3')
        assert session.wait(15) == 0

        # yesterdesk-nt has the same screen: only its ISO file, and no key.
        (home / 'other').write_text('#!/bin/sh\necho "$@" >> "$HOME/others"\n[ "$(wc -l < "$HOME/others")" = 2 ] && exit 0\necho "setup: ERROR: refused"\nexit 4\n')
        (home / 'other').chmod(0o755)
        screen = home / 'setup-screen'
        subprocess.run([ROOT.parent / 'yesterdesk-nt/package/setup-screen.sh', screen], check=True)
        other = subprocess.Popen([screen, 'Windows XP', 'Windows XP with SP3', home / 'other', '--install', 'xp'], env=env, stdout=subprocess.DEVNULL)
        time.sleep(1.5)
        keys('Return', 'F2', 'f', 'Return', 'w', 'Return')
        time.sleep(.5)
        assert other.poll() is None, 'a failure ended Setup'
        keys('Return', 'w', 'Return')
        assert other.wait(10) == 0 and (home / 'others').read_text() == f'--install xp {image}\n' * 2
        other = subprocess.Popen([screen, 'ReactOS', '', home / 'other', '--install', 'reactos'], env=env, stdout=subprocess.DEVNULL)
        time.sleep(1.5)
        keys('F3', 'F3')
        assert other.wait(10) == 1
        # An update asks nothing, and no key stops it.
        (home / 'update').write_text('#!/bin/sh\necho "progress: 40"\nsleep 3\necho "$@" > "$HOME/updated"\n')
        (home / 'update').chmod(0o755)
        other = subprocess.Popen([screen, 'Windows 7', '--update', home / 'update', '--update', 'win7'], env=env, stdout=subprocess.DEVNULL)
        time.sleep(1.2)
        if os.environ.get('SETUP_PICTURE'):
            subprocess.run(['import', '-window', 'root', os.environ['SETUP_PICTURE']], env=env)
        keys('F3', 'F3')
        assert other.wait(10) == 0 and (home / 'updated').read_text() == '--update win7\n'
    finally:
        if session.poll() is None:
            session.terminate()
            session.wait(20)
        server.terminate()
        server.wait()


if __name__ == '__main__':
    main()
