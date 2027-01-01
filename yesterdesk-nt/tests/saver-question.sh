#!/bin/sh
# Who may refuse the screen saver: tests/saver-question.sh WINE SAVER_REFUSAL_EXE LINUX_DESKTOP_EXE,
# on an X display of its own (Xvfb).
wine=$1 program=$2 half=$3 failures=0
request=/tmp/saver-request.$$
export YESTERDESK_NT_EXTERNAL_SHELL=1 YESTERDESK_NT_LOCK_REQUEST="Z:\\tmp\\saver-request.$$"
ask() { # NAME WHAT SECURE EXPECTED LINES
    rm -f $request
    "$wine" "$program" $2 > /tmp/saver-out.$$ & pid=$!
    sleep 2.5
    "$wine" "$half" --saver $3 ${6:-0}; code=$?
    wait $pid
    found=$(tr -d '\r' < /tmp/saver-out.$$ | grep -c '^asked '"$3")
    if [ $code = $4 ] && [ $found = $5 ] && [ ! -e $request ]; then echo "ok: $1"
    else echo "FAIL: $1 (answer $code, asked $found times, request '$(cat $request 2>/dev/null)')"; failures=$((failures + 1)); fi
}
ask "a program that passes the message on" passes 0 1 1
ask "one that refuses" refuses 0 0 1
ask "a secure screen saver, with SCF_ISSECURE" passes 1 1 1
ask "which can be refused" refuses 1 0 1
ask "the dialog in front refuses" modal 0 0 1
ask "a hung program has no say, and starts nothing later" hangs 0 1 0
rm -f $request
"$wine" "$half" --saver 0 0; code=$?
if [ $code = 1 ]; then echo "ok: no window in front"; else echo "FAIL: no window in front"; failures=$((failures + 1)); fi
"$wine" "$program" send
if [ "$(cat $request 2>/dev/null)" = saver ]; then echo "ok: a program starts it"
else echo "FAIL: a program starts it"; failures=$((failures + 1)); fi
rm -f $request /tmp/saver-out.$$
echo "$failures failures"
[ $failures = 0 ]
