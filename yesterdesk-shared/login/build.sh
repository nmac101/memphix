#!/bin/sh
# build.sh OUT: the programs of the login screen, in the folder OUT.
set -eu
here=$(cd -- "$(dirname -- "$0")" && pwd)
cc -std=c17 -D_GNU_SOURCE -O2 -Wall -Wextra -s -I "$here/../../yesterdesk-nt/greeter" "$here/dock.c" "$here/../../yesterdesk-nt/greeter/res.c" "$here/../../yesterdesk-nt/greeter/pixbuf.c" -o "$1/dock" $(pkg-config --cflags --libs cairo cairo-xlib gdk-pixbuf-2.0 x11 xcursor) -lm
c++ -std=c++17 -O2 -s -ffunction-sections -Wl,--gc-sections,--as-needed -I "$here/../../yesterdesk-9x/tools" \
    "$here/setup-logon.cpp" -o "$1/setup-logon" $(pkg-config --cflags --libs gtk+-3.0 sdl2 xrandr x11)
gdk-pixbuf-thumbnailer -s 256 "$here/reactos.svg" "$1/reactos.png"
