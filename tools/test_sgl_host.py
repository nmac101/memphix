#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""SGL.DLL draws what PowerSGL Direct describes.

tools/sgl_fixture.c draws small pictures through the driver, on the screen the
driver opens and into memory of its own; here its answers and pixels are
compared, each channel of five bits to within one step. Needs a rasterizer: on
a machine without a card NEO98_GPU=opengl LIBGL_ALWAYS_SOFTWARE=1 under Xvfb.

    build/analysis-venv/bin/python tools/test_sgl_host.py [--no-build] [--binary HOST]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

BAD_PARAMETER, BAD_NAME, BAD_DEVICE = -252, -253, -244
NUMBERS = dict(samepath=1, ordinal=1, highlevel=0, version=4, rand=1664525 + 1013904223, baddevice=BAD_DEVICE, device=1, getdevice=0,
               size=640480, screen=640, nodevice=BAD_NAME, memory=4096, badtype=BAD_PARAMETER, processed=2732, processed8=1024,
               freed=1, direct=0, direct4444=BAD_PARAMETER, textures=0, regions=1914, drawing=0, badcount=BAD_PARAMETER,
               render=0, complete=0, callback=1, order=1, delete=0, delete2=BAD_NAME, deletedevice=0,
               closed=BAD_DEVICE, address=0, status=1, ends=3)
# Red, green and blue of 0 to 31.
GROUND, RED, GREEN, BLUE, WHITE, BLACK = (4, 4, 4), (31, 0, 0), (0, 31, 0), (0, 0, 31), (31, 31, 31), (0, 0, 0)
COLORS = dict(background=GROUND, flat=RED, left=RED, right=RED, outside=GROUND, average=(10, 10, 10), smooth0=(3, 3, 3),
              smooth1=(16, 16, 16), highlight=(31, 31, 0), near=GREEN, front=WHITE, back=GROUND, d3dface=(31, 31, 0),
              vertex=(8, 8, 8), sorted=(8, 16, 0), late=GREEN, noz=BLUE, behind=GREEN, vertexfog=(16, 0, 15),
              fog=(16, 0, 15), fogmiddle=(15, 0, 16), texel0=RED, texel1=GREEN, texel2=BLUE, texel3=WHITE, clear=GROUND,
              solid=GREEN, made0=RED, made1=GREEN, byte0=GREEN, byte1=RED, twiddle0=BLACK, twiddle1=RED, twiddle2=GREEN,
              d4444=(2, 2, 18), d4444b=GROUND, d565=GREEN, palette=GREEN, palettekey=GROUND, masks=(31, 0, 31),
              level=(16, 16, 16), ownlevel=BLUE, mirror=GREEN, point=WHITE, point2=WHITE, point3=GROUND, line=GREEN,
              line2=GROUND, sprite=RED, sprite2=GROUND, memory1=RED, region=GROUND, untouched=(4, 17, 20), unsorted=(16, 8, 0),
              shown=RED, shown2d=(31, 0, 31),
              surface=GREEN, fogged=BLUE)
COLORS['global'] = (15, 0, 16)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    out = neo98.output_directory('sgl')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build else build_host())
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('sgl_fixture.c', drive / 'SGL.EXE', ('kernel32', 'user32', 'gdi32', 'ddraw'))
    lines, log = plain_fixture.run(out, binary, drive, r'C:\SGL.EXE', r'C:\SGL.TXT', seconds=60)
    got = dict(line.split(' ', 1) for line in lines)
    bad = [f'{name} is {got.get(name)}, not {want}' for name, want in NUMBERS.items() if got.get(name) != str(want)]
    for name, want in COLORS.items():
        value = int(got.get(name, 'ffff'), 16)
        color = (value >> 10, value >> 5 & 31, value & 31)
        if any(abs(a - b) > 1 for a, b in zip(color, want)):
            bad.append(f'{name} is {color}, not {want}')
    bad += [line for line in lines if line.startswith('failed')]
    if bad:
        print('SGL FAIL:', *bad, *([log[-600:]] if not lines else []), sep='\n  ')
        return 1
    print(f'SGL PASS: {len(NUMBERS)} answers and {len(COLORS)} pixels')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
