#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
r"""\\.\QUARTZ.VXD: the ring buffers of DirectShow.

QUARTZ.DLL opens the VxD on Windows 95 and 98: control code 1 answers 2N
pages for a count of N whose second half is the first one again, code 2
frees them. Without the device QUARTZ took the way of Windows NT, two views
of one mapping side by side, which Windows 98 refuses; the graph of an MPEG
file did not run ("Unable to download an appropriate decompressor", then
80070487h). tools/quartz_vxd_fixture.c asks for rings of one and of four
pages, and of 53808, the ring QUARTZ.DLL's MPEG-1 splitter asks for when
ffmpeg wrote the file (Neo98 refused rings above 64 MB, and the film stopped
with VFW_E_BADALIGN), writes into each half and reads the other, frees them,
and tries an unknown code and a short output. The answers are those Windows
98 SE gave under QEMU (128 MB of memory).

    build/analysis-venv/bin/python tools/test_quartz_vxd_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if _sys.platform != 'linux':
        print('SKIP: the test runs the Linux host')
        _sys.exit(77)
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]
import neo98  # noqa: E402
import shell_fixture  # noqa: E402
import win98_c  # noqa: E402
from native_app import build_host  # noqa: E402

# What Windows 98 SE answered (tools/quartz_vxd_fixture.c under QEMU).
EXPECTED = {
    'open': '1', 'version': '0,0,0', 'ring1': '1,4,1,1,1,1,10000', 'ring4': '1,4,1,1,1,1,10000',
    'ring53808': '1,4,1,1,1,1,10000',
    'bad': '0,1', 'small': '1,61166',
}
# FEXCore shares whole pages of the computer: where they have 16 KiB (a
# Raspberry Pi 5) a ring of one page is refused, and nothing asks for one
# (src/x86_memory.cpp, QuartzVxdControl).
if os.sysconf('SC_PAGE_SIZE') > 4096:
    EXPECTED['ring1'] = '1,4,0,0,0,1,0'


def host(binary, out, name, drive, steps, options):
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US',
               NEO98_HOST_INPUT=';'.join(steps), NEO98_HOST_DEADLINE='90')
    for variable in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_CPU', 'NEO98_STATE_IMAGE', 'NEO98_STATE_EXEC'):
        env.pop(variable, None)
    Path(str(drive) + '.host-lock').unlink(missing_ok=True)
    result = subprocess.run([str(binary), '--drive-c', str(drive), '--desktop', '800x600', *options,
                             '--crash-report-dir', str(out / 'reports')], cwd=ROOT, env=env, capture_output=True,
                            text=True, errors='replace', stdin=subprocess.DEVNULL, timeout=150)
    text = result.stdout + result.stderr
    (out / f'{name}.log').write_text(text)
    return text


def main():
    out = neo98.output_directory('quartz-vxd')
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got = shell_fixture.run_alone(out, binary, 'quartz_vxd_fixture.c', 'QTZVXD.EXE', 'QTZVXD',
                      ('kernel32', 'user32'))
    lines = dict(line.split('=', 1) for line in got if '=' in line)
    checks = {f'{name}: {lines.get(name)} (Windows 98: {value})': lines.get(name) == value
              for name, value in EXPECTED.items()}
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    print(f'quartz vxd host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
