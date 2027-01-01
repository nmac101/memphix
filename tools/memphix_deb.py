#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pack build/Neo98.AppDir (python3 neo98.py app --target linux-x64) as
build/memphix_VERSION_amd64.deb, with the login session. For Debian 13 and
Ubuntu 24.04 or later."""
from pathlib import Path
import shutil, subprocess, tempfile

import memphix_qt_style

ROOT = Path(__file__).resolve().parents[1]
DEPENDS = ('libc6 (>= 2.38)', 'libstdc++6 (>= 13.2)', 'libgtk-3-0t64', 'libx11-6', 'libxext6', 'libxrandr2', 'libxss1',
           'libxcursor1', 'libxi6', 'libxfixes3', 'libxcomposite1', 'libxdamage1', 'libxtst6', 'libpulse0', 'libasound2t64', 'libgl1', 'libudev1', 'libxkbcommon0', 'libvulkan1', 'zlib1g',
           'dbus-daemon', 'dbus-user-session', 'x11-xserver-utils', 'xauth', 'libpam-runtime', 'python3')
# What Setup needs to install Windows from an ISO, and a login screen.
RECOMMENDS = ('udisks2', 'libglib2.0-bin', 'cabextract', 'nasm', '7zip', 'alsa-utils', 'xserver-xorg', 'xserver-xephyr', 'xterm', 'x11-xkb-utils',
              'desktop-file-utils', 'xdg-desktop-portal', 'xdg-desktop-portal-gtk', 'pipewire', 'libcanberra-gtk3-module', 'libcanberra-pulse', 'lightdm | x-display-manager', 'polkitd', 'libgl1-mesa-dri')
# Wi-Fi and Bluetooth in the tray (not every computer has them, and NetworkManager
# is a decision about its network), and what memphix-mcp needs.
SUGGESTS = ('network-manager-gnome', 'blueman', 'python3-gi', 'gir1.2-atspi-2.0', 'at-spi2-core')
UDEV = '''if command -v udevadm >/dev/null && [ -d /run/udev ]; then
    ! command -v systemd-hwdb >/dev/null || systemd-hwdb update || true
    udevadm control --reload || true
    udevadm trigger --sysname-match='event*' || true
    udevadm trigger --subsystem-match=tty || true
fi
'''

# The login screen (docs/LOGIN-SCREEN.md) comes with the package, but only
# memphix-dm --enable puts it in the place of the one that the computer has.
SCRIPTS = {
    'postinst': UDEV + '''systemd-sysusers memphix-dm.conf
[ ! -d /run/systemd/system ] || systemctl daemon-reload || true
''',
    'prerm': '''[ "$1" != remove ] || /usr/sbin/memphix-dm --disable
''',
    'postrm': UDEV + '''[ ! -d /run/systemd/system ] || systemctl daemon-reload || true
[ "$1" != purge ] || rm -rf /var/lib/memphix-dm
''',
}


def main():
    bundle = ROOT / 'build/Neo98.AppDir'
    if not (bundle / 'usr/share/memphix/memphix-session').is_file():
        raise SystemExit('Build the package first: python3 neo98.py app --target linux-x64')
    built = ROOT / 'build/native-app/neo98-host'
    if built.is_file() and built.stat().st_mtime > (bundle / 'usr/bin/neo98-host').stat().st_mtime:
        raise SystemExit('The package is older than the program: python3 neo98.py app --target linux-x64')
    tag, commits, commit = subprocess.check_output(
        ['git', '-c', 'safe.directory=*', 'describe', '--tags', '--long', '--match', 'v*'], cwd=ROOT, text=True).strip().rsplit('-', 2)
    version = f'{tag[1:]}+memphix{commits}.{commit}'
    out = ROOT / f'build/memphix_{version}_amd64.deb'
    with tempfile.TemporaryDirectory(dir=ROOT / 'build') as name:
        root = Path(name) / 'root'
        shutil.copytree(bundle, root / 'opt/memphix', symlinks=True)
        if len(memphix_qt_style.build(root / 'opt/memphix/usr/share/memphix/qt')) < 2:
            print('Without the style for each Qt: qtbase5-dev and qt6-base-dev are not both here')
        memphix_qt_style.gtk(root / 'opt/memphix/usr/share/memphix/libmemphix-gtk.so')
        memphix_qt_style.cast(root / 'opt/memphix/usr/share/memphix/memphix-cast')
        for source, target in (('usr/share/memphix/memphix.desktop', 'usr/share/xsessions/memphix.desktop'),
                               *((f'usr/share/memphix/applications/{file.name}', f'usr/share/applications/{file.name}')
                                 for file in sorted((bundle / 'usr/share/memphix/applications').iterdir())),
                               ('usr/share/memphix/70-memphix-speaker.rules', 'usr/lib/udev/rules.d/70-memphix-speaker.rules'),
                               ('usr/share/memphix/70-memphix-serial.rules', 'usr/lib/udev/rules.d/70-memphix-serial.rules'),
                               ('usr/share/memphix/59-memphix-keyboard.hwdb', 'usr/lib/udev/hwdb.d/59-memphix-keyboard.hwdb'),
                               ('usr/share/memphix/portal/memphix.portal', 'usr/share/xdg-desktop-portal/portals/memphix.portal'),
                               ('usr/share/memphix/portal/memphix-portals.conf', 'usr/share/xdg-desktop-portal/memphix-portals.conf'),
                               ('usr/share/memphix/login/memphix-dm.service', 'usr/lib/systemd/system/memphix-dm.service'),
                               ('usr/share/memphix/login/memphix-dm.sysusers', 'usr/lib/sysusers.d/memphix-dm.conf'),
                               ('usr/share/memphix/login/memphix-dm.pam', 'etc/pam.d/memphix-dm'),
                               ('usr/share/memphix/login/memphix-dm-guest.pam', 'etc/pam.d/memphix-dm-guest'),
                               ('usr/share/memphix/login/memphix-guest.rules', 'usr/share/polkit-1/rules.d/memphix-guest.rules'),
                               ('THIRD_PARTY.md', 'usr/share/doc/memphix/copyright')):
            (root / target).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(bundle / source, root / target)
        (root / 'usr/sbin').mkdir()
        (root / 'usr/bin').mkdir(parents=True, exist_ok=True)
        (root / 'usr/bin/memphix-window').symlink_to('/opt/memphix/usr/share/memphix/memphix-window')
        (root / 'usr/sbin/memphix-dm').symlink_to('/opt/memphix/usr/share/memphix/login/memphix-dm')
        subprocess.run(['chmod', '-R', 'u=rwX,go=rX', str(root)], check=True)
        size = sum(file.lstat().st_size for file in root.rglob('*') if not file.is_dir()) // 1024
        control = root / 'DEBIAN'
        control.mkdir(mode=0o755)
        (control / 'control').write_text(
            f'Package: memphix\nVersion: {version}\nArchitecture: amd64\nSection: x11\nPriority: optional\n'
            f'Maintainer: nmac101 <34165961+nmac101@users.noreply.github.com>\nInstalled-Size: {size}\n'
            f'Depends: {", ".join(DEPENDS)}\nRecommends: {", ".join(RECOMMENDS)}\nSuggests: {", ".join(SUGGESTS)}\n'
            'Homepage: https://github.com/nmac101/memphix\n'
            'Description: Windows 98 as the X11 desktop, for Windows and Linux programs\n'
            ' A login session in which the real Windows 98 is the desktop, the taskbar and\n'
            ' the window manager. Contains no Windows files: Setup asks for your own CD image.\n')
        (control / 'conffiles').write_text('/etc/pam.d/memphix-dm\n/etc/pam.d/memphix-dm-guest\n')
        for script, text in SCRIPTS.items():
            (control / script).write_text('#!/bin/sh\nset -e\n' + text)
            (control / script).chmod(0o755)
        subprocess.run(['dpkg-deb', '--root-owner-group', '--build', str(root), str(out)], check=True)
    print(f'Package: {out}')


if __name__ == '__main__':
    main()
