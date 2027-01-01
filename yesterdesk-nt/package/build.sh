#!/bin/bash
# build.sh DOWNLOADS OUT: yesterdesk-nt as a part of another package, in the folder OUT,
# which may be moved anywhere. The programs are built here; Wine, which takes long,
# is a build of ours that DOWNLOADS keeps, checked against package/SHA256SUMS.
# The programs are the system's, and each user has a copy with their own Windows files.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
downloads=${1:?usage: package/build.sh DOWNLOADS OUT} out=${2:?usage: package/build.sh DOWNLOADS OUT}
release=v0.22.0 wine=11.0-3
mkdir -p "$downloads"
while read -r sum name; do
    file=$downloads/$name
    if ! sha256sum --status -c - <<< "$sum  $file" 2>/dev/null; then
        curl -fsSL --retry 3 -o "$file" "https://github.com/nmac101/yesterdesk/releases/download/wine-$wine/$name"
        sha256sum --quiet -c - <<< "$sum  $file"
    fi
done < "$root/package/SHA256SUMS"
rm -rf "$out"
"$root/bridge-wm/build.sh"
mkdir -p "$out/bin" "$out/w4w/bin" "$out/sources" "$out/wine"
for folder in bridge-wm greeter prefix resources scripts session wine xp-explorer; do
    cp -r "$root/$folder" "$out/sources/"
done
install -m755 "$("$root/w4w/build.sh" --path)" "$out/w4w/bin/w4w"
cp -r "$root/.local/bridge" "$out/bridge"
tar -C "$out/wine" --strip-components=1 -xJf "$downloads/yesterdesk-nt-wine-$wine-linux-amd64.tar.xz"
cp "$root/LICENSE" "$out/"
[[ $("$out/w4w/bin/w4w" patch-state --digest "$root/wine/patches") == "$(cat "$out/wine/yesterdesk-nt-patches")" ]] ||
    { echo 'The download is not the Wine of these patches: build it (wine/build.sh)' >&2; exit 1; }
program() {
    {
        printf '#!/bin/bash\nset -euo pipefail\npackage=$(dirname "$(dirname "$(readlink -f "$0")")")\n'
        printf 'sources=$package/sources version=%s\n' "$release"
        printf 'w4w=$package/w4w bridge=$package/bridge wine=$package/wine\n'
        printf 'build=%s\n' "$(cat "$out/w4w/bin/w4w" "$out/bridge/yesterdesk-nt-sources" "$root/package/SHA256SUMS" "$root"/package/*.sh "$root/scripts/setup.sh" | sha256sum | cut -c1-16)"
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
