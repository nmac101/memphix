#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# gtk_module.sh FOLDER [OPTION...]: builds gtk_module.c for each GTK whose headers are here,
# into FOLDER as GTK_PATH wants it (environment.sh), and gtk4_module.c for GTK 4.
# They are not linked with GTK: the program is.
set -e
folder=$1
shift
for version in 3.0.0 2.10.0; do
    case $version in 3*) gtk="gtk+-3.0" ;; *) gtk="gtk+-2.0" ;; esac
    if ! pkg-config --exists "$gtk"; then
        echo "Without the file dialogs of Windows in programs of $gtk: its headers are not here"
        continue
    fi
    mkdir -p "$folder/$version/modules"
    # shellcheck disable=SC2046
    cc -std=gnu11 -O2 -fPIC -shared -s -Wall -Wextra -Wno-deprecated-declarations "$@" $(pkg-config --cflags "$gtk" gio-2.0) \
        -o "$folder/$version/modules/libyesterdesk.so" "$(dirname -- "$0")/gtk_module.c"
done
mkdir -p "$folder/4.0.0/immodules"
# shellcheck disable=SC2046
cc -std=gnu11 -O2 -fPIC -shared -s -Wall -Wextra $(pkg-config --cflags gio-2.0 x11) \
    -o "$folder/4.0.0/immodules/libyesterdesk.so" "$(dirname -- "$0")/gtk4_module.c"
