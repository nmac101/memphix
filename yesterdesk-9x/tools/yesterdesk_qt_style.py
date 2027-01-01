#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build tools/yesterdesk/qt_style.cpp for each Qt whose headers are here:
    python3 tools/yesterdesk_qt_style.py [FOLDER]    makes FOLDER/5/styles and FOLDER/6/styles
(qtbase5-dev and qt6-base-dev of Debian; FOLDER is build/qt-style). It works
with that version of Qt and every later one of the same number."""
from pathlib import Path
import platform, subprocess, sys, tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'tools/yesterdesk/qt_style.cpp'
MOC = {5: '/usr/lib/qt5/bin/moc', 6: '/usr/lib/qt6/libexec/moc'}


def build(folder):
    """The numbers of the Qts that it was built for."""
    made = []
    for number, moc in MOC.items():
        headers = Path(f'/usr/include/{platform.machine()}-linux-gnu/qt{number}')
        if not Path(moc).exists() or not (headers / 'QtWidgets/QProxyStyle').exists():
            continue
        includes = [f'-I{headers}'] + [f'-I{headers}/Qt{name}' for name in ('Core', 'Gui', 'Widgets')]
        out = Path(folder) / str(number) / 'styles/libyesterdesk.so'
        out.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory() as name:
            subprocess.run([moc, *includes, str(SOURCE), '-o', f'{name}/qt_style.moc'], check=True)
            subprocess.run(['c++', '-std=c++17', '-O2', '-fPIC', '-shared', '-s', '-Wall', '-Wextra', '-DQT_PLUGIN', '-DQT_NO_DEBUG', *includes, f'-I{name}',
                            str(SOURCE), '-o', str(out), *(f'-lQt{number}{lib}' for lib in ('Widgets', 'Gui', 'Core'))], check=True)
        made.append(number)
    return made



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
