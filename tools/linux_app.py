#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build build/Neo98.AppDir, the program folder of the package (tools/memphix_deb.py), without original Windows files."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from native_app import ROOT, build_host, build_fast
from build_dosbox_pure import core_dylib
from included_soundfont import install as install_soundfont

SETUP_FILES = ('linux_setup.py', 'setup_win98.py', 'direct_setup.py', 'win98_import.py', 'win98_c.py', 'win98_folder.py', 'win98_short_names.py',
               'win98_time_zone.py', 'win98_glide_driver.py', 'win98_first_boot.py', 'win98_cabs.py', 'win98_iso.py', 'win98_source.py', 'win98_boot.py',
               'import_registry.py', 'provenance.py', 'win98_isos.json')
LAUNCHER = r'''#!/bin/sh
set -eu
neo98_bundle=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
export NEO98_APP_MODE=1
export NEO98_DOSBOX_CORE="$neo98_bundle/usr/lib/neo98/libdosbox-pure.so"
export NEO98_SETUP_SCRIPT="$neo98_bundle/usr/share/neo98/setup/tools/linux_setup.py"
# The setup toolkit (tools/setup_toolkit.py): QEMU, mtools, cabextract,
# tesseract and Python, so installing from an ISO needs nothing installed.
if [ -d "$neo98_bundle/usr/lib/neo98/toolkit/bin" ]; then
    export NEO98_TOOLKIT="$neo98_bundle/usr/lib/neo98/toolkit"
    export PATH="$NEO98_TOOLKIT/bin:$NEO98_TOOLKIT/python/bin:$PATH"
    export PYTHONDONTWRITEBYTECODE=1
fi
if [ -f "$neo98_bundle/usr/lib/neo98/libshaderc.so.1" ]; then
    export NEO98_SHADERC_LIBRARY="$neo98_bundle/usr/lib/neo98/libshaderc.so.1"
fi
if [ "${1-}" = --open ]; then
    shift
    if [ "$#" -gt 0 ]; then
        exec "$neo98_bundle/usr/bin/neo98-host" --open-host "$1"
    fi
fi
if [ "${1-}" = --cli ]; then
    shift
    neo98_config=${NEO98_SETTINGS_DIR:-${XDG_CONFIG_HOME:-$HOME/.config}/neo98}
    if [ -z "${NEO98_WIN98_ROOT-}" ] && [ -r "$neo98_config/machine-path" ]; then
        IFS= read -r NEO98_WIN98_ROOT < "$neo98_config/machine-path" || true
        export NEO98_WIN98_ROOT
    fi
    exec "$neo98_bundle/usr/bin/neo98-cli" "$@"
fi
exec "$neo98_bundle/usr/bin/neo98-host" "$@"
'''
# Libraries every desktop Linux provides. Bundling them would tie the package to
# the build machine's graphics stack (libstdc++ and the Mesa drivers, for one).
DESKTOP_LIBRARIES = (
    'linux-vdso', 'ld-linux', 'libc.so', 'libm.so', 'libdl.so', 'libpthread.so', 'librt.so', 'libresolv.so',
    'libutil.so', 'libstdc++', 'libgcc_s', 'libatomic', 'libgtk-3', 'libgdk', 'libatk', 'libatspi', 'libcairo',
    'libpango', 'libharfbuzz', 'libfontconfig', 'libfreetype', 'libglib-2', 'libgobject', 'libgio', 'libgmodule',
    'libX', 'libxcb', 'libxkbcommon', 'libwayland', 'libdbus', 'libsystemd', 'libGL', 'libEGL', 'libOpenGL',
    'libvulkan', 'libdrm', 'libgbm', 'libasound', 'libpulse', 'libepoxy', 'libfribidi', 'libthai', 'libdatrie',
    'libgraphite2', 'libpng16', 'libz.so', 'libexpat', 'libffi', 'libpcre2', 'libmount', 'libblkid',
    'libselinux', 'libbrotli', 'libbz2', 'liblcms2', 'libpixman', 'libglycin', 'libseccomp', 'libuuid',
    'libudev', 'libinput', 'libgudev', 'libevdev', 'libmtdev', 'libwacom', 'libmvec')


def bundle_libraries(binaries, libraries):
    """Copy what the programs link beyond the desktop (SDL 2, for one) into
    usr/lib/neo98 and let them find it there."""
    pending, done = list(binaries), set()
    while pending:
        binary = pending.pop()
        if binary in done: continue
        done.add(binary)
        listing = subprocess.run(['ldd', str(binary)], capture_output=True, text=True).stdout
        located = {}
        for line in listing.splitlines():
            name, arrow, location = line.strip().partition(' => ')
            if arrow: located[name] = location.split(' (')[0].strip()
        # Only what this file names itself: what a desktop library needs comes
        # with the desktop.
        needed = subprocess.run(['patchelf', '--print-needed', str(binary)], capture_output=True, text=True,
                                check=True).stdout.split()
        for name in needed:
            if name.startswith(DESKTOP_LIBRARIES): continue
            location = located.get(name, 'not found')
            if location == 'not found': raise RuntimeError(f'{binary.name}: {name} not found')
            target = libraries / name
            if not target.exists():
                shutil.copy2(Path(location).resolve(), target); target.chmod(0o755)
                pending.append(target)
    for binary in done:
        rpath = '$ORIGIN' if binary.parent == libraries else '$ORIGIN/../lib/neo98'
        subprocess.run(['patchelf', '--set-rpath', rpath, str(binary)], check=True)


def package(no_build=False):
    if not no_build:
        build_host(vulkan=os.environ.get('NEO98_WITH_VULKAN', '1') == '1')
        build_fast('neo98_cli.cpp', 'neo98-cli')
    from check_release_embedded import check_dependencies
    for name in ('neo98-host', 'neo98-cli'):
        binary = ROOT / 'build/native-app' / name
        if b'uc_open' in binary.read_bytes():
            # The package may carry Apache-2.0 shaderc only because nothing in
            # it is GPLv2-only; Unicorn is, so it must never be in here.
            raise RuntimeError(f'{name} contains Unicorn; the Linux package must not')
        import json
        dependencies = Path(str(binary) + '.dependencies.json')
        problems = check_dependencies(json.loads(dependencies.read_text()))
        if problems: raise RuntimeError('\n'.join(problems))
    out = ROOT / 'build/Neo98.AppDir'
    staging = ROOT / f'build/.NEO98.AppDir-{os.getpid()}'
    if staging.exists(): shutil.rmtree(staging)
    binaries = staging / 'usr/bin'; libraries = staging / 'usr/lib/neo98'
    scripts = staging / 'usr/share/neo98/setup/tools'
    for folder in (binaries, libraries, scripts): folder.mkdir(parents=True)
    for name in ('neo98-host', 'neo98-cli'):
        shutil.copy2(ROOT / 'build/native-app' / name, binaries / name)
        subprocess.run(['strip', '--strip-unneeded', str(binaries / name)], check=True)
    # Without the table of saved states the app keeps no Windows states (tools/native_app.py, state_problems).
    layout = ROOT / 'build/native-app/neo98-host.layout'
    if layout.is_file():
        shutil.copy2(layout, binaries / 'neo98-host.layout')
    else:
        print(f'warning: {layout} is missing; this app saves no states of Windows programs', file=sys.stderr)
    shutil.copy2(core_dylib(), libraries / 'libdosbox-pure.so')
    bundle_libraries([binaries / 'neo98-host', binaries / 'neo98-cli',
                      libraries / 'libdosbox-pure.so'], libraries)
    toolkit = ROOT / 'build/setup-toolkit'
    if not (toolkit / 'manifest.json').is_file():
        print('warning: no setup toolkit (tools/setup_toolkit.py); ISO setup needs the tools installed', file=sys.stderr)
    else:
        shutil.copytree(toolkit, libraries / 'toolkit', symlinks=True)
    # The Vulkan renderer loads shaderc by name while a game runs. The package
    # carries it when the build machine has it. Nothing in the package is
    # GPLv2-only (there is no Unicorn on Linux), so the package as a whole is
    # distributed under the GPL version 3, which accepts Apache-2.0 shaderc.
    candidates = [ROOT / 'build/toolchain/usr/lib/x86_64-linux-gnu/libshaderc.so.1',
                  Path('/usr/lib/x86_64-linux-gnu/libshaderc.so.1')]
    if os.environ.get('NEO98_SYSROOT'):
        candidates.insert(0, Path(os.environ['NEO98_SYSROOT']) / 'usr/lib/x86_64-linux-gnu/libshaderc.so.1')
    shaderc = next((p for p in candidates if p.is_file()), None)
    if shaderc: shutil.copy2(shaderc, libraries / 'libshaderc.so.1')

    for name in SETUP_FILES: shutil.copy2(ROOT / 'tools' / name, scripts / name)
    shutil.copytree(ROOT / 'tools/freedos_boot', scripts / 'freedos_boot')
    shutil.copytree(ROOT / 'tools/direct_setup', scripts / 'direct_setup', ignore=shutil.ignore_patterns('__pycache__'))
    for name in ('NEO98HW.EXE', 'NEO98CAP.DRV', 'NEO98FF.DLL', 'CAMERA.EXE', 'CAMERA.LNK', 'LINUX.EXE'):
        shutil.copy2(ROOT / 'build/host-devices' / name, staging / 'usr/share/neo98' / name)
    # The desktop session (docs/DESKTOP-SESSION.md).
    shutil.copytree(ROOT / 'tools/memphix', staging / 'usr/share/memphix')
    install_soundfont(staging / 'usr/share/neo98')
    launcher = staging / 'AppRun'; launcher.write_text(LAUNCHER); launcher.chmod(0o755)
    shutil.copy2(ROOT / 'COPYING', staging / 'COPYING')
    shutil.copy2(ROOT / 'THIRD_PARTY.md', staging / 'THIRD_PARTY.md')
    shutil.copytree(ROOT / 'LICENSES', staging / 'LICENSES')
    shutil.copy2(ROOT / 'docs/FREEDOS-BOOT.md', staging / 'FREEDOS-BOOT.md')
    shutil.copy2(ROOT / 'third_party/dosbox-pure/LICENSE', staging / 'DOSBox-Pure-LICENSE')
    if out.exists(): shutil.rmtree(out)
    staging.rename(out)
    print(f'Linux app: {out}')
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--no-build', action='store_true')
    args = parser.parse_args()
    package(args.no_build)
    return 0

if __name__ == '__main__': raise SystemExit(main())
