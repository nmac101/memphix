#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The OpenGL renderer shows the picture of a full-screen Glide program as the
card drew it, without reading it back.

tools/glide_fixture.c draws its patches again and again, under a gamma of the
card. The screen of an X server of its own and the screenshot of the host, whose
bytes are read back on demand, have the pictures of a run that copies them all
(YESTERDESK_NO_SCANOUT). A copy has the 16 bits of the display mode,
the card's picture all of its colours: a step of 16 bits is no difference.

    build/analysis-venv/bin/python tools/test_glide_direct_host.py [--no-build]
"""
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[1])]
from test_support import skip  # noqa: E402
if missing := [name for name in ('i686-w64-mingw32-gcc', 'Xvfb', 'import') if not shutil.which(name)]:
    skip('needs ' + ', '.join(missing))

import neo98  # noqa: E402
import plain_fixture  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
from png_reader import read_png  # noqa: E402


def run(binary, out, drive, name, **extra):
    shot, screen = out / f'{name}-shot.png', out / f'{name}-screen.png'
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', DISPLAY=':97', NEO98_GPU='opengl', NEO98_GLIDE_SCALE='1',
               NEO98_PRESENT_STATS='1', NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'),
               NEO98_HOST_INPUT=f'14:shot={shot}', NEO98_HOST_DEADLINE='18', **extra)
    with (out / f'{name}.txt').open('wb') as log:
        host = subprocess.Popen([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\GLIDE.EXE', '--quiet',
                                 '--desktop', '640x480', '--system-tree', str(drive), '--drive-c', str(drive),
                                 '--registry', str(out / 'c.registry')], cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 60
            while not shot.is_file() and host.poll() is None and time.monotonic() < deadline:
                time.sleep(0.1)
            time.sleep(0.3)
            subprocess.run(['import', '-display', ':97', '-window', 'root', '-depth', '8', f'PNG24:{screen}'], check=True)
            host.wait(60)
        finally:
            host.kill()
    text = (out / f'{name}.txt').read_text(errors='replace')
    found = re.search(r'gpu=(\d+)', text)
    return int(found[1]) if found else -1, read_png(shot), read_png(screen)


def far_apart(a, b):
    """The share of the pixels that differ by more than a step of 16 bits."""
    if a[:2] != b[:2]:
        return 1.0
    x, y = a[2], b[2]
    return sum(max(abs(x[i + k] - y[i + k]) for k in range(3)) > 12 for i in range(0, len(x), 3)) / (len(x) / 3)


def main():
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    out = neo98.output_directory('glide-direct')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = plain_fixture.drive_for(out)
    plain_fixture.FLAGS += ['-DINTERACTIVE', '-DDIRECT', '-DGAMMA=1.3f']
    plain_fixture.build('glide_fixture.c', drive / 'GLIDE.EXE')
    server = subprocess.Popen(['Xvfb', ':97', '-screen', '0', '800x600x24'], stderr=subprocess.DEVNULL)
    try:
        time.sleep(1)
        shown, shot, screen = run(binary, out, drive, 'direct')
        copied, copy_shot, copy = run(binary, out, drive, 'copy', YESTERDESK_NO_SCANOUT='1')
    finally:
        server.kill()
    colours = len({screen[2][i:i + 3] for i in range(0, len(screen[2]), 3)})
    differ, differ_shot = far_apart(screen, copy), far_apart(shot, copy_shot)
    good = shown > 100 and not copied and differ < 0.01 and differ_shot < 0.01 and colours > 8
    print(f'GLIDE DIRECT {"PASS" if good else "FAIL"}: {shown} pictures without a copy, {copied} with the copy, '
          f'{differ:.2%} and {differ_shot:.2%} of the pixels differ on the screen and in the screenshot, {colours} colours')
    return 0 if good else 1


if __name__ == '__main__':
    raise SystemExit(main())
