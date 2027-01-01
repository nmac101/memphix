#!/bin/bash
# install.sh [--reactos | --win7 | --win2k] : the XP shell's session. With --reactos,
# instead the "ReactOS Shell" session, which reads ~/.config/yesterdesk-nt/reactos-session.json.
# With --win7, instead the "Windows 7 Shell" session, which reads
# ~/.config/yesterdesk-nt/win7-session.json. With --win2k, instead the "Windows 2000 Shell"
# session, which reads ~/.config/yesterdesk-nt/win2k-session.json. The sessions of shells set up earlier stay; those
# that ran the Python supervisor of this checkout (before 0.18) run the C one.
# Also, per user, ~/.local/bin/yesterdesk-nt-wine (session/wine.c).
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
[[ $root != *$'\n'* ]] || exit 1
reactos=no
win7=no
win2k=no
if [[ ${1:-} == --reactos ]]; then
    reactos=yes
    shift
elif [[ ${1:-} == --win7 ]]; then
    win7=yes
    shift
elif [[ ${1:-} == --win2k ]]; then
    win2k=yes
    shift
fi
other=no
[[ $reactos == no && $win7 == no && $win2k == no ]] || other=yes
# As root (a fresh system without sudo) or through sudo
as_root() { if [[ $EUID -eq 0 ]]; then "$@"; else sudo "$@"; fi; }
wrapper=$(mktemp)
trap 'rm -f "$wrapper"' EXIT
# /usr/local/bin/NAME-session: the X11 session of a shell, with CONFIG, if not session.json
x11_session() {
    local name=$1 config=${2:-}
    if [[ -n $config ]]; then
        printf '#!/bin/bash\nexec %q %q --config "${XDG_CONFIG_HOME:-$HOME/.config}/yesterdesk-nt/%s" "$@"\n' \
            "$root/.local/bridge/linux-environment" "$root/.local/bridge/supervisor" "$config" > "$wrapper"
    else
        printf '#!/bin/bash\nexec %q %q "$@"\n' "$root/.local/bridge/linux-environment" "$root/.local/bridge/supervisor" > "$wrapper"
    fi
    as_root install -Dm755 "$wrapper" "/usr/local/bin/$name-session"
}
# The XP shell's session only when that is the shell being set up: with
# --reactos, --win7 or --win2k alone there is no session.json, and the login
# screen would list an "XP Shell" session that ends at once.
if [[ $other == no ]]; then
    x11_session xp-shell
    as_root install -Dm644 "$root/session/xp-shell.desktop" /usr/share/xsessions/xp-shell.desktop
    printf 'Installed Xsession. Configuration: ~/.config/yesterdesk-nt/session.json\n'
fi
# The file dialogs and screen sharing of Linux programs (session/linux-desktop.cpp).
as_root install -Dm644 "$root/package/yesterdesk-nt.portal" /usr/share/xdg-desktop-portal/portals/yesterdesk-nt.portal
as_root install -Dm644 "$root/package/yesterdesk-nt-portals.conf" /usr/share/xdg-desktop-portal/yesterdesk-nt-portals.conf
# yesterdesk-nt-wine: "wine" as the session runs it, for terminals outside the
# session. Per user, as it runs this user's checkout and session.json.
printf '#!/bin/bash\nexec %q "$@"\n' "$root/.local/bridge/yesterdesk-nt-wine" > "$wrapper"
install -Dm755 "$wrapper" "$HOME/.local/bin/yesterdesk-nt-wine"
printf 'Installed ~/.local/bin/yesterdesk-nt-wine\n'
if [[ $reactos == yes ]]; then
    x11_session reactos-shell reactos-session.json
    as_root install -Dm644 "$root/session/reactos-shell.desktop" /usr/share/xsessions/reactos-shell.desktop
    printf 'Installed the ReactOS shell Xsession. Configuration: ~/.config/yesterdesk-nt/reactos-session.json\n'
fi
if [[ $win7 == yes ]]; then
    x11_session windows7-shell win7-session.json
    as_root install -Dm644 "$root/session/windows7-shell.desktop" /usr/share/xsessions/windows7-shell.desktop
    printf 'Installed the Windows 7 shell Xsession. Configuration: ~/.config/yesterdesk-nt/win7-session.json\n'
fi
if [[ $win2k == yes ]]; then
    x11_session win2k-shell win2k-session.json
    as_root install -Dm644 "$root/session/win2k-shell.desktop" /usr/share/xsessions/win2k-shell.desktop
    printf 'Installed the Windows 2000 shell Xsession. Configuration: ~/.config/yesterdesk-nt/win2k-session.json\n'
fi
# Sessions of the other shells, set up earlier from this checkout with the
# Python supervisor (session/supervisor.py, gone in 0.18): the login screen
# lists them still, and they would end at once.
old=$(printf %q "$root/session/supervisor.py")
for shell in xp-shell:: reactos-shell:reactos-session.json windows7-shell:win7-session.json; do
    name=${shell%%:*} config=${shell#*:}
    config=${config#:}
    grep -qF -- "$old" "/usr/local/bin/$name-session" 2>/dev/null || continue
    x11_session "$name" "$config"
    printf 'Updated /usr/local/bin/%s-session to the C supervisor\n' "$name"
done
