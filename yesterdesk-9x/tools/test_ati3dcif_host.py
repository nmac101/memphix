#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""ATI3DCIF.DLL draws what the ATI 3D C Interface describes.

tools/ati3dcif_fixture.c draws small pictures through the driver into a
DirectDraw back buffer and reads them back; here they are compared, each
channel of five bits to within one step. Needs a rasterizer: on a machine
without a card NEO98_GPU=opengl LIBGL_ALWAYS_SOFTWARE=1 under Xvfb.

    build/analysis-venv/bin/python tools/test_ati3dcif_host.py [--no-build] [--binary HOST]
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

NUMBERS = dict(variable=1, samepath=1, early=0, init=0, info=0, pro=1, infosize=3, context=1, outside=5, tiled=8, begin=0,
               quads=0, mesh=0, list=0, animate=0, line=0, point=0, rectangle=6, tlvertex=0, badvalue=3, badstate=3, end=0,
               again=5, unregister=0, unregister2=3, nopalette=0, destroy=0, term=0)
# Red, green and blue of 0 to 31.
COLORS = dict(own=(4, 17, 20), smooth=(31, 0, 0), solid=(0, 31, 0), flat=(0, 0, 31), ramp0=(0, 0, 3), ramp1=(0, 0, 16),
              ramp2=(0, 0, 30), texel=(31, 0, 0), texel2=(0, 31, 0), modulate=(16, 0, 0), key=(31, 0, 0), key2=(0, 0, 0),
              mask=(31, 0, 0), mask2=(0, 0, 0), alpha=(17, 17, 17), decal=(31, 17, 17), level0=(0, 0, 31),
              level3=(31, 31, 0), ci8=(31, 0, 0), ci8b=(0, 0, 31), vq0=(31, 0, 0), vq1=(0, 31, 0), vq2=(0, 0, 31),
              vq3=(31, 31, 31), blend2=(8, 8, 31), modulate2=(0, 0, 31), half=(16, 16, 16), fog=(8, 0, 23),
              near=(31, 0, 0), far=(0, 0, 0), view0=(31, 31, 31), view1=(31, 31, 31), view2=(0, 0, 0), view3=(0, 0, 0),
              scissor0=(0, 0, 0), scissor1=(31, 31, 31), line1=(31, 31, 31), point1=(31, 31, 31), tl1=(31, 31, 0),
              flipped=(0, 31, 0))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    out = neo98.output_directory('ati3dcif')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build else build_host())
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('ati3dcif_fixture.c', drive / 'ATI.EXE', ('kernel32', 'user32', 'gdi32', 'ddraw'))
    lines, log = plain_fixture.run(out, binary, drive, r'C:\ATI.EXE', r'C:\ATI.TXT', seconds=60)
    got = dict(line.split(' ', 1) for line in lines)
    bad = [f'{name} is {got.get(name)}, not {want}' for name, want in NUMBERS.items() if got.get(name) != str(want)]
    for name, want in COLORS.items():
        value = int(got.get(name, 'ffff'), 16)
        color = (value >> 10, value >> 5 & 31, value & 31)
        if any(abs(a - b) > 1 for a, b in zip(color, want)):
            bad.append(f'{name} is {color}, not {want}')
    bad += [line for line in lines if line.split(' ')[0] in ('failed', 'refused', 'strip')]
    if bad:
        print('ATI3DCIF FAIL:', *bad, *([log[-600:]] if not lines else []), sep='\n  ')
        return 1
    print(f'ATI3DCIF PASS: {len(NUMBERS)} answers and {len(COLORS)} pixels')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
