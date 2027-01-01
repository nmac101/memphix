#!/bin/sh
# setup-screen.sh OUT: builds setup-screen.cpp, whose screen is that of yesterdesk-9x.
set -eu
here=$(cd -- "$(dirname -- "$0")" && pwd)
exec c++ -std=c++17 -O2 -s -ffunction-sections -Wl,--gc-sections,--as-needed -I "$here/../../yesterdesk-9x/tools" \
    "$here/setup-screen.cpp" -o "$1" $(pkg-config --cflags --libs gtk+-3.0 sdl2 xrandr x11)
