#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The blue screen of every version: its text is read back from the picture, a key ends it, and the
session of Windows 98 shows it only when Windows cannot start. Needs Xvfb, xdotool and ImageMagick."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parents[1] / 'yesterdesk-9x/tools'
sys.path.insert(0, str(TOOLS))
from yesterdesk_qt_style import stop_screen

WIDE, HIGH = 800, 600
REAL = '@4000007f\nIntrodução\n@40000081\nPrimeira vez\n@40000082\nPassos\n@40000083\nTécnica\n'


def font(name, high):
    data = [int(byte, 16) for byte in re.findall(r'0x([0-9a-f]{2}),', (HERE / name).read_text())]
    return {bytes(data[i * high:i * high + high]): bytes([i]) for i in range(255, 31, -1)}


def text(env, letters, high, line, blue, wide=640, tall=480, dots=8):
    """The letters on the screen; the title of Windows 98 is not white."""
    picture = subprocess.check_output(['import', '-window', 'root', '-depth', '8', 'rgb:-'], env=env)
    at = lambda x, y: picture[(y * WIDE + x) * 3:][:3]
    left, top = (WIDE - wide) // 2, (HIGH - tall) // 2
    assert at(left, top) == blue and at(left - 1, top) == at(left, top - 1) == bytes(3), 'the place or the colour'
    rows = []
    for y in range(top, top + tall - line + 1, line):
        cells = (bytes(sum((at(x + dot, y + k) == b'\xff\xff\xff') << 7 - dot for dot in range(8)) for k in range(high))
                 for x in range(left, left + wide, dots))
        rows.append(b''.join(letters.get(cell, b'?') for cell in cells).rstrip())
    return b'\n'.join(rows)


def main():
    with tempfile.TemporaryDirectory(prefix='yesterdesk-stop-') as folder:
        home = Path(folder)
        shutil.copytree(TOOLS / 'yesterdesk', home / 'session')
        shutil.copytree(HERE.parent / 'portal', home / 'session/portal', dirs_exist_ok=True)
        program = home / 'session/stop-screen'
        stop_screen(program)
        (home / 'real').write_text(REAL)
        end, begin = os.pipe()
        server = subprocess.Popen(['Xvfb', '-displayfd', str(begin), '-screen', '0', f'{WIDE}x{HIGH}x24', '-nolisten', 'tcp'],
                                  pass_fds=[begin], stderr=subprocess.DEVNULL)
        env = dict(os.environ, DISPLAY=':' + os.read(end, 16).decode().strip(), HOME=folder, XDG_CONFIG_HOME=folder + '/config',
                   DBUS_SESSION_BUS_ADDRESS='none', GDK_SCALE='2')
        boot, small, dos = font('boot_font.h', 13), font('vga_font_8x8.h', 8), font('vga_font.h', 16)
        words = [b'*** STOP: 0xC000021A (0x00000005,0x00000003,0x00000000,0x00000000)', b'STATUS_SYSTEM_PROCESS_TERMINATED', b'***  The shell ended.', b'/tmp/a.log', b'F8']
        navy, vga = bytes([0, 0, 0x80]), bytes([0, 0, 0x82])
        try:
            for version, *look, wanted in (
                    ('win2k', small, 8, 9, navy, words), ('xp', boot, 13, 14, vga, words), ('reactos', boot, 13, 14, navy, words),
                    ('win7', boot, 13, 14, vga, [b'*** STOP: 0xC000021A (0x0000000000000005,', *words[1:]]),
                    ('win98', dos, 16, 16, bytes([0, 0, 0xaa]), 720, 400, 9, [b'Fatal exception 0E', b'The shell ended.', b'/tmp/a.log', b'Press any key to continue'])):
                for real in (False, True):
                    stop = '0E' if version == 'win98' else 'C000021A,5,3'
                    process = subprocess.Popen([program, version, stop, 'The shell ended.', '/tmp/a.log', '--repair', *(['--text', home / 'real'] if real else [])], env=env)
                    time.sleep(1)
                    shown = text(env, *look)
                    ours = [] if version == 'win98' else ['Introdução', 'Primeira vez', 'Passos', 'Técnica'] if version != 'win2k' else ['Primeira vez', 'Passos']
                    for word in wanted + [word.encode('latin-1') for word in ours if real]:
                        assert word in shown, (version, word, shown.decode('latin-1'))
                    subprocess.run(['xdotool', 'key', 'Shift_L'], env=env, check=True)
                    time.sleep(.2)
                    assert process.poll() is None, 'Shift ended it'
                    subprocess.run(['xdotool', 'key', 'F8' if real else 'space'], env=env, check=True)
                    assert process.wait(5) == (8 if real else 0), version
            silent = subprocess.run([program, 'xp', '7B', 'No disk.', '/tmp/a.log'], env=dict(env, DISPLAY=':none'), stderr=subprocess.PIPE, text=True)
            assert silent.returncode == 1 and 'No disk.' in silent.stderr and '/tmp/a.log' in silent.stderr

            for name, code in (('host', 'echo x >> "$HOME/starts"; exit $CODE'), ('xsetroot', ':'), ('dbus-update-activation-environment', ':')):
                (home / name).write_text(f'#!/bin/sh\n{code}\n')
                (home / name).chmod(0o755)
            for code, starts in ((0, 1), (10, 1), (143, 1), (139, 3)):
                (home / 'starts').unlink(missing_ok=True)
                with open(home / 'log', 'w') as log:
                    session = subprocess.Popen([home / 'session/yesterdesk-session'], stderr=log, stdout=log,
                                               env=dict(env, YESTERDESK_HOST=str(home / 'host'), CODE=str(code), PATH=f"{home}:{env['PATH']}"))
                    if code == 139:
                        time.sleep(3)
                        shown = text(env, dos, 16, 16, bytes([0, 0, 0xaa]), 720, 400, 9)
                        assert b'Fatal exception 0E' in shown and b'/log' in shown, shown.decode('latin-1')
                        subprocess.run(['xdotool', 'key', 'Return'], env=env, check=True)
                    assert session.wait(10) == code, (code, (home / 'log').read_text())
                assert len((home / 'starts').read_text().split()) == starts, code
        finally:
            server.terminate()
    print('stop screen: ok')


if __name__ == '__main__':
    main()
