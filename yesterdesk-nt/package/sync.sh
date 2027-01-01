# Sourced by yesterdesk-nt-setup and yesterdesk-nt-session (package/build.sh): $tree, the
# user's own copy of the sources with everything built, brought to this
# version of the package.
#
# A copy, as the programs find each other from where they are, and the
# prefixes and the media's files are in $tree/.local too.
#
# From package/build.sh: build (changes with each package), sources, version, w4w, bridge, wine
tree=${XDG_DATA_HOME:-$HOME/.local/share}/yesterdesk-nt/checkout
# put NEW DEST: DEST becomes the folder NEW, at once
put() {
    rm -rf "$2.old"
    [[ ! -e $2 ]] || mv "$2" "$2.old"
    mv "$1" "$2"
    rm -rf "$2.old"
}
# copied FROM TO: a copy that its owner may write to
copied() {
    rm -rf "$2"
    cp -rv --reflink=auto "$1" "$2" | sed -u "s|.*/||; s/'\$//" >> "${YESTERDESK_NT_PROGRESS:-/dev/null}"
    chmod -R u+w "$2"
}
sync_tree() {
    local local=$tree/.local name file
    echo '=== Copying' >> "${YESTERDESK_NT_PROGRESS:-/dev/null}"
    mkdir -p "$local/bin" "$local/bridge"
    exec 9> "$local/package.lock"
    flock 9
    if [[ $(sed -n 2p "$tree/.yesterdesk-nt-packaged" 2>/dev/null) != "$package $build" ]]; then
        for name in "$sources"/*; do
            copied "$name" "$local/new"
            put "$local/new" "$tree/${name##*/}"
        done
        # New files, not new contents: a running session keeps its own
        for file in "$w4w"/bin/w4w "$bridge"/*; do
            name=$local/bridge/${file##*/}
            [[ $file != */bin/w4w ]] || name=$local/bin/w4w
            if [[ -d $file ]]; then
                copied "$file" "$name.new"
                put "$name.new" "$name"
                continue
            fi
            cp "$file" "$name.new"
            chmod u+w "$name.new"
            mv -f "$name.new" "$name"
        done
    fi
    # Wine beside the one in use; the login or yesterdesk-nt-setup puts it in its place.
    file=$local/wine-install
    [[ ! -e $file.next ]] || file=$file.next
    if [[ $(cat "$file/yesterdesk-nt-store" 2>/dev/null) != "$wine $build" ]]; then
        printf 'Copying Wine to %s\n' "$local"
        copied "$wine" "$local/wine-install.unpack"
        "$w4w/bin/w4w" patch-state --digest "$tree/wine/patches" > "$local/wine-install.unpack/yesterdesk-nt-patches"
        printf '%s\n' "$wine $build" > "$local/wine-install.unpack/yesterdesk-nt-store"
        put "$local/wine-install.unpack" "$local/wine-install.next"
        "$w4w/bin/w4w" wine-install --take "$local/wine-install" || true
    fi
    printf '%s\n%s\n' "$version" "$package $build" > "$tree/.yesterdesk-nt-packaged"  # last: all of it is there
    exec 9>&-
}
