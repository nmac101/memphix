# win4wine-session CONFIG: the session of the shell whose settings
# are ~/.config/win4wine/CONFIG
config=${XDG_CONFIG_HOME:-$HOME/.config}/win4wine/$1
if [[ ! -f $config ]]; then
    text="This shell is not set up for $USER yet.
Log in to another desktop or a console (Ctrl+Alt+F2) and run win4wine-setup (see docs/setup.md)."
    echo "$text" >&2
    xterm -fa Monospace -fs 12 -title win4wine -e sh -c 'echo "$1"; echo; echo "[Enter]"; read -r _' sh "$text"
    exit 1
fi
sync_tree
exec "$tree/.local/bridge/supervisor" --config "$config"
