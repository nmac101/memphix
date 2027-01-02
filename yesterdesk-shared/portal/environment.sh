# SPDX-License-Identifier: GPL-2.0-or-later
# What makes the questions and file dialogs of Linux programs those of Windows, for the
# scripts that start a session. "yesterdesk_portal NAME", with this folder in $portal:
# $asks goes in front of the PATH of Linux programs. NAME.portal is the installed file.
yesterdesk_portal() {
    # Themes that each session writes: those of versions up to 367 had another spelling.
    data=${XDG_DATA_HOME:-$HOME/.local/share}
    rm -rf "$HOME/.themes/YesterDesk-"* "$data/icons/YesterDesk-Icons" "$data/sounds/YesterDesk" "$data/sounds/YesterDesk-NT"
    # Plain questions are message boxes of Windows (message-box), where the program
    # they ask with is installed: without it they know another way.
    asks=${XDG_RUNTIME_DIR:-${XDG_CONFIG_HOME:-$HOME/.config}/$1}/$1-ask
    mkdir -p "$asks"
    for name in zenity kdialog xmessage; do
        rm -f "$asks/$name"
        ! command -v "$name" >/dev/null || ln -s "$portal/message-box" "$asks/$name"
    done
    # Programs that can let the desktop show their file dialogs do so (dialogs.h).
    if [ -e "/usr/share/xdg-desktop-portal/portals/$1.portal" ] && [ -e /usr/share/dbus-1/services/org.freedesktop.portal.Desktop.service ]; then
        export GTK_USE_PORTAL=1 GDK_DEBUG="${GDK_DEBUG:+$GDK_DEBUG,}portals"
    fi
    # Programs of GTK that make their file dialogs themselves get them too (gtk_module.c),
    # and the menus of GTK 4 hang from their buttons as in Windows (gtk4_module.c).
    if [ -d "$portal/gtk" ]; then
        export GTK_PATH="$portal/gtk${GTK_PATH:+:$GTK_PATH}" GTK_MODULES="${GTK_MODULES:+$GTK_MODULES:}yesterdesk"
    fi
}
