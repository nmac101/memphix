#!/bin/bash
# build.sh BUILDS OUT: yesterdesk-nt as a part of another package, in the folder OUT,
# which may be moved anywhere. All of it is built here. Wine takes long, so BUILDS
# keeps it until its patches or its build change.
# The programs are the system's, and each user has a copy with their own Windows files.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
builds=${1:?usage: package/build.sh BUILDS OUT} out=${2:?usage: package/build.sh BUILDS OUT}
release=v0.22.0
"$root/bridge-wm/build.sh"
w4w=$("$root/w4w/build.sh" --path)
key=$({ "$w4w" patch-state --digest "$root/wine/patches"; cat "$root"/wine/{build.sh,upstream.env,freetype.patch}; } | sha256sum | cut -c1-16)
built=$builds/wine-$key.tar.xz
if [[ ! -f $built ]]; then
    YESTERDESK_NT_RELEASE=1 JOBS=${JOBS:-$(nproc)} "$root/wine/build.sh"
    "$root/scripts/wine-package.sh" "$built"
fi
rm -rf "$out"
mkdir -p "$out/bin" "$out/w4w/bin" "$out/sources" "$out/wine"
for folder in bridge-wm greeter prefix resources scripts session wine xp-explorer; do
    cp -r "$root/$folder" "$out/sources/"
done
install -m755 "$w4w" "$out/w4w/bin/w4w"
cp -r "$root/.local/bridge" "$out/bridge"
tar -C "$out/wine" --strip-components=1 -xJf "$built"
cp "$root/LICENSE" "$out/"
program() {
    {
        printf '#!/bin/bash\nset -euo pipefail\npackage=$(dirname "$(dirname "$(readlink -f "$0")")")\n'
        printf 'sources=$package/sources version=%s\n' "$release"
        printf 'w4w=$package/w4w bridge=$package/bridge wine=$package/wine\n'
        printf 'build=%s\n' "$(cat "$out/w4w/bin/w4w" "$out/bridge/yesterdesk-nt-sources" "$out/wine/yesterdesk-nt-patches" "$root/wine/freetype.patch" "$root"/package/*.sh "$root/scripts/setup.sh" | sha256sum | cut -c1-16)"
        cat "$root/package/sync.sh" "${@:2}"
    } > "$out/bin/yesterdesk-nt-$1"
    chmod 755 "$out/bin/yesterdesk-nt-$1"
}
program setup "$root/package/setup.sh"
program session "$root/package/session.sh"
install -m755 "$root/session/yesterdesk-nt" "$out/bin/"
"$root/package/setup-screen.sh" "$out/bin/setup-screen"
program wine - <<< 'exec "$tree/.local/bridge/yesterdesk-nt-wine" "$@"'
# The image of a CD or a floppy that a Linux program opens, as a double click in Windows.
program disc - <<< 'exec "$tree/.local/bridge/yesterdesk-nt-wine" "$tree/.local/bridge/linux-launch.exe" --mount-iso "Z:$(realpath -- "$1" | tr / \\\\)"'
