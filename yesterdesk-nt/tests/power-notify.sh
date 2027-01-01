#!/bin/sh
# What programs hear of the battery and the lock: tests/power-notify.sh WINE POWER_NOTIFY_EXE
# LINUX_DESKTOP_EXE SUPPLY, on an X display of its own. SUPPLY is a folder that stands in for
# /sys/class/power_supply, mounted there (podman run -v SUPPLY:/sys/class/power_supply).
wine=$1 program=$2 half=$3 supply=$4 failures=0
check() { if eval "$2"; then echo "ok: $1"; else echo "FAIL: $1"; failures=$((failures + 1)); fi; }
set_supply() { mkdir -p $supply/AC $supply/BAT0
    echo Mains > $supply/AC/type; echo $1 > $supply/AC/online; echo Battery > $supply/BAT0/type; echo 1 > $supply/BAT0/present
    echo $2 > $supply/BAT0/status; echo $3 > $supply/BAT0/capacity; echo System > $supply/BAT0/scope
    echo 1000000 > $supply/BAT0/energy_full; echo ${3}0000 > $supply/BAT0/energy_now; echo 20000 > $supply/BAT0/power_now; }
set_supply 1 Charging 80
"$wine" "$program" | tr -d '\r'
"$wine" "$program" listen > /tmp/power-notify.$$ &
sleep 3
"$wine" "$half" --power status
set_supply 0 Discharging 79
"$wine" "$half" --power status
"$wine" "$half" --session lock
"$wine" "$half" --session unlock
wait
got=$(tr -d '\r' < /tmp/power-notify.$$ | grep '^source\|^percentage\|^power event\|^session [0-9]' | tr '\n' '|')
rm -f /tmp/power-notify.$$
echo "$got"
check "the first values, then only the changes, lock and unlock" \
    'echo "$got" | grep -qx "\(source 0|percentage 80|\|percentage 80|source 0|\)source 1|percentage 79|session 7, id [0-9]*|session 8, id [0-9]*|"'
echo "$failures failures"
[ $failures = 0 ]
