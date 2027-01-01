# yesterdesk-nt-setup OPTIONS: scripts/setup.sh
if [[ $EUID -eq 0 ]]; then
    echo 'Run this as the user who will log in, not as root' >&2
    exit 2
fi
sync_tree
exec "$tree/scripts/setup.sh" "$@"
