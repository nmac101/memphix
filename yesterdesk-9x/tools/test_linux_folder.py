#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build and run tools/test_linux_folder.cpp, test_linux_types.cpp, test_linux_control.cpp, test_linux_layout.cpp, test_linux_names.cpp, test_linux_icons.cpp, test_linux_canvas.cpp, test_linux_drives.cpp and test_sound_dls.cpp."""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98  # noqa: E402

with tempfile.TemporaryDirectory() as folder:
    pixbuf = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'gdk-pixbuf-2.0'], text=True).split()
    flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'gio-unix-2.0'], text=True).split()
    for name, extra in (('test_linux_folder', []), ('test_linux_types', flags), ('test_linux_control', []), ('test_linux_layout', []), ('test_linux_names', []), ('test_linux_icons', pixbuf),
                        ('test_linux_canvas', subprocess.check_output(['pkg-config', '--cflags', '--libs', 'sdl2'], text=True).split()),
                        ('test_linux_drives', [str(ROOT / 'src' / f'{part}.cpp') for part in ('files', 'volume', 'system_tree', 'sound_mixer')]),
                        ('test_sound_dls', [str(ROOT / 'src/sound_synth.cpp')])):
        binary = Path(folder) / name
        subprocess.run(['clang++', '-std=c++17', '-g', '-fsanitize=address,undefined', str(ROOT / f'tools/{name}.cpp'), *extra, '-o', str(binary)],
                       check=True, env=neo98.tool_environment())
        work = Path(folder) / f'{name}.d'
        work.mkdir()
        subprocess.run([binary, work], check=True)
