#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What YesterDesk loads into Linux programs: its Qt style (yesterdesk-shared/look/qt_style.py),
its GTK module, and the program that shares the screen.
    python3 tools/yesterdesk_qt_style.py [FOLDER]    makes FOLDER/5/styles and FOLDER/6/styles
(FOLDER is build/qt-style)."""
from pathlib import Path
import subprocess, sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent / 'yesterdesk-shared/look'))
from qt_style import build


def gtk(out):
    """Build tools/yesterdesk/gtk_module.c, for GTK 3."""
    flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'gtk+-3.0'], text=True).split()
    subprocess.run(['cc', '-O2', '-fPIC', '-shared', '-s', '-Wall', '-Wextra', str(ROOT / 'tools/yesterdesk/gtk_module.c'), '-o', str(out), *flags], check=True)


def cast(out):
    """Build yesterdesk-shared/portal/cast.c, which shares the screen through PipeWire."""
    flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'libpipewire-0.3', 'xcomposite', 'xdamage', 'xfixes', 'xext', 'x11'], text=True).split()
    subprocess.run(['cc', '-O2', '-s', '-Wall', '-Wextra', '-Wno-deprecated-declarations', str(ROOT.parent / 'yesterdesk-shared/portal/cast.c'), '-o', str(out), *flags], check=True)


if __name__ == '__main__':
    print('The Qt style was built for Qt', build(sys.argv[1] if len(sys.argv) > 1 else ROOT / 'build/qt-style') or 'none: no headers')
