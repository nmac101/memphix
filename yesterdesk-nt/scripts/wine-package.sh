#!/bin/bash
# wine-package.sh OUT.tar.xz: the Wine that wine/build.sh built (.local/wine-install), with
# Wine's licenses and those of the libraries in its libs/ (LICENSES/), for package/build.sh.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
out=$(realpath -m -- "${1:?usage: scripts/wine-package.sh OUT.tar.xz}")
install=${WINE_INSTALL:-$root/.local/wine-install}
src=${WINE_SOURCE:-$root/.local/wine-upstream}
source "$root/wine/upstream.env"

case $(uname -m) in
    x86_64) pe=x86_64 ;;
    i?86) pe=i386 ;;
    *) echo "Wine is packaged on x86_64 or i386, not $(uname -m)" >&2; exit 1 ;;
esac
[[ -f $install/lib/wine/$pe-windows/yesterdesk-nt-controls.dll && -x $install/bin/wine ]] ||
    { echo "$install is not a Wine install built by wine/build.sh" >&2; exit 1; }
[[ $(git -C "$src" rev-parse HEAD) == "$WINE_COMMIT" ]] ||
    { echo "$src is not the Wine source of wine/upstream.env" >&2; exit 1; }
[[ $(cat "$src/.git/yesterdesk-nt-patches" 2>/dev/null) == "$(cat "$install/yesterdesk-nt-patches")" ]] ||
    { echo "$src is not patched as $install was built: run wine/build.sh again" >&2; exit 1; }

name=wine
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir -p "$(dirname "$out")"

# The binaries, with the licenses
cp -a "$install" "$stage/$name"
licenses=$stage/$name/LICENSES
mkdir -p "$licenses/libs"
cp "$src"/{LICENSE,COPYING.LIB,AUTHORS} "$licenses/"
cp "$root/LICENSE" "$licenses/yesterdesk-nt-LICENSE"
# Libraries that Wine builds into its PE modules (libs/zlib, libs/png, ...)
for lib in "$src"/libs/*/; do
    lib=${lib%/}
    mapfile -t notices < <(find "$lib" -maxdepth 1 -type f \
        \( -iname 'LICENSE*' -o -iname 'COPYING*' -o -iname 'COPYRIGHT*' -o -iname 'NOTICE*' \) | sort)
    # zlib and a few others state theirs in the README
    ((${#notices[@]})) || mapfile -t notices < <(find "$lib" -maxdepth 1 -type f -iname 'README*' | sort)
    ((${#notices[@]})) || continue
    mkdir -p "$licenses/libs/${lib##*/}"
    cp "${notices[@]}" "$licenses/libs/${lib##*/}/"
done
# lib/wine/*-unix/libfreetype-yesterdesk.so
mkdir "$licenses/libs/freetype"
cp "$root"/.local/freetype/{LICENSE.TXT,docs/FTL.TXT} "$licenses/libs/freetype/"
cat > "$stage/$name/README.yesterdesk-nt" <<EOF
This is Wine $WINE_TAG ($WINE_COMMIT) with the patches of yesterdesk-nt
(yesterdesk-nt/wine/patches of https://github.com/nmac101/yesterdesk), built by its
yesterdesk-nt/wine/build.sh with YESTERDESK_NT_RELEASE=1.

It is an unofficial build, not made or supported by the Wine project
(WineHQ). It contains no Microsoft files.

Wine is free software under the GNU Lesser General Public License,
version 2.1 or later (LICENSES/COPYING.LIB, LICENSES/LICENSE). The libraries
that Wine includes keep their own licenses (LICENSES/libs). Its source
is that of Wine, at https://gitlab.winehq.org/wine/wine (tag $WINE_TAG),
with the patches above, which wine/build.sh applies.

Portions of this software are copyright (C) 2024 The FreeType Project
(www.freetype.org), with yesterdesk-nt/wine/freetype.patch. All rights reserved.
EOF
tar -C "$stage" -cf - "$name" | xz -T0 -6 > "$out.new"
mv "$out.new" "$out"
