#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""WMF bitmap records and their playback."""
from ui_clipboard_test_support import ROOT, serial, fixture, machine, host
from gdi_metafile_components import IMPORTS
import re


def main():
    with serial():
        out = ROOT / 'build/paint-clipboard'
        exe = fixture(out / 'fixture', ROOT / 'tools/gdi_metafile_fixture.c', IMPORTS,
                      defines=['-DGDI_METAFILE_STANDALONE', '-DGDI_METAFILE_STRETCH_ONLY'])
        with machine(out / 'wmf') as drive:
            log = host(out / 'wmf', drive, r'E:\TEST.EXE', seconds=12,
                       extra=['--drive-readonly', 'E=' + str(exe.parent)])
            assert re.search(r'NEO98 HOST exited code=0\b', log), log[-2000:]
        # Paint's clipboard is in tools/test_linux_clipboard.py.
        print('PASS WMF records and playback')


if __name__ == '__main__':
    main()
