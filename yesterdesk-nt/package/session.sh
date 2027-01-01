# yesterdesk-nt-session CONFIG: the session of the shell whose settings
# are ~/.config/yesterdesk-nt/CONFIG
config=${XDG_CONFIG_HOME:-$HOME/.config}/yesterdesk-nt/$1
case $1 in
    *win2k*) version=win2k ;;
    *win7*) version=win7 ;;
    *reactos*) version=reactos ;;
    *) version=xp ;;
esac
# stopped STOP REASON: the blue screen of this Windows, with the file that the messages go to
stopped() {
    local log assets=assets-$version
    [[ $version != xp ]] || assets=assets
    log=$(readlink "/proc/$$/fd/2")
    [[ -f $log ]] || log=
    exec "$bridge/stop-screen" "$version" "$1" "$2" "$log" --text "$tree/.local/$assets/stop.txt"
}
[[ -f $config ]] || stopped 7B "This Windows is not set up for $USER: there is no $config."
trap 'stopped 75 "The programs of the session could not be copied to $tree."' EXIT
sync_tree
trap - EXIT
exec "$tree/.local/bridge/linux-environment" "$tree/.local/bridge/supervisor" --config "$config"
