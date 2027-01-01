#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pack build/Neo98.AppDir (python3 neo98.py app --target linux-x64) as
build/yesterdesk_VERSION_amd64.deb, with the login session. For Debian 13 and
Ubuntu 24.04 or later."""
from pathlib import Path
import shutil, subprocess, tempfile

import yesterdesk_qt_style

ROOT = Path(__file__).resolve().parents[1]
DEPENDS = ('libc6 (>= 2.38)', 'libstdc++6 (>= 13.2)', 'libgtk-3-0t64', 'libx11-6', 'libxext6', 'libxrandr2', 'libxss1',
           'libxcursor1', 'libxi6', 'libxfixes3', 'libxcomposite1', 'libxdamage1', 'libxtst6', 'libpulse0', 'libasound2t64', 'libgl1', 'libudev1', 'libxkbcommon0', 'libvulkan1', 'zlib1g',
           'dbus-daemon', 'dbus-user-session', 'x11-xserver-utils', 'xauth', 'libpam-runtime', 'python3',
           # win4wine, for the other versions of Windows: its Wine, its window manager and what makes its files
           'libfreetype6', 'libfontconfig1', 'libgnutls30t64', 'libunwind8', 'libxrender1', 'libxinerama1', 'libegl1', 'libcups2t64', 'libdbus-1-3', 'libwayland-client0',
           'libxcb-composite0', 'libxcb-damage0', 'libxcb-shape0', 'libxcb-xtest0', 'libxcb-randr0', 'libxcb-present0', 'libxcb-render0', 'libxcb-xfixes0', 'librsvg2-common',
           'xvfb', 'x11-xkb-utils', 'xinput', 'xterm', 'cabextract', '7zip', 'curl', 'ca-certificates', 'locales')
# What Setup needs to install Windows from an ISO, and a login screen; for win4wine its sound and film formats, network drives and printers.
RECOMMENDS = ('udisks2', 'libglib2.0-bin', 'nasm', 'alsa-utils', 'xserver-xorg', 'xserver-xephyr',
              'desktop-file-utils', 'xdg-desktop-portal', 'xdg-desktop-portal-gtk', 'pipewire', 'libcanberra-gtk3-module', 'libcanberra-pulse', 'lightdm | x-display-manager', 'polkitd', 'libgl1-mesa-dri',
              'gstreamer1.0-plugins-base', 'gstreamer1.0-plugins-good', 'gstreamer1.0-plugins-ugly', 'gstreamer1.0-libav', 'gvfs-backends', 'gvfs-fuse', 'cups-client')
# Wi-Fi and Bluetooth in the tray (not every computer has them, and NetworkManager
# is a decision about its network), and what yesterdesk-mcp needs.
SUGGESTS = ('network-manager-gnome', 'blueman', 'python3-gi', 'gir1.2-atspi-2.0', 'at-spi2-core')
UDEV = '''if command -v udevadm >/dev/null && [ -d /run/udev ]; then
    ! command -v systemd-hwdb >/dev/null || systemd-hwdb update || true
    udevadm control --reload || true
    udevadm trigger --sysname-match='event*' || true
    udevadm trigger --subsystem-match=tty || true
fi
'''

# The login screen (docs/LOGIN-SCREEN.md) comes with the package, but only
# yesterdesk-dm --enable puts it in the place of the one that the computer has.
SCRIPTS = {
    # win4wine's shells of English discs need this locale.
    'postinst': UDEV + '''locale -a | grep -qix en_US.utf8 || localedef --no-archive -i en_US -f UTF-8 en_US.UTF-8 || true
systemd-sysusers yesterdesk-dm.conf
# The session that LightDM remembers of each user, from when this was Memphix.
(cd /var/lib/AccountsService/users && sed -i 's/^\\(X\\?Session=\\)memphix/\\1yesterdesk/' *) 2>/dev/null || true
[ ! -d /run/systemd/system ] || systemctl daemon-reload || true
''',
    'prerm': '''[ "$1" != remove ] || /usr/sbin/yesterdesk-dm --disable
''',
    'postrm': UDEV + '''[ ! -d /run/systemd/system ] || systemctl daemon-reload || true
[ "$1" != purge ] || rm -rf /var/lib/yesterdesk-dm
''',
}


def main():
    bundle = ROOT / 'build/Neo98.AppDir'
    if not (bundle / 'usr/share/yesterdesk/yesterdesk-session').is_file():
        raise SystemExit('Build the package first: python3 neo98.py app --target linux-x64')
    built = ROOT / 'build/native-app/neo98-host'
    if built.is_file() and built.stat().st_mtime > (bundle / 'usr/bin/neo98-host').stat().st_mtime:
        raise SystemExit('The package is older than the program: python3 neo98.py app --target linux-x64')
    tag, commits, commit = subprocess.check_output(
        ['git', '-c', 'safe.directory=*', 'describe', '--tags', '--long', '--match', 'v*'], cwd=ROOT, text=True).strip().rsplit('-', 2)
    version = f'{tag[1:]}+yesterdesk{commits}.{commit}'
    out = ROOT / f'build/yesterdesk_{version}_amd64.deb'
    with tempfile.TemporaryDirectory(dir=ROOT / 'build') as name:
        root = Path(name) / 'root'
        shutil.copytree(bundle, root / 'opt/yesterdesk', symlinks=True)
        if len(yesterdesk_qt_style.build(root / 'opt/yesterdesk/usr/share/yesterdesk/qt')) < 2:
            print('Without the style for each Qt: qtbase5-dev and qt6-base-dev are not both here')
        yesterdesk_qt_style.gtk(root / 'opt/yesterdesk/usr/share/yesterdesk/libyesterdesk-gtk.so')
        yesterdesk_qt_style.cast(root / 'opt/yesterdesk/usr/share/yesterdesk/yesterdesk-cast')
        # The other versions of Windows (docs/WINDOWS-VERSIONS.md).
        subprocess.run([ROOT / 'win4wine/package/build.sh', ROOT / 'build/downloads/win4wine', root / 'opt/yesterdesk/win4wine'], check=True)
        (root / 'etc/pam.d').mkdir(parents=True)
        shutil.copyfile(ROOT / 'win4wine/greeter/win4wine-lock.pam', root / 'etc/pam.d/win4wine-lock')
        (root / 'usr/share/xsessions').mkdir(parents=True)
        for shell, title, desktop in (('win2k', 'Windows 2000', 'Windows2000-Shell'), ('xp', 'Windows XP', 'XP-Shell'),
                                        ('win7', 'Windows 7', 'Windows7-Shell'), ('reactos', 'ReactOS', 'ReactOS-Shell')):
            (root / f'usr/share/xsessions/yesterdesk-{shell}.desktop').write_text(
                f'[Desktop Entry]\nName={title}\nComment={title} as the desktop, for Windows and Linux programs\n'
                f'Exec=/opt/yesterdesk/usr/share/yesterdesk/yesterdesk-nt {shell}\nType=Application\nDesktopNames={desktop}\n')
        for source, target in (('usr/share/yesterdesk/yesterdesk.desktop', 'usr/share/xsessions/yesterdesk.desktop'),
                               *((f'usr/share/yesterdesk/applications/{file.name}', f'usr/share/applications/{file.name}')
                                 for file in sorted((bundle / 'usr/share/yesterdesk/applications').iterdir())),
                               ('usr/share/yesterdesk/70-yesterdesk-speaker.rules', 'usr/lib/udev/rules.d/70-yesterdesk-speaker.rules'),
                               ('usr/share/yesterdesk/70-yesterdesk-serial.rules', 'usr/lib/udev/rules.d/70-yesterdesk-serial.rules'),
                               ('usr/share/yesterdesk/59-yesterdesk-keyboard.hwdb', 'usr/lib/udev/hwdb.d/59-yesterdesk-keyboard.hwdb'),
                               ('usr/share/yesterdesk/portal/yesterdesk.portal', 'usr/share/xdg-desktop-portal/portals/yesterdesk.portal'),
                               ('usr/share/yesterdesk/portal/yesterdesk-portals.conf', 'usr/share/xdg-desktop-portal/yesterdesk-portals.conf'),
                               ('usr/share/yesterdesk/login/yesterdesk-dm.service', 'usr/lib/systemd/system/yesterdesk-dm.service'),
                               ('usr/share/yesterdesk/login/yesterdesk-dm.sysusers', 'usr/lib/sysusers.d/yesterdesk-dm.conf'),
                               ('usr/share/yesterdesk/login/yesterdesk-dm.pam', 'etc/pam.d/yesterdesk-dm'),
                               ('usr/share/yesterdesk/login/yesterdesk-dm-guest.pam', 'etc/pam.d/yesterdesk-dm-guest'),
                               ('usr/share/yesterdesk/login/yesterdesk-guest.rules', 'usr/share/polkit-1/rules.d/yesterdesk-guest.rules'),
                               ('THIRD_PARTY.md', 'usr/share/doc/yesterdesk/copyright')):
            (root / target).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(bundle / source, root / target)
        (root / 'usr/sbin').mkdir()
        (root / 'usr/bin').mkdir(parents=True, exist_ok=True)
        (root / 'usr/bin/yesterdesk-window').symlink_to('/opt/yesterdesk/usr/share/yesterdesk/yesterdesk-window')
        (root / 'usr/sbin/yesterdesk-dm').symlink_to('/opt/yesterdesk/usr/share/yesterdesk/login/yesterdesk-dm')
        subprocess.run(['chmod', '-R', 'u=rwX,go=rX', str(root)], check=True)
        size = sum(file.lstat().st_size for file in root.rglob('*') if not file.is_dir()) // 1024
        control = root / 'DEBIAN'
        control.mkdir(mode=0o755)
        (control / 'control').write_text(
            f'Package: yesterdesk\nVersion: {version}\nArchitecture: amd64\nConflicts: memphix\nReplaces: memphix\nProvides: memphix\nSection: x11\nPriority: optional\n'
            f'Maintainer: nmac101 <34165961+nmac101@users.noreply.github.com>\nInstalled-Size: {size}\n'
            f'Depends: {", ".join(DEPENDS)}\nRecommends: {", ".join(RECOMMENDS)}\nSuggests: {", ".join(SUGGESTS)}\n'
            'Homepage: https://github.com/nmac101/yesterdesk\n'
            'Description: Windows 98 as the X11 desktop, for Windows and Linux programs\n'
            ' A login session in which the real Windows 98 is the desktop, the taskbar and\n'
            ' the window manager. Windows 2000, XP, 7 and ReactOS can be added (win4wine).\n'
            ' Contains no Windows files: Setup asks for your own CD image.\n')
        (control / 'conffiles').write_text('/etc/pam.d/yesterdesk-dm\n/etc/pam.d/yesterdesk-dm-guest\n/etc/pam.d/win4wine-lock\n')
        for script, text in SCRIPTS.items():
            (control / script).write_text('#!/bin/sh\nset -e\n' + text)
            (control / script).chmod(0o755)
        subprocess.run(['dpkg-deb', '--root-owner-group', '--build', str(root), str(out)], check=True)
    print(f'Package: {out}')


if __name__ == '__main__':
    main()
