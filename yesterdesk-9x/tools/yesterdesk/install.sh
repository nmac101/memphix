#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Installs the built package to /opt/yesterdesk and adds "Yesterdesk" to the login
# screen. --remove takes both away again; drive C: of the users stays.
set -eu
[ "$(id -u)" = 0 ] || { echo "Run this as root: sudo $0 $*" >&2; exit 1; }
session=/usr/share/xsessions/yesterdesk.desktop
apps=/usr/share/applications
speaker=/etc/udev/rules.d/70-yesterdesk-speaker.rules
serial=/etc/udev/rules.d/70-yesterdesk-serial.rules
keys=/etc/udev/hwdb.d/59-yesterdesk-keyboard.hwdb
portal=/usr/share/xdg-desktop-portal
apply_speaker() { command -v systemd-hwdb >/dev/null && systemd-hwdb update; command -v udevadm >/dev/null && udevadm control --reload && udevadm trigger --sysname-match='event*' && udevadm trigger --subsystem-match=tty || true; }
apply_types() { command -v update-desktop-database >/dev/null && update-desktop-database -q "$apps" || true; }
if [ "${1-}" = --remove ]; then rm -rf /opt/yesterdesk "$session" "$speaker" "$serial" "$keys" "$portal/portals/yesterdesk.portal" "$portal/yesterdesk-portals.conf" "$apps"/yesterdesk-*.desktop "$apps/yesterdesk-mimeapps.list"; apply_speaker; apply_types; exit 0; fi
bundle=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
[ -x "$bundle/AppRun" ] || { echo "Run the install.sh inside the built package (build/Neo98.AppDir/usr/share/yesterdesk)." >&2; exit 1; }
[ "$bundle" != /opt/yesterdesk ] || { echo "Yesterdesk is already installed from this folder." >&2; exit 1; }
rm -rf /opt/yesterdesk.new
cp -r --no-preserve=ownership "$bundle" /opt/yesterdesk.new
chmod -R a+rX /opt/yesterdesk.new
rm -rf /opt/yesterdesk
mv /opt/yesterdesk.new /opt/yesterdesk
install -Dm644 "$bundle/usr/share/yesterdesk/yesterdesk.desktop" "$session"
command -v restorecon >/dev/null && restorecon -R /opt/yesterdesk "$session" || true
install -Dm644 -t "$apps" "$bundle"/usr/share/yesterdesk/applications/*
install -Dm644 -t "$portal/portals" "$bundle/usr/share/yesterdesk/portal/yesterdesk.portal"
install -Dm644 -t "$portal" "$bundle/usr/share/yesterdesk/portal/yesterdesk-portals.conf"
apply_types
if [ -d /etc/udev ]; then
    install -Dm644 "$bundle/usr/share/yesterdesk/70-yesterdesk-speaker.rules" "$speaker"
    install -Dm644 "$bundle/usr/share/yesterdesk/70-yesterdesk-serial.rules" "$serial"
    install -Dm644 "$bundle/usr/share/yesterdesk/59-yesterdesk-keyboard.hwdb" "$keys"
    apply_speaker
fi
echo 'Installed. Choose "Yesterdesk" as the session on the login screen.'
