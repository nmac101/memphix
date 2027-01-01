#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""gtk_module.c in a program of GTK 3, and of GTK 2 where its headers are (test_gtk_module.c).
Needs a C compiler, xvfb-run and dbus-run-session:
    python3 yesterdesk-shared/portal/test_gtk_module.py"""
import os, subprocess, tempfile
from pathlib import Path

HERE = Path(__file__).parent
with tempfile.TemporaryDirectory() as name:
    subprocess.run(['sh', HERE / 'gtk_module.sh', name + '/gtk'], check=True)
    for version in (3, 2):
        if not (Path(name) / 'gtk' / {3: '3.0.0', 2: '2.10.0'}[version]).is_dir():
            continue
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', f'gtk+-{version}.0', 'gio-2.0'], text=True).split()
        subprocess.run(['cc', '-std=gnu11', '-g', '-Wall', '-Wextra', '-Wno-deprecated-declarations', HERE / 'test_gtk_module.c', '-o', name + '/test', *flags], check=True)
        # What GTK or GLib find wrong ends it.
        env = dict(os.environ, HOME=name, GTK_PATH=name + '/gtk', GTK_MODULES='yesterdesk', G_DEBUG='fatal-criticals', NO_AT_BRIDGE='1', GDK_BACKEND='x11')
        subprocess.run([*os.environ.get('UNDER', '').split(), 'xvfb-run', '-a', 'dbus-run-session', '--', name + '/test'], env=env, check=True, timeout=300)
        print(f'file dialogs of GTK {version} programs: ok')
