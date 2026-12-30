#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Installs the built package to /opt/memphix and adds "Memphix" to the login
# screen. --remove takes both away again; drive C: of the users stays.
set -eu
[ "$(id -u)" = 0 ] || { echo "Run this as root: sudo $0 $*" >&2; exit 1; }
session=/usr/share/xsessions/memphix.desktop
apps=/usr/share/applications
speaker=/etc/udev/rules.d/70-memphix-speaker.rules
serial=/etc/udev/rules.d/70-memphix-serial.rules
keys=/etc/udev/hwdb.d/59-memphix-keyboard.hwdb
portal=/usr/share/xdg-desktop-portal
apply_speaker() { command -v systemd-hwdb >/dev/null && systemd-hwdb update; command -v udevadm >/dev/null && udevadm control --reload && udevadm trigger --sysname-match='event*' && udevadm trigger --subsystem-match=tty || true; }
apply_types() { command -v update-desktop-database >/dev/null && update-desktop-database -q "$apps" || true; }
if [ "${1-}" = --remove ]; then rm -rf /opt/memphix "$session" "$speaker" "$serial" "$keys" "$portal/portals/memphix.portal" "$portal/memphix-portals.conf" "$apps"/memphix-*.desktop "$apps/memphix-mimeapps.list"; apply_speaker; apply_types; exit 0; fi
bundle=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
[ -x "$bundle/AppRun" ] || { echo "Run the install.sh inside the built package (build/Neo98.AppDir/usr/share/memphix)." >&2; exit 1; }
[ "$bundle" != /opt/memphix ] || { echo "Memphix is already installed from this folder." >&2; exit 1; }
rm -rf /opt/memphix.new
cp -r --no-preserve=ownership "$bundle" /opt/memphix.new
chmod -R a+rX /opt/memphix.new
rm -rf /opt/memphix
mv /opt/memphix.new /opt/memphix
install -Dm644 "$bundle/usr/share/memphix/memphix.desktop" "$session"
command -v restorecon >/dev/null && restorecon -R /opt/memphix "$session" || true
install -Dm644 -t "$apps" "$bundle"/usr/share/memphix/applications/*
install -Dm644 -t "$portal/portals" "$bundle/usr/share/memphix/portal/memphix.portal"
install -Dm644 -t "$portal" "$bundle/usr/share/memphix/portal/memphix-portals.conf"
apply_types
if [ -d /etc/udev ]; then
    install -Dm644 "$bundle/usr/share/memphix/70-memphix-speaker.rules" "$speaker"
    install -Dm644 "$bundle/usr/share/memphix/70-memphix-serial.rules" "$serial"
    install -Dm644 "$bundle/usr/share/memphix/59-memphix-keyboard.hwdb" "$keys"
    apply_speaker
fi
echo 'Installed. Choose "Memphix" as the session on the login screen.'
